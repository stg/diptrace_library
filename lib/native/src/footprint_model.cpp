#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/asc_pad.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/text_model.hpp>

#include <array>
#include <cmath>
#include <stdexcept>

namespace diptrace::detail {
namespace {
double number(const Record& record, std::string_view name, double fallback = 0) {
    return record.has(name) ? record.number(name) : fallback;
}
void include(std::optional<geometry::Bounds>& current, std::optional<geometry::Bounds> value) {
    if (value) current = current ? current->united(*value) : value;
}
std::vector<geometry::Point> points(const Record& record, std::string_view name, const PhysicalProjection& projection, bool global) {
    if (!record.child_count(name)) return {};
    const auto owner = record.child(name);
    std::vector<geometry::Point> result;
    result.reserve(owner.child_count("pt"));
    for (const auto& point : owner.children("pt")) result.push_back(global ? projection.point(point.number("X"), point.number("Y")) :
        geometry::Point{projection.scalar(point.number("X")), projection.scalar(point.number("Y"))});
    return result;
}
std::optional<Record> pattern_of(const ValidationView& view, Record record) {
    for (;;) {
        if (view.kind(record) == "Pattern") return record;
        const auto parent = view.parent(record);
        if (!parent) return {};
        record = *parent;
    }
}
bool child_of(const ValidationView& view, const Record& record, const Record& pattern, std::string_view collection) {
    const auto parent = view.parent(record);
    return parent && view.kind(*parent) == collection && view.parent(*parent) == pattern;
}
}

std::optional<geometry::Bounds> rotated_footprint_drawing_bounds(std::int64_t type, std::vector<geometry::Point> points, double angle) {
    using namespace geometry;
    if (angle == 0.) return drawing_bounds(type, points);
    if (points.size() == 2 && type >= 2 && type <= 5) {
        const auto first = points[0], last = points[1];
        if (type == 3 || type == 5) {
            const auto body = *point_bounds(points);
            return pad_bounds({.shape = 1, .position = transform(body.center(), {}, angle),
                .width = body.width(), .height = body.height(), .angle = angle, .surface = true});
        }
        points.push_back({first.x, last.y});
        points.push_back({last.x, first.y});
    }
    for (auto& point : points) point = transform(point, {}, angle);
    return drawing_bounds(type, points);
}

std::optional<geometry::Bounds> footprint_object_bounds(const Record& object, const PhysicalProjection& projection) {
    const auto kind = object.kind();
    const auto angle = projection.marking_axes_angle.value_or(0.);
    if (kind == "Pad") {
        if (!object.has("PadWidth_New") || !object.has("PadHeight_New")) return {};
        geometry::Pad pad;
        pad.shape = object.integer("PadShape_New");
        pad.width = projection.scalar(object.number("PadWidth_New")); pad.height = projection.scalar(object.number("PadHeight_New"));
        pad.position = projection.point(object.number("X"), object.number("Y")); pad.angle = projection.dimensionless(number(object, "PadAngle"));
        if (projection.restore_pad_angle) pad.angle = projection.restore_pad_angle(pad.angle);
        if (angle != 0.) {
            pad.position = geometry::transform(pad.position, {}, angle);
            pad.angle += angle;
        }
        pad.corner = projection.dimensionless(number(object, "PadCorner"));
        pad.copper_offset = {projection.scalar(number(object, "PadShape_X")), projection.scalar(number(object, "PadShape_Y"))};
        pad.surface = object.boolean("SurfacePad");
        const auto polygon = pad.shape == 3 ? points(object, "PadPoints_New", projection, false) : std::vector<geometry::Point>{};
        pad.polygon = polygon;
        const auto copper = geometry::pad_bounds(pad);
        if (projection.fiducials == FiducialBounds::copper || pad.shape != 20 || !pad.surface)
            return copper;
        const auto mask = geometry::hole_bounds(pad.position, projection.scalar(object.number("PadHole")));
        return projection.fiducials == FiducialBounds::copper_and_mask && copper ? copper->united(mask) : mask;
    }
    if (kind == "Hole") {
        if (!object.boolean("Enabled")) return {};
        const auto center = projection.point(object.number("X"), object.number("Y"));
        if (projection.marking_axes_angle) return geometry::hole_bounds(geometry::transform(center, {}, angle), 0.);
        return geometry::hole_bounds(center, projection.scalar(object.number("Diam")));
    }
    if (kind == "Shape") {
        const auto type = object.integer("Type");
        if (type <= 0 || type == 7) return {};
        return rotated_footprint_drawing_bounds(type, points(object, "Points_New", projection, true), angle);
    }
    return {};
}
std::optional<geometry::Bounds> footprint_body_bounds(const Record& pattern, const PhysicalProjection& projection,
                                                     std::optional<geometry::Bounds>* arc_bounds) {
    std::optional<geometry::Bounds> result;
    for (const std::string_view name : {"Pads", "Shapes", "Holes"}) if (pattern.child_count(name)) {
        const auto track_arcs = arc_bounds && name == "Shapes";
        for (const auto& object : pattern.child(name).children()) {
            const auto bounds = footprint_object_bounds(object, projection);
            include(result, bounds);
            if (track_arcs && object.integer("Type") == 6) include(*arc_bounds, bounds);
        }
    }
    return result;
}
geometry::Point standalone_xml_footprint_center(const geometry::Bounds& bounds,
                                                 const std::optional<geometry::Bounds>& arc_bounds, LengthScale units) {
    auto center = bounds.center();
    if (!arc_bounds) return center;
    // Computing an arc extremum can amplify coordinate conversion roundoff.
    // Keep an already centered arc envelope at the native length resolution.
    // Inch exports use their six-decimal print grid for this check.
    constexpr double ticks_per_inch = 1'000'000;
    const bool inches = units.unit() == LengthUnit::inch;
    const auto half_tick = inches ? units.to_shared(.5 / ticks_per_inch) : .00005;
    const auto centered = [&](double low, double high) {
        if (low >= 0 || high <= 0) return false;
        if (!inches) {
            const auto extent = round_four_decimals(high);
            return extent > 0 && extent == round_four_decimals(-low);
        }
        const auto negative = units.from_shared(-low) * ticks_per_inch;
        const auto positive = units.from_shared(high) * ticks_per_inch;
        if (!std::isfinite(negative) || !std::isfinite(positive)) return false;
        const auto ticks = round_integral(negative);
        return ticks > 0 && ticks == round_integral(positive);
    };
    if ((bounds.left == arc_bounds->left || bounds.right == arc_bounds->right) && center.x != 0
            && std::abs(center.x) <= half_tick && centered(bounds.left, bounds.right)) center.x = 0;
    if ((bounds.top == arc_bounds->top || bounds.bottom == arc_bounds->bottom) && center.y != 0
            && std::abs(center.y) <= half_tick && centered(bounds.top, bounds.bottom)) center.y = 0;
    return center;
}
std::optional<geometry::Bounds> standalone_asc_footprint_bounds(const Record& pattern, geometry::Point origin) {
    return footprint_body_bounds(pattern, {.offset = origin,
        .number = round_four_decimals, .restore_pad_angle = asc_pad_compatibility_angle});
}
std::optional<geometry::Bounds> standalone_binary_footprint_bounds(const Record& pattern, geometry::Point origin, bool reopened) {
    return footprint_body_bounds(pattern, {.offset = origin, .number = round_four_decimals,
        .restore_pad_angle = reopened ? restore_stored_degree_angle : nullptr});
}
Value footprint_body_size(const Record& pattern, const ComputedField& property) {
    const auto bounds = footprint_body_bounds(pattern);
    const auto size = bounds ? (property.name == "Width" ? bounds->width() : bounds->height()) : 0.;
    return size > 0 ? size : .0001;
}
std::optional<geometry::Bounds> footprint_group_bounds(const Record& group, TextEnvelope text) {
    return footprint_group_bounds(group, [](const Record& shape, const void* state) {
        const auto provider = *static_cast<const TextEnvelope*>(state);
        if (!provider) throw std::runtime_error("group text geometry requires a native text-layout provider");
        return provider(shape);
    }, &text);
}
std::optional<geometry::Bounds> footprint_group_bounds(const Record& group, ContextTextEnvelope text, const void* context) {
    std::optional<geometry::Bounds> result;
    for (const auto& use : group.incoming()) {
        if (use.name != "Group") continue;
        const auto& member = use.source;
        if (member.has("Enabled") && !member.boolean("Enabled")) continue;
        if (member.kind() == "Dimension") {
            const std::array points{geometry::Point{member.number("X1"), member.number("Y1")},
                geometry::Point{member.number("X2"), member.number("Y2")}, geometry::Point{member.number("XD"), member.number("YD")}};
            const auto bounds = *geometry::point_bounds(points);
            include(result, geometry::Bounds{bounds.left - 2, bounds.top - 2, bounds.right + 2, bounds.bottom + 2});
        } else if (member.kind() == "Shape" && member.integer("Type") == 7) {
            if (!text) throw std::runtime_error("group text geometry requires a native text-layout provider");
            include(result, text(member, context));
        } else include(result, footprint_object_bounds(member));
    }
    return result;
}
std::optional<geometry::Point> footprint_group_position(const Record& group) {
    if (!group.has("Position")) return {};
    return geometry::Point{group.number("X"), group.number("Y")};
}
FieldDefinition footprint_group_position_field() {
    return {.name = "Position", .kind = FieldKind::tuple,
        .members = {{.name = "X", .kind = FieldKind::number, .nullable = true, .unit = "shared length"},
                    {.name = "Y", .kind = FieldKind::number, .nullable = true, .unit = "shared length"}},
        .description = "Explicit X/Y position of a footprint group"};
}
Value footprint_group_coordinate(const Record& group, const ComputedField& field) {
    if (group.has("Position")) {
        const auto position = std::get<Tuple>(group.get("Position"));
        const auto& coordinate = position[field.name == "X" ? 0 : 1];
        if (!std::holds_alternative<Null>(coordinate)) return coordinate;
    }
    const auto bounds = footprint_group_bounds(group, footprint_text_bounds);
    const auto center = bounds ? bounds->center() : geometry::Point{0, 0};
    if (field.name == "X") return center.x;
    if (field.name == "Y") return center.y;
    throw std::invalid_argument("group coordinate must be X or Y");
}
void validate_footprint_group(const ValidationView& view, const Record& source, const Record& target) {
    const auto owner = pattern_of(view, source);
    if (!owner || view.kind(target) != "pt" || !child_of(view, target, *owner, "Pattern_Groups") || !view.boolean(target, "Enabled"))
        throw ReferenceError("group must be enabled and belong to the same pattern");
}
void validate_drawing_pad(const ValidationView& view, const Record& source, const Record& target) {
    const auto owner = pattern_of(view, source);
    if (!owner || view.kind(source) != "Shape" || view.kind(target) != "Pad" || !child_of(view, source, *owner, "Shapes")
            || !child_of(view, target, *owner, "Pads"))
        throw ReferenceError("drawing pad must belong to the same pattern");
}
void validate_internal_pad(const ValidationView& view, const Record& source, const Record& target) {
    const auto owner = pattern_of(view, source);
    if (!owner || view.kind(source) != "IntCon" || view.kind(target) != "Pad" || !child_of(view, source, *owner, "InternalConnections")
            || !child_of(view, target, *owner, "Pads"))
        throw ReferenceError("internal connection pad must belong to the same pattern");
}
} // namespace diptrace::detail
