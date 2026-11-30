#pragma once

#include <string_view>
#include <cstdint>
#include <utility>

namespace diptrace::detail {

#include "generated/pcb_dip_layout.inc"
#include "generated/pcb_checks.inc"

inline constexpr double dip_unavailable_phase = -100'000.;

} // namespace diptrace::detail
