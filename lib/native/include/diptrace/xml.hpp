#pragma once
#include <diptrace/conversion.hpp>
#include <diptrace/units.hpp>
#include <cstdint>
#include <concepts>
#include <iosfwd>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace diptrace::text { class Layout; }

namespace diptrace::xml {
struct InputContext { Diagnostics diagnostics; };
struct OutputContext {
    std::optional<std::string> version = {};
    LengthUnit units = LengthUnit::mm;
    Diagnostics diagnostics;
    std::shared_ptr<const text::Layout> text_layout = {};
};
struct Position { std::int64_t byte; std::uint64_t line, column; };
class Error : public std::runtime_error {
public:
    Error(Position position, std::string message);
    [[nodiscard]] Position position() const noexcept { return position_; }
private:
    Position position_;
};
struct Attribute { std::string_view name, value; };
class Events {
public:
    virtual ~Events() = default;
    // All strings/attributes are borrowed until the current callback returns.
    // Text may arrive in multiple callbacks. No source tree is constructed.
    virtual void start(std::string_view name, std::span<const Attribute> attributes, Position position) = 0;
    virtual void end(std::string_view name, Position position) = 0;
    virtual void text(std::string_view content, Position position) = 0;
    virtual void comment(std::string_view, Position) {}
    virtual void instruction(std::string_view, std::string_view, Position) {}
};
// XML declarations determine byte encoding. DTDs are outside the design-file
// grammar; external resources are never opened. Callback exceptions propagate
// unchanged after the C parser has stopped.
void parse(std::span<const std::uint8_t> bytes, Events& events);
void parse(std::string_view bytes, Events& events);

class Writer {
public:
    Writer();
    // The destination stream owns its lifetime and any platform text mode.
    explicit Writer(std::ostream& stream);
    void begin(std::string_view name);
    void attribute(std::string_view name, std::u16string_view value);
    void attribute(std::string_view name, const char16_t* value) { attribute(name, std::u16string_view{value}); }
    void attribute(std::string_view name, std::string_view utf8);
    void attribute(std::string_view name, const char* utf8) { attribute(name, std::string_view{utf8}); }
    void attribute(std::string_view name, bool value);
    void attribute(std::string_view name, std::int64_t value);
    template<std::integral Integer> void attribute(std::string_view name, Integer value) {
        if constexpr (std::is_unsigned_v<Integer> && sizeof(Integer) >= sizeof(std::int64_t)) {
            if (value > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
                throw std::out_of_range("XML integer is outside the signed domain");
        }
        attribute(name, static_cast<std::int64_t>(value));
    }
    void attribute(std::string_view name, double value);
    void text(std::u16string_view value);
    void text(std::string_view utf8);
    void integer_text(std::int64_t value);
    void number_text(double value);
    void end();
    [[nodiscard]] const std::string& finish() const &;
    [[nodiscard]] std::string finish() &&;
    [[nodiscard]] bool streaming() const noexcept { return stream_ != nullptr; }
    void finish_stream();
private:
    struct Frame { std::string name; bool open = true, text = false, children = false; std::vector<std::string> attributes{}; };
    std::vector<Frame> stack_;
    std::string output_;
    std::ostream* stream_ = nullptr;
    bool root_ = false;
    void append(std::string_view bytes);
    void put(char byte);
    void flush();
    void require_closed() const;
    void close_start();
    void escape(std::u16string_view value, bool attribute);
    void escape_bytes(std::string_view value, bool attribute);
    [[noreturn]] void invalid_character(char16_t character, bool attribute) const;
    void attribute_start(std::string_view name);
    void indent(std::size_t depth);
};
} // namespace diptrace::xml
