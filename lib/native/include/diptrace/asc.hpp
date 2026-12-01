#pragma once

#include <diptrace/conversion.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace diptrace::text { class Layout; }

namespace diptrace::asc {

enum class Encoding { windows_1252, unicode };
struct InputContext { Diagnostics diagnostics; };
struct OutputContext {
    std::optional<int> version = {};
    Diagnostics diagnostics;
    std::optional<std::string> target_application = {};
    std::shared_ptr<const text::Layout> text_layout = {};
    Encoding encoding = Encoding::windows_1252;
    std::function<double(std::int64_t)> line_width = {};
    std::vector<std::u16string> legacy_picture_files = {};
};

class Error : public std::runtime_error {
public:
    Error(std::size_t offset, std::string message);
    // Byte offset for encoded sources, UTF-16 code-unit index for decoded text.
    [[nodiscard]] std::size_t offset() const noexcept { return offset_; }
private:
    std::size_t offset_;
};

enum class Kind { open, close, text, atom, end };
enum class Dialect { document, library };
struct Token {
    Kind kind;
    std::u16string value;
    std::size_t start, end;
};
struct Number { double value; bool percent; };

// Copyable lexical cursor. Copies share the input and retain their own offsets.
// The caller keeps the input immutable and alive while any cursor is in use.
// Stream input must be seekable and contain `size` bytes from its beginning.
class Reader {
public:
    explicit Reader(std::u16string_view input, Dialect dialect = Dialect::document)
        : input_(input), dialect_(dialect) {}
    explicit Reader(std::span<const std::uint8_t> input, std::optional<Encoding> encoding = {},
        Dialect dialect = Dialect::document);
    Reader(std::istream& input, std::size_t size, std::optional<Encoding> encoding = {},
        Dialect dialect = Dialect::document);
    [[nodiscard]] Token peek() const;
    [[nodiscard]] Kind next_kind() const;
    [[nodiscard]] std::size_t position() const noexcept { return position_; }
    [[nodiscard]] std::size_t depth() const noexcept { return depth_; }
    // A dialect may qualify record names. Return a cursor over the same
    // source that strips this prefix from names, leaving scalar text intact.
    [[nodiscard]] Reader ignoring_name_prefix(std::u16string_view prefix) const noexcept;
    [[nodiscard]] Reader with_dialect(Dialect dialect) const noexcept;
    // EOF or the library's optional empty final expression returns no name.
    // Names stay valid for the lifetime of the shared input cursor state.
    std::optional<std::u16string_view> begin();
    void begin(std::u16string_view expected);
    void end();
    std::u16string text();
    std::u16string symbol();
    // A text position may use the entire token as its value, including quotes
    // and any original numeric spelling.
    std::u16string literal();
    bool boolean();
    std::int64_t integer();
    std::int64_t strict_integer();
    // Consume the remaining fields and closing delimiter of an open record,
    // for structural look-ahead. The real adapter still validates its fields.
    void discard_record_body();
    // Strict integer spelling, nonnegative and bounded by remaining input.
    std::uint32_t count();
    Number number();
    void finish() const;

private:
    struct Source;
    struct Lexeme { Kind kind; std::size_t start, end; };
    struct Scan;
    [[nodiscard]] Lexeme scan(bool kind_only = false) const;
    [[nodiscard]] Lexeme scalar() const;
    [[nodiscard]] std::u16string decoded(std::size_t start, std::size_t end) const;
    [[nodiscard]] std::u16string_view record_name(const Lexeme&, bool retain) const;
    [[nodiscard]] std::string_view digits(const Lexeme&, std::span<char> local, std::string& extended) const;
    [[nodiscard]] std::size_t size() const noexcept;
    std::optional<std::u16string_view> open(bool retain_name);
    explicit Reader(std::shared_ptr<Source>, std::optional<Encoding>, Dialect);
    std::u16string_view input_;
    std::u16string_view name_prefix_;
    std::shared_ptr<Source> source_;
    Dialect dialect_;
    std::size_t position_ = 0, depth_ = 0;
};

// Canonical output to a UTF-16 string or a bounded encoded stream.
// A stream should be opened in binary mode so it preserves the emitted bytes.
class Writer {
public:
    Writer() = default;
    Writer(std::ostream& stream, Encoding encoding);
    void begin(std::u16string_view name);
    void begin(std::string_view name, std::string_view prefix = {});
    // Begin a list whose quoted values occupy separate lines.
    void begin_text_block(std::string_view name, std::string_view prefix = {});
    void end();
    // Close a section on its own line, including an empty counted collection.
    void end_section();
    void text(std::u16string_view value);
    void symbol(std::u16string_view value);
    // A text position whose unquoted spelling may also look like a number.
    void bare_token(std::u16string_view value);
    void boolean(bool value);
    void integer(std::int64_t value);
    void number(double value, bool percent = false);
    void number_four_decimals(double value, bool percent = false);
    void library_end();
    [[nodiscard]] const std::u16string& finish() const &;
    [[nodiscard]] std::u16string finish() &&;
    [[nodiscard]] bool streaming() const noexcept { return stream_ != nullptr; }
    void finish_stream();

private:
    enum class Content { empty, values, block };

    void end(bool section);
    void append(std::u16string_view);
    void put(char16_t);
    void flush();
    void require_closed() const;
    void separator();
    void indent(std::size_t depth);
    void ascii(std::string_view value);
    std::u16string output_;
    std::vector<Content> contents_;
    std::ostream* stream_ = nullptr;
    Encoding encoding_ = Encoding::windows_1252;
    bool started_stream_ = false;
    bool terminated_ = false;
};

} // namespace diptrace::asc
