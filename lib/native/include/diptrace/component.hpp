#pragma once

#include <diptrace/asc.hpp>
#include <diptrace/model.hpp>
#include <diptrace/conversion.hpp>
#include <diptrace/xml.hpp>

#include <array>
#include <functional>

namespace diptrace::text { class Layout; }

namespace diptrace::component {

// Native editing for owned component definitions. Physical records on an
// attached footprint use the same pad, drawing and dimension types as patterns.
[[nodiscard]] std::shared_ptr<const Schema> schema();
[[nodiscard]] Document new_library(std::u16string name = u"Library", std::u16string hint = u"Untitled Library");
[[nodiscard]] RecordInit new_component(std::u16string name = {}, std::u16string reference = {},
                                       std::u16string part_name = u"Part 1");
[[nodiscard]] RecordInit new_part(std::u16string name = u"Part 1");
[[nodiscard]] RecordInit new_pin();
[[nodiscard]] RecordInit new_drawing(std::int64_t kind = 1);
[[nodiscard]] RecordInit new_pattern(std::u16string name = {});

struct EliInputContext {
    Diagnostics diagnostics;
    // Older ANSI libraries use Windows-1252 by default.
    std::function<std::u16string(std::span<const std::uint8_t>)> ansi_decoder = {};
};
[[nodiscard]] std::span<const int> eli_read_versions();
[[nodiscard]] Document read_eli(std::span<const std::uint8_t> input, const EliInputContext& context = {});

using AscEncoding = asc::Encoding;
using AscInputContext = asc::InputContext;
using AscOutputContext = asc::OutputContext;
[[nodiscard]] std::span<const int> asc_read_versions();
[[nodiscard]] Document read_asc(std::u16string_view input, const AscInputContext& context = {});
[[nodiscard]] Document read_asc(asc::Reader input, const AscInputContext& context = {});
[[nodiscard]] std::span<const int> asc_write_versions();
[[nodiscard]] std::span<const std::string_view> asc_application_versions();
[[nodiscard]] std::u16string write_asc(const Document& document, const AscOutputContext& context = {});
void write_asc_to(std::ostream&, const Document&, const AscOutputContext& = {});

using XmlInputContext = xml::InputContext;
using XmlOutputContext = xml::OutputContext;
[[nodiscard]] std::span<const std::array<int, 2>> xml_read_families();
[[nodiscard]] Document read_elixml(std::span<const std::uint8_t> input, const XmlInputContext& context = {});
[[nodiscard]] Document read_elixml(std::string_view input, const XmlInputContext& context = {});
[[nodiscard]] std::span<const std::string_view> xml_write_versions();
[[nodiscard]] std::string write_elixml(const Document& document, const XmlOutputContext& context = {});
void write_elixml_to(std::ostream&, const Document&, const XmlOutputContext& = {});

struct EliOutputContext {
    std::optional<int> version;
    Diagnostics diagnostics;
    std::shared_ptr<const text::Layout> text_layout;
};
[[nodiscard]] std::span<const int> eli_write_versions();
[[nodiscard]] int eli_default_write_version() noexcept;
[[nodiscard]] std::vector<std::uint8_t> write_eli(const Document& document, const EliOutputContext& context = {});
void write_eli_to(std::ostream&, const Document&, const EliOutputContext& = {});

} // namespace diptrace::component
