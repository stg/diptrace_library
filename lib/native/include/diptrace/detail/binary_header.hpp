#pragma once

#include <diptrace/formats.hpp>
#include <diptrace/wire.hpp>

namespace diptrace::detail {

struct BinaryHeader {
    Family family;
    Format format;
    std::optional<int> version;
    std::size_t body_offset;
};

std::optional<BinaryHeader> binary_header(std::span<const std::uint8_t> input);
BinaryHeader require_binary_header(std::span<const std::uint8_t> input, Format expected);
void write_binary_header(wire::Writer& writer, Format format, int version);
std::optional<std::size_t> binary_library_save_token_offset(std::span<const std::uint8_t> input);

} // namespace diptrace::detail
