#pragma once

#include <diptrace/detail/library_output.hpp>
#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/xml.hpp>

#include <memory>
#include <unordered_set>
#include <utility>

namespace diptrace::detail {

struct SchematicPadProjection;
class XmlCatalogueOutput;

std::string xml_label(std::int64_t value, std::span<const std::string_view> names, std::string_view negative = {});
std::string xml_pattern_style_key(std::size_t ordinal);
std::optional<std::int64_t> xml_missing_key(const Value& value);
std::vector<std::int64_t> xml_keys(std::size_t count, std::int64_t first,
                                   const std::unordered_set<std::int64_t>& reserved);
std::int64_t xml_selection(const Record& owner, std::string_view role, std::span<const std::int64_t> keys);
void write_xml_pad_mask(xml::Writer&, const Record&, LengthScale, bool placed_override = false, bool reflect = false,
                        bool swap_sides = false);
double reflected_footprint_angle(double angle);

enum class XmlFootprintScope { library, library_positional_pads, schematic, schematic_symbol, pcb_placement, pcb_cache };

struct XmlFootprintKeys {
    std::array<std::vector<std::int64_t>, 3> objects;
    std::vector<std::int64_t> groups;
    explicit XmlFootprintKeys(const Record& pattern, std::unordered_set<std::int64_t> reserved_pads = {},
        XmlFootprintScope scope = XmlFootprintScope::library, std::span<const std::size_t> pin_pads = {});
    std::optional<std::int64_t> omitted_pad(std::size_t ordinal) const;
    std::int64_t unavailable_pad_key(std::int64_t key) const;
    std::array<std::int64_t, 4> endpoint(const Record& owner, std::string_view side) const;
    [[nodiscard]] std::int64_t placement_group(const Record& member) const;
    [[nodiscard]] std::size_t placement_group_count() const { return placement_groups_.size(); }
    [[nodiscard]] bool placement_groups_changed() const { return placement_groups_changed_; }
private:
    bool schematic_;
    bool library_;
    std::vector<std::pair<std::size_t, std::int64_t>> omitted_pads_;
    std::vector<std::pair<std::int64_t, std::int64_t>> displaced_pad_keys_;
    std::vector<std::int64_t> placement_groups_;
    bool placement_groups_changed_ = false;
};

// Output planning retains handles and style/selector keys for the duration of
// a single write. Geometry and authored fields are read from the const model.
class XmlFootprintOutput {
protected:
    xml::Writer& out;
    const LibraryApplication profile;
    const LengthScale scale;
    ExportNotices notices;
    const text::Layout layout;

    XmlFootprintOutput(LibraryApplication application, const xml::OutputContext& options,
                       std::string_view format, xml::Writer& output, int schematic_version = 0);
    ~XmlFootprintOutput();
    void header(std::string_view type, const Record& library);
    void attr(const Record& source, std::string_view name, std::string_view own = {});
    void field(std::string_view name, std::u16string_view value);
    void field(const Record& source, std::string_view name, std::string_view own = {});
    void optional_text(const Record& source, std::string_view name, std::string_view own = {});
    void point(geometry::Point coordinate, std::string_view x = "X", std::string_view y = "Y");
    void catalog(const Record& source, std::string_view key_name = "Number");
    void category(const Record& source, std::string_view prefix, bool logical, bool legacy_empty = false);
    void user_fields(const Record& owner);
    void symbol_pin(const Record&, geometry::Point center, std::int64_t pad, std::int64_t group,
                    std::u16string_view name, std::optional<std::size_t> key = {});
    void symbol_drawing(const Record&, geometry::Point center, std::int64_t group,
                        std::optional<std::size_t> key = {});
    void symbol_simulation(const Record&);
    void font_size(double size, bool mono, std::string_view legacy = "FontSize");
    double stroke(double width) const;
    std::size_t include(const Record& pattern, XmlFootprintScope scope = XmlFootprintScope::library);
    std::size_t include_pcb_cache(const Record& pattern);
    std::size_t include_pcb_placement(const Record& pattern, bool reflect, std::int64_t placement_kind);
    std::pair<double, double> pcb_saved_extents(std::size_t index) const;
    std::optional<LibraryFrame> pcb_footprint_frame(const Record& pattern, std::int64_t kind, bool fiducials,
        const XmlFootprintKeys* wire_keys = nullptr) const;
    std::size_t include_schematic(const Record& pattern, const XmlFootprintKeys&,
                                  std::optional<std::u16string> model_path = {});
    void include_named_pad_style(const Record& style);
    void pad_styles();
    void standalone_patterns();
    struct PcbFootprintComparison {
        std::optional<geometry::Point> reopened_center;
    };
    void footprint(std::size_t index, const XmlFootprintKeys& keys, std::optional<std::string_view> key = {},
                   const XmlCatalogueOutput* catalogue = nullptr, bool with_dimensions = true,
                   const PcbFootprintComparison* comparison = nullptr);
    std::int64_t unavailable_pad_selection(const Record&, const XmlFootprintKeys&, std::int64_t key) const;
    std::string capture(auto&& emit) {
        // Compare the actual projection without retaining every fragment.
        xml::Writer saved;
        std::swap(out, saved);
        try {
            emit();
            auto signature = std::move(out).finish();
            std::swap(out, saved);
            return signature;
        } catch (...) {
            std::swap(out, saved);
            throw;
        }
    }

private:
    struct PadUse {
        std::size_t style;
        geometry::Point anchor;
        bool standard;
        bool generated_via_number = false;
    };
    struct Use {
        Record pattern;
        std::size_t default_style;
        std::vector<PadUse> pads;
        LibraryFrame frame{};
        std::optional<std::u16string> model_path{};
        XmlFootprintScope scope = XmlFootprintScope::library;
        bool reflect = false;
    };
    class Styles;
    std::unique_ptr<Styles> styles_;
    std::vector<Use> uses_;
    LibraryFrame frame;
    const int schematic_version_;
    const bool standalone_;
    const bool catalogue_by_name_;
    const bool pcb_;
    const std::string_view pad_point_element_;

    std::string style_key(std::size_t index) const;
    void scalar(std::string_view name, const Value& value);
    void rows(const Record& owner, std::string_view collection, bool reflect = false);
    void stack(const Record& source, bool terminal = false, const SchematicPadProjection* projection = nullptr, bool reflect = false);
    void pad_style(const Record& source, std::string_view name, const SchematicPadProjection* projection, bool reflect,
                   bool implicit_top_side = false);
    void footprint_position(double x, double y, std::string_view x_name = "X", std::string_view y_name = "Y");
    void font(const Record& source);
    geometry::Bounds text_bounds(const Record& source) const;
    void group_selection(const Record& source, const XmlFootprintKeys& keys);
    void report_project_hole_omissions(const Record& pattern);
    void omitted_drawing_lines(const Record& source, std::span<const Record> lines, bool geometric);
    void drawing(const Record& source, std::int64_t key, const XmlFootprintKeys& keys);
    void dimension(const Record& source, const XmlFootprintKeys& keys);
    void model(const Record& source, const std::optional<std::u16string>& path);
    XmlFootprintScope scope_ = XmlFootprintScope::library;
    bool reflect_ = false;
    const PcbFootprintComparison* comparison_ = nullptr;
};
} // namespace diptrace::detail
