#include <diptrace/xml.hpp>
#include <diptrace/detail/xml_source.hpp>
#include <diptrace/unicode.hpp>
#include <expat.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <exception>
#include <istream>
#include <memory>
#include <ostream>
#include <utility>

namespace diptrace::xml {
Error::Error(Position position, std::string message)
    : std::runtime_error(std::move(message) + " at XML line " + std::to_string(position.line) + ", column " + std::to_string(position.column)), position_(position) {}
namespace {
static_assert(sizeof(XML_Char) == 1, "the XML adapter requires Expat's UTF8 interface");
constexpr std::size_t output_chunk = 64 * 1024;
class Parser {
    using Owned = std::unique_ptr<std::remove_pointer_t<XML_Parser>, decltype(&XML_ParserFree)>;
    Owned parser_{XML_ParserCreate(nullptr), XML_ParserFree};
    Events& events_;
    std::exception_ptr failure_;
    std::vector<Attribute> attributes_;
    unsigned depth_ = 0;
    [[nodiscard]] Position position() const {
        return {XML_GetCurrentByteIndex64(parser_.get()), XML_GetCurrentLineNumber64(parser_.get()), XML_GetCurrentColumnNumber64(parser_.get())};
    }
    template<class Action> void callback(Action&& action) noexcept {
        if (failure_) return;
        try { action(); }
        catch (...) { failure_ = std::current_exception(); (void)XML_StopParser(parser_.get(), XML_FALSE); }
    }
    static void XMLCALL start(void* opaque, const XML_Char* name, const XML_Char** attributes) {
        auto& self = *static_cast<Parser*>(opaque);
        self.callback([&] {
            if (++self.depth_ > 256) throw Error(self.position(), "XML nesting exceeds 256 elements");
            self.attributes_.clear();
            for (std::size_t i = 0; attributes[i]; i += 2) self.attributes_.push_back({attributes[i], attributes[i+1]});
            self.events_.start(name, self.attributes_, self.position());
        });
    }
    static void XMLCALL end(void* opaque, const XML_Char* name) {
        auto& self = *static_cast<Parser*>(opaque);
        self.callback([&] { self.events_.end(name, self.position()); --self.depth_; });
    }
    static void XMLCALL text(void* opaque, const XML_Char* value, int length) {
        auto& self = *static_cast<Parser*>(opaque);
        self.callback([&] { self.events_.text({value, static_cast<std::size_t>(length)}, self.position()); });
    }
    static void XMLCALL comment(void* opaque, const XML_Char* value) {
        auto& self = *static_cast<Parser*>(opaque);
        self.callback([&] { self.events_.comment(value, self.position()); });
    }
    static void XMLCALL instruction(void* opaque, const XML_Char* target, const XML_Char* value) {
        auto& self = *static_cast<Parser*>(opaque);
        self.callback([&] { self.events_.instruction(target, value, self.position()); });
    }
    static void XMLCALL doctype(void* opaque, const XML_Char*, const XML_Char*, const XML_Char*, int) {
        auto& self = *static_cast<Parser*>(opaque);
        self.callback([&] { throw Error(self.position(), "design XML does not use document type declarations"); });
    }
    void check(XML_Status status) const {
        if (failure_) std::rethrow_exception(failure_);
        if (status != XML_STATUS_OK) throw Error(position(), XML_ErrorString(XML_GetErrorCode(parser_.get())));
    }
public:
    explicit Parser(Events& events) : events_(events) {
        if (!parser_) throw std::bad_alloc();
        XML_SetUserData(parser_.get(), this);
        XML_SetElementHandler(parser_.get(), start, end);
        XML_SetCharacterDataHandler(parser_.get(), text);
        XML_SetCommentHandler(parser_.get(), comment);
        XML_SetProcessingInstructionHandler(parser_.get(), instruction);
        XML_SetStartDoctypeDeclHandler(parser_.get(), doctype);
        (void)XML_SetParamEntityParsing(parser_.get(), XML_PARAM_ENTITY_PARSING_NEVER);
    }
    void run(std::span<const std::uint8_t> bytes) {
        std::size_t at = 0;
        do {
            // A bounded feed is independent of token/record size. Expat retains
            // partial tokens and defers reparsing; no full-file copy is needed.
            const auto count = std::min(bytes.size() - at, std::size_t{1} << 20);
            const auto data = count ? reinterpret_cast<const char*>(bytes.data() + at) : "";
            check(XML_Parse(parser_.get(), data, static_cast<int>(count), at + count == bytes.size()));
            at += count;
        } while (at != bytes.size());
    }
    void run(std::istream& input, std::size_t remaining) {
        if (!remaining) {
            check(XML_Parse(parser_.get(), "", 0, XML_TRUE));
            return;
        }
        while (remaining) {
            constexpr std::size_t input_chunk = 64 * 1024;
            const auto count = static_cast<int>(std::min(remaining, input_chunk));
            auto* buffer = static_cast<char*>(XML_GetBuffer(parser_.get(), count));
            if (!buffer) throw std::bad_alloc();
            input.read(buffer, count);
            if (!input) throw detail::XmlStreamError("cannot read the complete XML input");
            remaining -= static_cast<std::size_t>(count);
            check(XML_ParseBuffer(parser_.get(), count, remaining == 0));
        }
    }
};
void name(std::string_view value) {
    const auto first = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    if (value.empty() || !first(value.front()) || !std::all_of(value.begin()+1, value.end(), [&](char c) {
        return first(c) || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == ':';
    })) throw std::invalid_argument("invalid XML output name");
}
template<class Number> std::string numeric(Number value) {
    std::array<char, 384> buffer;
    const auto result = std::to_chars(buffer.data(), buffer.data()+buffer.size(), value);
    if (result.ec != std::errc{}) throw std::invalid_argument("XML number formatting failed");
    return {buffer.data(), result.ptr};
}
}
void parse(std::span<const std::uint8_t> bytes, Events& events) { Parser(events).run(bytes); }
void parse(std::string_view bytes, Events& events) {
    parse(std::span{reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()}, events);
}
Writer::Writer() : output_("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n") {}
Writer::Writer(std::ostream& stream) : Writer() {
    stream_ = &stream;
    output_.reserve(output_chunk);
}
void Writer::flush() {
    stream_->write(output_.data(), static_cast<std::streamsize>(output_.size()));
    if (!*stream_) throw std::runtime_error("cannot write XML output");
    output_.clear();
}
void Writer::append(std::string_view bytes) {
    if (!stream_) {
        output_.append(bytes);
        return;
    }
    while (!bytes.empty()) {
        const auto count = std::min(bytes.size(), output_chunk - output_.size());
        output_.append(bytes.substr(0, count));
        if (output_.size() == output_chunk) flush();
        bytes.remove_prefix(count);
    }
}
void Writer::put(char byte) {
    output_.push_back(byte);
    if (stream_ && output_.size() == output_chunk) flush();
}
void Writer::indent(std::size_t depth) {
    if (!stream_) {
        output_.append(depth * 2, ' ');
        return;
    }
    constexpr std::string_view spaces = "                                ";
    while (depth >= spaces.size() / 2) {
        append(spaces);
        depth -= spaces.size() / 2;
    }
    append(spaces.substr(0, depth * 2));
}
void Writer::close_start() { if (!stack_.empty() && stack_.back().open) { put('>'); stack_.back().open = false; stack_.back().attributes.clear(); } }
void Writer::begin(std::string_view tag) {
    name(tag);
    if (stack_.empty()) { if (root_) throw std::logic_error("XML output already has a root"); root_ = true; }
    else {
        close_start(); auto& parent = stack_.back();
        if (!parent.text) { put('\n'); indent(stack_.size()); }
        parent.children = true;
    }
    put('<'); append(tag); stack_.push_back({std::string(tag)});
}
void Writer::escape(std::u16string_view value, bool attribute) {
    // Conversion validates surrogate pairs. XML1.0 permits supplementary scalar
    // values but excludes these controls and the two BMP noncharacters.
    for (const auto c : value) if ((c < 32 && c != '\t' && c != '\n' && c != '\r') || c == 0xfffe || c == 0xffff)
        invalid_character(c, attribute);
    escape_bytes(unicode::to_utf8(value), attribute);
}
void Writer::escape_bytes(std::string_view bytes, bool attribute) {
    std::size_t start = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const auto c = bytes[i];
        if (static_cast<unsigned char>(c) < 32 && c != '\t' && c != '\n' && c != '\r')
            invalid_character(static_cast<unsigned char>(c), attribute);
        std::string_view escaped;
        switch (c) {
        case '&': escaped = "&amp;"; break;
        case '<': escaped = "&lt;"; break;
        case '>': escaped = "&gt;"; break;
        case '"': if (attribute) escaped = "&quot;"; break;
        case '\r': escaped = "&#13;"; break;
        case '\n': if (attribute) escaped = "&#10;"; break;
        case '\t': if (attribute) escaped = "&#9;"; break;
        }
        if (escaped.empty()) continue;
        append(bytes.substr(start, i - start));
        append(escaped);
        start = i + 1;
    }
    append(bytes.substr(start));
}
void Writer::invalid_character(char16_t character, bool attribute) const {
    constexpr std::string_view digits = "0123456789ABCDEF";
    std::string message = "XML 1.0 cannot encode U+";
    for (const auto shift : {12, 8, 4, 0}) message += digits[(character >> shift) & 15];
    message += " at ";
    for (const auto& frame : stack_) message += '/' + frame.name;
    if (attribute) message += "/@" + stack_.back().attributes.back();
    throw std::invalid_argument(message);
}
void Writer::attribute_start(std::string_view key) {
    name(key);
    if (stack_.empty() || !stack_.back().open) throw std::logic_error("XML attributes precede element content");
    auto& names = stack_.back().attributes;
    if (std::find(names.begin(), names.end(), key) != names.end()) throw std::invalid_argument("duplicate XML output attribute");
    names.emplace_back(key); put(' '); append(key); append("=\"");
}
void Writer::attribute(std::string_view key, std::u16string_view value) {
    attribute_start(key); escape(value, true); put('"');
}
void Writer::attribute(std::string_view key, std::string_view value) {
    if (std::all_of(value.begin(), value.end(), [](unsigned char c) { return c < 128; })) {
        attribute_start(key); escape_bytes(value, true); put('"');
    } else attribute(key, unicode::from_utf8(value));
}
void Writer::attribute(std::string_view key, bool value) { attribute(key, std::string_view{value ? "Y" : "N"}); }
void Writer::attribute(std::string_view key, std::int64_t value) { attribute(key, numeric(value)); }
void Writer::attribute(std::string_view key, double value) {
    if (!std::isfinite(value)) throw std::invalid_argument("XML requires a finite number");
    attribute(key, numeric(value == 0 ? 0. : value));
}
void Writer::integer_text(std::int64_t value) { text(numeric(value)); }
void Writer::number_text(double value) {
    if (!std::isfinite(value)) throw std::invalid_argument("XML number must be finite");
    text(numeric(value == 0 ? 0. : value));
}
void Writer::text(std::u16string_view value) {
    if (stack_.empty()) throw std::logic_error("XML text needs an open element");
    if (!value.empty()) { close_start(); stack_.back().text = true; escape(value, false); }
}
void Writer::text(std::string_view value) { text(unicode::from_utf8(value)); }
void Writer::end() {
    if (stack_.empty()) throw std::logic_error("XML output has no open element");
    const auto& frame = stack_.back();
    if (frame.open) append("/>");
    else {
        if (frame.children && !frame.text) { put('\n'); indent(stack_.size()-1); }
        append("</"); append(frame.name); put('>');
    }
    stack_.pop_back(); if (stack_.empty()) put('\n');
}
void Writer::require_closed() const {
    if (!root_ || !stack_.empty()) throw std::logic_error("XML output needs one closed root");
}
const std::string& Writer::finish() const & {
    require_closed();
    if (stream_) throw std::logic_error("finish_stream is required for stream output");
    return output_;
}
std::string Writer::finish() && { (void)std::as_const(*this).finish(); return std::move(output_); }
void Writer::finish_stream() {
    require_closed();
    if (!stream_) throw std::logic_error("finish_stream requires an XML output stream");
    flush();
}
} // namespace diptrace::xml

namespace diptrace::detail {
void XmlSource::parse(xml::Events& events) const {
    if (!stream_) return xml::parse(bytes_, events);
    const auto position = stream_->tellg();
    if (position == std::streampos(-1)) throw XmlStreamError("cannot determine the XML input position");
    stream_->seekg(0);
    if (!*stream_) throw XmlStreamError("cannot rewind the XML input");
    try {
        xml::Parser(events).run(*stream_, size_);
    } catch (...) {
        if (*stream_) stream_->seekg(position);
        throw;
    }
    stream_->seekg(position);
    if (!*stream_) throw XmlStreamError("cannot restore the XML input position");
}
} // namespace diptrace::detail
