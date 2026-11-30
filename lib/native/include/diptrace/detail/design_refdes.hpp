#pragma once

#include <diptrace/refdes.hpp>
#include <diptrace/validation.hpp>

namespace diptrace::detail {

// Placed families choose occupancy rules while sharing numeric identity.
bool schematic_refdes_member(const Record& part);
bool pcb_refdes_member(const Record& component);

void validate_schematic_refdes(const ValidationView& view, const Record& part);
void validate_pcb_refdes(const ValidationView& view, const Record& component);

} // namespace diptrace::detail
