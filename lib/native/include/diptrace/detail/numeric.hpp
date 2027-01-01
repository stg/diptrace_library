#pragma once

#include <cstdint>

namespace diptrace::detail {
// Locale/rounding-mode independent ties-to-even. These are output calculations,
// never an extra exact-decimal representation in a stored record.
double round_integral(double value);
double round_four_decimals(double value);
double restore_stored_degree_angle(double radians);
inline constexpr double binary_number_limit = 100'000.;
double binary_viewport_factor(double percent);
// Binary64 rounding intervals below this magnitude are narrower than one
// four-place decimal tick. Each representable value has at most one such tick.
inline constexpr double unique_four_decimal_limit = 0x1p38;
// The scaled result fits int64 for finite magnitudes below 2^48.
std::int64_t four_decimal_units(double value);
// Named document colors can carry extra flags; binary RGB holds three bytes.
std::uint32_t binary_rgb(std::int64_t value);
} // namespace diptrace::detail
