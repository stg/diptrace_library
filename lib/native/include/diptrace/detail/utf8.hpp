#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>

namespace diptrace::unicode::detail {

struct Utf8Scalar { std::uint32_t value; std::size_t width; };

template<class ByteAt>
Utf8Scalar utf8_scalar(std::size_t remaining, ByteAt byte_at) {
    const std::uint32_t first = byte_at(0);
    if (first < 0x80) return {first, 1};
    std::size_t width;
    std::uint32_t value;
    std::uint32_t minimum;
    if (first >= 0xc2 && first <= 0xdf) { width = 2; value = first & 31u; minimum = 0x80; }
    else if (first >= 0xe0 && first <= 0xef) { width = 3; value = first & 15u; minimum = 0x800; }
    else if (first >= 0xf0 && first <= 0xf4) { width = 4; value = first & 7u; minimum = 0x10000; }
    else throw std::invalid_argument("invalid Unicode encoding");
    if (width > remaining) throw std::invalid_argument("invalid Unicode encoding");
    for (std::size_t i = 1; i < width; ++i) {
        const std::uint32_t byte = byte_at(i);
        if ((byte & 0xc0u) != 0x80u) throw std::invalid_argument("invalid Unicode encoding");
        value = (value << 6) | (byte & 63u);
    }
    if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
        throw std::invalid_argument("invalid Unicode encoding");
    return {value, width};
}

} // namespace diptrace::unicode::detail
