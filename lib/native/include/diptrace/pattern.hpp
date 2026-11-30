#pragma once

#include <diptrace/asc.hpp>
#include <diptrace/model.hpp>
#include <diptrace/conversion.hpp>
#include <diptrace/text.hpp>
#include <diptrace/units.hpp>
#include <diptrace/xml.hpp>
#include <functional>
#include <array>

namespace diptrace::pattern {

// Experimental native authoring catalogue and constructors. File adapters and
// the remaining public API are still being integrated; this is not yet the
// production pattern backend. Codecs use bulk assembly, not these edit helpers.
[[nodiscard]] std::shared_ptr<const Schema> schema();
[[nodiscard]] Document new_library(std::u16string name = u"Library", std::u16string hint = u"Untitled Library");
[[nodiscard]] RecordInit new_pattern(std::u16string name = {});
[[nodiscard]] RecordInit new_pad(std::u16string number = {}, std::u16string name = {}, double x = 0, double y = 0);
[[nodiscard]] RecordInit new_drawing(std::int64_t kind = 1);
[[nodiscard]] RecordInit new_group();
[[nodiscard]] RecordInit new_internal_connection();
[[nodiscard]] RecordInit new_dimension();

struct LibInputContext {
    Diagnostics diagnostics;
    // Empty uses the portable Windows-1252 decoder for legacy ANSI strings.
    std::function<std::u16string(std::span<const std::uint8_t>)> ansi_decoder = {};
};
struct LibOutputContext {
    std::optional<int> version = {};
    Diagnostics diagnostics;
    std::shared_ptr<const text::Layout> text_layout = {};
};
[[nodiscard]] std::span<const int> lib_read_versions();
[[nodiscard]] std::span<const int> lib_write_versions();
[[nodiscard]] int lib_default_write_version() noexcept;
[[nodiscard]] Document read_lib(std::span<const std::uint8_t> input, const LibInputContext& context = {});
[[nodiscard]] std::vector<std::uint8_t> write_lib(const Document& document, const LibOutputContext& context = {});
void write_lib_to(std::ostream&, const Document&, const LibOutputContext& = {});

using AscEncoding = asc::Encoding;
using AscInputContext = asc::InputContext;
using AscOutputContext = asc::OutputContext;
[[nodiscard]] std::span<const int> asc_write_versions();
[[nodiscard]] std::span<const int> asc_read_versions();
[[nodiscard]] std::span<const std::string_view> asc_application_versions();
// Decoded text with receiving substitutions applied. Byte I/O selects the
// corresponding external encoding; no source spelling or syntax tree is kept.
[[nodiscard]] std::u16string write_asc(const Document& document, const AscOutputContext& context = {});
void write_asc_to(std::ostream&, const Document&, const AscOutputContext& = {});
// Input is borrowed decoded UTF16 during this call; the returned model owns its
// authored values and keeps no input spelling, borrowed strings or syntax tree.
[[nodiscard]] Document read_asc(std::u16string_view input, const AscInputContext& context = {});
[[nodiscard]] Document read_asc(asc::Reader input, const AscInputContext& context = {});

using XmlOutputContext = xml::OutputContext;
using XmlInputContext = xml::InputContext;
[[nodiscard]] std::span<const std::array<int, 2>> xml_read_families();
[[nodiscard]] Document read_libxml(std::span<const std::uint8_t> input, const XmlInputContext& context = {});
[[nodiscard]] Document read_libxml(std::string_view input, const XmlInputContext& context = {});
[[nodiscard]] std::span<const std::string_view> xml_write_versions();
[[nodiscard]] std::string write_libxml(const Document& document, const XmlOutputContext& context = {});
void write_libxml_to(std::ostream&, const Document&, const XmlOutputContext& = {});

} // namespace diptrace::pattern
