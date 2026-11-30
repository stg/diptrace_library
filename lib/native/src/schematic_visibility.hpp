#pragma once

#include <diptrace/record.hpp>

namespace diptrace::detail {

// The wires belong to one net and are ordered by their owned position.
// An unavailable power dependency leaves the saved visibility authoritative.
std::optional<std::vector<bool>> project_wire_visibility(std::span<const Record> wires, bool hide_power);

} // namespace diptrace::detail
