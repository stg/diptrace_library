#pragma once

#include <diptrace/geometry.hpp>
#include <diptrace/validation.hpp>

namespace diptrace::detail {

// Shared declarations for the contents of standalone and attached footprints.
// Each family supplies the owning Pattern and its group calculation.
std::vector<RecordDefinition> footprint_library_definitions(FieldCalculation group_coordinate);

using TextEnvelope = std::optional<geometry::Bounds> (*)(const Record&);
using ContextTextEnvelope = std::optional<geometry::Bounds> (*)(const Record&, const void*);

// A temporary receiving geometry view. Local contours are projected without
// translation; object positions and drawing points use the translated frame.
// This is calculation policy, never another editable geometry copy.
struct PhysicalProjection {
    geometry::Point offset{0, 0};
    double (*number)(double) = nullptr;
    [[nodiscard]] double scalar(double value) const { return number ? number(value) : value; }
    [[nodiscard]] geometry::Point point(double x, double y) const { return {scalar(x - offset.x), scalar(y - offset.y)}; }
};

// Named current footprint objects, shared by standalone physical libraries and
// attached footprints. Text has an explicit layout provider, not stored bounds.
std::optional<geometry::Bounds> footprint_object_bounds(const Record& object, const PhysicalProjection& projection = {});
std::optional<geometry::Bounds> footprint_body_bounds(const Record& pattern, const PhysicalProjection& projection = {});
// Current body size in shared length units. No serialized/imported size cache
// is retained; edits are visible immediately without an explicit rebuild.
Value footprint_body_size(const Record& pattern, const ComputedField& property);
std::optional<geometry::Bounds> footprint_group_bounds(const Record& group, TextEnvelope text = nullptr);
std::optional<geometry::Bounds> footprint_group_bounds(const Record& group, ContextTextEnvelope text, const void* context);
Value footprint_group_coordinate(const Record& group, const ComputedField& field);

void validate_footprint_group(const ValidationView& view, const Record& source, const Record& target);
void validate_drawing_pad(const ValidationView& view, const Record& source, const Record& target);
void validate_internal_pad(const ValidationView& view, const Record& source, const Record& target);

} // namespace diptrace::detail
