#pragma once

#include <string_view>
#include <cstdint>
#include <utility>

namespace diptrace::detail {

#include "generated/pcb_dip_layout.inc"
#include "generated/pcb_checks.inc"

inline constexpr double dip_unavailable_phase = -100'000.;
inline constexpr double dip_current_panel_side_gap = 7.2;


inline constexpr std::string_view pcb_drc_check_flags[]{"CheckClearance", "CheckSize", "CheckJumpers",
    "CheckCopperPours", "CheckClassToClass", "CheckSilk", "CheckLength", "CheckKeepouts",
    "CheckSameNet", "CheckSameComponentPads", "CheckCourtyard"};
inline constexpr std::string_view pcb_drc_same_net_fields[]{"SameTraceToTrace", "SameSmdToVia", "SameSmdToPad", "SameSmdToSmd"};
inline constexpr std::string_view pcb_drc_size_fields[]{"MinTrace", "MinDrill", "MinRing", "MaxRing", "MaxPlatedHole", "MaxNonPlatedHole"};

} // namespace diptrace::detail
