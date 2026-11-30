#include <diptrace/xml.hpp>
#include <diptrace/detail/xml_source.hpp>
#include <diptrace/unicode.hpp>
#include <algorithm>
#include <iostream>
#include <limits>
#include <map>
#include <ostream>
#include <sstream>
#include <streambuf>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool value) { ++checks; if (!value) throw std::runtime_error("XML check failed: " + std::to_string(checks)); }
template<class Error, class Action> void rejects(Action action) {
    bool caught = false; try { action(); } catch (const Error&) { caught = true; } check(caught);
}
struct Capture : xml::Events {
    std::vector<std::string> starts, ends;
    std::map<std::string, std::string> attributes;
    std::string content;
    void start(std::string_view name, std::span<const xml::Attribute> values, xml::Position p) override {
        check(p.byte >= 0 && p.line > 0); starts.emplace_back(name);
        for (const auto& v : values) attributes[std::string(v.name)] = v.value;
    }
    void end(std::string_view name, xml::Position) override { ends.emplace_back(name); }
    void text(std::string_view value, xml::Position) override { content += value; }
};
void unicode_values() {
    for (const auto text : {std::u16string{u""}, std::u16string{u"ASCII\t\n"}, std::u16string{u"\u03a9\u20ac\U0001f642"}, std::u16string{u"\u0000", 1}})
        check(unicode::from_utf8(unicode::to_utf8(text)) == text);
    for (const auto bad : {std::string{"\xc0\x80"}, std::string{"\xed\xa0\x80"}, std::string{"\xf4\x90\x80\x80"}, std::string{"\xe2\x82"}})
        rejects<std::invalid_argument>([&] { (void)unicode::from_utf8(bad); });
    rejects<std::invalid_argument>([] { (void)unicode::to_utf8(std::u16string{char16_t{0xd800}}); });
    rejects<std::invalid_argument>([] { (void)unicode::to_utf8(std::u16string{char16_t{0xdc00}}); });
}
void stream_round_trip() {
    xml::Writer output; output.begin("Library"); output.attribute("Name", u"\u03a9 & \"\U0001f642\"\r\n\t");
    output.attribute("Type", "Example"); output.attribute("Visible", true); output.attribute("Version", std::int64_t{24}); output.attribute("Scale", .125);
    output.begin("Text"); output.text(u"<literal>\r\n\t\u20ac\U0001f642"); output.end(); output.begin("Empty"); output.end(); output.end();
    const auto text = std::move(output).finish();
    check(text.find("&#13;&#10;&#9;") != std::string::npos);
    Capture parsed; xml::parse(text, parsed);
    check(parsed.starts == std::vector<std::string>{"Library", "Text", "Empty"});
    check(parsed.ends == std::vector<std::string>{"Text", "Empty", "Library"});
    check(unicode::from_utf8(parsed.attributes.at("Name")) == u"\u03a9 & \"\U0001f642\"\r\n\t");
    check(parsed.attributes.at("Type") == "Example" && parsed.attributes.at("Visible") == "Y");
    check(parsed.attributes.at("Version") == "24" && parsed.attributes.at("Scale") == "0.125");
    check(parsed.content.find(unicode::to_utf8(u"<literal>\r\n\t\u20ac\U0001f642")) != std::string::npos);
    // Text preserves literal whitespace; structural pretty-printing is separate.
    std::u16string utf16 = u"<?xml version=\"1.0\" encoding=\"UTF-16\"?><Root>\u03a9</Root>";
    std::vector<std::uint8_t> bytes{0xff, 0xfe};
    for (const auto unit : utf16) { bytes.push_back(static_cast<std::uint8_t>(unit)); bytes.push_back(static_cast<std::uint8_t>(unit >> 8)); }
    Capture wide; xml::parse(bytes, wide); check(wide.content == unicode::to_utf8(u"\u03a9"));
    Capture long_token; const std::string large = "<Root Text=\""+std::string(2'100'000, 'x')+"\"/>";
    xml::parse(large, long_token); check(long_token.attributes.at("Text").size() == 2'100'000);
}
void bounded_output() {
    struct Sink : std::streambuf {
        std::string data;
        std::streamsize largest = 0;
        bool reject = false;
        std::streamsize xsputn(const char* bytes, std::streamsize count) override {
            if (reject) return 0;
            largest = std::max(largest, count);
            data.append(bytes, static_cast<std::size_t>(count));
            return count;
        }
    } sink;
    std::ostream stream(&sink);
    xml::Writer streamed(stream), buffered;
    std::u16string text(250'000, u'x');
    text.insert(65'496, u"\U0001f642&\t\r\n\"");
    for (auto* target : {&streamed, &buffered}) {
        target->begin("Root");
        target->attribute("Value", text);
        target->begin("Text");
        target->text(text);
        target->end();
        target->end();
    }
    check(sink.data.size() > text.size() && sink.largest <= 64 * 1024);
    rejects<std::logic_error>([&] { (void)streamed.finish(); });
    streamed.finish_stream();
    check(sink.data == buffered.finish());
    sink.reject = true;
    xml::Writer failed(stream);
    failed.begin("Root");
    failed.end();
    rejects<std::runtime_error>([&] { failed.finish_stream(); });
    check(!stream);
}

void repeat_file_input() {
    const auto xml_text = "<Root><Embedded/>" + std::string(180'000, 'z') + "<After/></Root>";
    struct Reads : std::stringbuf {
        using std::stringbuf::stringbuf;
        std::streamsize largest = 0;
        std::streamsize xsgetn(char* data, std::streamsize count) override {
            largest = std::max(largest, count);
            return std::stringbuf::xsgetn(data, count);
        }
    } serialized(xml_text);
    std::istream stream(&serialized);
    stream.seekg(5);
    const detail::XmlSource source(stream, xml_text.size());
    struct Outer : Capture {
        const detail::XmlSource& source;
        Capture nested;
        explicit Outer(const detail::XmlSource& input) : source(input) {}
        void start(std::string_view name, std::span<const xml::Attribute> attrs, xml::Position at) override {
            if (name == "Embedded") source.parse(nested);
            Capture::start(name, attrs, at);
        }
    } outer(source);
    source.parse(outer);
    check(stream.tellg() == std::streampos(5) && serialized.largest <= 64 * 1024);
    check(outer.starts == outer.nested.starts && outer.ends == outer.nested.ends
        && outer.content == outer.nested.content && outer.content.size() == 180'000);

    detail::XmlSource shrunk_file(stream, xml_text.size() + 1);
    Capture truncated;
    rejects<detail::XmlStreamError>([&] { shrunk_file.parse(truncated); });
}
void errors() {
    for (const auto text : {"<A><B></A>", "<A X=\"1\" X=\"2\"/>", "<!DOCTYPE A><A/>", "<!DOCTYPE A SYSTEM \"file:///unopened\"><A/>", "<A>&unknown;</A>", ""}) {
        Capture parsed; rejects<xml::Error>([&] { xml::parse(text, parsed); });
    }
    struct CallbackFailure : xml::Events {
        void start(std::string_view, std::span<const xml::Attribute>, xml::Position) override { throw std::domain_error("callback failure"); }
        void end(std::string_view, xml::Position) override {}
        void text(std::string_view, xml::Position) override {}
    } callback;
    rejects<std::domain_error>([&] { xml::parse("<Root/>", callback); });
    std::string deep; for (int i = 0; i < 257; ++i) deep += "<A>"; for (int i = 0; i < 257; ++i) deep += "</A>";
    Capture parsed; rejects<xml::Error>([&] { xml::parse(deep, parsed); });
    xml::Writer writer; rejects<std::logic_error>([&] { (void)writer.finish(); });
    writer.begin("A"); writer.attribute("X", "first");
    rejects<std::invalid_argument>([&] { writer.attribute("X", "second"); });
    writer.text("content"); rejects<std::logic_error>([&] { writer.attribute("Y", "late"); }); writer.end();
    rejects<std::logic_error>([&] { writer.begin("B"); });
    xml::Writer invalid; invalid.begin("A");
    rejects<std::invalid_argument>([&] { invalid.attribute("X", std::numeric_limits<double>::infinity()); });
    try {
        invalid.text(std::u16string{char16_t{0}});
        throw std::runtime_error("XML control character was accepted");
    } catch (const std::invalid_argument& error) {
        check(std::string_view(error.what()).find("U+0000 at /A") != std::string_view::npos);
    }
    xml::Writer invalid_attribute;
    invalid_attribute.begin("A");
    invalid_attribute.begin("B");
    try {
        invalid_attribute.attribute("Note", "\v");
        throw std::runtime_error("XML attribute control character was accepted");
    } catch (const std::invalid_argument& error) {
        check(std::string_view(error.what()).find("U+000B at /A/B/@Note") != std::string_view::npos);
    }
}
}
int main() {
    try { unicode_values(); stream_round_trip(); bounded_output(); repeat_file_input(); errors();
        std::cout << checks << " XML/Unicode checks passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
