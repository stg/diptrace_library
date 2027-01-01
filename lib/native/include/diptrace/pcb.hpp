#pragma once

#include <diptrace/asc.hpp>
#include <diptrace/conversion.hpp>
#include <diptrace/model.hpp>
#include <diptrace/path_variables.hpp>
#include <diptrace/text.hpp>
#include <diptrace/units.hpp>
#include <diptrace/xml.hpp>

#include <array>

namespace diptrace::pcb {

// Experimental native PCB editing and conversion during the core migration.
[[nodiscard]] std::shared_ptr<const Schema> schema();
[[nodiscard]] Document new_document();
[[nodiscard]] RecordInit new_component(std::u16string name = {}, std::u16string reference = {});
[[nodiscard]] RecordInit new_pad(std::u16string number = {}, std::u16string name = {}, double x = 0, double y = 0);
[[nodiscard]] RecordInit new_user_field(std::u16string name = {}, std::u16string value = {}, std::int64_t kind = 0);
[[nodiscard]] RecordInit new_pattern_drawing(std::int64_t kind = 0);
[[nodiscard]] RecordInit new_net(std::u16string name = {});
[[nodiscard]] RecordInit new_trace();
[[nodiscard]] RecordInit new_point(double x = 0, double y = 0, double width = -1);
[[nodiscard]] RecordInit new_layer(std::u16string name = {});
[[nodiscard]] RecordInit new_via_style(std::u16string name = {}, double size = 0, double hole_size = 0);
[[nodiscard]] RecordInit new_net_class(std::u16string name = {});
[[nodiscard]] RecordInit new_pair(std::u16string name = {});
[[nodiscard]] RecordInit new_removed_pair(std::u16string name = {});

struct DipInputContext {
    Diagnostics diagnostics;
    LengthUnit fallback_units = LengthUnit::mm;
    std::shared_ptr<const text::Layout> text_layout = {};
};

[[nodiscard]] std::span<const int> dip_read_versions() noexcept;
[[nodiscard]] Document read_dip(std::span<const std::uint8_t> input, const DipInputContext& context = {});

struct DipOutputContext {
    std::optional<int> version = {};
    Diagnostics diagnostics = {};
    std::optional<LengthUnit> units = {};
    std::optional<std::u16string> project_dir = {};
    double font_size = 2., grid_size = .3, line_width = .3;
    geometry::Point sheet_size{891., 630.};
    bool vector_font = true, default_main_supplier = false;
    std::vector<std::u16string> legacy_picture_files = {};
    std::optional<PathVariables> path_variables = {};
    std::shared_ptr<const text::Layout> text_layout = {};
};

[[nodiscard]] std::span<const int> dip_write_versions() noexcept;
[[nodiscard]] int dip_default_write_version() noexcept;
[[nodiscard]] std::vector<std::uint8_t> write_dip(const Document&, const DipOutputContext& context = {});
void write_dip_to(std::ostream&, const Document&, const DipOutputContext& = {});

using AscEncoding = asc::Encoding;
using AscInputContext = asc::InputContext;
struct AscOutputContext {
    std::optional<int> version = {};
    Diagnostics diagnostics = {};
    AscEncoding encoding = AscEncoding::windows_1252;
    std::vector<std::u16string> legacy_picture_files = {};
    std::optional<LengthUnit> units = {};
    std::optional<std::u16string> project_dir = {};
    std::shared_ptr<const text::Layout> text_layout = {};
};

[[nodiscard]] std::span<const int> asc_read_versions() noexcept;
[[nodiscard]] std::span<const int> asc_write_versions() noexcept;
[[nodiscard]] int asc_default_write_version() noexcept;
// Borrow decoded UTF-16 text for the call. The returned board owns its data.
[[nodiscard]] Document read_asc(std::u16string_view, const AscInputContext& context = {});
[[nodiscard]] Document read_asc(asc::Reader input, const AscInputContext& context = {});
// Return ASC text with the selected receiving encoding policy applied.
[[nodiscard]] std::u16string write_asc(const Document&, const AscOutputContext& context = {});
void write_asc_to(std::ostream&, const Document&, const AscOutputContext& = {});

using XmlInputContext = xml::InputContext;
struct XmlOutputContext {
    std::optional<int> version{};
    std::optional<LengthUnit> units{};
    Diagnostics diagnostics{};
    std::vector<std::u16string> legacy_picture_files{};
    std::optional<std::u16string> project_dir{};
};

[[nodiscard]] std::span<const std::array<int, 2>> xml_read_families() noexcept;
[[nodiscard]] std::span<const int> xml_write_versions() noexcept;
[[nodiscard]] int xml_default_write_version() noexcept;
[[nodiscard]] std::string_view xml_write_declaration(int version);
// XML input encoding follows its declaration. The returned board owns its data.
[[nodiscard]] Document read_dipxml(std::span<const std::uint8_t>, const XmlInputContext& context = {});
[[nodiscard]] Document read_dipxml(std::string_view, const XmlInputContext& context = {});
// Write UTF-8 XML from current model data.
[[nodiscard]] std::string write_dipxml(const Document&, const XmlOutputContext& context = {});
void write_dipxml_to(std::ostream&, const Document&, const XmlOutputContext& = {});

} // namespace diptrace::pcb
