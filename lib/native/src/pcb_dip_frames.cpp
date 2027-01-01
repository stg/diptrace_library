#include "pcb_dip_input.hpp"
#include "pcb_import_frame.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace diptrace::detail {
namespace {
using geometry::Point;
using Node = LibraryImport::Node;
constexpr auto pi = std::numbers::pi;
constexpr auto turn = 2*pi;

double full_turn(double angle) {
    const auto reduced = std::fmod(angle, turn);
    return reduced < 0. ? reduced + turn : reduced;
}

Point position(LibraryImport& rows, Node node, std::string_view type) {
    return {rows.number(type, node, "X"), rows.number(type, node, "Y")};
}

void set_position(LibraryImport& rows, Node node, std::string_view type, Point point) {
    rows.update(type, node, {{"X", point.x}, {"Y", point.y}});
}

void rotate_fields(LibraryImport& rows, Node node, std::string_view type, const char* x, const char* y, double angle) {
    const auto changed = geometry::transform({rows.number(type, node, x), rows.number(type, node, y)}, {}, angle);
    rows.update(type, node, {{x, changed.x}, {y, changed.y}});
}

std::vector<Node> point_slots(LibraryImport& rows, Node owner, std::string_view kind) {
    if (const auto points = rows.child(owner, kind)) return rows.children(*points, "pt");
    return {};
}

std::vector<Point> basic_copper(std::int64_t shape, double width, double height) {
    const auto x = width / 2, y = height / 2;
    std::vector<Point> result;
    switch (shape) {
    case 0:
        for (int step = 0; step < 20; ++step) {
            const auto angle = turn * step / 20;
            result.push_back({x*std::cos(angle), y*std::sin(angle)});
        }
        break;
    case 1: {
        const auto radius = std::min(x, y), distance = std::abs(x-y);
        for (const int side : {1, -1}) for (int step = 0; step < 8; ++step) {
            const auto angle = side*pi/2 - step*pi/7;
            const auto u = side*distance + radius*std::cos(angle), v = radius*std::sin(angle);
            result.push_back(width > height ? Point{u, v} : Point{v, u});
        }
        break;
    }
    case 2:
        return {{-x,-y}, {x,-y}, {x,y}, {-x,y}};
    case 4: {
        const auto center = x-y;
        result = {{x,y}, {-x,y}, {-x,center}};
        for (int step = 1; step <= 12; ++step) {
            const auto angle = pi + step*pi/12;
            result.push_back({x*std::cos(angle), center + x*std::sin(angle)});
        }
        break;
    }
    }
    return result;
}

void rebase_copper(LibraryImport& rows, Node pad, double angle, std::vector<Node>& discarded) {
    const auto shape = rows.integer("PcbPad", pad, "PadShape_New");
    if (shape < 0 || shape > 4) return;
    auto points = rows.child(pad, "PadPoints_New");
    std::vector<Point> vertices;
    if (shape == 3) {
        if (!points) return;
        for (const auto row : rows.children(*points, "pt")) {
            const auto p = geometry::transform(position(rows, row, "Point"), {}, angle);
            set_position(rows, row, "Point", p);
            vertices.push_back(p);
        }
    } else {
        const auto width = rows.get("PcbPad", pad, "PadWidth_New"), height = rows.get("PcbPad", pad, "PadHeight_New");
        if (std::holds_alternative<Null>(width) || std::holds_alternative<Null>(height)) return;
        const auto w = rows.number("PcbPad", pad, "PadWidth_New"), h = rows.number("PcbPad", pad, "PadHeight_New");
        if ((shape == 0 || shape == 1) && std::abs(w-h) <= .02) return;
        vertices = basic_copper(shape, w, h);
        if (points) {
            const auto old = rows.children(*points, "pt");
            discarded.insert(discarded.end(), old.begin(), old.end());
        } else points = rows.append("Points", pad, "PadPoints_New");
        for (auto& p : vertices) {
            p = geometry::transform(p, {}, angle);
            (void)rows.append("Point", *points, "pt", {{"X", p.x}, {"Y", p.y}});
        }
        rows.update("PcbPad", pad, {{"PadShape_New", std::int64_t{3}}});
    }
    if (const auto bounds = geometry::point_bounds(vertices))
        rows.update("PcbPad", pad, {{"PadWidth_New", bounds->width()}, {"PadHeight_New", bounds->height()}});
}

void rebase_drawing(LibraryImport& rows, Node shape, double angle, bool half_turn) {
    const auto points = point_slots(rows, shape, "Points_New");
    if (points.empty()) return;
    const auto type = rows.integer("PcbPatternDrawing", shape, "Type");
    if (type <= 0) return;
    if (half_turn && type == 7)
        rows.update("PcbPatternDrawing", shape, {{"TextAngle", full_turn(rows.number("PcbPatternDrawing", shape, "TextAngle")+pi)},
            {"TextAlign", -rows.integer("PcbPatternDrawing", shape, "TextAlign")}});
    if (!half_turn && points.size() == 2 && type > 1 && type < 6) {
        const auto a = position(rows, points[0], "Point"), b = position(rows, points[1], "Point");
        const auto width = std::abs(a.x-b.x), height = std::abs(a.y-b.y);
        if ((type == 3 || type == 5) && std::abs(width-height) < .3) {
            const auto center = geometry::transform({geometry::stable_midpoint(a.x,b.x), geometry::stable_midpoint(a.y,b.y)}, {}, angle);
            const auto radius = width / 2;
            set_position(rows, points[0], "Point", {center.x-radius, center.y-radius});
            set_position(rows, points[1], "Point", {center.x+radius, center.y+radius});
        } else {
            const auto first = geometry::transform(a, {}, angle), last = geometry::transform(b, {}, angle);
            set_position(rows, points[0], "Point", {std::min(first.x,last.x), std::min(first.y,last.y)});
            set_position(rows, points[1], "Point", {std::max(first.x,last.x), std::max(first.y,last.y)});
        }
        return;
    }
    for (const auto point : points) rotate_fields(rows, point, "Point", "X", "Y", angle);
}
} // namespace

void DipInput::rebase_legacy_placements(std::span<const DipPlacement> placements, const Diagnostics& diagnostics) {
    if (version_ >= 47) return;
    std::size_t changed = 0;
    std::vector<Node> discarded_points;
    std::vector<Node> remeasured_patterns;
    for (const auto& placement : placements) if (placement.component && placement.legacy_markings) {
        const auto component = *placement.component, pattern = *placement.pattern;
        const auto degrees = placement.legacy_markings->extra_rotation_degrees;
        const auto extra = degrees*pi/180.;
        const auto old_angle = rows_.number("PcbComponent", component, "Angle");
        const auto quarter = std::llround(old_angle / (pi/2));
        const auto kind = rows_.integer("PcbPattern", pattern, "Type");
        const bool half_turn = kind < 14 && rows_.boolean("PcbComponent", component, "HorizontalFlip");
        const auto angle = full_turn(old_angle + extra + (half_turn ? pi : 0.));
        bool updated = degrees != 0. || half_turn || angle != old_angle;
        rows_.update("PcbComponent", component, {{"Angle", angle}});
        if (half_turn) rows_.update("PcbComponent", component,
            {{"Flipped", !rows_.boolean("PcbComponent", component, "Flipped")}, {"HorizontalFlip", false}});
        const auto rotate_geometry = [&](double correction, bool flipped_frame) {
            for (std::size_t index = 1; index+1 < placement.drawings.size(); ++index)
                if (const auto shape = placement.drawings[index].drawing) rebase_drawing(rows_, *shape, correction, flipped_frame);
            for (std::size_t index = 1; index+1 < placement.holes.size(); ++index)
                if (const auto hole = placement.holes[index]) rotate_fields(rows_, *hole, "Hole", "X", "Y", correction);
            for (const auto& slot : placement.dimensions) if (slot.dimension) {
                const auto dimension = *slot.dimension;
                constexpr auto type = "PcbPatternDimension";
                if (!flipped_frame && rows_.integer(type, dimension, "Type") < 2)
                    rows_.update(type, dimension, {{"Type", std::int64_t{2}}});
                for (const auto& [x, y] : {std::pair{"X1", "Y1"}, {"X2", "Y2"}, {"XD", "YD"}})
                    rotate_fields(rows_, dimension, type, x, y, correction);
            }
            rotate_fields(rows_, pattern, "PcbPattern", "OriginX", "OriginY", correction);
        };
        if (half_turn) rotate_geometry(-pi, true);
        const bool rotate_extra = std::abs(degrees) > .001;
        for (std::size_t index = 1; index+1 < placement.pads.size(); ++index) {
            const auto& slot = placement.pads[index];
            if (!slot || slot->key != static_cast<std::int64_t>(index)) continue;
            const auto pad = slot->pad;
            const auto shape = rows_.integer("PcbPad", pad, "PadShape_New");
            auto pad_angle = rows_.number("PcbPad", pad, "PadAngle");
            if (half_turn) {
                rotate_fields(rows_, pad, "PcbPad", "X", "Y", -pi);
                for (const auto point : point_slots(rows_, pad, "PadPoints_New"))
                    rotate_fields(rows_, point, "Point", "X", "Y", -pi);
                if (shape == 4) {
                    pad_angle = full_turn(pad_angle+pi);
                    rows_.update("PcbPad", pad, {{"PadAngle", pad_angle}});
                }
            }
            auto orientation = quarter + std::llround(pad_angle / (pi/2));
            if (orientation > 3) orientation -= 4;
            if (shape == 3 && orientation > 1) {
                for (const auto point : point_slots(rows_, pad, "PadPoints_New"))
                    rotate_fields(rows_, point, "Point", "X", "Y", -pi);
                updated = true;
            }
            if (rotate_extra) {
                rotate_fields(rows_, pad, "PcbPad", "X", "Y", -extra);
                rebase_copper(rows_, pad, -extra, discarded_points);
            }
        }
        if (rotate_extra) rotate_geometry(-extra, false);
        if (kind < 14) remeasured_patterns.push_back(pattern);
        changed += updated;
    }
    rows_.assembler().erase_closed_subtrees(discarded_points);
    for (const auto pattern : remeasured_patterns) {
        using namespace pcb_placement_frame;
        const auto kind = rows_.integer(pattern_type, pattern, "Type");
        // The saved box has served drawing coordinates and caption placement.
        // Measure the reconstructed body even when its orientation is unchanged.
        if (const auto bounds = footprint_bounds(rows_, PhysicalRows(rows_, pattern), kind, true))
            size_pattern(rows_, pattern, bounds);
    }
    if (changed && diagnostics.report)
        diagnostics.report->notices.push_back({"legacy-footprint-frame", "dip",
            "Modernized older footprint placement and local geometry (" + std::to_string(changed) + ").", {},
            "Placement angles and local geometry describe the current footprint frame.", Severity::info, Operation::import_,
            diagnostics.file, diagnostics.label});
}
} // namespace diptrace::detail
