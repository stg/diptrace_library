#include "schematic_footprint_projection.hpp"
#include "schematic_output_keys.hpp"
#include "schematic_output_records.hpp"

#include <diptrace/detail/numeric.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace diptrace::detail {
namespace {

using geometry::Bounds;
using geometry::Point;

void include(std::optional<Bounds>& result, const Bounds& other) {
    result = result ? result->united(other) : other;
}

double selection_translation(double midpoint, double origin, double low, double high) {
    // Keep an already centered frame within half a storage increment.
    // A unit conversion can move the origin off the decimal grid by an ulp.
    const auto midpoint_roundoff = std::numeric_limits<double>::epsilon() * std::max(std::abs(low), std::abs(high));
    if (std::abs(midpoint) <= .00005 + midpoint_roundoff) return 0.;
    const auto saved_origin = round_four_decimals(origin);
    if (origin != saved_origin && origin != std::nextafter(saved_origin, origin)) return midpoint;
    // A grid-aligned origin can translate by whole storage increments.
    // A fractional translation would leave the next binary save to round
    // the same offset independently on the origin and each member.
    return round_four_decimals(midpoint);
}

double asc_frame_angle(double radians) {
    constexpr auto quarter_turn = std::numbers::pi / 2.;
    const auto cardinal = std::round(radians / quarter_turn) * quarter_turn;
    // The four-place spelling of a right angle should select the same
    // coordinate frame as the exact angle. The stored pad angle still wins
    // for the pad itself and for measurement of the emitted body.
    return std::isfinite(cardinal) && round_four_decimals(cardinal) == radians ? cardinal : radians;
}

} // namespace

std::vector<Point> schematic_points(const Record& owner, std::string_view kind) {
    const auto rows = schematic_children(owner, kind, "pt");
    std::vector<Point> result;
    result.reserve(rows.size());
    for (const auto& row : rows) result.push_back({row.number("X"), row.number("Y")});
    return result;
}

bool prepare_schematic_pad(SchematicPadProjection& view, std::int64_t shape, bool surface, double angle) {
    if (shape == 2) view.corner = std::clamp(view.corner, 0., 50.);
    if (shape != 3) return true;
    const auto bounds = geometry::point_bounds(view.points);
    if (!bounds) return false;
    if (std::max({std::abs(bounds->left + bounds->right), std::abs(bounds->top + bounds->bottom),
                  std::abs(bounds->width() - view.width), std::abs(bounds->height() - view.height)}) <= .05)
        return true;
    if (surface) {
        const auto center = bounds->center();
        for (auto& point : view.points) {
            point.x -= center.x;
            point.y -= center.y;
        }
        view.anchor = geometry::transform(center, view.anchor, angle);
        view.width = bounds->width();
        view.height = bounds->height();
        if (std::abs(center.x) > .05 || std::abs(center.y) > .05) view.standard = false;
    } else {
        view.width = 2. * std::max(std::abs(bounds->left), std::abs(bounds->right));
        view.height = 2. * std::max(std::abs(bounds->top), std::abs(bounds->bottom));
    }
    return true;
}

Bounds schematic_pad_selection(const geometry::Pad& pad, double hole_diameter) {
    const auto angle = pad.angle;
    const auto anchor = pad.surface ? pad.position : geometry::transform(pad.copper_offset, pad.position, angle);
    if (pad.shape == 20) return geometry::hole_bounds(anchor, hole_diameter);
    if (pad.shape == 0 && std::abs(pad.width - pad.height) < .001) return geometry::hole_bounds(anchor, pad.width);

    // This receiving frame includes the anchor. Its sampled ellipse and
    // rounded shapes describe selection bounds used by the schematic editor.
    Bounds result{anchor.x, anchor.y, anchor.x, anchor.y};
    const double a = pad.width / 2., b = pad.height / 2.;
    const auto add = [&](Point point, double radius = 0.) {
        result = result.united(geometry::hole_bounds(geometry::transform(point, anchor,
            std::abs(angle) > .001 ? angle : 0.), 2. * radius));
    };
    switch (pad.shape) {
    case 0:
        for (int step = 0; step != 12; ++step) {
            const auto [cosine, sine] = geometry::rotation(step * (std::numbers::pi / 6.));
            add({a * cosine, b * sine});
        }
        break;
    case 1: {
        const auto radius = std::min(a, b);
        const auto dx = a - radius, dy = b - radius;
        add({-dx, -dy}, radius);
        add({dx, dy}, radius);
        break;
    }
    case 2: {
        const auto radius = std::min(pad.width, pad.height) * (std::clamp(pad.corner, 0., 50.) / 100.);
        for (const auto x : {radius - a, a - radius})
            for (const auto y : {radius - b, b - radius}) add({x, y}, radius);
        break;
    }
    case 3:
        for (const auto point : pad.polygon) add(point);
        break;
    case 4:
        add({-a, b});
        add({a, b});
        add({0., std::min(a - b, 0.)}, std::min(a, b));
        break;
    default: break;
    }
    return result;
}

std::optional<Bounds> schematic_drawing_selection(std::int64_t type, std::span<const Point> points) {
    if (type <= 0 || type == 7) return {};
    if (type == 6 && points.size() == 3) return geometry::circular_arc_bounds(points[0], points[1], points[2]);
    return geometry::point_bounds(points);
}

namespace {

SchematicPadProjection schematic_pad(const Record& pad, bool refresh_polygon) {
    SchematicPadProjection view{{pad.number("X"), pad.number("Y")}, pad.number("PadWidth_New"),
        pad.number("PadHeight_New"), pad.number("PadCorner"), pad.boolean("Standard"), schematic_points(pad, "PadPoints_New")};
    if (refresh_polygon && !prepare_schematic_pad(view, pad.integer("PadShape_New"), pad.boolean("SurfacePad"), pad.number("PadAngle")))
        throw std::invalid_argument(pad.path() + ": a polygon pad needs vertices");
    return view;
}

Point asc_footprint_point(Point point, Point center) {
    return {round_four_decimals(point.x - center.x), round_four_decimals(point.y - center.y)};
}

} // namespace

SchematicFootprintProjection::SchematicFootprintProjection(const Record& pattern, bool refresh,
                                                           const SchematicOutputRecords& records, Frame selection_frame)
    : refresh(refresh), pads(records.children(pattern, "Pads", "Pad")),
      drawings(records.children(pattern, "Shapes", "Shape")), holes(records.children(pattern, "Holes", "Hole")) {
    if (!refresh) {
        frame.width = pattern.number("Width");
        frame.height = pattern.number("Height");
        return;
    }

    const auto bounds = selection_bounds(std::nullopt, selection_frame);
    if (!bounds) return;
    frame.width = bounds->width() > 0. ? bounds->width() : .0001;
    frame.height = bounds->height() > 0. ? bounds->height() : .0001;
    const auto center = bounds->center();
    if (std::abs(center.x) > .00001 || std::abs(center.y) > .00001)
        frame.center = {selection_translation(center.x, pattern.number("OriginX"), bounds->left, bounds->right),
                        selection_translation(center.y, pattern.number("OriginY"), bounds->top, bounds->bottom)};
}

std::optional<Bounds> SchematicFootprintProjection::selection_bounds(std::optional<Point> saved_center, Frame selection_frame) {
    std::optional<Bounds> bounds;
    for (std::size_t index = 1; index + 1 < pads.size(); ++index) {
        const auto& pad = pads[index];
        if (!pad.follows_ordinal("Number_New")) continue;
        auto projection = saved_center ? this->pad(index) : schematic_pad(pad, true);
        if (saved_center) {
            projection.anchor = asc_footprint_point(projection.anchor, *saved_center);
            projection.width = round_four_decimals(projection.width);
            projection.height = round_four_decimals(projection.height);
            projection.corner = round_four_decimals(projection.corner);
            for (auto& vertex : projection.points) vertex = asc_footprint_point(vertex, {});
        }
        const auto number = [&](std::string_view name) {
            const auto value = pad.number(name);
            return saved_center ? round_four_decimals(value) : value;
        };
        const auto angle = number("PadAngle");
        const geometry::Pad physical{pad.integer("PadShape_New"), projection.anchor, projection.width, projection.height,
            selection_frame == Frame::asc ? asc_frame_angle(angle) : angle,
            projection.corner, pad.boolean("SurfacePad"), {number("PadShape_X"), number("PadShape_Y")},
            projection.points};
        include(bounds, schematic_pad_selection(physical, physical.shape == 20 ? number("PadHole") : 0.));
        if (!saved_center && physical.shape == 3) polygons_.push_back({index, std::move(projection)});
    }
    for (std::size_t index = 1; index + 1 < drawings.size(); ++index) {
        const auto& drawing = drawings[index];
        const auto type = drawing.integer("Type");
        if (type <= 0 || type == 7) continue;
        auto points = schematic_points(drawing, "Points_New");
        if (saved_center) for (auto& vertex : points) vertex = asc_footprint_point(vertex, *saved_center);
        const auto box = schematic_drawing_selection(type, points);
        if (box) include(bounds, *box);
    }
    for (std::size_t index = 1; index + 1 < holes.size(); ++index) {
        const auto& hole = holes[index];
        if (!hole.boolean("Enabled")) continue;
        const Point position{hole.number("X"), hole.number("Y")};
        const auto diameter = hole.number("Diam");
        const auto box = saved_center ? geometry::hole_bounds(asc_footprint_point(position, *saved_center), round_four_decimals(diameter))
                                      : geometry::hole_bounds(position, diameter);
        include(bounds, box);
    }
    return bounds;
}

void SchematicFootprintProjection::measure_asc_extent() {
    if (!refresh) return;
    // Measure the positions and pad geometry the writer actually stores,
    // without modifying the prepared geometry or the chosen translation.
    if (const auto bounds = selection_bounds(frame.center)) {
        frame.width = std::max(.0001, round_four_decimals(bounds->width()));
        frame.height = std::max(.0001, round_four_decimals(bounds->height()));
    }
}

std::optional<std::pair<double, double>> schematic_footprint_wire_extent(const Record& pattern, bool rounded) {
    if (pattern.type() != "Pattern") return {};
    SchematicFootprintProjection view(pattern, false, SchematicOutputRecords{});
    if (const auto bounds = view.selection_bounds(std::nullopt)) {
        const auto saved_size = [rounded](double size) {
            const auto extent = size > 0. ? size : .0001;
            return rounded ? round_four_decimals(extent) : extent;
        };
        return std::pair{saved_size(bounds->width()), saved_size(bounds->height())};
    }
    return {};
}

SchematicPadProjection SchematicFootprintProjection::pad(std::size_t index) const {
    const auto polygon = std::ranges::lower_bound(polygons_, index, {}, &Polygon::index);
    if (polygon != polygons_.end() && polygon->index == index) return polygon->projection;
    const auto& record = pads.at(index);
    return schematic_pad(record, refresh && index > 0 && index + 1 < pads.size() && record.follows_ordinal("Number_New"));
}

} // namespace diptrace::detail
