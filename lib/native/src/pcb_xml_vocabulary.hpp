#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace diptrace::detail::pcb_xml_labels {

inline constexpr std::string_view drawing_layers[]{"Top Assy", "Top Silk", "Route Keepout", "Signal/Plane",
    "Bottom Silk", "Bottom Assy", "Top Mask", "Top Paste", "Bottom Paste", "Bottom Mask", "Board Cutout",
    "Placement Keepout", "None", "Top Dimension", "Bottom Dimension", "Non-Signal", "Top Courtyard",
    "Bottom Courtyard", "Top Outline", "Bottom Outline", "Top Terminals", "Bottom Terminals"};
inline constexpr std::string_view drawing_kinds[]{"Line", "Arc", "Rectangle", "FillRect", "Obround", "FillObround",
    "Text", "Picture", "Polyline", "Polygon"};
inline constexpr std::string_view horizontal[]{"Center", "Right", "Left"}, vertical[]{"Center", "Bottom", "Top"};
inline constexpr std::string_view pour_kinds[]{"Solid", "Horizontal Lines", "Vertical Lines", "Cross 45", "Cross 90"};
inline constexpr std::string_view spokes[]{"Direct", "2 spoke 90", "2 spoke", "4 spoke 45", "4 spoke"};
inline constexpr std::string_view ratlines[]{"Automaticaly", "All Ratlines", "Do Not Hide"};
inline constexpr std::string_view route_modes[]{"Ratlines", "Correct Traces", "Full Reroute", "Dont Route"};

} // namespace diptrace::detail::pcb_xml_labels

namespace diptrace::detail {

inline constexpr double pcb_xml_phase_limit = -100'000.;
inline constexpr double pcb_xml_unavailable_phase = -100'001.;

} // namespace diptrace::detail
