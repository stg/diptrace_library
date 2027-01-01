#pragma once

#include <diptrace/asc.hpp>
#include <diptrace/conversion.hpp>
#include <diptrace/model.hpp>
#include <diptrace/path_variables.hpp>
#include <diptrace/refdes.hpp>
#include <diptrace/units.hpp>
#include <diptrace/xml.hpp>

#include <array>
#include <functional>

namespace diptrace::schematic {

// Native schematic authoring. Format adapters and remaining design rules are
// being integrated separately with this model.
[[nodiscard]] std::shared_ptr<const Schema> schema();
[[nodiscard]] Document new_schematic(std::u16string sheet_name = u"Sheet 1");
[[nodiscard]] RecordInit new_page(std::u16string name = u"Sheet 1");
[[nodiscard]] RecordInit new_part(const Record& sheet, std::u16string name = {}, std::u16string reference = {});
[[nodiscard]] RecordInit new_pin();
[[nodiscard]] RecordInit new_net(std::u16string name = {});
[[nodiscard]] RecordInit new_shape(const Record& sheet);
[[nodiscard]] RecordInit new_wire(const Record& sheet, bool bus = false);
[[nodiscard]] RefDesFamily refdes(const Document& document, std::u16string prefix);

// Change electrical membership. Reassignment moves the existing member
// to the end of the receiving net's ordered membership.
void assign_net(const Record& pin, std::optional<Record> net);

struct RemovedRoutePoint {
    Record line;
    Record point;
    std::size_t position;
};

// Remove excess coincident points from ordinary net wires. The result owns
// the detached point handles and gives their original zero-based positions.
// Related or unclassified unresolved endpoints prevent the entire edit.
[[nodiscard]] std::vector<RemovedRoutePoint> coalesce_routes(Document&, bool enabled_only = false);

// Native DCH works directly with the editable schematic document.
struct DchInputContext {
    Diagnostics diagnostics;
    std::shared_ptr<const text::Layout> text_layout;
    std::int64_t default_marking_size = 2;
    // System marking family for legacy schematics without a saved choice.
    std::u16string marking_font_name;
};
[[nodiscard]] std::span<const int> dch_read_versions() noexcept;
[[nodiscard]] std::span<const int> dch_write_versions() noexcept;
[[nodiscard]] int dch_default_write_version() noexcept;
[[nodiscard]] Document read_dch(std::span<const std::uint8_t> input, const DchInputContext& context = {});

using AscInputContext = asc::InputContext;
using AscEncoding = asc::Encoding;

struct MarkingStyle {
    double font_size = 2, font_width = -2, font_scale = 1;
    bool vector = true;
    std::int64_t font_color = 0;
    std::u16string font_name = {};
    bool monospaced = false;
    double pen_width = 1;
};

struct UserFieldChoice {
    std::u16string name, key;
    std::int64_t show = 2, align = 7;
    bool operator==(const UserFieldChoice&) const = default;
};

struct DchOutputContext {
    std::optional<int> version = {};
    Diagnostics diagnostics = {};
    std::shared_ptr<const text::Layout> text_layout = {};
    std::optional<LengthUnit> units = {};
    std::optional<bool> use_part_font_color = {};
    std::optional<std::u16string> project_dir = {};
    std::optional<MarkingStyle> marking_style = {};
    std::vector<std::u16string> legacy_picture_files = {};
    std::optional<PathVariables> path_variables = {};
    std::vector<UserFieldChoice> additional_user_fields = {};
    bool refresh_user_fields = false;
    bool default_main_supplier = false;
    bool compact_inactive = false;
};
[[nodiscard]] std::vector<std::uint8_t> write_dch(const Document&, const DchOutputContext& context = {});
void write_dch_to(std::ostream&, const Document&, const DchOutputContext& = {});

struct LegacyLabelSlot {
    std::int64_t mode = 0, alignment = 0;
    std::u16string user_field;
};
using LegacyLabelSlots = std::array<LegacyLabelSlot, 2>;

struct AscOutputContext {
    std::optional<int> version;
    Diagnostics diagnostics;
    std::shared_ptr<const text::Layout> text_layout;
    AscEncoding encoding = AscEncoding::windows_1252;
    std::function<double(std::int64_t)> line_width;
    std::optional<LengthUnit> units;
    std::optional<bool> grid_snap, use_part_font_color;
    std::optional<std::u16string> project_dir;
    std::optional<MarkingStyle> marking_style;
    LegacyLabelSlots legacy_labels{};
    std::vector<std::u16string> legacy_picture_files;
    std::optional<PathVariables> path_variables;
    std::vector<UserFieldChoice> additional_user_fields;
    bool refresh_user_fields = false;
    bool default_main_supplier = false;
    // Omit inactive schematic records where the receiver's format permits it.
    bool compact_inactive = true;
};

[[nodiscard]] std::span<const int> asc_read_versions() noexcept;
[[nodiscard]] std::span<const int> asc_write_versions() noexcept;
[[nodiscard]] int asc_default_write_version() noexcept;
// Borrow decoded UTF-16 text for the call. The returned schematic owns its data.
[[nodiscard]] Document read_asc(std::u16string_view input, const AscInputContext& context = {});
[[nodiscard]] Document read_asc(asc::Reader input, const AscInputContext& context = {});
// Project the current schematic to decoded ASC text with the selected encoding policy.
[[nodiscard]] std::u16string write_asc(const Document& document, const AscOutputContext& context = {});
void write_asc_to(std::ostream&, const Document&, const AscOutputContext& = {});

using XmlInputContext = xml::InputContext;
struct XmlOutputContext {
    std::optional<int> version = {};
    Diagnostics diagnostics = {};
    std::shared_ptr<const text::Layout> text_layout = {};
    std::optional<LengthUnit> units = {};
    std::optional<std::size_t> active_sheet = {};
    std::optional<std::u16string> project_dir = {};
    std::optional<bool> grid_snap = {}, use_part_font_color = {};
    std::optional<MarkingStyle> marking_style = {};
    std::optional<PathVariables> path_variables = {};
    std::vector<std::u16string> legacy_picture_files = {};
    std::vector<UserFieldChoice> additional_user_fields = {};
    bool refresh_user_fields = false;
};
[[nodiscard]] std::span<const std::array<int, 2>> xml_read_families() noexcept;
[[nodiscard]] std::span<const int> xml_write_versions() noexcept;
[[nodiscard]] int xml_default_write_version() noexcept;
[[nodiscard]] std::string_view xml_write_declaration(int version);
// The XML declaration selects the input encoding. The returned design owns its data.
[[nodiscard]] Document read_dchxml(std::span<const std::uint8_t> input, const XmlInputContext& context = {});
[[nodiscard]] Document read_dchxml(std::string_view input, const XmlInputContext& context = {});
// Project the current schematic to UTF-8 XML without changing its model.
[[nodiscard]] std::string write_dchxml(const Document&, const XmlOutputContext& context = {});
void write_dchxml_to(std::ostream&, const Document&, const XmlOutputContext& = {});

} // namespace diptrace::schematic
