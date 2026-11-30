#include "../src/component_input.hpp"
#include "../src/component_xml_resources.hpp"

#include <diptrace/component.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

namespace {
using namespace diptrace;
using namespace diptrace::detail;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

bool reported(const ConversionReport& report, std::string_view rule) {
    return std::any_of(report.notices.begin(), report.notices.end(), [&](const auto& notice) { return notice.rule == rule; });
}

std::vector<std::uint8_t> load(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    require(static_cast<bool>(stream), "could not open component XML fixture");
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

void shared_footprint(const std::filesystem::path& fixtures) {
    const auto path = fixtures / "parameters_input.elixml";
    std::ifstream stream(path, std::ios::binary);
    stream.seekg(13);
    require(static_cast<bool>(stream), "could not open and seek the component XML fixture");
    const auto position = stream.tellg();
    LibraryImport build(component::schema(), component_import_prototype);
    const auto root = build.append("ComponentDocument");
    const auto library = build.append("ComponentLibrary", root, "Library", {{"Name", u""}, {"Hint", u""}});
    const auto list = build.append("LibraryComponents", library, "Components");
    std::array requests{
        ComponentXmlAttachment{build.append_tree(component::new_component(u"First"), list, "Component"),
            u"Physical0", {{1, std::nullopt}, {2, std::nullopt}}},
        ComponentXmlAttachment{build.append_tree(component::new_component(u"Second"), list, "Component"),
            u"Physical0", {{2, std::nullopt}, {99, std::nullopt}}}
    };
    const XmlSource source(stream, static_cast<std::size_t>(std::filesystem::file_size(path)));
    read_component_xml_attachments(source, build, {{}, {}, "5.3.5.1", LengthUnit::mm}, requests, {}, {});
    require(stream.tellg() == position, "embedded XML reads restore the input position");
    require(requests[0].pads.at(1) && requests[0].pads.at(2) && requests[1].pads.at(2) && !requests[1].pads.at(99),
        "public pad keys resolve within each attachment");

    for (const auto& request : requests) {
        const auto part = build.children(*build.child(request.owner, "Parts"), "Part").front();
        const auto pins = *build.child(part, "Pins");
        const auto pin = build.append("LibraryPin", pins, "Pin");
        build.resolve(pin, "Pad", *request.pads.at(2));
    }
    const auto document = build.finish();
    const auto entries = document.root().child("Library").child("Components");
    const auto first = entries.child("Component"), second = entries.child("Component", 1);
    const auto first_footprint = first.child("Pattern"), second_footprint = second.child("Pattern");
    require(first_footprint.text("Name") == u"Example package" && first_footprint != second_footprint,
        "a reused definition becomes independently editable");
    const auto first_pad = first_footprint.child("Pads").child("Pad", 1);
    auto second_pad = second_footprint.child("Pads").child("Pad", 1);
    const auto drawing = second_footprint.child("Shapes").child("Shape");
    const auto pin = second.child("Parts").child("Part").child("Pins").child("Pin");
    require(pin.target("Pad") == second_pad && drawing.target("Pad") == second_pad
        && drawing.number("FontSize") == 7.25 && drawing.boolean("FontMono"),
        "footprint drawing and symbol pin own the same physical identity");
    require(std::abs(second_pad.number("PadWidth_New") - LengthScale(LengthUnit::mm).to_shared(2.35)) < 1e-12,
        "resolved pad style supplies current physical geometry");
    second_pad.set("Name", u"Changed");
    require(first_pad.text("Name") != second_pad.text("Name"), "pad edits remain independent");
}

void inherited_header() {
    const std::string input = R"(<Library Type="DipTrace-ComponentLibrary" Units="inch">
      <Library>
        <Categories><Category Number="9"><Name>Physical label</Name>
          <Types><Type Number="4"><Name>Series</Name></Type></Types>
        </Category></Categories>
        <PadStyles><PadStyle Name="P"><MainStack Shape="Rectangle" Width="0.1" Height="0.2"/></PadStyle></PadStyles>
        <Patterns><Pattern><PatternStyle>named</PatternStyle><Name>Package</Name>
          <DefPad Style="P"/><Category Index="9"><CategoryTypes>
            <CategoryType><Type Index="4"/></CategoryType>
          </CategoryTypes></Category>
        </Pattern><Pattern PatternStyle="unused"><DefPad Style="P"/></Pattern></Patterns>
      </Library>
    </Library>)";
    const std::span bytes{reinterpret_cast<const std::uint8_t*>(input.data()), input.size()};
    LibraryImport build(component::schema(), component_import_prototype);
    const auto root = build.append("ComponentDocument");
    const auto library = build.append("ComponentLibrary", root, "Library", {{"Name", u""}, {"Hint", u""}});
    const auto entries = build.append("LibraryComponents", library, "Components");
    const auto owner = build.append_tree(component::new_component(), entries, "Component");
    std::array requests{ComponentXmlAttachment{owner, u"named", {}}};
    ConversionReport report;
    read_component_xml_attachments(bytes, build, {{}, {}, "4.3.0.5", LengthUnit::inch}, requests, {}, {&report, {}, {}});
    const auto pattern = build.finish().root().child("Library").child("Components").child("Component").child("Pattern");
    require(std::abs(pattern.number("PadWidth") - LengthScale(LengthUnit::inch).to_shared(.1)) < 1e-12,
        "embedded pad style uses inherited units");
    require(pattern.text("Pattern_CategoryName") == u"Physical label" && pattern.integer("Pattern_CategoryIndex") == 9,
        "physical catalogue labels resolve without linking to the logical catalogue");
    const auto kind = pattern.child("Pattern_CategoryTypes").child("CategoryType");
    require(kind.text("Type") == u"Series" && kind.integer("TypeIndex") == 4, "embedded classification uses the physical key");
    require(std::any_of(report.notices.begin(), report.notices.end(), [](const auto& notice) {
        return notice.rule == "unused-component-pattern" && notice.severity == Severity::info;
    }), "unused footprint is validated and reported");
}

void complete_library(const std::filesystem::path& fixtures) {
    const auto document = component::read_elixml(load(fixtures / "parameters_input.elixml"));
    const auto entry = document.root().child("Library").child("Components").child("Component");
    const auto part = entry.child("Parts").child("Part");
    const auto pin = part.child("Pins").child("Pin");
    const auto package = entry.child("Pattern");
    require(entry.text("Name") == u"Example component" && part.text("Value") == u"Control value", "primary symbol properties");
    require(pin.target("Pad") == package.child("Pads").child("Pad") && pin.number("NameFontSize") == 3.25
        && pin.boolean("NameFontMono"), "symbol pin identity and text settings");
    require(part.child("Shapes").child("Shape").number("PenWidth") == .75, "symbol stroke has physical units");
    const auto reopened = component::read_eli(component::write_eli(document));
    const auto written = reopened.root().child("Library").child("Components").child("Component");
    require(written.child("Parts").child("Part").child("Pins").child("Pin").target("Pad")
        == written.child("Pattern").child("Pads").child("Pad"), "ELIXML to ELI retains the linked pad");

    ConversionReport report;
    const auto multi = component::read_elixml(load(fixtures / "secondary_connections_input.elixml"), {{&report, {}, {}}});
    const auto multipart = multi.root().child("Library").child("Components").child("Component");
    const auto physical = multipart.child("Pattern");
    const auto pairs = physical.child("InternalConnections");
    require(multipart.child("Parts").child_count("Part") == 2 && pairs.child_count("IntCon") == 1,
        "primary part supplies the component's single footprint");
    require(pairs.child("IntCon").target("Pad2") == physical.child("Pads").child("Pad", 1)
        && reported(report, "secondary-internal-connections"), "primary connection binds to the physical pad");
    const auto unattached = component::read_elixml("<Library><Components><Component><Part><Name>Standalone</Name></Part></Component></Components></Library>");
    require(!unattached.root().child("Library").child("Components").child("Component").child_count("Pattern"), "an unattached symbol has no footprint");
    try {
        (void)component::read_elixml("<Library Version=\"5.2\"/>");
        throw std::runtime_error("unsupported component XML version was accepted");
    } catch (const UnsupportedFileError&) {}
}

void absent_attachment() {
    constexpr auto input = R"(<Library Type="DipTrace-ComponentLibrary" Version="5.3.5.1">
      <Library><PadStyles><PadStyle Name="P"><MainStack Shape="Rectangle" Width="1" Height="2"/></PadStyle></PadStyles>
        <Patterns><Pattern PatternStyle="empty"><DefPad Style="P"/>
          <Shapes><Shape Id="17"><Type>None</Type><Points><Item X="700" Y="800"/></Points></Shape></Shapes>
        </Pattern></Patterns>
      </Library>
      <Components>
        <Component><Part><Name>Empty style</Name><Pattern Style="empty"/></Part></Component>
        <Component><Part><Name>Authored connection</Name><Pattern Style="empty"/>
          <InternalConnections><IntCon X="17" Y="42"/></InternalConnections>
        </Part></Component>
      </Components>
    </Library>)";
    const auto document = component::read_elixml(input);
    const auto entries = document.root().child("Library").child("Components");
    require(!entries.child("Component").child_count("Pattern"), "an empty XML footprint resource has no model attachment");
    const auto connected = entries.child("Component", 1).child("Pattern");
    require(!connected.child("Shapes").child_count("Shape"), "inactive shape never becomes authored geometry");
    const auto pair = connected.child("InternalConnections").child("IntCon");
    require(pair.integer("UnresolvedX") == 17 && pair.integer("UnresolvedY") == 42,
        "positive unavailable keys retain the authored internal connection");
}

void write_library(const std::filesystem::path& fixtures) {
    const auto document = component::read_elixml(load(fixtures / "secondary_connections_input.elixml"));
    auto entry = document.root().child("Library").child("Components").child("Component");
    auto part = entry.child("Parts").child("Part");
    auto pin = part.child("Pins").child("Pin");
    entry.set("Name", u"Edited & saved");
    pin.set("Pad", UnresolvedReference{{{"Index", std::int64_t{1}}}});
    const auto original_font = pin.number("NameFontSize");
    const auto current = component::xml_write_versions().back();
    for (const auto profile : component::xml_write_versions()) {
        ConversionReport report;
        const auto output = component::write_elixml(document, {std::string(profile), LengthUnit::inch, {&report, {}, {}}});
        const auto reopened = component::read_elixml(output);
        const auto received = reopened.root().child("Library").child("Components").child("Component");
        const auto received_parts = received.child("Parts");
        const auto received_pin = received_parts.child("Part").child("Pins").child("Pin");
        const auto pattern = received.child("Pattern");
        const auto physical = pattern.child("Pads");
        const auto connection = pattern.child("InternalConnections").child("IntCon");
        require(received.text("Name") == u"Edited & saved" && received_parts.child_count("Part") == 2,
            "edited multipart component writes through each ELIXML profile");
        require(received_pin.integer("UnresolvedPadId") == 1 && reported(report, "unresolved-local-reference"),
            "generated pad keys avoid an unavailable symbol selection");
        require(connection.target("Pad1") == physical.child("Pad") && connection.target("Pad2") == physical.child("Pad", 1),
            "attached physical data and primary internal connections share the pad key allocation");
        require(received_pin.number("NameFontSize") == (profile == current ? original_font : std::round(original_font)),
            "the selected receiving profile controls fractional font output");
        require(pin.number("NameFontSize") == original_font && pin.integer("UnresolvedPadId") == 1,
            "writing projects from a const model");
    }
    try {
        (void)component::write_elixml(document, {std::string{"5.2.0.1"}});
        throw std::runtime_error("unsupported component XML output version was accepted");
    } catch (const UnsupportedFileError&) {}
}
}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "expected the portable component fixture directory");
        shared_footprint(argv[1]);
        inherited_header();
        complete_library(argv[1]);
        absent_attachment();
        write_library(argv[1]);
        std::cout << "Component XML footprint resource and ownership checks passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
