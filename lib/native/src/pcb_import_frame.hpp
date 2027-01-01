#pragma once

#include <diptrace/detail/library_import.hpp>

namespace diptrace::detail::pcb_placement_frame {

using Node = LibraryImport::Node;
inline constexpr auto component_type = "PcbComponent", pattern_type = "PcbPattern", pad_type = "PcbPad";
inline constexpr auto drawing_type = "PcbPatternDrawing", dimension_type = "PcbPatternDimension";

std::vector<Node> children(LibraryImport&, Node, std::string_view collection, std::string_view kind);
geometry::Point xy(LibraryImport&, Node, std::string_view type);
bool present(LibraryImport&, Node, std::string_view type, std::string_view name);

struct PhysicalRows {
    std::vector<Node> pads, drawings, holes, dimensions;
    PhysicalRows(LibraryImport&, Node pattern);
};

std::optional<geometry::Bounds> footprint_bounds(LibraryImport&, const PhysicalRows&, std::int64_t type, bool fiducials,
    std::optional<double> marking_axes_angle = {});
enum class FootprintDomain { placed, cached };
void transform_footprint(LibraryImport&, Node pattern, const PhysicalRows&, geometry::Point center, bool reflect,
    bool shift_origin, FootprintDomain domain = FootprintDomain::placed);
void size_pattern(LibraryImport&, Node pattern, const std::optional<geometry::Bounds>&);
void rebase_placement(LibraryImport&, Node component, Node pattern, const PhysicalRows&, geometry::Point delta,
    bool shift_origin, bool rotate_markings);

} // namespace diptrace::detail::pcb_placement_frame
