#include <diptrace/detail/numeric.hpp>

#include <array>
#include <charconv>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace diptrace::detail {
namespace {
constexpr std::uint64_t power_of_ten(unsigned exponent) {
    std::uint64_t value = 1;
    while (exponent-- != 0) value *= 10;
    return value;
}

template<unsigned places>
std::int64_t decimal_units(double value) {
    if (!std::isfinite(value) || std::abs(value) >= 0x1p48)
        throw std::invalid_argument("scaled decimal result exceeds its calculation range");
    constexpr auto scale = static_cast<double>(power_of_ten(places));
    if (std::abs(value) < unique_four_decimal_limit) {
        const auto candidate = static_cast<std::int64_t>(value * scale + (value < 0. ? -.5 : .5));
        if (static_cast<double>(candidate) / scale == value) return candidate;
    }
    std::array<char, 64> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, std::chars_format::general);
    if (result.ec != std::errc{}) throw std::runtime_error("could not format a finite number");
    auto cursor = buffer.data();
    const bool negative = *cursor == '-';
    if (negative) ++cursor;
    std::uint64_t digits = 0;
    int fractional = 0;
    bool after_point = false;
    while (cursor != result.ptr && *cursor != 'e' && *cursor != 'E') {
        if (*cursor == '.') after_point = true;
        else { digits = digits * 10 + static_cast<unsigned>(*cursor - '0'); fractional += after_point ? 1 : 0; }
        ++cursor;
    }
    int exponent = 0;
    if (cursor != result.ptr) {
        ++cursor;
        const bool minus = *cursor == '-';
        if (*cursor == '+' || minus) ++cursor;
        while (cursor != result.ptr) exponent = exponent * 10 + (*cursor++ - '0');
        if (minus) exponent = -exponent;
    }
    const int shift = exponent - fractional + static_cast<int>(places);
    std::uint64_t ticks = 0;
    if (shift >= 0) ticks = digits * power_of_ten(static_cast<unsigned>(shift));
    else if (shift > -19) {
        const auto divisor = power_of_ten(static_cast<unsigned>(-shift));
        ticks = digits / divisor;
        const auto twice_remainder = (digits % divisor) * 2;
        if (twice_remainder > divisor || (twice_remainder == divisor && (ticks & 1) != 0)) ++ticks;
    }
    const auto signed_ticks = static_cast<std::int64_t>(ticks);
    return negative ? -signed_ticks : signed_ticks;
}
}
double round_integral(double value) {
    if (!std::isfinite(value)) throw std::invalid_argument("rounding requires a finite number");
    if (std::abs(value) >= 0x1p52) return value;
    const auto lower = std::floor(value), fraction = value - lower;
    return lower + (fraction > .5 || (fraction == .5 && std::fmod(lower, 2) != 0) ? 1 : 0);
}
std::int64_t four_decimal_units(double value) { return decimal_units<4>(value); }

double binary_viewport_factor(double percent) {
    const auto factor = percent / 100.;
    if (!(factor >= -binary_number_limit && factor <= binary_number_limit)) return factor;
    // Two decimal places in percent correspond to four places in the ratio.
    // Round the authored decimal before division can move a half tick.
    return static_cast<double>(decimal_units<2>(percent)) / 10'000.;
}

double round_four_decimals(double value) {
    if (!std::isfinite(value)) throw std::invalid_argument("rounding requires a finite number");
    // At this magnitude binary64 spacing is at least 1/16, which already lies
    // exactly on the four-place decimal grid. No overflowing scale is needed.
    if (std::abs(value) >= 0x1p48) return value;
    const auto units = four_decimal_units(value);
    if (units >= -0x20'0000'0000'0000LL && units <= 0x20'0000'0000'0000LL)
        return static_cast<double>(units) / 10'000.;
    // Above binary64's exact integer range, converting the scaled integer first
    // can erase a low decimal place. The integral part is still exactly
    // representable; add its small signed fraction at the destination scale.
    return static_cast<double>(units / 10'000) + static_cast<double>(units % 10'000) / 10'000.;
}

double restore_stored_degree_angle(double radians) {
    constexpr auto radians_per_degree = std::numbers::pi_v<double> / 180.;
    const auto degrees = std::abs(radians) / radians_per_degree;
    const auto whole = std::floor(degrees);
    return degrees - whole < .001 ? std::copysign(whole * radians_per_degree, radians) : radians;
}

std::uint32_t binary_rgb(std::int64_t value) {
    if (value < -0x80000000LL || value > 0xffffffffLL)
        throw std::invalid_argument("binary document color exceeds its 32-bit domain");
    return value < 0 || value >= 0x80000000LL ? 0 : static_cast<std::uint32_t>(value) & 0xffffff;
}
} // namespace diptrace::detail
