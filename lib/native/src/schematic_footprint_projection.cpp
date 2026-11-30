#include "schematic_footprint_projection.hpp"
#include "schematic_output_keys.hpp"
#include "schematic_output_records.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace diptrace::detail {
namespace {

using geometry::Bounds;
using geometry::Point;

void include(std::optional<Bounds>& result, const Bounds& other) {
    result = result ? result->united(other) : other;
}

} // namespace

std::vector<Point> schematic_points(const Record& owner, std::string_view kind) {
    const auto rows = schematic_children(owner, kind, "pt");
    std::vector<Point> result;
    result.reserve(rows.size());
    for (const auto& row : rows) result.push_back({row.number("X"), row.number("Y")});
    return result;
}

SchematicPadProjection schematic_pad(const Record& pad, bool refresh_polygon) {
    SchematicPadProjection view{{pad.number("X"), pad.number("Y")}, pad.number("PadWidth_New"),
        pad.number("PadHeight_New"), pad.number("PadCorner"), pad.boolean("Standard"), schematic_points(pad, "PadPoints_New")};
    if (!refresh_polygon) return view;
    const auto shape = pad.integer("PadShape_New");
    if (shape == 2) view.corner = std::clamp(view.corner, 0., 50.);
    if (shape != 3) return view;
    const auto bounds = geometry::point_bounds(view.points);
    if (!bounds) throw std::invalid_argument(pad.path() + ": a polygon pad needs vertices");
    if (std::max({std::abs(bounds->left + bounds->right), std::abs(bounds->top + bounds->bottom),
                  std::abs(bounds->width() - view.width), std::abs(bounds->height() - view.height)}) <= .05)
        return view;
    if (pad.boolean("SurfacePad")) {
        const auto center = bounds->center();
        for (auto& point : view.points) {
            point.x -= center.x;
            point.y -= center.y;
        }
        view.anchor = geometry::transform(center, view.anchor, pad.number("PadAngle"));
        view.width = bounds->width();
        view.height = bounds->height();
        if (std::abs(center.x) > .05 || std::abs(center.y) > .05) view.standard = false;
    } else {
        view.width = 2. * std::max(std::abs(bounds->left), std::abs(bounds->right));
        view.height = 2. * std::max(std::abs(bounds->top), std::abs(bounds->bottom));
    }
    return view;
}

Bounds schematic_pad_selection(const Record& pad, const SchematicPadProjection& view) {
    const auto shape = pad.integer("PadShape_New");
    const auto angle = pad.number("PadAngle");
    auto anchor = view.anchor;
    if (!pad.boolean("SurfacePad"))
        anchor = geometry::transform({pad.number("PadShape_X"), pad.number("PadShape_Y")}, anchor, angle);
    if (shape == 20) return geometry::hole_bounds(anchor, pad.number("PadHole"));
    if (shape == 0 && std::abs(view.width - view.height) < .001) return geometry::hole_bounds(anchor, view.width);

    // This receiving frame includes the anchor. Its sampled ellipse and
    // rounded shapes describe selection bounds used by the schematic editor.
    Bounds result{anchor.x, anchor.y, anchor.x, anchor.y};
    const double a = view.width / 2., b = view.height / 2.;
    const auto add = [&](Point point, double radius = 0.) {
        result = result.united(geometry::hole_bounds(geometry::transform(point, anchor,
            std::abs(angle) > .001 ? angle : 0.), 2. * radius));
    };
    switch (shape) {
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
        const auto radius = std::min(view.width, view.height) * (std::clamp(view.corner, 0., 50.) / 100.);
        for (const auto x : {radius - a, a - radius})
            for (const auto y : {radius - b, b - radius}) add({x, y}, radius);
        break;
    }
    case 3:
        for (const auto point : view.points) add(point);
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

SchematicFootprintProjection::SchematicFootprintProjection(const Record& pattern, bool refresh,
                                                           const SchematicOutputRecords& records)
    : refresh(refresh), pads(records.children(pattern, "Pads", "Pad")),
      drawings(records.children(pattern, "Shapes", "Shape")), holes(records.children(pattern, "Holes", "Hole")) {
    if (!refresh) {
        frame.width = pattern.number("Width");
        frame.height = pattern.number("Height");
        return;
    }

    std::optional<Bounds> bounds;
    for (std::size_t index = 1; index + 1 < pads.size(); ++index) {
        const auto& pad = pads[index];
        if (!pad.follows_ordinal("Number_New")) continue;
        auto projection = schematic_pad(pad, true);
        include(bounds, schematic_pad_selection(pad, projection));
        if (pad.integer("PadShape_New") == 3) polygons_.push_back({index, std::move(projection)});
    }
    for (std::size_t index = 1; index + 1 < drawings.size(); ++index) {
        const auto& drawing = drawings[index];
        const auto type = drawing.integer("Type");
        if (type <= 0 || type == 7) continue;
        const auto points = schematic_points(drawing, "Points_New");
        const auto box = type == 6 && points.size() == 3
            ? std::optional{geometry::circular_arc_bounds(points[0], points[1], points[2])} : geometry::point_bounds(points);
        if (box) include(bounds, *box);
    }
    for (std::size_t index = 1; index + 1 < holes.size(); ++index) {
        const auto& hole = holes[index];
        if (hole.boolean("Enabled"))
            include(bounds, geometry::hole_bounds({hole.number("X"), hole.number("Y")}, hole.number("Diam")));
    }
    if (!bounds) return;
    frame.width = bounds->width() > 0. ? bounds->width() : .0001;
    frame.height = bounds->height() > 0. ? bounds->height() : .0001;
    const auto center = bounds->center();
    if (std::abs(center.x) > .00001 || std::abs(center.y) > .00001) frame.center = center;
}

SchematicPadProjection SchematicFootprintProjection::pad(std::size_t index) const {
    const auto polygon = std::ranges::lower_bound(polygons_, index, {}, &Polygon::index);
    if (polygon != polygons_.end() && polygon->index == index) return polygon->projection;
    const auto& record = pads.at(index);
    return schematic_pad(record, refresh && index > 0 && index + 1 < pads.size() && record.follows_ordinal("Number_New"));
}

} // namespace diptrace::detail
