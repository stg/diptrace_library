#include <diptrace/component.hpp>
#include <diptrace/wire.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

namespace {
using namespace diptrace;

void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

std::vector<std::uint8_t> load(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    require(static_cast<bool>(input), "could not open ELI fixture");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

Record first_component(const Document& document) {
    return document.root().child("Library").child("Components").child("Component");
}

void multipart(const std::filesystem::path& fixtures) {
    for (const auto version : {31, 32, 33}) {
        const auto bytes = load(fixtures / ("multipart_" + std::to_string(version) + ".eli"));
        auto document = component::read_eli(bytes);
        auto owner = first_component(document);
        auto parts = owner.child("Parts");
        require(owner.text("Name") == u"Example component" && parts.child_count("Part") == 2, "component metadata");
        auto first = parts.child("Part");
        auto second = parts.child("Part", 1);
        require(first.text("Value") == u"First value" && second.text("Value") == u"Second value", "independent part values");
        require(second.text("ModelString") == u"ExampleB" && second.text("Manufacturer") == u"Example maker", "shared and part-local metadata");
        require(owner.child_count("Pattern") == 1, "primary footprint ownership");
        require(owner.child("UserFields").child("UserField").text("Value") == u"First note", "primary user fields");
        second.set("Name", u"Renamed");
        require(first.text("Name") == u"Renamed" && owner.text("Name") == u"Renamed", "editing imported shared data");
        document.validate();
    }
}

void footprint_links(const std::filesystem::path& fixtures) {
    auto document = component::read_eli(load(fixtures / "parameters.eli"));
    auto owner = first_component(document);
    auto pads = owner.child("Pattern").child("Pads");
    auto pins = owner.child("Parts").child("Part").child("Pins");
    auto first_pad = pads.child("Pad"), second_pad = pads.child("Pad", 1);
    require(pins.child("Pin").target("Pad") == first_pad && pins.child("Pin", 1).target("Pad") == second_pad, "pin identities");
    require(pins.child("Pin").number("NameFontSize") == 3.25 && pins.child("Pin").boolean("NameFontMono"), "fractional monospaced pin size");
    require(owner.child("Pattern").child("Shapes").child("Shape").target("Pad") == second_pad, "drawing pad identity");
    second_pad.move_to(pads, "Pad", 0);
    require(pins.child("Pin").integer("Number") == 2 && pins.child("Pin", 1).integer("Number") == 1, "pin projections follow order");
    document.validate();

    for (const auto version : component::eli_write_versions()) {
        ConversionReport report;
        const component::EliOutputContext context{version, {&report, {}, {}}};
        const auto bytes = component::write_eli(document, context);
        const auto reopened = component::read_eli(bytes);
        const auto entry = first_component(reopened);
        const auto footprint = entry.child("Pattern");
        const auto restored_pads = footprint.child("Pads");
        const auto restored = entry.child("Parts").child("Part").child("Pins");
        require(restored.child("Pin").target("Pad") == restored_pads.child("Pad", 1)
            && restored.child("Pin", 1).target("Pad") == restored_pads.child("Pad"), "ELI projects edited pad order into pin links");
        require((footprint.child("Shapes").child("Shape").target("Pad") == restored_pads.child("Pad")) == (version >= 32),
            "drawing-to-pad output gate");
        require(restored.child("Pin").number("NameFontSize") == (version >= 33 ? 3.25 : 3.), "pin compatibility font size");
        require(restored.child("Pin").boolean("NameFontMono") == (version >= 33), "pin mono output gate");
        const auto reported = [&](std::string_view rule) {
            return std::any_of(report.notices.begin(), report.notices.end(),
                [&](const auto& notice) { return notice.rule == rule && notice.severity == Severity::warning; });
        };
        require(reported("drawing-pad-reference") == (version < 32), "drawing link downgrade notice");
        require(reported("fractional-font-size") == (version < 33) && reported("monospaced-font") == (version < 33),
            "font downgrade notices");
        require(pins.child("Pin").number("NameFontSize") == 3.25 && pins.child("Pin").boolean("NameFontMono")
            && owner.child("Pattern").child("Shapes").child("Shape").target("Pad") == second_pad, "export keeps the source editable facts");
    }
}

void save_multipart(const std::filesystem::path& fixtures) {
    auto document = component::read_eli(load(fixtures / "multipart_33.eli"));
    auto entry = first_component(document);
    auto second = entry.child("Parts").child("Part", 1);
    second.update({{"Name", u"Edited component"}, {"Value", u"Edited second value"}});
    const auto restored = first_component(component::read_eli(component::write_eli(document)));
    require(restored.text("Name") == u"Edited component", "shared metadata written after editing a part");
    require(restored.child("Parts").child("Part", 1).text("Value") == u"Edited second value", "edited local part value written");
    require(restored.child("UserFields").child("UserField").text("Value") == u"First note", "user fields written on primary part");
    require(restored.child("Pattern").text("Name") == entry.child("Pattern").text("Name"), "primary pattern survives save");
}

void malformed(const std::filesystem::path& fixtures) {
    auto bytes = load(fixtures / "multipart_31.eli");
    bytes.pop_back();
    ConversionReport report;
    try {
        (void)component::read_eli(bytes, {{&report, {}, {}}});
        throw std::runtime_error("truncated ELI was accepted");
    } catch (const wire::ReadError&) {}
    require(report.notices.back().severity == Severity::error && report.notices.back().operation == Operation::import_, "import diagnostic");

    wire::Writer header;
    constexpr std::uint8_t signature[]{6, 'D', 'T', 'E', 'L', 'I', 'B'};
    header.bytes(signature);
    header.integer(34);
    try {
        (void)component::read_eli(header.data());
        throw std::runtime_error("unsupported revision was accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.reason == "version" && error.version == FormatVersion{34}, "structured version error");
    }
    try {
        (void)component::write_eli(component::new_library(), {30, {&report, {}, {}}});
        throw std::runtime_error("unsupported ELI output revision was accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.family == "component" && error.format == "eli" && error.version == FormatVersion{30}, "structured output version error");
    }
    require(report.notices.back().severity == Severity::error && report.notices.back().operation == Operation::export_,
        "export diagnostic");
}

void supported_headers() {
    constexpr std::uint8_t signature[]{6, 'D', 'T', 'E', 'L', 'I', 'B'};
    constexpr std::uint8_t ansi_name[]{2, 'M', 0xe4};
    constexpr std::uint8_t no_hint[]{0};
    constexpr std::uint8_t identifier[4]{};
    for (auto version : component::eli_read_versions()) {
        wire::Writer file;
        file.bytes(signature);
        file.integer(version);
        if (version < 24) {
            file.bytes(ansi_name);
            file.bytes(no_hint);
        } else {
            file.text(u"M\u00e4");
            file.text(u"");
        }
        if (version >= 33) file.bytes(identifier);
        if (version >= 24) file.integer(0); // categories
        file.integer(0); // folders
        file.integer(0); // components
        const auto document = component::read_eli(file.data());
        require(document.root().child("Library").text("Name") == u"M\u00e4", "ANSI/Unicode header transition");
        require(document.root().child("Library").child("Components").child_count() == 0, "empty library");
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "expected portable ELI fixture directory");
        const std::filesystem::path fixtures = argv[1];
        multipart(fixtures);
        save_multipart(fixtures);
        footprint_links(fixtures);
        malformed(fixtures);
        supported_headers();
        std::cout << "Component ELI read, edit and write checks passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
