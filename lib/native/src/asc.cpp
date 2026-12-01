#include <diptrace/asc.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/utf8.hpp>
#include <diptrace/unicode.hpp>
#include <diptrace/wire.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <istream>
#include <limits>
#include <ostream>
#include <unordered_set>

namespace diptrace::asc {
namespace {
bool space(std::uint32_t c) noexcept {
    // Decoded text whitespace, including the separators recognized by the
    // existing public text API. Surrogate code units are ordinary text.
    return (c >= 9 && c <= 13) || (c >= 28 && c <= 32) || c == 0x85 || c == 0xa0
        || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029
        || c == 0x202f || c == 0x205f || c == 0x3000;
}
template<class Char>
bool name(std::basic_string_view<Char> value) noexcept {
    const auto first = [](Char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; };
    if (value.empty() || !first(value.front())) return false;
    return std::all_of(value.begin() + 1, value.end(), [&](char16_t c) { return first(c) || (c >= u'0' && c <= u'9'); });
}
struct Numeric { bool valid = false, percent = false; std::size_t point = std::string_view::npos; };
template<class Char>
Numeric numeric(std::basic_string_view<Char> text) noexcept {
    Numeric result;
    if (text.empty()) return result;
    if (text.back() == u'%') { result.percent = true; text.remove_suffix(1); }
    std::size_t index = !text.empty() && text.front() == u'-' ? 1 : 0;
    const auto first = index;
    while (index < text.size() && text[index] >= u'0' && text[index] <= u'9') ++index;
    if (index == first) return result;
    if (index < text.size() && text[index] == u'.') {
        result.point = index++;
        const auto start = index;
        while (index < text.size() && text[index] >= u'0' && text[index] <= u'9') ++index;
        if (index == start) return result;
    }
    result.valid = index == text.size();
    return result;
}
std::int64_t integral(std::string_view value, std::size_t start, bool strict) {
    const auto grammar = numeric(value);
    if (!grammar.valid || grammar.percent) throw Error(start, "expected an integer");
    if (grammar.point != std::string_view::npos) {
        if (strict || !std::all_of(value.begin() + static_cast<std::ptrdiff_t>(grammar.point + 1), value.end(), [](auto c) { return c == u'0'; }))
            throw Error(start, "expected an integral value");
        value = value.substr(0, grammar.point);
    }
    const bool negative = value.front() == u'-';
    std::uint64_t magnitude = 0;
    const auto limit = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) + (negative ? 1u : 0u);
    for (std::size_t i = negative ? 1 : 0; i != value.size(); ++i) {
        const auto digit = static_cast<unsigned>(value[i] - u'0');
        if (magnitude > (limit - digit) / 10) throw Error(start, "integer is out of range");
        magnitude = magnitude * 10 + digit;
    }
    if (negative && magnitude == limit) return std::numeric_limits<std::int64_t>::min();
    return negative ? -static_cast<std::int64_t>(magnitude) : static_cast<std::int64_t>(magnitude);
}
std::string fixed(double value) {
    if (!std::isfinite(value)) throw std::invalid_argument("ASC requires finite numbers");
    char buffer[128];
    const auto result = std::to_chars(buffer, buffer + sizeof buffer, value);
    if (result.ec != std::errc{}) throw std::runtime_error("number formatting failed");
    const std::string_view raw(buffer, static_cast<std::size_t>(result.ptr - buffer));
    const auto exponent_start = raw.find_first_of("eE");
    if (exponent_start == std::string_view::npos) return std::string(raw);
    auto exponent_text = raw.substr(exponent_start + 1);
    if (!exponent_text.empty() && exponent_text.front() == '+') exponent_text.remove_prefix(1);
    int exponent;
    const auto parsed = std::from_chars(exponent_text.data(), exponent_text.data() + exponent_text.size(), exponent);
    if (parsed.ec != std::errc{} || parsed.ptr != exponent_text.data() + exponent_text.size()) throw std::runtime_error("invalid formatted exponent");
    auto mantissa = raw.substr(0, exponent_start);
    const bool negative = mantissa.front() == '-';
    if (negative) mantissa.remove_prefix(1);
    const auto point = mantissa.find('.');
    const auto integer_digits = point == std::string_view::npos ? mantissa.size() : point;
    std::string digits;
    for (const auto c : mantissa) if (c != '.') digits.push_back(c);
    const auto position = static_cast<int>(integer_digits) + exponent;
    std::string text = negative ? "-" : "";
    if (position <= 0) { text += "0."; text.append(static_cast<std::size_t>(-position), '0'); text += digits; }
    else if (static_cast<std::size_t>(position) >= digits.size()) { text += digits; text.append(static_cast<std::size_t>(position) - digits.size(), '0'); }
    else { text.append(digits, 0, static_cast<std::size_t>(position)); text += '.'; text.append(digits, static_cast<std::size_t>(position)); }
    return text;
}
}

Error::Error(std::size_t offset, std::string message)
    : std::runtime_error(std::move(message) + " at ASC position " + std::to_string(offset)), offset_(offset) {}

struct Reader::Source {
    explicit Source(std::span<const std::uint8_t> bytes) : size(bytes.size()) {
        if (!bytes.empty()) memory = {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }
    Source(std::istream& file, std::size_t size) : size(size), file(&file) {
        if (size > static_cast<std::uintmax_t>(std::numeric_limits<std::streamoff>::max()))
            throw std::length_error("ASC input exceeds the stream offset range");
    }

    std::string_view view(std::size_t at) {
        if (!file) return memory.substr(at);
        constexpr std::size_t page_size = 64 * 1024;
        const auto base = at / page_size * page_size;
        auto page = std::ranges::find(pages, base, &Page::base);
        if (page == pages.end()) {
            page = std::ranges::min_element(pages, {}, &Page::use);
            const auto count = std::min(page_size, size - base);
            page->data.resize(count);
            file->seekg(static_cast<std::streamoff>(base), std::ios::beg);
            file->read(page->data.data(), static_cast<std::streamsize>(count));
            if (!*file) throw Error(base, "cannot read ASC source page");
            page->base = base;
        }
        page->use = ++clock;
        return std::string_view(page->data).substr(at - base);
    }
    std::string_view range(std::size_t at, std::size_t count, std::string& buffer, std::span<char> local = {}) {
        if (!count) return {};
        const auto first = view(at);
        if (first.size() >= count) return first.substr(0, count);
        if (count > local.size()) { buffer.resize(count); local = buffer; }
        for (std::size_t copied = 0; copied < count;) {
            const auto chunk = view(at + copied);
            const auto length = std::min(chunk.size(), count - copied);
            std::copy_n(chunk.data(), length, local.data() + copied);
            copied += length;
        }
        return {local.data(), count};
    }

    const std::size_t size;
    Encoding encoding = Encoding::windows_1252;
    struct NameHash {
        using is_transparent = void;
        std::size_t operator()(std::u16string_view name) const noexcept {
            return std::hash<std::u16string_view>{}(name);
        }
    };
    std::unordered_set<std::u16string, NameHash, std::equal_to<>> names;

private:
    struct Page {
        std::size_t base = std::string_view::npos;
        std::uint64_t use = 0;
        std::string data;
    };
    std::string_view memory;
    std::istream* file = nullptr;
    std::array<Page, 4> pages;
    std::uint64_t clock = 0;
};

struct Reader::Scan {
    const Reader& reader;
    std::string_view page = {};
    std::size_t base = 0;
    std::size_t width = 1;

    unsigned char byte(std::size_t at) {
        if (at < base || at - base >= page.size()) {
            page = reader.source_->view(at);
            base = at;
        }
        return static_cast<unsigned char>(page[at - base]);
    }
    std::uint32_t point(std::size_t at) {
        width = 1;
        if (!reader.source_) return reader.input_[at];
        const auto first = byte(at);
        if (first < 0x80) return first;
        if (reader.source_->encoding == Encoding::windows_1252) {
            // In CP1252 only 0xA0 above the ASCII range is whitespace.
            return first == 0x85 ? 0x2026 : first;
        }
        try {
            const auto decoded = unicode::detail::utf8_scalar(reader.size() - at, [&](std::size_t i) {
                return i ? byte(at + i) : first;
            });
            width = decoded.width;
            return decoded.value;
        } catch (const std::invalid_argument&) { throw Error(at, "invalid UTF-8"); }
    }
    std::size_t skip_space(std::size_t at) {
        while (at < reader.size() && space(point(at))) at += width;
        return at;
    }
};

Reader::Reader(std::span<const std::uint8_t> input, std::optional<Encoding> encoding, Dialect dialect)
    : Reader(std::make_shared<Source>(input), encoding, dialect) {}
Reader::Reader(std::istream& input, std::size_t size, std::optional<Encoding> encoding, Dialect dialect)
    : Reader(std::make_shared<Source>(input, size), encoding, dialect) {}
Reader::Reader(std::shared_ptr<Source> source, std::optional<Encoding> encoding, Dialect dialect)
    : source_(std::move(source)), dialect_(dialect) {
    const bool bom = source_->size >= 3 && source_->view(0).starts_with("\xef\xbb\xbf");
    source_->encoding = encoding.value_or(bom ? Encoding::unicode : Encoding::windows_1252);
    if (source_->encoding == Encoding::unicode) position_ = bom ? 3 : 0;
    else if (source_->encoding != Encoding::windows_1252) throw std::invalid_argument("unknown ASC input encoding");
}
std::size_t Reader::size() const noexcept { return source_ ? source_->size : input_.size(); }

Reader::Lexeme Reader::scan(bool kind_only) const {
    Scan cursor{*this};
    const auto start = cursor.skip_space(position_);
    if (start == size()) return {Kind::end, start, start};
    const auto first = cursor.point(start);
    if (first == '(' || first == ')') return {first == '(' ? Kind::open : Kind::close, start, start + 1};
    if (first == '"') {
        if (kind_only) return {Kind::text, start, start};
        for (auto end = start + 1; end < size(); end += cursor.width)
            if (cursor.point(end) == '"') return {Kind::text, start, end + 1};
        throw Error(start, "unterminated text");
    }
    auto end = start + cursor.width;
    if (!kind_only) while (end < size()) {
        const auto point = cursor.point(end);
        if (space(point) || point == '(' || point == ')' || point == '"') break;
        end += cursor.width;
    }
    return {Kind::atom, start, end};
}
std::u16string Reader::decoded(std::size_t start, std::size_t end) const {
    if (!source_) return std::u16string(input_.substr(start, end - start));
    std::string buffer;
    const auto bytes = source_->range(start, end - start, buffer);
    if (source_->encoding == Encoding::unicode) return unicode::from_utf8(bytes);
    return wire::decode_windows_1252({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
}
Token Reader::peek() const {
    const auto token = scan();
    const bool quoted = token.kind == Kind::text;
    return {token.kind, decoded(token.start + quoted, token.end - quoted), token.start, token.end};
}
Kind Reader::next_kind() const { return scan(true).kind; }
Reader Reader::ignoring_name_prefix(std::u16string_view prefix) const noexcept {
    auto result = *this;
    result.name_prefix_ = prefix;
    return result;
}
Reader Reader::with_dialect(Dialect dialect) const noexcept {
    auto result = *this;
    result.dialect_ = dialect;
    return result;
}
std::u16string_view Reader::record_name(const Lexeme& token, bool retain) const {
    if (token.kind != Kind::atom) throw Error(token.start, "expected a record name");
    if (!source_) {
        const auto value = input_.substr(token.start, token.end - token.start);
        if (!name(value)) throw Error(token.start, "expected a record name");
        return value;
    }
    std::array<char, 128> local;
    std::string extended;
    const auto value = source_->range(token.start, token.end - token.start, extended, local);
    if (!name(value)) throw Error(token.start, "expected a record name");
    if (!retain) return {};
    std::array<char16_t, 128> wide;
    if (value.size() > wide.size())
        return *source_->names.emplace(value.begin(), value.end()).first;
    std::copy(value.begin(), value.end(), wide.begin());
    const std::u16string_view key(wide.data(), value.size());
    const auto found = source_->names.find(key);
    if (found != source_->names.end()) return *found;
    return *source_->names.emplace(key).first;
}
std::optional<std::u16string_view> Reader::open(bool retain_name) {
    auto token = scan();
    if (token.kind == Kind::end && depth_ == 0) return std::nullopt;
    if (token.kind != Kind::open) throw Error(token.start, "expected a record");
    position_ = token.end;
    token = scan();
    if (token.kind == Kind::close && depth_ == 0 && dialect_ == Dialect::library) {
        const auto tail = Scan{*this}.skip_space(token.end);
        if (tail == size()) { position_ = tail; return std::nullopt; }
    }
    auto value = record_name(token, retain_name);
    if (depth_ == std::numeric_limits<std::size_t>::max()) throw Error(token.start, "record nesting is too deep");
    ++depth_;
    position_ = token.end;
    if (!name_prefix_.empty() && value.starts_with(name_prefix_)) value.remove_prefix(name_prefix_.size());
    return value;
}
std::optional<std::u16string_view> Reader::begin() { return open(true); }
void Reader::begin(std::u16string_view expected) {
    const auto opened = begin();
    if (!opened || *opened != expected) throw Error(position_, "unexpected record name");
}
void Reader::end() {
    const auto token = scan();
    if (!depth_ || token.kind != Kind::close) throw Error(token.start, "expected record end");
    --depth_; position_ = token.end;
}
Reader::Lexeme Reader::scalar() const {
    const auto token = scan();
    if (!depth_ || (token.kind != Kind::text && token.kind != Kind::atom)) throw Error(token.start, "expected a scalar inside a record");
    return token;
}
std::u16string Reader::text() {
    const auto token = scalar();
    if (token.kind != Kind::text) throw Error(token.start, "expected quoted text");
    auto value = decoded(token.start + 1, token.end - 1);
    position_ = token.end; return value;
}
std::u16string Reader::symbol() {
    const auto token = scalar();
    auto value = decoded(token.start, token.end);
    if (token.kind != Kind::atom || numeric(std::u16string_view(value)).valid) throw Error(token.start, "expected a symbol");
    position_ = token.end; return value;
}
std::u16string Reader::literal() {
    const auto token = scalar();
    auto value = decoded(token.start, token.end);
    position_ = token.end;
    return value;
}
std::string_view Reader::digits(const Lexeme& token, std::span<char> local, std::string& extended) const {
    const auto count = token.end - token.start;
    if (source_) return source_->range(token.start, count, extended, local);
    if (count > local.size()) { extended.resize(count); local = extended; }
    std::transform(input_.data() + token.start, input_.data() + token.end, local.data(), [](char16_t c) {
        return c <= 127 ? static_cast<char>(c) : '\xff';
    });
    return {local.data(), count};
}
bool Reader::boolean() {
    const auto token = scalar();
    const bool quoted = token.kind == Kind::text;
    const auto at = token.start + quoted;
    if (token.end - at - quoted != 1) throw Error(token.start, "expected boolean Y or N");
    const auto value = Scan{*this}.point(at);
    if (value != 'Y' && value != 'N') throw Error(token.start, "expected boolean Y or N");
    position_ = token.end; return value == 'Y';
}
std::int64_t Reader::integer() {
    const auto token = scalar();
    if (token.kind != Kind::atom) throw Error(token.start, "expected an integer");
    std::array<char, 32> local;
    std::string extended;
    const auto value = integral(digits(token, local, extended), token.start, false);
    position_ = token.end; return value;
}
std::int64_t Reader::strict_integer() {
    const auto token = scalar();
    if (token.kind != Kind::atom) throw Error(token.start, "expected an integer");
    std::array<char, 32> local;
    std::string extended;
    const auto value = integral(digits(token, local, extended), token.start, true);
    position_ = token.end; return value;
}
void Reader::discard_record_body() {
    if (!depth_) throw Error(position_, "no record to discard");
    const auto open_depth = depth_;
    do {
        const auto token = scan();
        if (token.kind == Kind::open) (void)open(false);
        else if (token.kind == Kind::close) { --depth_; position_ = token.end; }
        else if (token.kind == Kind::end) throw Error(token.start, "unterminated record");
        else position_ = token.end;
    } while (depth_ >= open_depth);
}
std::uint32_t Reader::count() {
    const auto start = position_;
    const auto value = strict_integer();
    if (value < 0 || static_cast<std::uint64_t>(value) > size() - position_
            || static_cast<std::uint64_t>(value) > std::numeric_limits<std::uint32_t>::max())
    {
        const auto token_start = Scan{*this}.skip_space(start);
        position_ = start;
        throw Error(token_start, "record count exceeds remaining input");
    }
    return static_cast<std::uint32_t>(value);
}
Number Reader::number() {
    const auto token = scalar();
    if (token.kind != Kind::atom) throw Error(token.start, "expected a number");
    std::array<char, 384> local;
    std::string extended;
    auto raw = digits(token, local, extended);
    const auto grammar = numeric(raw);
    if (!grammar.valid) throw Error(token.start, "expected a number");
    if (grammar.percent) raw.remove_suffix(1);
    double value;
    const auto parsed = std::from_chars(raw.data(), raw.data() + raw.size(), value, std::chars_format::fixed);
    if (parsed.ec != std::errc{} || parsed.ptr != raw.data() + raw.size() || !std::isfinite(value))
        throw Error(token.start, "number is outside the finite floating-point domain");
    position_ = token.end; return {value, grammar.percent};
}
void Reader::finish() const {
    const auto token = scan();
    if (depth_ || token.kind != Kind::end) throw Error(token.start, "unconsumed or unclosed ASC content");
}

namespace {
constexpr std::size_t output_chunk = 16 * 1024;
}

Writer::Writer(std::ostream& stream, Encoding encoding) : stream_(&stream), encoding_(encoding) {
    if (encoding != Encoding::windows_1252 && encoding != Encoding::unicode)
        throw std::invalid_argument("unknown ASC output encoding");
    output_.reserve(output_chunk);
}
void Writer::flush() {
    if (encoding_ == Encoding::unicode) {
        if (!started_stream_) stream_->write("\xef\xbb\xbf", 3);
        const auto bytes = unicode::to_utf8(output_);
        stream_->write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    } else {
        const auto bytes = wire::encode_windows_1252(output_, false);
        if (!bytes.empty())
            stream_->write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    if (!*stream_) throw std::runtime_error("cannot write ASC output");
    started_stream_ = true;
    output_.clear();
}
void Writer::append(std::u16string_view value) {
    if (!stream_) { output_ += value; return; }
    while (!value.empty()) {
        if (output_.size() == output_chunk) flush();
        auto count = std::min(value.size(), output_chunk - output_.size());
        // Never split a UTF-16 surrogate pair between encoded chunks.
        if (encoding_ == Encoding::unicode && count < value.size()
                && value[count - 1] >= 0xd800 && value[count - 1] <= 0xdbff) --count;
        output_.append(value.substr(0, count));
        value.remove_prefix(count);
        if (!value.empty()) flush();
    }
}
void Writer::put(char16_t c) {
    if (stream_ && output_.size() == output_chunk) flush();
    output_.push_back(c);
}
void Writer::indent(std::size_t depth) {
    if (!stream_) { output_.append(depth * 2, u' '); return; }
    constexpr std::u16string_view spaces = u"                                                                ";
    for (auto remaining = depth * 2; remaining;) {
        const auto count = std::min(spaces.size(), remaining);
        append(spaces.substr(0, count));
        remaining -= count;
    }
}
void Writer::ascii(std::string_view value) {
    for (const auto c : value) put(static_cast<char16_t>(c));
}
void Writer::begin(std::u16string_view value) {
    if (terminated_) throw std::logic_error("ASC library is already terminated");
    if (!name(value)) throw std::invalid_argument("ASC record name is not an identifier");
    if (!contents_.empty()) { contents_.back() = Content::block; put(u'\n'); indent(contents_.size()); }
    put(u'('); append(value); contents_.push_back(Content::empty);
}
void Writer::begin(std::string_view value, std::string_view prefix) {
    if (terminated_) throw std::logic_error("ASC library is already terminated");
    const auto initial = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    const auto identifier = [&](std::string_view part) {
        return !part.empty() && initial(part.front()) && std::all_of(part.begin() + 1, part.end(), [&](char c) {
            return initial(c) || (c >= '0' && c <= '9') || c == '-' || c == '.';
        });
    };
    if (!identifier(value) || (!prefix.empty() && !identifier(prefix)))
        throw std::invalid_argument("ASC record name is not an identifier");
    if (!contents_.empty()) { contents_.back() = Content::block; put(u'\n'); indent(contents_.size()); }
    put(u'('); ascii(prefix); ascii(value); contents_.push_back(Content::empty);
}
void Writer::begin_text_block(std::string_view name, std::string_view prefix) {
    begin(name, prefix);
    contents_.back() = Content::block;
}
void Writer::end() { end(false); }
void Writer::end_section() { end(true); }
void Writer::end(bool section) {
    if (contents_.empty()) throw std::logic_error("ASC writer has no open record");
    // DipTrace's ASC importer can reject a named empty section on one line.
    const bool multiline = section || contents_.back() != Content::values;
    contents_.pop_back();
    if (multiline) { put(u'\n'); indent(contents_.size()); }
    put(u')');
    if (contents_.empty()) put(u'\n');
}
void Writer::separator() {
    if (contents_.empty()) throw std::logic_error("ASC scalar needs an open record");
    if (contents_.back() == Content::block) { put(u'\n'); indent(contents_.size()); }
    else {
        contents_.back() = Content::values;
        put(u' ');
    }
}
void Writer::text(std::u16string_view value) {
    if (value.find(u'"') != std::u16string_view::npos) throw std::invalid_argument("ASC has no supported embedded-quote escape");
    separator(); put(u'"'); append(value); put(u'"');
}
void Writer::symbol(std::u16string_view value) {
    if (numeric(value).valid) throw std::invalid_argument("ASC symbol cannot be numeric");
    bare_token(value);
}
void Writer::bare_token(std::u16string_view value) {
    if (value.empty() || std::ranges::any_of(value, [](char16_t c) { return space(c) || c == u'(' || c == u')' || c == u'"'; }))
        throw std::invalid_argument("ASC bare token is empty or contains syntax punctuation");
    separator(); append(value);
}
void Writer::boolean(bool value) { text(value ? u"Y" : u"N"); }
void Writer::integer(std::int64_t value) {
    char buffer[32]; const auto written = std::to_chars(buffer, buffer + sizeof buffer, value);
    if (written.ec != std::errc{}) throw std::runtime_error("integer formatting failed");
    separator(); ascii(std::string_view(buffer, static_cast<std::size_t>(written.ptr - buffer)));
}
void Writer::number(double value, bool percent) {
    const auto text = fixed(value); separator(); ascii(text);
    if (percent) put(u'%');
}
void Writer::number_four_decimals(double value, bool percent) {
    if (!(std::abs(value) < detail::unique_four_decimal_limit)) {
        number(detail::round_four_decimals(value), percent);
        return;
    }
    auto units = detail::four_decimal_units(value);
    char buffer[32];
    auto* cursor = buffer;
    if (units < 0) {
        *cursor++ = '-';
        units = -units;
    }
    const auto integer = std::to_chars(cursor, buffer + sizeof buffer, units / 10'000);
    if (integer.ec != std::errc{}) throw std::runtime_error("number formatting failed");
    cursor = integer.ptr;
    auto fraction = units % 10'000;
    if (fraction) {
        *cursor++ = '.';
        for (const auto place : {1000, 100, 10, 1}) {
            *cursor++ = static_cast<char>('0' + fraction / place);
            fraction %= place;
        }
        while (cursor[-1] == '0') --cursor;
    }
    separator(); ascii(std::string_view(buffer, static_cast<std::size_t>(cursor - buffer)));
    if (percent) put(u'%');
}
void Writer::library_end() {
    if (!contents_.empty() || terminated_) throw std::logic_error("ASC library terminator needs closed, unterminated records");
    append(u"()\n");
    terminated_ = true;
}
void Writer::require_closed() const {
    if (!contents_.empty()) throw std::logic_error("ASC writer has unclosed records");
}
const std::u16string& Writer::finish() const & {
    if (stream_) throw std::logic_error("complete stream output with finish_stream");
    require_closed();
    return output_;
}
std::u16string Writer::finish() && {
    if (stream_) throw std::logic_error("complete stream output with finish_stream");
    require_closed();
    return std::move(output_);
}
void Writer::finish_stream() {
    if (!stream_) throw std::logic_error("ASC writer has no stream");
    require_closed();
    flush();
}
} // namespace diptrace::asc
