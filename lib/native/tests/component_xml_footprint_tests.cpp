#include "../src/component_input.hpp"
#include "../src/component_xml_resources.hpp"

#include <diptrace/component.hpp>
#include <diptrace/pattern.hpp>
#include <diptrace/xml.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <utility>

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
      <Library><PadStyles><PadStyle Name="P"><MainStack Shape="Ellipse" Width="0" Height="0"/></PadStyle></PadStyles>
        <Patterns><Pattern PatternStyle="empty"><DefPad Style="P"/></Pattern>
          <Pattern PatternStyle="retained"><DefPad Style="P"/>
          <Shapes><Shape Id="17"><Type>None</Type><Points><Item X="700" Y="800"/></Points></Shape></Shapes>
        </Pattern></Patterns>
      </Library>
      <Components>
        <Component><Part><Name>Empty style</Name><Pattern Style="empty"/></Part></Component>
        <Component><Part><Name>Authored connection</Name><Pattern Style="retained"/>
          <InternalConnections><IntCon X="17" Y="42"/></InternalConnections>
        </Part></Component>
        <Component><Part><Name>Inactive geometry only</Name><Pattern Style="retained"/></Part></Component>
      </Components>
    </Library>)";
    const auto document = component::read_elixml(input);
    const auto entries = document.root().child("Library").child("Components");
    require(!entries.child("Component").child_count("Pattern"), "an empty XML footprint resource has no model attachment");
    const auto connected = entries.child("Component", 1).child("Pattern");
    const auto inactive = connected.child("Shapes").child("Shape");
    require(inactive.integer("Type") == 0 && inactive.child("Points_New").child_count("pt") == 1,
        "inactive shape retains its stored vertex");
    require(entries.child("Component", 2).child("Pattern").child("Shapes").child_count("Shape") == 1,
        "an otherwise empty attachment retains populated inactive drawings");
    const auto pair = connected.child("InternalConnections").child("IntCon");
    require(pair.integer("UnresolvedX") == 17 && pair.integer("UnresolvedY") == 42,
        "positive unavailable keys retain the authored internal connection");
}

void multipart_entry_metadata() {
    auto document = component::new_library(u"Parts");
    const auto library = document.root().child("Library");
    auto entry = document.create(component::new_component(u"Device", u"U", u"First symbol"));
    library.child("Components").append("Component", entry);
    auto other = document.create(component::new_part(u"Second symbol"));
    other.set("Value", u"Secondary value");
    entry.child("Parts").append("Part", other);
    const auto folder = document.create({"LibrarySubfolder", {{"Name", u"Devices"}}, {}});
    library.child("Subfolders").append("Folder", folder);
    const auto logical = document.create({"CatalogCategory", {{"Name", u"Logic"}, {"Index", std::int64_t{3}}}, {}});
    library.child("Categories").append("Category", logical);
    entry.update({{"Manufacturer", u"Fixture Vendor"}, {"Datasheet", u"https://example.invalid/device"}});
    entry.set("Folder", folder);
    entry.set("Category", logical);

    const auto contains = [](std::string_view text, std::string_view field) {
        return text.find(field) != std::string_view::npos;
    };
    for (const auto version : component::xml_write_versions()) {
        const auto output = component::write_elixml(document, {std::string(version)});
        const auto first = output.find("<Part ");
        const auto first_end = output.find("</Part>", first);
        const auto second = output.find("<Part ", first_end);
        const auto second_end = output.find("</Part>", second);
        require(first != output.npos && second_end != output.npos, "saved both symbol parts");
        const auto primary = std::string_view(output).substr(first, first_end-first);
        const auto secondary = std::string_view(output).substr(second, second_end-second);
        require(contains(primary, "RefDes=\"U\"") && contains(primary, "<Name>Device</Name>")
                && contains(primary, "<Manufacturer>Fixture Vendor</Manufacturer>") && contains(primary, "<Datasheet>")
                && contains(primary, "<Category") && contains(primary, "SubFolderIndex=\"0\""),
            "entry metadata belongs to the primary part");
        require(!contains(secondary, "RefDes=") && !contains(secondary, "<Name>")
                && !contains(secondary, "<Manufacturer>") && !contains(secondary, "<Datasheet>")
                && !contains(secondary, "<Category"),
            "the secondary part carries no independent component metadata");
        const auto current = version == component::xml_write_versions().back();
        require(current ? !contains(secondary, "SubFolderIndex=") : contains(secondary, "SubFolderIndex=\"-1\""),
            "the receiver profile represents an unassigned secondary folder");
        const auto saved = component::read_elixml(output).root().child("Library").child("Components").child("Component");
        const auto saved_part = saved.child("Parts").child("Part", 1);
        const auto saved_category = saved.target("Category"), saved_folder = saved.target("Folder");
        require(saved.text("Name") == u"Device" && saved.text("RefDes") == u"U"
                && saved.text("Manufacturer") == u"Fixture Vendor" && saved.text("Datasheet") == u"https://example.invalid/device"
                && saved_category && saved_category->text("Name") == u"Logic" && saved_folder && saved_folder->text("Name") == u"Devices"
                && saved_part.text("PartName") == u"Second symbol" && saved_part.text("Value") == u"Secondary value",
            "ELIXML reconstructs shared ownership and independent symbol data");
    }
}

void write_library(const std::filesystem::path& fixtures) {
    const auto document = component::read_elixml(load(fixtures / "secondary_connections_input.elixml"));
    auto entry = document.root().child("Library").child("Components").child("Component");
    auto part = entry.child("Parts").child("Part");
    auto pin = part.child("Pins").child("Pin");
    entry.set("Name", u"Edited & saved");
    auto attached = entry.child("Pattern");
    attached.update({{"Pattern_Manufacturer", u"Fixture Vendor"},
        {"Datasheet", u"https://example.invalid/footprint"}});
    pin.set("Pad", UnresolvedReference{{{"Index", std::int64_t{1}}}});
    const auto original_font = pin.number("NameFontSize");
    const auto current = component::xml_write_versions().back();
    for (const auto profile : component::xml_write_versions()) {
        ConversionReport report;
        const auto output = component::write_elixml(document, {std::string(profile), LengthUnit::inch, {&report, {}, {}}});
        const auto vendor = output.find("<Manufacturer>Fixture Vendor</Manufacturer>");
        const auto datasheet = output.find("<Datasheet>https://example.invalid/footprint</Datasheet>");
        require(vendor < datasheet && datasheet != std::string::npos, "attached footprint metadata follows the library XML order");
        require((output.find("<Category Index=\"-1\"") == std::string::npos) == (profile == current),
            "older component XML explicitly marks an unclassified footprint");
        const auto reopened = component::read_elixml(output);
        const auto received = reopened.root().child("Library").child("Components").child("Component");
        const auto received_parts = received.child("Parts");
        const auto received_pin = received_parts.child("Part").child("Pins").child("Pin");
        const auto pattern = received.child("Pattern");
        require(pattern.text("Pattern_Manufacturer") == u"Fixture Vendor"
            && pattern.text("Datasheet") == u"https://example.invalid/footprint"
            && pattern.integer("Pattern_CategoryIndex") == -1, "footprint metadata and unclassified choice survive reopening");
        const auto physical = pattern.child("Pads");
        const auto connection = pattern.child("InternalConnections").child("IntCon");
        require(received.text("Name") == u"Edited & saved" && received_parts.child_count("Part") == 2,
            "edited multipart component writes through each ELIXML profile");
        if (profile == current)
            require(received_pin.integer("UnresolvedPadId") == 1 && reported(report, "unresolved-local-reference"),
                "current XML can keep an unavailable key by leaving a gap in its pad keys");
        else
            require(received_pin.integer("UnresolvedPadId") > static_cast<std::int64_t>(physical.child_count("Pad"))
                && reported(report, "unavailable-xml-pad-key"),
                "older XML keeps the unavailable key outside live pad positions");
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

void footprint_grouping(const std::filesystem::path& fixtures) {
    class Catalog : public xml::Events {
    public:
        std::vector<std::string> definitions;
        std::vector<std::string> attachments;
        void start(std::string_view tag, std::span<const xml::Attribute> attrs, xml::Position) override {
            if (tag != "Pattern") return;
            for (const auto& attribute : attrs) {
                if (attribute.name == "PatternStyle") definitions.emplace_back(attribute.value);
                else if (attribute.name == "Style") attachments.emplace_back(attribute.value);
            }
        }
        void end(std::string_view, xml::Position) override {}
        void text(std::string_view, xml::Position) override {}
    };

    const auto document = component::read_elixml(load(fixtures / "parameters_input.elixml"));
    auto entries = document.root().child("Library").child("Components");
    const auto first = entries.child("Component");
    (void)first.copy_to(entries, "Component");
    auto other = first.copy_to(entries, "Component");
    other.child("Pattern").set("Name", u"Alternate footprint");
    (void)first.copy_to(entries, "Component");
    auto unattached = entries.add("Component", component::new_component(u"Unattached"));
    (void)first.copy_to(entries, "Component");
    (void)other.copy_to(entries, "Component");
    for (const auto profile : component::xml_write_versions()) {
        const bool current = profile == component::xml_write_versions().back();
        const auto output = component::write_elixml(document, {std::string(profile)});
        Catalog catalog;
        xml::parse(output, catalog);
        const auto& keys = catalog.attachments;
        require(keys.size() == 6 && catalog.definitions.size() == (current ? 3 : 5)
            && keys[0] != keys[1] && keys[3] == keys[4]
            && (keys[1] == keys[3]) == current && (keys[2] == keys[5]) == current,
            "component XML groups consecutive or library-wide identical projections by receiving profile");
        for (std::size_t index = 0; index < catalog.definitions.size(); ++index)
            require(catalog.definitions[index] == "PatType" + std::to_string(index),
                "attached pattern keys follow their declaration order");
        const auto reopened = component::read_elixml(output);
        auto components = reopened.root().child("Library").child("Components");
        auto left = components.child("Component", 3);
        auto right = components.child("Component", 5);
        auto first_pad = left.child("Pattern").child("Pads").child("Pad");
        auto other_pad = right.child("Pattern").child("Pads").child("Pad");
        require(left.child("Parts").child("Part").child("Pins").child("Pin").target("Pad") == first_pad
            && right.child("Parts").child("Part").child("Pins").child("Pin").target("Pad") == other_pad,
            "each pin still refers to its own independently editable pad");
        first_pad.set("Name", u"Edited");
        require(other_pad.text("Name") != u"Edited", "a shared saved pattern opens as independently editable footprints");
    }

    unattached.move_to(entries, "Component", 0);
    const auto output = component::write_elixml(document);
    Catalog leading;
    xml::parse(output, leading);
    require(leading.definitions.size() == 2 && leading.attachments[0] == leading.attachments[1],
        "consecutive attached footprints can share when the first component is unattached");

    auto collision = entries.child("Component", 2);
    auto missing_pin = collision.child("Parts").child("Part").child("Pins").child("Pin");
    missing_pin.set("Pad", UnresolvedReference{{{"Index", std::int64_t{1}}}});
    auto retained = entries.child("Component", 5).child("Pattern");
    retained.set("VariableParameter1", true);
    ConversionReport report;
    const auto with_missing = component::write_elixml(document, {.diagnostics = {&report}});
    Catalog distinct;
    xml::parse(with_missing, distinct);
    require(distinct.definitions.size() == 3 && distinct.attachments[0] != distinct.attachments[1],
        "different pad key allocations keep otherwise identical footprints separate");
    const auto restored = component::read_elixml(with_missing).root().child("Library").child("Components");
    require(restored.child("Component", 2).child("Parts").child("Part").child("Pins").child("Pin").integer("UnresolvedPadId") == 1
        && restored.child("Component", 1).child("Parts").child("Part").child("Pins").child("Pin").target("Pad")
            == restored.child("Component", 1).child("Pattern").child("Pads").child("Pad"),
        "sharing preserves each owner's resolved and unavailable references");
    require(std::ranges::count_if(report.notices, [&](const auto& notice) {
            return notice.rule == "pattern-parameter-options" && notice.paths == std::vector{retained.path()};
        }) == 1 && !reported(report, "pattern-internal-connections"),
        "projecting a shared row retains owner diagnostics and does not report loss of component connections");
}

void distinct_terminal_widths() {
    auto document = component::new_library();
    auto entries = document.root().child("Library").child("Components");
    const auto add_component = [&](std::u16string name, double width) {
        auto entry = entries.add("Component", component::new_component(std::move(name)));
        auto footprint = entry.add("Pattern", component::new_pattern(u"Shared name"));
        auto pad = footprint.child("Pads").add("Pad", pattern::new_pad(u"1"));
        const RecordInit terminal{"PadTerminal", {{"Type", std::int64_t{2}}, {"X", 0.}, {"Y", .474},
            {"Angle", 0.}, {"ShapeWidth", width}, {"ShapeHeight", 2.514}, {"ShapeCorner", 0.}}, {}};
        (void)footprint.add("PadTerminal", terminal);
        (void)pad.add("PadTerminal", terminal);
        return entry;
    };
    auto narrower = add_component(u"Narrower", .759);
    auto wider = add_component(u"Wider", .762);
    const auto verify = [&] {
        for (const auto profile : component::xml_write_versions()) {
            const auto saved = component::write_elixml(document, {std::string(profile), LengthUnit::inch});
            const auto reopened = component::read_elixml(saved);
            const auto components = reopened.root().child("Library").child("Components").children("Component");
            require(components.size() == 2, "both components reopen");
            for (const auto& entry : components) {
                const auto expected = entry.text("Name") == u"Narrower" ? .759 : .762;
                const auto footprint = entry.child("Pattern");
                const auto pad = footprint.child("Pads").child("Pad");
                require(std::abs(footprint.child("PadTerminal").number("ShapeWidth") - expected) < 1e-12
                    && std::abs(pad.child("PadTerminal").number("ShapeWidth") - expected) < 1e-12,
                    "component XML keeps distinct nearby footprint and pad terminal widths");
            }
        }
    };
    verify();
    wider.move_to(entries, "Component", 0);
    require(entries.child("Component") == wider && entries.child("Component", 1) == narrower,
        "component order was reversed");
    verify();
}
}

int main(int argc, char** argv) {
    try {
        require(argc == 2, "expected the portable component fixture directory");
        shared_footprint(argv[1]);
        inherited_header();
        complete_library(argv[1]);
        absent_attachment();
        multipart_entry_metadata();
        write_library(argv[1]);
        footprint_grouping(argv[1]);
        distinct_terminal_widths();
        std::cout << "Component XML footprint resource and ownership checks passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
