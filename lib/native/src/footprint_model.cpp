#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/text_model.hpp>

#include <array>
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

std::optional<geometry::Bounds> footprint_object_bounds(const Record& object, const PhysicalProjection& projection) {
    const auto kind = object.kind();
    if (kind == "Pad") {
        if (!object.has("PadWidth_New") || !object.has("PadHeight_New")) return {};
        geometry::Pad pad;
        pad.shape = object.integer("PadShape_New");
        pad.width = projection.scalar(object.number("PadWidth_New")); pad.height = projection.scalar(object.number("PadHeight_New"));
        pad.position = projection.point(object.number("X"), object.number("Y")); pad.angle = projection.scalar(number(object, "PadAngle"));
        pad.corner = projection.scalar(number(object, "PadCorner"));
        pad.copper_offset = {projection.scalar(number(object, "PadShape_X")), projection.scalar(number(object, "PadShape_Y"))};
        pad.surface = object.boolean("SurfacePad");
        const auto polygon = pad.shape == 3 ? points(object, "PadPoints_New", projection, false) : std::vector<geometry::Point>{};
        pad.polygon = polygon;
        return geometry::pad_bounds(pad);
    }
    if (kind == "Hole") return geometry::hole_bounds(projection.point(object.number("X"), object.number("Y")), projection.scalar(object.number("Diam")));
    if (kind == "Shape") {
        const auto type = object.integer("Type");
        if (type <= 0 || type == 7) return {};
        return geometry::drawing_bounds(type, points(object, "Points_New", projection, true));
    }
    return {};
}
std::optional<geometry::Bounds> footprint_body_bounds(const Record& pattern, const PhysicalProjection& projection) {
    std::optional<geometry::Bounds> result;
    for (const auto name : {"Pads", "Shapes", "Holes"}) if (pattern.child_count(name))
        for (const auto& object : pattern.child(name).children()) include(result, footprint_object_bounds(object, projection));
    return result;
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
Value footprint_group_coordinate(const Record& group, const ComputedField& field) {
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
