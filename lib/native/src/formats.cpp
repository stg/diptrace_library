#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/asc_header.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/detail/xml_source.hpp>
#include <diptrace/pattern.hpp>
#include <diptrace/unicode.hpp>
#include <diptrace/xml.hpp>

#include <algorithm>
#include <charconv>

namespace diptrace {
namespace {

#include "generated/component_revisions.inc"

struct FileFamily {
    Family family;
    Format binary, xml;
    std::string_view name, signature, asc_type, xml_root, xml_type;
};

constexpr FileFamily families[]{
    {Family::schematic, Format::dch, Format::dchxml, "schematic", "DTSCHEM",
        "DipTrace-Schematic", "Source", "DipTrace-Schematic"},
    {Family::pcb, Format::dip, Format::dipxml, "pcb", "DTBOARD",
        "DipTrace-PCBN", "Source", "DipTrace-PCB"},
    {Family::component, Format::eli, Format::elixml, "component", "DTELIB",
        "DipTrace-ElementLibrary", "Library", "DipTrace-ComponentLibrary"},
    {Family::pattern, Format::lib, Format::libxml, "pattern", "DTCLIB",
        "DipTrace-ComLibrary", "Library", "DipTrace-PatternLibrary"}
};
struct Legacy {
    std::string_view signature;
    Family family;
    Format format;
    int version;
};
constexpr Legacy historical[]{
    {"DTSCHEM2.2", Family::schematic, Format::dch, 27},
    {"DTSCHEM2.21", Family::schematic, Format::dch, 28},
    {"DTSCHEM2.22", Family::schematic, Format::dch, 29},
    {"DTBOARD2.2", Family::pcb, Format::dip, 31},
    {"DTBOARD2.21", Family::pcb, Format::dip, 32},
    {"DTBOARD2.22", Family::pcb, Format::dip, 33}
};

const FileFamily& binary_format(Format format) {
    for (const auto& row : families) if (row.binary == format) return row;
    throw std::invalid_argument("expected a binary DipTrace format");
}

std::span<const std::uint8_t> bytes(std::string_view text) {
    return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
}

bool space(unsigned char value) {
    return (value >= 9 && value <= 13) || (value >= 28 && value <= 32)
        || value == 0x85 || value == 0xa0;
}

FormatVersion ascii_version(std::string_view value) {
    if (!value.empty() && std::all_of(value.begin(), value.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        int number;
        const auto result = std::from_chars(value.data(), value.data() + value.size(), number);
        if (result.ec == std::errc{}) return number;
    }
    return std::string(value);
}

FileIdentity source_identity(std::string_view type, std::optional<std::string_view> version) {
    FileIdentity result;
    result.format = Format::asc;
    for (const auto& row : families) {
        if (type == row.asc_type) { result.family = row.family; break; }
    }
    if (version) result.version = ascii_version(*version);
    return result;
}

} // namespace

FileIdentity detail::xml_identity(XmlSource input) {
    struct RootFound {};
    class IdentifyRoot final : public xml::Events {
    public:
        FileIdentity found;
        void start(std::string_view name, std::span<const xml::Attribute> attrs, xml::Position) override {
            std::string_view type;
            for (const auto& attr : attrs) {
                if (attr.name == "Type") type = attr.value;
                if (attr.name == "Version") found.version = std::string(attr.value);
            }
            for (const auto& row : families) if (row.xml_root == name && row.xml_type == type) {
                found.family = row.family;
                found.format = row.xml;
                break;
            }
            throw RootFound{};
        }
        void end(std::string_view, xml::Position) override {}
        void text(std::string_view, xml::Position) override {}
    };
    IdentifyRoot root;
    try { input.parse(root); }
    catch (const RootFound&) {}
    catch (const xml::Error&) {}
    return std::move(root.found);
}

std::string_view family_name(Family family) {
    for (const auto& row : families) if (row.family == family) return row.name;
    throw std::invalid_argument("unknown document family");
}

std::string_view format_name(Format format) {
    switch (format) {
    case Format::dch: return "dch";
    case Format::dip: return "dip";
    case Format::eli: return "eli";
    case Format::lib: return "lib";
    case Format::asc: return "asc";
    case Format::dchxml: return "dchxml";
    case Format::dipxml: return "dipxml";
    case Format::elixml: return "elixml";
    case Format::libxml: return "libxml";
    }
    throw std::invalid_argument("unknown document format");
}

std::optional<Family> format_family(Format format) {
    for (const auto& row : families)
        if (row.binary == format || row.xml == format) return row.family;
    return std::nullopt;
}

FileIdentity identify(std::span<const std::uint8_t> input) {
    if (const auto header = detail::binary_header(input)) {
        const auto version = header->version ? std::optional<FormatVersion>{*header->version} : std::nullopt;
        return {header->family, header->format, version};
    }
    if (input.empty()) return {};
    auto text = std::string_view(reinterpret_cast<const char*>(input.data()), input.size());
    if (text.starts_with("\xff\xfe") || text.starts_with("\xfe\xff")) return detail::xml_identity(input);
    if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
    while (!text.empty() && space(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
    if (text.starts_with('<')) return detail::xml_identity(input);
    try { return detail::asc_identity(asc::Reader(input)); }
    catch (const asc::Error&) { return {}; }
}

FileIdentity identify(std::string_view input) { return identify(bytes(input)); }

namespace detail {

FileIdentity asc_identity(asc::Reader input) {
    while (input.next_kind() == asc::Kind::open) {
        if (input.begin() == u"Source") {
            const auto type_kind = input.next_kind();
            const auto type = type_kind == asc::Kind::text ? input.text()
                : type_kind == asc::Kind::atom ? input.literal() : std::u16string{};
            const auto revision_kind = input.next_kind();
            const auto revision = revision_kind == asc::Kind::text ? input.text()
                : revision_kind == asc::Kind::atom ? input.literal() : std::u16string{};
            const auto type_text = unicode::to_utf8(type);
            const auto version_text = unicode::to_utf8(revision);
            input.discard_record_body();
            const auto version = revision_kind == asc::Kind::text || revision_kind == asc::Kind::atom
                ? std::optional<std::string_view>{version_text} : std::nullopt;
            return source_identity(type_text, version);
        }
        input.discard_record_body();
    }
    return {};
}

std::optional<BinaryHeader> binary_header(std::span<const std::uint8_t> input) {
    if (input.empty() || input.size() <= input.front()) return {};
    const auto length = input.front();
    const auto offset = static_cast<std::size_t>(length) + 1;
    const auto signature = std::string_view(reinterpret_cast<const char*>(input.data() + 1), length);
    for (const auto& row : families) if (row.signature == signature) {
        std::optional<int> version;
        if (input.size() - offset >= 3) {
            auto header = wire::Reader(input.subspan(offset, 3));
            version = header.integer();
        }
        return BinaryHeader{row.family, row.binary, version, offset + 3};
    }
    for (const auto& row : historical) if (row.signature == signature)
        return BinaryHeader{row.family, row.format, row.version, offset};
    return {};
}

BinaryHeader require_binary_header(std::span<const std::uint8_t> input, Format expected) {
    const auto header = binary_header(input);
    if (!header || header->format != expected)
        throw UnsupportedFileError("not a " + std::string(format_name(expected)) + " stream",
            std::string(binary_format(expected).name), std::string(format_name(expected)));
    if (!header->version) throw wire::ReadError(header->body_offset - 3, "truncated binary version");
    return *header;
}

void write_binary_header(wire::Writer& writer, Format format, int version) {
    const auto signature = binary_format(format).signature;
    const auto length = static_cast<std::uint8_t>(signature.size());
    writer.bytes({&length, 1});
    writer.bytes(bytes(signature));
    writer.integer(version);
}

std::optional<std::size_t> binary_library_save_token_offset(std::span<const std::uint8_t> input) {
    const auto header = binary_header(input);
    if (!header || !header->version) return {};
    const auto version = *header->version;
    const bool pattern_library = header->format == Format::lib;
    if (pattern_library) {
        const auto supported = pattern::lib_read_versions();
        if (std::find(supported.begin(), supported.end(), version) == supported.end()
                || !pattern_lib_revision(version, false).extended_fonts) return {};
    } else if (header->format != Format::eli || version < eli_extended_fonts_since
            || std::find(std::begin(eli_input_versions), std::end(eli_input_versions), version) == std::end(eli_input_versions)) {
        return {};
    }

    try {
        wire::Reader cursor(input.subspan(header->body_offset));
        if (pattern_library) (void)cursor.count("library entries");
        (void)cursor.text(); // Library name
        (void)cursor.text(); // Library hint
        const auto offset = header->body_offset + cursor.position();
        (void)cursor.take(sizeof(std::uint32_t));
        return offset;
    } catch (const wire::ReadError&) {
        return {};
    }
}

} // namespace detail
} // namespace diptrace
