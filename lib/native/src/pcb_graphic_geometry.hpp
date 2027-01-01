#pragma once

#include <diptrace/geometry.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace diptrace::detail {

inline bool pcb_board_box(std::int64_t kind) {
    return kind >= 2 && kind <= 5; // Rectangles and obrounds, outlined or filled.
}

inline bool pcb_board_geometric_drawing(std::int64_t kind) {
    return (kind >= 0 && kind <= 5) || kind == 8 || kind == 9;
}

inline bool pcb_board_filled_drawing(std::int64_t kind) {
    return kind == 3 || kind == 5 || kind == 9; // Filled rectangle, filled obround, or polygon.
}

inline std::array<geometry::Point, 2> ordered_box(geometry::Point first, geometry::Point second) {
    return {{{std::min(first.x, second.x), std::min(first.y, second.y)},
             {std::max(first.x, second.x), std::max(first.y, second.y)}}};
}

inline bool degenerate_filled_span(double a, double b) {
    constexpr double minimum_span = .0001;
    const auto first = std::round(a * 10'000.), second = std::round(b * 10'000.);
    if (first / 10'000. == a && second / 10'000. == b) return first == second;
    return std::abs(a - b) < minimum_span;
}

template<class PointAt>
bool degenerate_pcb_drawing(std::int64_t kind, std::size_t points, PointAt at) {
    if (kind == 9) return points == 2;
    if ((kind != 3 && kind != 5) || points < 2) return false;
    const auto first = at(0), second = at(1);
    return degenerate_filled_span(first.x, second.x) || degenerate_filled_span(first.y, second.y);
}

} // namespace diptrace::detail
