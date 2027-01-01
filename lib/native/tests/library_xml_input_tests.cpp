#include <diptrace/detail/library_xml_input.hpp>
#include <diptrace/component.hpp>
#include <diptrace/pattern.hpp>
#include <algorithm>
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
          <MaskPaste Segment_EdgeGap=".02" Segment_Side="0" CustomShrink=".1"><TopSegments><Item X1="0" Y1="1" X2="2" Y2="3"/></TopSegments></MaskPaste>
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
    check(number(first, "PadMask_EdgeGap") == .02*76.2 && number(first, "PadMask_SegmentGap") == .6 &&
        number(first, "PadMask_SegmentSide") == 0 && number(first, "CustomSwell_New") == -1000);
    check(number(first, "CustomShrink_New") == .1*76.2 && std::get<std::int64_t>(field(first, "PadShape")) == 2);
    const auto& point = child(first, "PadPoints").children.front().record;
    check(number(point, "Y") == -76.2);
    const auto& terminal = child(first, "PadTerminal");
    check(number(terminal, "X") == 38.1 && number(terminal, "Y") == -.25*76.2 && number(terminal, "Angle") == .31);
    check(std::get<std::int64_t>(field(terminal, "Type")) == -1 && child(terminal, "ShapePoints").children.empty());
    check(number(child(first, "PadMask_TopSegments").children.front().record, "Y1") == -76.2);
    check(number(resources.pad_styles.at(u"Inherited"), "PadMask_EdgeGap") == .9);
    const auto& empty = resources.pad_styles.at(u"Empty");
    check(number(empty, "PadMask_Percent") == 50 && number(empty, "PadMask_EdgeGap") == .9 &&
        number(empty, "PadMask_SegmentGap") == .6 && number(empty, "PadMask_SegmentSide") == 3);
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

void catalogue_profiles() {
    constexpr std::string_view catalogue = R"xml(<Categories><Category Index="7"><Name>Connectors</Name>
      <Types><Type Index="3"><Name>Header</Name><SubTypes><SubType Index="0"><Name>Existing</Name></SubType>
      </SubTypes></Type></Types></Category></Categories>)xml";
    constexpr std::string_view selected = R"xml(<Category Index="7"><Name>Connectors</Name><CategoryTypes>
      <CategoryType><Type Index="3">Header</Type><SubType Index="18">New subtype</SubType></CategoryType>
      </CategoryTypes></Category>)xml";
    for (const bool footprint : {false, true}) {
        const auto empty = footprint ? pattern::write_libxml(pattern::new_library())
                                     : component::write_elixml(component::new_library());
        check(empty.find("<Categories") == empty.npos);
        const auto read_document = [&](std::string_view xml) {
            return footprint ? pattern::read_libxml(xml) : component::read_elixml(xml);
        };
        const auto versions = footprint ? pattern::xml_write_versions() : component::xml_write_versions();
        for (const auto version : versions) {
            const auto type = footprint ? "DipTrace-PatternLibrary" : "DipTrace-ComponentLibrary";
            auto source = std::string("<Library Type=\"") + type + "\" Version=\"" + std::string(version) + "\">" + std::string(catalogue);
            if (footprint) {
                source += "<PadStyles><PadStyle Name=\"P\"><MainStack/></PadStyle></PadStyles>"
                          "<Patterns><Pattern><Name>Example</Name><DefPad Style=\"P\"/>";
            } else source += "<Components><Component><Part><Name>Example</Name>";
            source += selected;
            source += footprint ? "</Pattern></Patterns></Library>" : "</Part></Component></Components></Library>";
            const bool legacy = version != "5.3.5.1";
            const auto verify_selection = [&](const Document& doc) {
                const auto library = doc.root().child("Library");
                const auto owner = footprint ? library.child("Patterns").child("Pattern") : library.child("Components").child("Component");
                const auto selection = owner.child(footprint ? "Pattern_CategoryTypes" : "Component_CategoryTypes").child("CategoryType");
                const auto category = library.child("Categories").child("Category");
                const auto type = category.child("Type");
                check(owner.target("Category") == category && category.integer("Index") == (legacy ? 7 : 0));
                check(type.integer("Index") == (legacy ? 3 : 0));
                check(selection.target("TypeDefinition") == type && type.child_count("Subtype") == (legacy ? 1 : 2));
                check(selection.text("SubType") == u"New subtype" && selection.integer("SubTypeIndex") == (legacy ? 18 : 1));
                check(legacy ? std::holds_alternative<UnresolvedReference>(selection.get("SubTypeDefinition"))
                             : selection.target("SubTypeDefinition") == type.child("Subtype", 1));
            };
            const auto doc = read_document(source);
            verify_selection(doc);
            ConversionReport report;
            const xml::OutputContext options{.version = std::string(version), .diagnostics = {&report}};
            const auto bytes = footprint ? pattern::write_libxml(doc, options) : component::write_elixml(doc, options);
            const auto pads = bytes.find("<PadStyles"), categories = bytes.find("<Categories");
            check(pads < categories);
            if (footprint) check(categories < bytes.find("<Patterns"));
            else check(bytes.find("</Library>") < categories && categories < bytes.find("<Components"));
            verify_selection(read_document(bytes));
            check(std::ranges::none_of(report.notices, [](const auto& notice) {
                return notice.rule == "catalogue-selection-by-name" || notice.rule == "library-catalogue-selection";
            }));
        }
    }
}
}
int main() {
    try { verify(); catalogue_profiles(); std::cout << checks << " XML library resource checks passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
