#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace diptrace {
class Record;

namespace detail {

enum class DchCompatibilityField {
    footprint_corners, geometric_empty_line, boundary_pad_group, boundary_drawing_kind, drawing_boundary_pad
};

struct DchCompatibilitySpan {
    DchCompatibilityField field;
    std::size_t begin, end;
};

// Inspect the saved compatibility fields without adding them to the model.
std::vector<DchCompatibilitySpan> dch_compatibility_spans(std::span<const std::uint8_t> bytes);

struct DchFootprintDrawingOffsets {
    std::size_t corners = 0, normalized_points = 0, physical_points = 0;
    std::size_t vertex_count = 0;
    std::int64_t type = 0;
};

struct DchFootprintOffsets {
    // Positions of the consecutive Width and Height fields.
    std::size_t extent = 0;
    std::vector<DchFootprintDrawingOffsets> drawings;
};

struct DchFootprintLayouts {
    std::vector<DchFootprintOffsets> placed, cached;
    std::vector<std::size_t> cache_slot_starts;
};

DchFootprintLayouts dch_footprint_layouts(std::span<const std::uint8_t> bytes);

inline constexpr bool dch_inactive_drawing_boundary(std::int64_t type, std::size_t slot, std::size_t count) {
    // Both inactive codes represent the same reserved opening or closing slot.
    return (type == -1 || type == 0) && count > 1 && (slot == 0 || slot == count - 1);
}

inline constexpr std::size_t dch_reserved_footprint_corners = 3;
inline constexpr std::size_t dch_used_footprint_corners(std::int64_t type) {
    return type == 6 ? 3u : (type > 0 && type < 8 ? 2u : 0u);
}
inline constexpr double dch_compatibility_limit = 100'000.;
double dch_footprint_compatibility_coordinate(double normalized);

// Measure an existing body, optionally rounding to binary selection precision.
// An unattached or otherwise unmeasurable body has no derived size.
std::optional<std::pair<double, double>> schematic_footprint_wire_extent(const Record& pattern, bool rounded = true);

} // namespace detail
} // namespace diptrace
