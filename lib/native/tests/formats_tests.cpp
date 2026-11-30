#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/library_output.hpp>
#include <diptrace/io.hpp>
#include <diptrace/unicode.hpp>

#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>

namespace {
using namespace diptrace;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void binary() {
    struct Case { Family family; Format format; int version; std::string_view prefix; };
    const std::array cases{
        Case{Family::schematic, Format::dch, 52, "\x07" "DTSCHEM" "\x0f\x42\x74"},
        Case{Family::pcb, Format::dip, 62, "\x07" "DTBOARD" "\x0f\x42\x7e"},
        Case{Family::component, Format::eli, 33, "\x06" "DTELIB" "\x0f\x42\x61"},
        Case{Family::pattern, Format::lib, 26, "\x06" "DTCLIB" "\x0f\x42\x5a"}
    };
    for (const auto& item : cases) {
        const auto identity = identify(item.prefix);
        require(identity.family == item.family && identity.format == item.format && identity.version
            && std::get<int>(*identity.version) == item.version, "identify recognizes a binary version from content");
        wire::Writer output;
        detail::write_binary_header(output, item.format, item.version);
        const std::string_view encoded(reinterpret_cast<const char*>(output.data().data()), output.data().size());
        require(encoded == item.prefix, "binary writer uses the observable envelope");
        require(detail::require_binary_header(output.data(), item.format).body_offset == item.prefix.size(),
            "body starts after the known signature and revision");
    }
    const auto old = identify("\x0a" "DTBOARD2.2");
    require(old.family == Family::pcb && old.format == Format::dip && old.version && std::get<int>(*old.version) == 31,
        "the older PCB signature declares its own revision");
    const auto obsolete = identify("\x0b" "DTSCHEM2.21");
    require(obsolete.family == Family::schematic && obsolete.version && std::get<int>(*obsolete.version) == 28,
        "identification can recognize an unsupported schematic revision");
    const auto truncated = identify("\x06" "DTELIB");
    require(truncated.family == Family::component && truncated.format == Format::eli && !truncated.version,
        "an incomplete revision does not erase a recognized family");
}

void ascii() {
    const auto schematic = identify("\xef\xbb\xbf \n(Source \"DipTrace-Schematic\" 46)\n(incomplete");
    require(schematic.family == Family::schematic && schematic.format == Format::asc && schematic.version
        && std::get<int>(*schematic.version) == 46, "ASC inspection ends after the Source record");
    const auto board = identify("(Wrapper (Source \"DipTrace-Schematic\" 46)) (Source \"DipTrace-PCBN\" 53)");
    require(board.family == Family::pcb && board.format == Format::asc && board.version
        && std::get<int>(*board.version) == 53, "nested text does not determine document identity");
    require(identify("(Source \"DipTrace-ComLibrary\" 24)").family == Family::pattern
        && identify("(Source \"DipTrace-ElementLibrary\" 31)").family == Family::component, "library ASC envelopes are distinct");
    const auto later = identify("(Source \"Future-Format\" \"Next\")");
    require(!later.family && later.format == Format::asc && later.version && std::get<std::string>(*later.version) == "Next",
        "unknown Source types retain their declared format and version");
    require(!identify("(Source \"DipTrace-PCBN\" 53").family, "an unclosed Source has no complete identity");
}

void xml_identification() {
    const auto schematic = identify(R"(<?xml version="1.0"?><Source Type="DipTrace-Schematic" Version="5.3.5.1"><unclosed)");
    require(schematic.family == Family::schematic && schematic.format == Format::dchxml && schematic.version
        && std::get<std::string>(*schematic.version) == "5.3.5.1", "XML identification uses the root declaration");
    const auto pattern = identify(R"(<!--prelude--><Library Type="DipTrace-PatternLibrary" Version="4.3"/>)");
    require(pattern.family == Family::pattern && pattern.format == Format::libxml, "XML comments can precede the root");
    require(identify(R"(<Source Type="DipTrace-PCB"/>)").format == Format::dipxml
        && identify(R"(<Library Type="DipTrace-ComponentLibrary"/>)").format == Format::elixml,
        "PCB and component XML roots have independent signatures");
    require(!identify(R"(<Library Type="DipTrace-PCB"/>)").format, "an XML Type belongs to its own root kind");
    const std::u16string_view wide = u"<Library Type=\"DipTrace-ComponentLibrary\" Version=\"4.9\"/>";
    std::vector<std::uint8_t> utf16{0xff, 0xfe};
    for (const auto unit : wide) {
        utf16.push_back(static_cast<std::uint8_t>(unit));
        utf16.push_back(static_cast<std::uint8_t>(unit >> 8));
    }
    const auto component = identify(utf16);
    require(component.format == Format::elixml && component.version && std::get<std::string>(*component.version) == "4.9",
        "XML inspection honors the UTF-16 byte order mark");
    require(!identify("no signature").family, "unknown content has no assumed family");
}

void conversion(const Document& original, Family family, std::array<Format, 3> formats) {
    for (const auto format : formats) {
        const auto encoded = write(original, format);
        const auto signature = identify(encoded);
        const auto& capabilities = format_capabilities(format, family);
        require(signature.family == family && signature.format == format && signature.version
            && capabilities.supports_read(*signature.version), "output declares a supported file identity");
        const auto versions = capabilities.output_versions_for(*signature.version);
        require(std::ranges::find(versions, capabilities.default_write_version) != versions.end(),
            "the writer's default can be recovered from its declaration");
        const auto reopened = read(encoded);
        require(reopened.schema() == original.schema() && document_family(reopened) == family,
            "all three formats read into the same native schema for their family");
        reopened.validate();
    }
}

void byte_conversion() {
    const auto drawing = schematic::new_schematic();
    const auto board = read(R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board/></Source>)xml");
    auto components = component::new_library(u"Logic");
    (void)components.root().child("Library").child("Components").add("Component", component::new_component(u"Gate", u"U"));
    auto patterns = pattern::new_library(u"Caf\u00e9 \u0416");
    (void)patterns.root().child("Library").child("Patterns").add("Pattern", pattern::new_pattern(u"Test footprint"));
    conversion(drawing, Family::schematic, {Format::dch, Format::asc, Format::dchxml});
    conversion(board, Family::pcb, {Format::dip, Format::asc, Format::dipxml});
    conversion(components, Family::component, {Format::eli, Format::asc, Format::elixml});
    conversion(patterns, Family::pattern, {Format::lib, Format::asc, Format::libxml});

    const auto check_binary_stream = [](const Document& document, Format format, int version) {
        const auto expected = write(document, format, {.version = version});
        std::ostringstream stream;
        write_to(stream, document, format, {.version = version});
        require(stream.str() == std::string_view(reinterpret_cast<const char*>(expected.data()), expected.size()),
            "the common stream and byte API emit the same encoded binary output");
    };
    check_binary_stream(drawing, Format::dch, schematic::dch_default_write_version());
    check_binary_stream(board, Format::dip, pcb::dip_default_write_version());
    check_binary_stream(components, Format::eli, 31);
    check_binary_stream(patterns, Format::lib, 24);

    const auto check_xml_stream = [](const Document& document, Format format, FormatVersion version, std::string_view expected) {
        std::ostringstream stream;
        write_to(stream, document, format, {.version = version});
        require(stream.str() == expected, "the common stream emits the same XML as the family byte writer");
    };
    check_xml_stream(drawing, Format::dchxml, 46, schematic::write_dchxml(drawing, {.version = 46}));
    check_xml_stream(board, Format::dipxml, 54, pcb::write_dipxml(board, {.version = 54}));
    const std::string legacy_xml = "4.3.0.5";
    check_xml_stream(components, Format::elixml, legacy_xml, component::write_elixml(components, {.version = legacy_xml}));
    check_xml_stream(patterns, Format::libxml, legacy_xml, pattern::write_libxml(patterns, {.version = legacy_xml}));

    const auto unicode = write(patterns, Format::asc, {.options = pattern::AscOutputContext{.encoding = asc::Encoding::unicode}});
    require(unicode.size() > 3 && unicode[0] == 0xef && unicode[1] == 0xbb && unicode[2] == 0xbf
        && read(unicode).root().child("Library").text("Name") == u"Caf\u00e9 \u0416"
        && read(std::span(unicode).subspan(3), {.asc_encoding = asc::Encoding::unicode}).root().child("Library").text("Name")
            == u"Caf\u00e9 \u0416", "ASC byte I/O supports legacy text and explicitly selected Unicode");
    const auto latin = write(patterns, Format::asc);
    require(std::ranges::find(latin, 0xe9) != latin.end() &&
        read(latin).root().child("Library").text("Name").starts_with(u"Caf\u00e9 "),
        "the ordinary ASC byte encoding is Windows-1252");
}

void pcb_projection_options() {
    const auto board = read(R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board/></Source>)xml");
    board.root().child("Board").set("ProjectDir", u"Authored");
    pcb::AscOutputContext asc_options;
    asc_options.units = LengthUnit::mil;
    asc_options.project_dir = u"Receiving";
    pcb::XmlOutputContext xml_options;
    xml_options.units = LengthUnit::mil;
    xml_options.project_dir = u"Receiving";
    const auto asc = read(write(board, Format::asc, {.options = asc_options}));
    const auto xml = read(write(board, Format::dipxml, {.options = xml_options}));
    for (const auto* received : {&asc, &xml}) {
        require(received->root().text("Units") == u"mil"
                && received->root().child("Board").text("ProjectDir") == u"Receiving",
            "PCB text formats apply their export context on reopen");
    }
    require(board.root().text("Units") == u"mm" && board.root().child("Board").text("ProjectDir") == u"Authored",
        "PCB text output options do not change the current document");
}

void file_conversion() {
    struct Fixture {
        std::filesystem::path path{u"formats_file_conversion_\u00e9.fixture"};
        ~Fixture() { std::error_code ignored; std::filesystem::remove(path, ignored); }
    } fixture;
    const auto save = [&](std::span<const std::uint8_t> bytes, std::string_view prefix = {}) {
        std::ofstream output(fixture.path, std::ios::binary | std::ios::trunc);
        output.write(prefix.data(), static_cast<std::streamsize>(prefix.size()));
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        output.close();
        require(bool(output), "write a native file input fixture");
    };
    const auto patterns = pattern::new_library(u"Caf\u00e9 \u0416");
    const auto unicode = write(patterns, Format::asc, {.options = pattern::AscOutputContext{.encoding = asc::Encoding::unicode}});
    // The encoded whitespace places the Source declaration beyond the probe.
    std::string prefix = "\xef\xbb\xbf";
    for (int i = 0; i < 300; ++i) prefix += "\xe2\x80\x83";
    save(std::span(unicode).subspan(3), prefix);
    FileIdentity actual;
    const auto streamed = read_file(fixture.path, {}, &actual);
    const auto expected = identify(unicode);
    require(actual.family == expected.family && actual.format == expected.format && actual.version == expected.version,
        "file detection uses a Source beyond the initial probe");
    require(streamed.root().child("Library").text("Name") == u"Caf\u00e9 \u0416", "paged file input decodes Unicode");

    ConversionReport report;
    try {
        (void)read_file(fixture.path, {.family = Family::pcb, .diagnostics = {&report, {}, "fixture"}});
        throw std::runtime_error("contradictory input family did not fail");
    } catch (const UnsupportedFileError& error) {
        require(error.reason == "family" && report.notices.size() == 1 && report.notices.front().format == "asc"
            && report.notices.front().file && report.notices.front().label == "fixture", "file errors retain source diagnostics");
    }

    for (const auto format : {Format::lib, Format::libxml}) {
        const auto encoded = write(patterns, format);
        save(encoded);
        require(document_family(read_file(fixture.path, {}, &actual)) == Family::pattern && actual.format == format,
            "binary and XML file input retain native content detection");
    }

    const auto xml = write(patterns, Format::libxml);
    const std::string_view xml_text(reinterpret_cast<const char*>(xml.data()), xml.size());
    std::u16string far_root = u"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n";
    far_root.append(70'000, u' ');
    far_root += unicode::from_utf8(xml_text.substr(xml_text.find('\n') + 1));
    std::vector<std::uint8_t> wide_xml{0xff, 0xfe};
    for (const auto unit : far_root) {
        wide_xml.push_back(static_cast<std::uint8_t>(unit));
        wide_xml.push_back(static_cast<std::uint8_t>(unit >> 8));
    }
    save(wide_xml);
    require(read_file(fixture.path, {}, &actual).root().child("Library").text("Name") == u"Caf\u00e9 \u0416"
        && actual.format == Format::libxml && actual.family == Family::pattern,
        "the XML file stream honors UTF-16 and a root beyond the initial probe");

    const auto bytes = [&] {
        std::ifstream input(fixture.path, std::ios::binary);
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    };
    write_file(fixture.path, patterns, Format::asc, {.asc_encoding = asc::Encoding::unicode});
    require(bytes() == unicode && read_file(fixture.path).root().child("Library").text("Name") == u"Caf\u00e9 \u0416",
        "file saves replace the previous output with the selected ASC encoding");
    report.clear();
    try {
        write_file(fixture.path, patterns, Format::asc, {.version = 999, .diagnostics = {&report, {}, "save"}});
        throw std::runtime_error("unsupported save version did not fail");
    } catch (const UnsupportedFileError&) {
        require(bytes() == unicode && report.notices.size() == 1 && report.notices.front().file
            && report.notices.front().label == "save", "a failed save keeps the old destination and reports its identity");
    }

    const auto bad_xml = pattern::new_library(std::u16string(200'000, u'x'));
    (void)bad_xml.root().child("Library").child("Patterns").add("Pattern", pattern::new_pattern(u"Invalid\v"));
    report.clear();
    try {
        write_file(fixture.path, bad_xml, Format::libxml, {.diagnostics = {&report, {}, "save"}});
        throw std::runtime_error("an invalid XML control character did not fail");
    } catch (const std::invalid_argument&) {
        require(bytes() == unicode && report.notices.size() == 1 && report.notices.front().format == "libxml"
            && report.notices.front().file && report.notices.front().label == "save",
            "a late failure after XML streaming leaves the previous file intact");
    }

    const auto bad_binary = pattern::new_library(std::u16string(40'000, u'x'));
    (void)bad_binary.root().child("Library").child("Patterns").add("Pattern", pattern::new_pattern(std::u16string(65'536, u'y')));
    std::ostringstream partial;
    try {
        write_to(partial, bad_binary, Format::lib);
        throw std::runtime_error("binary output accepted an oversized UTF-16 field");
    } catch (const std::invalid_argument&) {
        require(!partial.str().empty(), "a late binary error follows at least one written chunk");
    }
    report.clear();
    try {
        write_file(fixture.path, bad_binary, Format::lib, {.diagnostics = {&report, {}, "save"}});
        throw std::runtime_error("binary file output accepted an oversized UTF-16 field");
    } catch (const std::invalid_argument&) {
        require(bytes() == unicode && report.notices.size() == 1 && report.notices.front().format == "lib"
            && report.notices.front().file && report.notices.front().label == "save",
            "a late failure after binary streaming leaves the previous file intact");
    }

    const auto missing = std::filesystem::path(u"missing_parent_\u00e9/fixture.dch");
    for (const bool writing : {false, true}) {
        report.clear();
        try {
            if (writing) write_file(missing, patterns, Format::asc, {.diagnostics = {&report}});
            else (void)read_file(missing, {.diagnostics = {&report}});
            throw std::runtime_error("a missing parent did not produce a filesystem exception");
        } catch (const std::filesystem::filesystem_error& error) {
            require(error.path1() == missing && error.code() == std::errc::no_such_file_or_directory
                && report.notices.size() == 1 && report.notices.front().rule == (writing ? "export-failed" : "import-failed"),
                "a file I/O failure reports the requested path and action");
        }
    }
}

void conversion_errors() {
    const auto design = schematic::new_schematic();
    ConversionReport report, adapter_report;
    const auto encoded = write(design, Format::dch, {.version = 91, .diagnostics = {&report, {}, "frame"},
        .options = schematic::DchOutputContext{.version = 46, .diagnostics = {&adapter_report, "drawing.dch"}},
        .allow_earlier_version = true});
    require(identify(encoded).version == FormatVersion{schematic::dch_write_versions().back()}
        && std::ranges::any_of(report.notices, [](const auto& note) {
            return note.rule == "output-version-fallback" && note.severity == Severity::warning
                && note.file == "drawing.dch" && note.label == "frame";
        }) && adapter_report.notices.empty(), "common options override matching adapter options for one call");

    report.clear();
    try {
        (void)write(design, Format::dch, {.version = 91, .diagnostics = {&report}});
        throw std::runtime_error("unsupported write version did not fail");
    } catch (const UnsupportedFileError& error) {
        require(error.family == "schematic" && error.format == "dch" && error.version == FormatVersion{91}
            && error.reason == "version" && report.notices.size() == 1, "the selected output version errors by default");
    }

    report.clear();
    try {
        (void)read(encoded, {.family = Family::pcb, .diagnostics = {&report}});
        throw std::runtime_error("contradictory input family did not fail");
    } catch (const UnsupportedFileError& error) {
        require(error.family == "schematic" && error.format == "dch" && error.reason == "family"
            && report.notices.size() == 1 && report.notices.front().operation == Operation::import_,
            "an input override cannot reinterpret another family");
    }
    try {
        (void)format_capabilities(Format::asc);
        throw std::runtime_error("family-free ASC capability did not fail");
    } catch (const UnsupportedFileError& error) {
        require(error.format == "asc" && error.reason == "family", "ASC capability selection requires a family");
    }
    report.clear();
    try {
        (void)read("(Source \"DipTrace-PCBN\" 53)", {.diagnostics = {&report}});
        throw std::runtime_error("truncated input body did not fail");
    } catch (const asc::Error&) {
        require(report.notices.size() == 1 && report.notices.front().format == "asc",
            "adapter failures appear only once in the common report");
    }
    require(format_capabilities(Format::dchxml).output_versions_for(std::string("4.9.5.0")).size() > 1
        && !format_capabilities(Format::dipxml).supports_read(std::string("5.3.invalid")),
        "XML declaration lookups preserve ambiguity and validate application versions");
}

void diagnostic_order() {
    const auto document = pattern::new_library(u"Parts");
    const auto root = document.root();
    const auto library = root.child("Library");
    ConversionReport report;
    const Diagnostics diagnostics{&report, {}, "conversion"};
    {
        const detail::ExportNotices earlier(diagnostics, "libxml");
        earlier.add("imported-label", "Earlier", library, "");
    }
    const detail::ExportNotices current(diagnostics, "libxml");
    current.add("imported-label", "Current", library, "");
    {
        const detail::ExportNotices sibling(diagnostics, "libxml");
        sibling.add("projected-metadata", "Sibling", root, "");
    }
    current.add("projected-metadata", "Duplicate", root, "");
    current.add("imported-label", "Other record", root, "");
    current.add("imported-label", "Duplicate", library, "", Severity::info);
    require(report.notices.size() == 4 && report.notices[0].message == "Earlier"
        && report.notices[1].message == "Current" && report.notices[2].message == "Sibling"
        && report.notices[3].message == "Other record",
        "conversion notices deduplicate the active range and retain append order across exporters");
}
}

int main() {
    try {
        binary();
        ascii();
        xml_identification();
        byte_conversion();
        pcb_projection_options();
        file_conversion();
        conversion_errors();
        diagnostic_order();
        std::cout << "DipTrace file identification and common conversion checks passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
