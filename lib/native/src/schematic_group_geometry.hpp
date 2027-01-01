#pragma once

#include <diptrace/geometry.hpp>
#include <diptrace/record.hpp>

namespace diptrace::detail {

// Reconstruct the origin absent from schematic XML using sheet coordinates.
std::optional<geometry::Point> schematic_group_origin(std::span<const ReferenceUse> members);

} // namespace diptrace::detail
