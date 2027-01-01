#pragma once

#include <diptrace/geometry.hpp>
#include <diptrace/units.hpp>
#include <diptrace/validation.hpp>

namespace diptrace::detail {

// Shared declarations for the contents of standalone and attached footprints.
// Each family supplies the owning Pattern and its group calculation.
std::vector<RecordDefinition> footprint_library_definitions(FieldCalculation group_coordinate);
FieldDefinition footprint_group_position_field();

using TextEnvelope = std::optional<geometry::Bounds> (*)(const Record&);
using ContextTextEnvelope = std::optional<geometry::Bounds> (*)(const Record&, const void*);

enum class FiducialBounds { copper, mask, copper_and_mask };

// A temporary receiving geometry view. Local contours are projected without
// translation; object positions and drawing points use the translated frame.
// This is calculation policy, never another editable geometry copy.
struct PhysicalProjection {
    geometry::Point offset{0, 0};
    double (*number)(double) = nullptr;
    FiducialBounds fiducials = FiducialBounds::copper;
    double (*restore_pad_angle)(double) = nullptr;
    std::optional<LengthScale> xml_readback{};
    std::optional<double> marking_axes_angle{};
    [[nodiscard]] double dimensionless(double value) const { return number ? number(value) : value; }
    [[nodiscard]] double scalar(double value) const {
        return xml_readback ? xml_readback->to_shared(xml_readback->from_shared(value)) : dimensionless(value);
    }
    [[nodiscard]] geometry::Point point(double x, double y) const { return {scalar(x - offset.x), scalar(y - offset.y)}; }
};

[[nodiscard]] inline PhysicalProjection standalone_xml_footprint_projection(bool attached) {
    return {.fiducials = attached ? FiducialBounds::copper_and_mask : FiducialBounds::mask};
}

// Named current footprint objects, shared by standalone physical libraries and
// attached footprints. Text has an explicit layout provider, not stored bounds.
std::optional<geometry::Bounds> footprint_object_bounds(const Record& object, const PhysicalProjection& projection = {});
std::optional<geometry::Bounds> rotated_footprint_drawing_bounds(std::int64_t type, std::vector<geometry::Point> points, double angle);
std::optional<geometry::Bounds> footprint_body_bounds(const Record& pattern, const PhysicalProjection& projection = {},
    std::optional<geometry::Bounds>* arc_bounds = nullptr);
geometry::Point standalone_xml_footprint_center(const geometry::Bounds& bounds,
    const std::optional<geometry::Bounds>& arc_bounds, LengthScale units);
std::optional<geometry::Bounds> standalone_asc_footprint_bounds(const Record& pattern, geometry::Point origin);
std::optional<geometry::Bounds> standalone_binary_footprint_bounds(const Record& pattern, geometry::Point origin,
    bool reopened = false);
// Current body size in shared length units. No serialized/imported size cache
// is retained; edits are visible immediately without an explicit rebuild.
Value footprint_body_size(const Record& pattern, const ComputedField& property);
std::optional<geometry::Bounds> footprint_group_bounds(const Record& group, TextEnvelope text = nullptr);
std::optional<geometry::Bounds> footprint_group_bounds(const Record& group, ContextTextEnvelope text, const void* context);
std::optional<geometry::Point> footprint_group_position(const Record& group);
Value footprint_group_coordinate(const Record& group, const ComputedField& field);

void validate_footprint_group(const ValidationView& view, const Record& source, const Record& target);
void validate_drawing_pad(const ValidationView& view, const Record& source, const Record& target);
void validate_internal_pad(const ValidationView& view, const Record& source, const Record& target);

} // namespace diptrace::detail
