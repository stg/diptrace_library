#pragma once

#include <diptrace/detail/numeric.hpp>

#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace diptrace::detail {

inline std::int64_t quarter_turns(double angle, double full_turn) {
    if (!std::isfinite(angle)) throw std::invalid_argument("schematic angle must be finite");
    auto normalized = std::fmod(angle, full_turn);
    if (normalized < 0.) normalized += full_turn;
    return static_cast<std::int64_t>(round_integral(normalized / (full_turn / 4.))) % 4;
}

} // namespace diptrace::detail
