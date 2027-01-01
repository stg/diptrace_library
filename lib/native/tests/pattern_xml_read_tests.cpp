#include <diptrace/pattern.hpp>
#include <diptrace/xml.hpp>
#include <cmath>
#include <iostream>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool value) { ++checks; if (!value) throw std::runtime_error("pattern XML input check failed: "+std::to_string(checks)); }
template<class Error = std::exception, class Action> void rejects(Action action) {
    bool caught = false; try { action(); } catch (const Error&) { caught = true; } check(caught);
}
void replace(std::string& text, std::string_view before, std::string_view after) {
    const auto at = text.find(before); if (at == text.npos) throw std::logic_error("control text not found"); text.replace(at, before.size(), after);
}
Record footprint(const Document& document) { return document.root().child("Library").child("Patterns").child("Pattern"); }
std::string without_nonce(std::string text) {
    const auto at = text.find(" UID32=\"");
    if (at != text.npos) text.erase(at, text.find('"', at+8)-at+1);
    return text;
}
const std::string source = R"xml(<Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Name="Example &#937;">
  <Patterns><Pattern Name="Package" Orientation="270" Manufacturer="Example" Value="Authored" RefDes="U">
    <Pads><Pad Id="0" Style="S" X="-1" Group="77"><Number>1</Number></Pad><Pad Id="42" Style="S" X="1" Side="Bottom" DefStyle="N" Group="80"><Number>2</Number></Pad></Pads>
    <Shapes><Shape Id="20" Type="Polyline" LineWidth=".1" Group="77"><Points><Item X="-1" Y="0"/><Point X="1" Y="0"/></Points></Shape>
      <Shape Id="30" PadId="42" FontSize="6" FontSizeFloat="2.5" FontMono="Y" FontWidth=".1" Group="77"><Type>Text</Type>
        <Points><Item X="0" Y="2"/></Points><TextLines><TextLine>Value &amp; &#937;</TextLine></TextLines></Shape></Shapes>
    <Holes><Hole Id="9" X="0" Y="0" Diam=".2" HoleDiam=".1"/></Holes>
    <Dimensions><Dimension Connected1="Pad" SubObject1="0" Point1="2" Connected2="Shape" SubObject2="20" Point2="1"/>
      <Dimension Connected1="Terminal" Object1="42" SubObject1="0" Point1="2" Connected2="Hole" SubObject2="9"/>
      <Dimension Connected1="Shape" SubObject1="20" Point1="99" Connected2="Pad" SubObject2="99"/></Dimensions>
    <Groups><Group Id="77"/><Item Number="80" Enabled="N"/></Groups>
    <DefPad Style="S"/><Origin X="0" Y="0" Common="Hide"/><RecoveryCode Generator="N">authored</RecoveryCode>
    <PossibleNames><PossibleName>Alternate</PossibleName></PossibleNames><AddFields><AddField Name="Link" Type="Link" Text="https://example.com"/></AddFields>
    <Suppliers Manufacturer="Example" Currency="EUR"/>
    <Category Name="New category" Index="90"><CategoryTypes><CategoryType><Type Index="20">New type</Type><SubType Index="8">New subtype</SubType></CategoryType></CategoryTypes></Category>
    <Model3D Units="inch" Type="Outline" IPC_XOff="1" IPC_YOff="2" AutoHeight="3"><Filename Path="model.step" Var=""/>
      <Offset X="1" Y="2" Z="3"/><Rotate X="10" Y="20" Z="30"/><Zoom X="2"/></Model3D>
  </Pattern></Patterns>
  <PadStyles><PadStyle Name="S" Type="Surface" Hole=".2"><MainStack Shape="Rectangle" Width=".6" Height=".4"/>
    <Terminals><Terminal Shape="Polygon" Width=".2" Height=".2"><Points><Item X="0" Y="0"/><Item X=".1" Y="0"/><Item X="0" Y=".1"/></Points></Terminal></Terminals>
  </PadStyle></PadStyles><Units>mm</Units>
</Library>)xml";

void verify_fiducial_diameter() {
    const std::string circular = R"xml(<Library Type="DipTrace-PatternLibrary" Version="4.3.0.5" Units="mm">
        <PadStyles><PadStyle Name="Mark" Type="Surface" Hole="1.2"><MainStack Shape="Fiducial" Width=".6"/></PadStyle></PadStyles>
        <Patterns><Pattern Name="Mark"><DefPad Style="Mark"/><Pads><Pad Id="0" Style="Mark"/></Pads></Pattern></Patterns>
    </Library>)xml";
    auto document = pattern::read_libxml(circular);
    const auto p = footprint(document);
    const auto pad = p.child("Pads").child("Pad");
    const auto diameter = pad.number("PadWidth_New");
    check(diameter > 0 && p.number("PadHeight") == diameter && pad.number("PadHeight_New") == diameter);
    check(p.number("Width") == diameter && p.number("Height") == diameter && pad.number("PadHole") > diameter);

    const auto reopened = pattern::read_libxml(pattern::write_libxml(document));
    check(footprint(reopened).number("Height") == diameter);

    auto explicit_height = circular;
    replace(explicit_height, "Width=\".6\"", "Width=\".6\" Height=\".4\"");
    auto other = pattern::read_libxml(explicit_height);
    check(std::abs(footprint(other).number("Height") - 1.2) < 1e-15);
}

void verify_arc_footprint_frame() {
    const auto source = R"xml(<Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mm">
      <PadStyles><PadStyle Name="Main" Type="Surface">
        <MainStack Shape="Rectangle" Width="1" Height="1"/>
      </PadStyle></PadStyles>
      <Patterns>
        <Pattern Name="Near-centered"><DefPad Style="Main"/><Origin X=".25" Y="0"/><Shapes><Shape Id="0" Type="Arc">
          <Points><Point X="-2.999999" Y="-4"/><Point X="3.000001" Y="4"/><Point X="-3.999999" Y="-3"/></Points>
        </Shape></Shapes></Pattern>
        <Pattern Name="Offset"><DefPad Style="Main"/><Origin X=".25" Y="0"/><Shapes><Shape Id="0" Type="Arc">
          <Points><Point X="-2" Y="-4"/><Point X="4" Y="4"/><Point X="-3" Y="-3"/></Points>
        </Shape></Shapes></Pattern>
      </Patterns>
    </Library>)xml";
    const auto document = pattern::read_libxml(source);
    const auto patterns = document.root().child("Library").child("Patterns");
    const auto first_x = [](const Record& pattern) {
        return pattern.child("Shapes").child("Shape").child("Points_New").child("pt").number("X");
    };
    const auto centered = patterns.child("Pattern"), shifted = patterns.child("Pattern", 1);
    const auto first = -2.999999 * 3.;
    check(centered.number("OriginX") == .75 && first_x(centered) == first);
    check(std::abs(shifted.number("OriginX") + 2.25) < 1e-12 && std::abs(first_x(shifted) + 9.) < 1e-12);
    for (const auto version : {"4.3.0.5", "5.3.5.1"}) {
        const auto text = pattern::write_libxml(document, {.version = version});
        const auto reopened = pattern::read_libxml(text);
        const auto kept = footprint(reopened);
        check(kept.number("OriginX") == .75 && std::abs(first_x(kept) - first) < 1e-12);
        check(without_nonce(pattern::write_libxml(reopened, {.version = version})) == without_nonce(text));
    }
}

void verify_unnamed_pad_shape_codes() {
    const std::string source = R"xml(<Library Type="DipTrace-PatternLibrary" Version="4.3.0.5" Units="mm">
        <PadStyles>
          <PadStyle Name="Main" Type="Through" Hole=".5"><MainStack Shape="10" Width="1" Height="1"/></PadStyle>
          <PadStyle Name="Other" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>
        </PadStyles>
        <Patterns><Pattern Name="Shapes"><DefPad Style="Main"/>
          <Pads><Pad Id="1" Style="Main" X="-2"><Number>1</Number></Pad>
            <Pad Id="2" Style="Other" X="2" DefStyle="N"><Number>2</Number></Pad></Pads>
        </Pattern></Patterns>
    </Library>)xml";
    for (const auto& [label, expected] : {std::pair{"10", 10}, {"", 5}}) {
        auto xml = source;
        replace(xml, "Shape=\"10\"", std::string("Shape=\"") + label + "\"");
        ConversionReport report;
        const auto initial = pattern::read_libxml(xml, {.diagnostics = {&report}});
        check(report.notices.size() == (expected == 5 ? 1 : 0));
        if (expected == 5)
            check(report.notices.front().rule == "empty-pad-shape"
                  && report.notices.front().severity == Severity::info);
        const auto check_shape = [](const Document& doc, int shape) {
            const auto body = footprint(doc);
            const auto pads = body.child("Pads").children("Pad");
            check(body.integer("PadShape") == shape);
            check(pads[0].integer("PadShape_New") == shape && pads[0].boolean("Standard"));
            check(pads[1].integer("PadShape_New") == 2 && !pads[1].boolean("Standard"));
        };
        check_shape(initial, expected);
        check_shape(pattern::read_lib(pattern::write_lib(initial)), expected);
        check_shape(pattern::read_asc(pattern::write_asc(initial)), expected);
        for (const auto version : pattern::xml_write_versions())
            check_shape(pattern::read_libxml(pattern::write_libxml(initial, {.version = std::string(version)})), expected);
    }
}

void verify_empty_terminal_spelling() {
    const std::string source = R"xml(<Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mm">
      <PadStyles><PadStyle Name="Main" Type="Surface">
        <MainStack Shape="Rectangle" Width="1" Height="1"/>
        <Terminals><Terminal Shape="None" X=".25" Y=".5" Angle="90" Width=".3" Height=".4"/></Terminals>
      </PadStyle></PadStyles>
      <Patterns><Pattern Name="Terminals"><DefPad Style="Main"/><Pads>
        <Pad Id="1" Style="Main" X="0" Y="0"><Number>1</Number></Pad>
      </Pads></Pattern></Patterns>
    </Library>)xml";
    for (const auto spelling : {"None", ""}) {
        auto input = source;
        replace(input, "Shape=\"None\"", std::string("Shape=\"") + spelling + "\"");
        const auto original = pattern::read_libxml(input);
        const auto verify = [](const Document& document) {
            const auto body = footprint(document);
            const auto pad = body.child("Pads").child("Pad");
            for (const auto& owner : {body, pad}) {
                const auto terminal = owner.child("PadTerminal");
                check(terminal.integer("Type") == -1);
                check(std::abs(terminal.number("X") - .75) < 1e-14);
                check(std::abs(terminal.number("Y") + 1.5) < 1e-14);
                check(std::abs(terminal.number("ShapeWidth") - .9) < 1e-14);
                check(std::abs(terminal.number("ShapeHeight") - 1.2) < 1e-14);
            }
        };
        verify(original);
        for (const auto version : pattern::xml_write_versions()) {
            const auto output = pattern::write_libxml(original, {.version = std::string(version)});
            check(output.find("Shape=\"None\"") != output.npos);
            verify(pattern::read_libxml(output));
        }
    }
}

void verify() {
    ConversionReport report; pattern::XmlInputContext context; context.diagnostics = {&report, "input", "control"};
    const auto original = source; auto document = pattern::read_libxml(source, context); document.validate(); check(source == original);
    const auto p = footprint(document); const auto pads = p.child("Pads").children("Pad"), shapes = p.child("Shapes").children("Shape");
    const auto dimensions = p.child("Dimensions").children("Dimension");
    check(document.root().child("Library").text("Name") == u"Example \u03a9");
    check(p.text("Name") == u"Package" && p.number("PatternOrientation") == 3 && p.text("Value") == u"Authored");
    check(pads.size() == 2 && shapes.size() == 2 && dimensions.size() == 3 && p.child("Pattern_Groups").child_count("pt") == 1);
    check(pads[0].number("X") == -3 && pads[1].number("X") == 3 && pads[0].number("Y") == 0);
    check(pads[0].boolean("Standard") && !pads[1].boolean("Standard") && pads[1].boolean("Sided"));
    check(pads[0].target("Group") == shapes[0].target("Group") && !pads[1].target("Group"));
    check(shapes[1].target("Pad") == pads[1] && shapes[1].number("FontSize") == 2.5 && shapes[1].boolean("FontMono"));
    check(std::abs(shapes[1].number("FontWidth")-.3) < 1e-15 && shapes[1].child("TextLine").child("pt").text("Text") == u"Value & \u03a9");
    check(!shapes[1].has("Width") && shapes[0].number("Width") == .1*3);
    check(dimensions[0].target("Attachment1") == pads[0] && dimensions[0].integer("Anchor1") == 2);
    check(dimensions[0].target("Attachment2") == shapes[0].child("Points_New").children("pt")[1]);
    check(dimensions[1].target("Attachment1") == pads[1].child("PadTerminal").child("ShapePoints").children("pt")[1]);
    check(dimensions[1].target("Attachment2") == p.child("Holes").child("Hole"));
    check(std::holds_alternative<UnresolvedReference>(dimensions[2].get("Attachment1")) && dimensions[2].target("AttachmentContainer1") == shapes[0]
        && std::holds_alternative<UnresolvedReference>(dimensions[2].get("Attachment2")));
    rejects<ReferenceError>([&] { (void)dimensions[2].target("Attachment1"); });
    check(p.target("Category")->text("Name") == u"New category" && p.target("Category")->integer("Index") == 0);
    check(p.child("Pattern_CategoryTypes").child("CategoryType").target("SubTypeDefinition")->text("Name") == u"New subtype");
    check(p.child("PossibleNames").child("PossibleName").text("Name") == u"Alternate" && p.text("RecoveryCode") == u"authored" && !p.boolean("RecoveryCode_Generator"));
    check(p.child("UserFields").child("UserField").integer("Type") == 1 && p.child("Suppliers").text("Currency") == u"EUR");
    const auto model = p.child("Model3D"); check(model.text("Model3DFile") == u"model.step" && model.text("Model3DFile_Variable").empty());
    check(model.child("Offset").number("X") == 3 && model.child("Offset").number("Y") == -6 && model.child("Offset").number("Z") == 9);
    check(model.child("Rotate").number("Y") == 20 && model.child("Zoom").number("X") == 2 && model.child("Zoom").number("Y") == 1);
    check(report.notices.size() >= 3);
    for (const auto& notice : report.notices) check(notice.operation == Operation::import_ && notice.file == "input" && notice.label == "control" && notice.severity != Severity::error);
    // Authored records and resolved links are editable immediately. Mutating a
    // pad changes its identity-based consumers without touching another pad.
    auto pad = pads[1]; pad.set("StringNumber", u"A2"); check(shapes[1].target("Pad")->text("StringNumber") == u"A2");
    pad.set("PadWidth_New", 4.); check(p.number("PadWidth") != 4. && pads[0].number("PadWidth_New") != 4.);
    document.validate();
    for (const auto unit : {LengthUnit::mm, LengthUnit::mil, LengthUnit::inch}) {
        pattern::XmlOutputContext output; output.units = unit;
        auto text = pattern::write_libxml(document, output);
        auto imported = pattern::read_libxml(text); imported.validate();
        const auto first = without_nonce(pattern::write_libxml(imported, output));
        for (int cycle = 0; cycle < 3; ++cycle) {
            auto next = pattern::read_libxml(text); text = pattern::write_libxml(next, output); check(without_nonce(text) == first);
        }
    }
    for (const auto version : {"", "4.3", "4.9.99", "5.2.0.1", "5.3.5", " 005.003.0005.0001 ", "5.3.999999999999999999999999999999"}) {
        auto text = source; replace(text, "Version=\"5.3.5.1\"", std::string("Version=\"")+version+"\"");
        auto incoming = pattern::read_libxml(text); check(footprint(incoming).text("Name") == u"Package");
    }
    check(pattern::xml_read_families().size() == 4);
    for (const auto version : {"4.0", "5.4.0.1", "6.0.0.0"}) {
        auto text = source; replace(text, "Version=\"5.3.5.1\"", std::string("Version=\"")+version+"\"");
        rejects<UnsupportedFileError>([&] { (void)pattern::read_libxml(text); });
    }
    for (const auto version : {"5..3", "5.3.", "5.3.-1", "5.3.1.1.1", "5.3.x"}) {
        auto text = source; replace(text, "Version=\"5.3.5.1\"", std::string("Version=\"")+version+"\"");
        rejects<std::invalid_argument>([&] { (void)pattern::read_libxml(text); });
    }
    // Strict failures must report once and never publish a partial document.
    for (const auto change : {std::pair{" Version=\"5.3.5.1\"", ""}, {"<DefPad Style=\"S\"/>", ""}, {"Id=\"42\"", "Id=\"0\""},
            {"Id=\"30\"", "Id=\"20\""}, {"Style=\"S\"", "Style=\"missing\""}, {"<Number>1</Number>", "<Unknown>x</Unknown>"},
            {"<Type>Text</Type>", "<Type>Text</Type><Type>Text</Type>"}, {"<Type>Text</Type>", "<Type>Line</Type>"},
            {"<Type>Text</Type>", "<Type Font=\"x\">Text</Type>"}, {"<Points><Item X=\"-1\"", "<Points><Item X=\"bad\""},
            {"<Groups>", "<Groups>bad"}, {"<TextLines>", "<TextLines><!--inside-->"}}) {
        auto text = source; replace(text, change.first, change.second); report.clear();
        rejects([&] { (void)pattern::read_libxml(text, context); });
        check(report.notices.back().rule == "import-failed" && report.notices.back().severity == Severity::error);
    }
    auto text = source; replace(text, " Var=\"\"", ""); auto path_default = pattern::read_libxml(text);
    check(footprint(path_default).child("Model3D").text("Model3DFile_Variable") == u"model.step");
    // An explicitly empty library is valid; missing and empty Version differ.
    auto empty = pattern::read_libxml(std::string_view{"<Library Type='DipTrace-PatternLibrary' Version=''/>"});
    check(empty.root().child("Library").child("Patterns").child_count() == 0);
}
}
int main() {
    try { verify(); verify_fiducial_diameter(); verify_unnamed_pad_shape_codes();
          verify_empty_terminal_spelling(); verify_arc_footprint_frame();
          std::cout << checks << " pattern XML input checks passed\n"; return 0; }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
