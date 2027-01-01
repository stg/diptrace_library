#include <diptrace/wire.hpp>
#include <diptrace/detail/numeric.hpp>

#include <array>
#include <algorithm>
#include <charconv>
#include <climits>
#include <cmath>
#include <limits>
#include <functional>
#include <ostream>
#include <utility>

namespace diptrace::wire {
namespace {

static_assert(CHAR_BIT == 8);
static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);

constexpr std::int32_t integer_bias = 1'000'000;
constexpr std::int64_t number_bias = 1'000'000'000;
constexpr std::size_t output_chunk = 64 * 1024;
#include "generated/windows_1252.inc"

std::uint32_t unsigned_big_endian(std::span<const std::uint8_t> bytes) noexcept {
    std::uint32_t value = 0;
    for (const auto byte : bytes) {
        value = (value << 8) | byte;
    }
    return value;
}


} // namespace

ReadError::ReadError(std::size_t offset, std::string message)
    : std::runtime_error(std::move(message)), offset_(offset) {}

std::span<const std::uint8_t> Reader::take(std::size_t count) {
    if (count > remaining()) {
        throw ReadError(position_, "truncated binary field");
    }
    const auto result = input_.subspan(position_, count);
    position_ += count;
    return result;
}

std::int32_t Reader::integer() {
    return static_cast<std::int32_t>(unsigned_big_endian(take(3))) - integer_bias;
}

double Reader::number() {
    const auto ticks = static_cast<std::int64_t>(unsigned_big_endian(take(number_bytes))) - number_bias;
    return static_cast<double>(ticks) / 10'000.;
}

bool Reader::boolean() {
    const auto start = position_;
    const auto value = take(1)[0];
    if (value > 1) {
        throw ReadError(start, "invalid binary boolean");
    }
    return value != 0;
}

std::uint32_t Reader::color() {
    const auto bytes = take(3);
    return static_cast<std::uint32_t>(bytes[0])
        | (static_cast<std::uint32_t>(bytes[1]) << 8)
        | (static_cast<std::uint32_t>(bytes[2]) << 16);
}

std::u16string Reader::text() {
    const auto length = unsigned_big_endian(take(2));
    const auto bytes = take(static_cast<std::size_t>(length) * 2);
    std::u16string result;
    result.reserve(length);
    for (std::size_t offset = 0; offset < bytes.size(); offset += 2) {
        result.push_back(static_cast<char16_t>(unsigned_big_endian(bytes.subspan(offset, 2))));
    }
    return result;
}

std::span<const std::uint8_t> Reader::ansi_bytes(unsigned length_bytes) {
    const auto start = position_;
    std::int32_t length;
    if (length_bytes == 1) length = take(1)[0];
    else if (length_bytes == 3) length = integer();
    else throw std::invalid_argument("ANSI string length must use one or three bytes");
    if (length < 0) throw ReadError(start, "negative ANSI string length");
    return take(static_cast<std::size_t>(length));
}

std::u16string decode_windows_1252(std::span<const std::uint8_t> input) {
    std::u16string result; result.reserve(input.size());
    for (const auto byte : input) result.push_back(byte >= 0x80 && byte < 0xa0 ? code_page_controls[byte - 0x80] : static_cast<char16_t>(byte));
    return result;
}
std::vector<std::uint8_t> encode_windows_1252(std::u16string_view input, bool best_fit) {
    std::vector<std::uint8_t> result; result.reserve(input.size());
    for (const auto character : input) {
        std::uint8_t byte = code_page_default;
        if (character < 0x80 || (character >= 0xa0 && character <= 0xff)) byte = static_cast<std::uint8_t>(character);
        else {
            const auto found = std::lower_bound(std::begin(code_page_extra), std::end(code_page_extra), character,
                [](const auto& entry, char16_t value) { return entry.character < value; });
            if (found != std::end(code_page_extra) && found->character == character) byte = found->byte;
        }
        const auto decoded = byte >= 0x80 && byte < 0xa0 ? code_page_controls[byte - 0x80] : static_cast<char16_t>(byte);
        if (!best_fit && decoded != character) throw std::invalid_argument("text is not representable in Windows-1252");
        result.push_back(byte);
    }
    return result;
}
std::u16string project_windows_1252(std::u16string_view input) {
    if (std::all_of(input.begin(), input.end(), [](char16_t unit) { return unit < 0x80; })) return std::u16string(input);
    return decode_windows_1252(encode_windows_1252(input));
}

std::uint32_t Reader::count(std::string_view label) {
    const auto start = position_;
    const auto value = integer();
    if (value < 0 || static_cast<std::size_t>(value) > remaining()) {
        throw ReadError(start, "invalid " + std::string(label) + " count");
    }
    return static_cast<std::uint32_t>(value);
}

std::int32_t number_ticks(double value) {
    if (!std::isfinite(value) || value < -detail::binary_number_limit || value > detail::binary_number_limit)
        throw std::invalid_argument("binary number must be finite and in -100000..100000");
    return static_cast<std::int32_t>(detail::four_decimal_units(value));
}

Writer::Writer(std::ostream* destination) : stream_(destination) {
    if (stream_) output_.reserve(output_chunk);
}

void Writer::send(std::span<const std::uint8_t> value) {
    if (!value.empty())
        stream_->write(reinterpret_cast<const char*>(value.data()), static_cast<std::streamsize>(value.size()));
    if (!*stream_) throw std::runtime_error("cannot write binary design output");
}

void Writer::flush() {
    send(output_);
    output_.clear();
}

void Writer::make_room(std::size_t count) {
    if (stream_ && count > output_chunk - output_.size()) flush();
}

const std::vector<std::uint8_t>& Writer::data() const {
    if (stream_) throw std::logic_error("binary output has a stream destination");
    return output_;
}

std::vector<std::uint8_t> Writer::finish() && {
    if (stream_) {
        flush();
        return {};
    }
    return std::move(output_);
}

void Writer::big_endian(std::uint32_t value, unsigned bytes) {
    make_room(bytes);
    for (unsigned i = bytes; i != 0; --i) {
        output_.push_back(static_cast<std::uint8_t>(value >> ((i - 1) * 8)));
    }
}

void Writer::integer(std::int32_t value) {
    if (value < -integer_bias || value > integer_bias) {
        throw std::invalid_argument("binary integer must be in -1000000..1000000");
    }
    big_endian(static_cast<std::uint32_t>(value + integer_bias), 3);
}
void Writer::bytes(std::span<const std::uint8_t> value) {
    if (value.empty()) return;
    if (stream_) {
        make_room(value.size());
        while (value.size() >= output_chunk) {
            send(value.first(output_chunk));
            value = value.subspan(output_chunk);
        }
        output_.insert(output_.end(), value.begin(), value.end());
        return;
    }
    const std::less<const std::uint8_t*> before;
    if (!output_.empty() && !before(value.data(), output_.data()) && before(value.data(), output_.data() + output_.size())) {
        const std::vector<std::uint8_t> copy(value.begin(), value.end());
        output_.insert(output_.end(), copy.begin(), copy.end());
    } else output_.insert(output_.end(), value.begin(), value.end());
}

void Writer::number(double value) {
    const auto biased = static_cast<std::int64_t>(number_ticks(value)) + number_bias;
    big_endian(static_cast<std::uint32_t>(biased), number_bytes);
}

void Writer::boolean(bool value) {
    make_room(1);
    output_.push_back(value ? 1 : 0);
}

void Writer::color(std::uint32_t value) {
    if (value > 0xffffff) {
        throw std::invalid_argument("binary color must be in 0..0xffffff");
    }
    make_room(3);
    for (unsigned shift = 0; shift != 24; shift += 8) {
        output_.push_back(static_cast<std::uint8_t>(value >> shift));
    }
}

void Writer::text(std::u16string_view value) {
    if (value.size() > 65535) {
        throw std::invalid_argument("binary text exceeds 65535 UTF-16 code units");
    }
    big_endian(static_cast<std::uint32_t>(value.size()), 2);
    for (const auto code_unit : value) {
        big_endian(code_unit, 2);
    }
}

} // namespace diptrace::wire
