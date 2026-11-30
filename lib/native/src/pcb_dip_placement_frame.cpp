#include "pcb_dip_encoder.hpp"
#include "pcb_import_placement.hpp"

#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/numeric.hpp>

#include <cmath>
#include <limits>

namespace diptrace::detail {
namespace {
using geometry::Bounds;
using geometry::Point;
constexpr double number_limit = 100'000.;

bool in_range(Point point) {
    return std::abs(point.x) <= number_limit && std::abs(point.y) <= number_limit;
}

Point at(const Record& record, std::string_view x = "X", std::string_view y = "Y") {
    return {optional_number(record, x, 0.), optional_number(record, y, 0.)};
}

Point minus(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }

template<class Visit>
void fixed_markings(const Record& record, std::string_view prefix, Visit visit) {
    const std::string stem{prefix};
    if (optional_integer(record, stem + "Align", 0) == 8)
        visit(at(record, stem + "X", stem + "Y"));
}
} // namespace

PcbPlacementOutput pcb_placement_output(const Record& component, bool show_fiducials, const ExportNotices& notices,
                                        Format format) {
    const bool ascii = format == Format::asc;
    const auto coordinate = ascii ? round_four_decimals : +[](double value) { return wire::number_ticks(value) / 10'000.; };
    const auto pattern = component.child("Pattern");
    const auto kind = project_pcb_placement_kind(component, notices);
    const bool enabled = optional_boolean(component, "Enabled", true);
    PcbPlacementOutput output{component, pattern, at(component), {.001, .001}, {}, component.number("Angle"),
        kind, enabled && pcb_standalone_hidden_markings(kind)};
    const auto pad_rows = pcb_children(pattern, "Pads", "Pad");
    const auto drawing_rows = pcb_children(pattern, "Shapes", "Shape");
    const auto hole_rows = pcb_children(pattern, "Holes", "Hole");
    const bool independent_origin = kind != 15 && kind != 16;
    const auto visibility = optional_integer(component, "ShowFiducial", 0);
    const bool include_fiducials = kind == 20 || visibility == 1 || (visibility == 0 && show_fiducials);
    const auto origin = at(pattern, "OriginX", "OriginY");

    std::optional<Bounds> body, extent;
    const auto include = [](std::optional<Bounds>& box, const Bounds& additional) {
        box = box ? box->united(additional) : additional;
    };
    const auto limit = [&](Point point) { include(extent, {point.x, point.y, point.x, point.y}); };
    bool on_grid = true;
    const auto test_grid = [&](double value) {
        if (!on_grid) return;
        if (!ascii && std::abs(value) > number_limit) { on_grid = false; return; }
        const auto saved = coordinate(value);
        on_grid = value == saved || std::nextafter(value, saved) == saved;
    };
    const auto anchor = [&](Point point) {
        if (!ascii) limit(point);
        test_grid(point.x);
        test_grid(point.y);
    };
    const auto physical = [&](const Record& record) {
        // Text output needs to know whether loading will center the body.
        // Only the binary envelope needs every bound for its saved dimensions.
        if (ascii && body) return;
        if (const auto bounds = footprint_object_bounds(record)) include(body, *bounds);
    };
    const auto visible_pad = [&](const Record& pad) {
        return !std::holds_alternative<Null>(pad.get("PadWidth_New"))
            && !std::holds_alternative<Null>(pad.get("PadHeight_New"))
            && (include_fiducials || pad.integer("PadShape_New") != 20);
    };
    test_grid(output.position.x);
    test_grid(output.position.y);
    for (const auto& pad : pad_rows) {
        anchor(at(pad));
        if (visible_pad(pad)) physical(pad);
        for (const auto name : {"PadAngle", "PadWidth_New", "PadHeight_New", "PadShape_X", "PadShape_Y", "PadCorner"})
            if (pad.has(name) && !std::holds_alternative<Null>(pad.get(name))) test_grid(pad.number(name));
        for (const auto& point : pcb_children(pad, "PadPoints_New", "pt")) {
            test_grid(point.number("X"));
            test_grid(point.number("Y"));
        }
    }
    for (const auto& drawing : drawing_rows) {
        const auto type = drawing.integer("Type");
        if (type <= 0) continue;
        if (ascii && type == 7) continue;
        if (type != 7) physical(drawing);
        for (const auto& point : pcb_children(drawing, "Points_New", "pt")) {
            if (type != 7) anchor(at(point));
            else limit(at(point));
        }
    }
    for (const auto& hole : hole_rows) if (hole.boolean("Enabled")) {
        physical(hole);
        anchor(at(hole));
        test_grid(hole.number("Diam"));
    }

    if (!body) return output;
    const auto finish = [&] {
        if (ascii) return output;
        if (!on_grid) {
            const PhysicalProjection projection{output.shift, coordinate};
            body.reset();
            const auto project = [&](const Record& row) {
                if (const auto bounds = footprint_object_bounds(row, projection)) include(body, *bounds);
            };
            for (const auto& pad : pad_rows) if (visible_pad(pad)) project(pad);
            for (const auto& drawing : drawing_rows) project(drawing);
            for (const auto& hole : hole_rows) if (hole.boolean("Enabled")) project(hole);
        }
        if (body) {
            // The compatibility dimensions describe the same geometry received
            // from the binary stream. Caption positions are in the source frame.
            const auto center = body->center();
            output.body_center = {center.x + output.shift.x, center.y + output.shift.y};
            if (body->width() > 0.) output.dimensions.x = body->width();
            if (body->height() > 0.) output.dimensions.y = body->height();
        }
        return output;
    };
    if ((!independent_origin && !ascii) || on_grid || !enabled) return finish();

    if (!ascii) {
        limit(origin);
        for (const auto& dimension : pcb_children(pattern, "Dimensions", "Dimension")) if (dimension.boolean("Enabled")) {
            limit(at(dimension, "X1", "Y1"));
            limit(at(dimension, "X2", "Y2"));
            limit(at(dimension, "XD", "YD"));
        }
        for (const auto* label : {"RefDes", "Name", "Value", "Pattern", "Manufacturer", "Datasheet"})
            for (const auto* side : {"_Silk", "_Assy"})
                fixed_markings(component, std::string(label) + side, limit);
        for (const auto& field : pcb_children(component, "UserFields", "UserField"))
            for (const auto* side : {"Silk", "Assy"}) fixed_markings(field, side, limit);
    }

    const auto angle = coordinate(output.angle);
    const auto use = [&](Point shift) {
        if (!ascii && (!in_range(minus({extent->left, extent->top}, shift)) ||
            !in_range(minus({extent->right, extent->bottom}, shift)))) return false;
        const auto compensated = geometry::transform(shift, output.position, angle);
        if (!ascii && !in_range(compensated)) return false;
        output.shift = shift;
        output.position = compensated;
        return true;
    };
    const auto apply = [&] {
        if (independent_origin && use(origin)) return true;
        for (const auto& pad : pad_rows) if (use(at(pad))) return true;
        for (const auto& drawing : drawing_rows) {
            const auto type = drawing.integer("Type");
            if (type > 0 && type != 7)
                for (const auto& point : pcb_children(drawing, "Points_New", "pt")) if (use(at(point))) return true;
        }
        for (const auto& hole : hole_rows) if (hole.boolean("Enabled") && use(at(hole))) return true;
        return false;
    };
    if (apply() && (output.shift.x != 0. || output.shift.y != 0.))
        notices.add(ascii ? "asc-footprint-frame" : "binary-footprint-frame",
            ascii ? "Selected a stable ASC footprint frame." : "Selected a stable DIP footprint frame.", component,
            "Placement is compensated so board geometry remains in place.", Severity::info);
    return finish();
}

} // namespace diptrace::detail
