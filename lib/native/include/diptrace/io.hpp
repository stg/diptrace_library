#pragma once

#include <diptrace/component.hpp>
#include <diptrace/formats.hpp>
#include <diptrace/pattern.hpp>
#include <diptrace/pcb.hpp>
#include <diptrace/schematic.hpp>

#include <filesystem>

namespace diptrace {

// XML read versions describe application families, such as "5.3". Output
// options may be schemas or application versions depending on the adapter.
struct FormatCapabilities {
    Family family;
    Format format;
    std::vector<FormatVersion> read_versions, write_versions;
    FormatVersion default_write_version;
    std::vector<std::pair<FormatVersion, FormatVersion>> write_declarations;
    std::vector<std::string> asc_application_versions;

    [[nodiscard]] bool supports_read(const FormatVersion&) const;
    [[nodiscard]] bool supports_write(const FormatVersion&) const;
    [[nodiscard]] FormatVersion output_version(std::optional<FormatVersion> requested = {},
        bool allow_earlier = false) const;
    [[nodiscard]] std::vector<FormatVersion> output_versions_for(const FormatVersion& declaration) const;
};

[[nodiscard]] const FormatCapabilities& format_capabilities(Format, std::optional<Family> family = {});
[[nodiscard]] Family document_family(const Document&);
// A live view of the placed reference designators of a schematic or PCB.
[[nodiscard]] RefDesFamily document_refdes(const Document&, std::u16string prefix);

// The common options apply for one call. An explicitly supplied report, file
// label or version takes precedence over the corresponding adapter option.
using ReadOptions = std::variant<std::monostate, schematic::DchInputContext, pcb::DipInputContext,
    component::EliInputContext, pattern::LibInputContext, asc::InputContext, xml::InputContext>;
struct ReadContext {
    std::optional<Family> family = {};
    std::optional<Format> format = {};
    Diagnostics diagnostics = {};
    ReadOptions options = {};
    // With no override, an ASC UTF-8 BOM selects UTF-8. Other ASC uses Windows-1252.
    std::optional<asc::Encoding> asc_encoding = {};
    // Overrides the layout of adapters that measure text on import.
    std::shared_ptr<const text::Layout> text_layout = {};
};

using WriteOptions = std::variant<std::monostate, schematic::DchOutputContext, pcb::DipOutputContext,
    component::EliOutputContext, pattern::LibOutputContext, schematic::AscOutputContext,
    pcb::AscOutputContext, asc::OutputContext, schematic::XmlOutputContext, pcb::XmlOutputContext, xml::OutputContext>;
struct WriteContext {
    std::optional<FormatVersion> version = {};
    Diagnostics diagnostics = {};
    WriteOptions options = {};
    bool allow_earlier_version = false;
    std::optional<asc::Encoding> asc_encoding = {};
    // Overrides the layout of adapters that measure text on export.
    std::shared_ptr<const text::Layout> text_layout = {};
};

// The declarations determine the reader, including when a format or family
// is supplied explicitly. Explicit selectors must agree with the input.
[[nodiscard]] Document read(std::span<const std::uint8_t>, const ReadContext& = {});
[[nodiscard]] Document read(std::string_view, const ReadContext& = {});
// ASC and XML decode files in chunks. Binary file adapters read a byte buffer.
// The optional identity receives the source declaration after a successful read.
// Filesystem failures raise std::filesystem::filesystem_error with the caller's path.
[[nodiscard]] Document read_file(const std::filesystem::path&, const ReadContext& = {}, FileIdentity* = nullptr);
// Unicode ASC is written as UTF-8 with a BOM. Output family follows the document.
[[nodiscard]] std::vector<std::uint8_t> write(const Document&, Format, const WriteContext& = {});
// Write to a binary stream. A failed conversion can leave an incomplete prefix.
// ASC and XML are encoded in bounded chunks. Binary formats use a byte buffer.
void write_to(std::ostream&, const Document&, Format, const WriteContext& = {});
// Publish only a completed file. An existing destination survives a failed save.
// Filesystem failures raise std::filesystem::filesystem_error with the destination path.
void write_file(const std::filesystem::path&, const Document&, Format, const WriteContext& = {});

} // namespace diptrace
