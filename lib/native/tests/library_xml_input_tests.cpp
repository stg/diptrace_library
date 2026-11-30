#include <diptrace/detail/library_xml_input.hpp>
#include <diptrace/pattern.hpp>
#include <array>
#include <cmath>
#include <iostream>

namespace {
using namespace diptrace;
using namespace diptrace::detail;
#include "../src/generated/library_xml_dialects.inc"
unsigned checks = 0;
void check(bool value) { ++checks; if (!value) throw std::runtime_error("library XML input check failed: "+std::to_string(checks)); }
const XMLVocabulary vocabulary{{pattern_number_attributes, pattern_number_attributes_scoped},
    {pattern_boolean_attributes, pattern_boolean_attributes_scoped}, {pattern_number_text, pattern_number_text_scoped},
    {pattern_boolean_text, pattern_boolean_text_scoped}};
constexpr std::string_view deferred[]{"Patterns"};
struct Input {
    LibraryImport output{pattern::schema(), pattern_import_prototype};
    LibraryImport::Node library;
    Input() : library(output.append("PatternLibrary", output.append("PatternDocument"), "Library", {{"Name", u""}, {"Hint", u""}})) {
        (void)output.append("Patterns", library, "Patterns");
    }
    LibraryXMLResources read(std::string_view text, ConversionReport* report = nullptr) {
        const LibraryXMLGrammar grammar{"DipTrace-PatternLibrary", "libxml", deferred, vocabulary, {report}};
        return read_library_xml_resources(std::span{reinterpret_cast<const std::uint8_t*>(text.data()), text.size()},
            output, library, pattern::new_pattern(), grammar);
    }
};
const Value& field(const RecordInit& record, std::string_view name) {
    for (const auto& value : record.values) if (value.name == name) return value.value;
    throw std::runtime_error("missing normalized style field");
}
double number(const RecordInit& record, std::string_view name) {
    const auto& v = field(record, name); return std::holds_alternative<double>(v) ? std::get<double>(v) : static_cast<double>(std::get<std::int64_t>(v));
}
const RecordInit& child(const RecordInit& record, std::string_view name) {
    for (const auto& value : record.children) if (value.name == name) return value.record;
    throw std::runtime_error("missing normalized style child");
}
void rejects(std::string_view text) {
    Input input; bool caught = false;
    try { (void)input.read(text); } catch (const std::exception&) { caught = true; }
    check(caught);
    caught = false; try { (void)input.output.finish(); } catch (const std::logic_error&) { caught = true; } check(caught);
}
void verify() {
    constexpr std::string_view xml = R"xml(<!--outside--><Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Hint="Unicode &#937;">
      <PadStyles>
        <PadStyle Name="First" Hole=".1"><MainStack Shape="rectangle" Width="1" Height=".5" Corner="25" XOff="2" YOff="3"><Points><Point X="0" Y="1"/></Points></MainStack>
          <Terminals><Terminal X=".5" Y=".25" Angle=".31" Shape="" Width=".2" Height=".4"/></Terminals>
          <MaskPaste Segment_EdgeGap=".02" CustomShrink=".1"><TopSegments><Item X1="0" Y1="1" X2="2" Y2="3"/></TopSegments></MaskPaste>
        </PadStyle>
        <PadStyle Name="Inherited"><MainStack/></PadStyle>
        <PadStyle Name="Empty"><MainStack/><MaskPaste/></PadStyle>
      </PadStyles>
      <Patterns><Pattern><DeferredBody/></Pattern></Patterns>
      <Categories><Category Number="9007199254740993.0"><Name>Devices</Name><Types><Type Index="7"><Name>Analog</Name><SubTypes><SubType Number="9"><Name>Linear</Name></SubType></SubTypes></Type></Types></Category></Categories>
      <Name>Example &amp; parts</Name><Units>inch</Units>
    </Library>)xml";
    Input input; ConversionReport report; auto resources = input.read(xml, &report);
    check(resources.header.name == u"Example & parts" && resources.header.hint == u"Unicode \u03a9");
    check(resources.header.units == LengthUnit::inch && resources.header.version == "5.3.5.1");
    check(resources.pad_styles.size() == 3);
    const auto& first = resources.pad_styles.at(u"First");
    check(number(first, "PadWidth") == 76.2 && number(first, "PadHeight") == 38.1 && number(first, "PadCorner") == 25);
    check(number(first, "PadShape_X") == 152.4 && std::abs(number(first, "PadShape_Y")+228.6) < 1e-12);
    check(number(first, "PadHole") == .1*76.2 && number(first, "PadHoleH") == number(first, "PadHole"));
    check(number(first, "PadMask_EdgeGap") == .02*76.2 && number(first, "PadMask_SegmentGap") == 0 && number(first, "CustomSwell_New") == -1000);
    check(number(first, "CustomShrink_New") == .1*76.2 && std::get<std::int64_t>(field(first, "PadShape")) == 2);
    const auto& point = child(first, "PadPoints").children.front().record;
    check(number(point, "Y") == -76.2);
    const auto& terminal = child(first, "PadTerminal");
    check(number(terminal, "X") == 38.1 && number(terminal, "Y") == -.25*76.2 && number(terminal, "Angle") == .31);
    check(std::get<std::int64_t>(field(terminal, "Type")) == -1 && child(terminal, "ShapePoints").children.empty());
    check(number(child(first, "PadMask_TopSegments").children.front().record, "Y1") == -76.2);
    check(number(resources.pad_styles.at(u"Inherited"), "PadMask_EdgeGap") == .9);
    check(number(resources.pad_styles.at(u"Empty"), "PadMask_EdgeGap") == 0);
    check(report.notices.size() == 1 && report.notices.front().severity == Severity::info && report.notices.front().operation == Operation::import_);
    input.output.update("PatternLibrary", input.library, {{"Name", resources.header.name}, {"Hint", resources.header.hint}});
    const auto pattern = input.output.append_tree(pattern::new_pattern(u"Styled"), *input.output.child(input.library, "Patterns"), "Pattern");
    apply_library_pad_style(input.output, pattern, false, first);
    const auto pad = input.output.append_tree(pattern::new_pad(u"1"), *input.output.child(pattern, "Pads"), "Pad");
    apply_library_pad_style(input.output, pad, true, first);
    auto document = input.output.finish(); document.validate();
    const auto categories = document.root().child("Library").child("Categories");
    check(categories.child("Category").integer("Index") == 9'007'199'254'740'993LL);
    check(categories.child("Category").child("Type").child("Subtype").text("Name") == u"Linear");
    const auto model_pattern = document.root().child("Library").child("Patterns").child("Pattern");
    const auto model_pad = model_pattern.child("Pads").child("Pad");
    check(model_pad.number("PadWidth_New") == model_pattern.number("PadWidth") && model_pad.integer("PadShape_New") == model_pattern.integer("PadShape"));
    check(model_pad.child("PadTerminal").integer("Type") == -1 && model_pad.child("PadPoints_New").child("pt").number("Y") == -76.2);
    auto editable = model_pad; editable.set("PadWidth_New", 2.);
    check(model_pattern.number("PadWidth") == 76.2 && model_pad.number("PadWidth_New") == 2.);
    for (const auto body : {
        "<PadStyles><PadStyle Name='x'/></PadStyles>",
        "<PadStyles><PadStyle Name='x'><MainStack/><MainStack/></PadStyle></PadStyles>",
        "<PadStyles><PadStyle Name='x' Extra='bad'><MainStack/></PadStyle></PadStyles>",
        "<PadStyles><PadStyle Name='x' Side='3'><MainStack/></PadStyle></PadStyles>",
        "<PadStyles><PadStyle Name='x'><MainStack><Points><Item><X>1</X><Y>2</Y></Item></Points></MainStack></PadStyle></PadStyles>",
        "<PadStyles><PadStyle Name='x'><MainStack/></PadStyle><PadStyle Name='x'><MainStack/></PadStyle></PadStyles>",
        "<Categories><Category Number='1' Index='2'/></Categories>",
        "<Categories><Category Number='1'/><Category Number='1.0'/></Categories>",
        "<Units>in</Units>", "<Unknown/>", "<Categories/><!--inside-->",
        "<Categories>content</Categories>", "<Patterns><Bad></Patterns>"}) {
        rejects(std::string("<Library Type='DipTrace-PatternLibrary'>")+body+"</Library>");
    }
    rejects("<Library/>"); rejects("<Other/>"); rejects("<Library Type='Other'/>");
    // Existing empty catalogue is reused, not appended a second time.
    Input existing; (void)existing.output.append("Categories", existing.library, "Categories");
    (void)existing.read("<Library Type='DipTrace-PatternLibrary'/>");
    check(existing.output.finish().root().child("Library").child_count("Categories") == 1);
}
}
int main() {
    try { verify(); std::cout << checks << " XML library resource checks passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
