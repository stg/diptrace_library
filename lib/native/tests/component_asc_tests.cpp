#include <diptrace/asc.hpp>
#include <diptrace/component.hpp>
#include <diptrace/wire.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

namespace {
using namespace diptrace;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

std::vector<std::uint8_t> load_bytes(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    require(static_cast<bool>(stream), "could not open component fixture");
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

Document load(const std::filesystem::path& path) {
    return component::read_asc(wire::decode_windows_1252(load_bytes(path)));
}

Record first_component(const Document& document) {
    return document.root().child("Library").child("Components").child("Component");
}

void multipart(const std::filesystem::path& fixtures) {
    for (const auto version : {31, 32, 33}) {
        const auto document = load(fixtures / ("multipart_" + std::to_string(version) + ".asc"));
        const auto entry = first_component(document);
        const auto parts = entry.child("Parts");
        const auto first = parts.child("Part"), second = parts.child("Part", 1);
        require(entry.text("Name") == u"Example component" && parts.child_count("Part") == 2, "multipart component");
        require(first.text("Value") == u"First value" && second.text("Value") == u"Second value", "per-part values");
        require(second.child("ModelBody").child("Line").text("Text") == u"Detail B", "model body line");
        const auto pads = entry.child("Pattern").child("Pads");
        require(pads.child_count("Pad") == 2, "physical boundary slots are inactive");
        require(first.child("Pins").child("Pin").target("Pad") == pads.child("Pad"), "bind primary pin to pad");
        require(second.child("Pins").child("Pin", 1).target("Pad") == pads.child("Pad", 1), "bind secondary pin to shared pad");
        const auto category = entry.target("Category");
        require(category && category->text("Name") == u"First category", "primary catalogue selection");
    }
}

void selections(const std::filesystem::path& fixtures) {
    const auto connections = load(fixtures / "connections.asc");
    const auto footprint = first_component(connections).child("Pattern");
    const auto pair = footprint.child("InternalConnections").child("IntCon");
    const auto pads = footprint.child("Pads");
    require(pair.target("Pad1") == pads.child("Pad") && pair.target("Pad2") == pads.child("Pad", 1), "internal pad connection");
    for (const auto name : {"text_31.asc", "text_33.asc"}) {
        auto document = load(fixtures / name);
        const auto entry = first_component(document);
        auto note = entry.child("UserFields").child("UserField");
        const auto second = entry.child("Parts").child("Part", 1);
        const auto shape = second.child("Shapes").child("Shape", 7);
        require(shape.target("UserField") == note && note.text("Value") == u"First note", "shared user-field selection");
        note.set("Value", u"Edited note");
        const auto saved = first_component(component::read_eli(component::write_eli(document)));
        require(saved.child("UserFields").child("UserField").text("Value") == u"Edited note", "ASC edits can be saved as ELI");
    }
}

void rejected() {
    ConversionReport report;
    try {
        (void)component::read_asc(u"(Source \"DipTrace-ElementLibrary\" 900)", {{&report}});
        throw std::runtime_error("unsupported ASC revision was accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.reason == "version" && error.version == FormatVersion{900}, "component ASC revision diagnostic");
    }
    require(report.notices.size() == 1 && report.notices.front().operation == Operation::import_, "structured import notice");
    component::AscOutputContext context;
    context.target_application = "5.2.0.1";
    try {
        (void)component::write_asc(component::new_library(), context);
        throw std::runtime_error("unsupported component ASC application profile was accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.family == "component" && error.version == FormatVersion{std::string("5.2.0.1")},
            "component output keeps its own application support");
    }
}

void write_controls(const std::filesystem::path& fixtures) {
    auto document = load(fixtures / "text_33.asc");
    auto entry = first_component(document);
    auto pin = entry.child("Parts").child("Part").child("Pins").child("Pin");
    pin.update({{"NameFontSize", 3.25}, {"NameFontMono", true}});
    entry.set("Name", u"Edited part");
    for (const auto version : component::asc_application_versions()) {
        ConversionReport report;
        component::AscOutputContext context;
        context.target_application = std::string(version);
        context.diagnostics.report = &report;
        const auto text = component::write_asc(document, context);
        const auto reopened = component::read_asc(text);
        const auto restored = first_component(reopened);
        const auto main = restored.child("Parts").child("Part");
        const auto restored_pin = main.child("Pins").child("Pin");
        const auto pads = restored.child("Pattern").child("Pads");
        require(restored.text("Name") == u"Edited part" && restored_pin.target("Pad") == pads.child("Pad"), "ASC write retains edits and pin association");
        require(restored_pin.number("NameFontSize") == (version == "5.3.5.1" ? 3.25 : 3.), "ASC receiving profile font size");
        require(!restored_pin.boolean("NameFontMono") && pin.boolean("NameFontMono"), "ASC conversion remains detached");
        const auto warned = [&](std::string_view rule) {
            return std::any_of(report.notices.begin(), report.notices.end(), [&](const auto& item) {
                return item.rule == rule && item.operation == Operation::export_ && item.severity == Severity::warning;
            });
        };
        require(warned("monospaced-font") && warned("fractional-font-size") == (version != "5.3.5.1"),
            "ASC profile diagnostics describe the font projection");
        require(main.child("Shapes").child("Shape", 7).target("UserField") == restored.child("UserFields").child("UserField"),
            "ASC output preserves an authored text selection");
        require(component::write_asc(reopened, context) == text, "ASC output stable across reopen");
    }
}

void write_attachment(const std::filesystem::path& fixtures) {
    auto document = load(fixtures / "connections.asc");
    auto pads = first_component(document).child("Pattern").child("Pads");
    pads.child("Pad", 1).move_to(pads, "Pad", 0);
    const auto reopened = component::read_asc(component::write_asc(document));
    const auto footprint = first_component(reopened).child("Pattern");
    const auto restored = footprint.child("Pads");
    const auto pair = footprint.child("InternalConnections").child("IntCon");
    require(pair.target("Pad1") == restored.child("Pad", 1) && pair.target("Pad2") == restored.child("Pad"),
        "ASC output uses current pad ordinals for internal connections");

    auto unplaced = component::new_library();
    auto collection = unplaced.root().child("Library").child("Components");
    collection.append("Component", unplaced.create(component::new_component(u"No footprint")));
    const auto restored_unplaced = component::read_asc(component::write_asc(unplaced));
    require(first_component(restored_unplaced).child_count("Pattern") == 0, "generated footprint borders do not create an attachment");
}

void save_vector_text_from_binary(const std::filesystem::path& fixtures) {
    const auto document = component::read_eli(load_bytes(fixtures / "text_33.eli"));
    const auto drawing = first_component(document).child("Pattern").child("Shapes").child("Shape");
    require(drawing.boolean("FontMono"), "binary fixture uses monospaced vector text");
    const auto first = component::write_asc(document);
    const auto reopened = component::read_asc(first);
    const auto restored = first_component(reopened).child("Pattern").child("Shapes").child("Shape");
    require(!restored.boolean("FontMono") && drawing.boolean("FontMono"), "ASC projects the destination font selection");
    require(component::write_asc(reopened) == first, "first write calculates the receiving text box");
}
} // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "expected standalone component fixture directory");
        multipart(argv[1]);
        selections(argv[1]);
        write_controls(argv[1]);
        write_attachment(argv[1]);
        save_vector_text_from_binary(argv[1]);
        rejected();
        std::cout << "Component ASC read, edit and write checks passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
