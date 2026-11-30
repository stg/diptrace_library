#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

namespace diptrace::wire {

inline constexpr std::size_t number_bytes = 4;

class ReadError : public std::runtime_error {
public:
    ReadError(std::size_t offset, std::string message);
    [[nodiscard]] std::size_t offset() const noexcept { return offset_; }

private:
    std::size_t offset_;
};

// Input is borrowed and must remain immutable and alive for this cursor's
// lifetime. Fields are decoded explicitly; native padding/endianness is unused.
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> input) noexcept : input_(input) {}

    [[nodiscard]] std::size_t position() const noexcept { return position_; }
    [[nodiscard]] std::size_t remaining() const noexcept { return input_.size() - position_; }
    std::span<const std::uint8_t> take(std::size_t count);
    std::int32_t integer();
    double number();
    bool boolean();
    std::uint32_t color();
    std::u16string text();
    // Legacy file adapters select their length convention explicitly. The
    // returned bytes borrow the input; decoding policy belongs to the caller.
    std::span<const std::uint8_t> ansi_bytes(unsigned length_bytes = 1);
    std::uint32_t count(std::string_view label);

private:
    std::span<const std::uint8_t> input_;
    std::size_t position_ = 0;
};

class Writer {
public:
    Writer() = default;
    // The stream is borrowed until finish. Open file streams in binary mode.
    explicit Writer(std::ostream* destination);
    void bytes(std::span<const std::uint8_t> value);
    void integer(std::int32_t value);
    void number(double value);
    void boolean(bool value);
    void color(std::uint32_t value);
    void text(std::u16string_view value);

    // data() is available for in-memory output. On a streamed write, finish()
    // sends the final buffered bytes and returns an empty vector.
    [[nodiscard]] const std::vector<std::uint8_t>& data() const;
    [[nodiscard]] std::vector<std::uint8_t> finish() &&;

private:
    void make_room(std::size_t count);
    void flush();
    void send(std::span<const std::uint8_t> value);
    void big_endian(std::uint32_t value, unsigned bytes);
    std::vector<std::uint8_t> output_;
    std::ostream* stream_ = nullptr;
};

// Quantize the shortest round-trip decimal spelling, using ties to even. This
// avoids changing a decimal halfway case through an intermediate multiplication.
std::int32_t number_ticks(double value);
std::u16string decode_windows_1252(std::span<const std::uint8_t> input);
std::vector<std::uint8_t> encode_windows_1252(std::u16string_view input, bool best_fit = true);
std::u16string project_windows_1252(std::u16string_view input);

} // namespace diptrace::wire
