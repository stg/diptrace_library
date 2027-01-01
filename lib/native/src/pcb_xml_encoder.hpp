#pragma once

#include "pcb_dip_encoder.hpp"

#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/xml.hpp>

#include <unordered_map>

namespace diptrace::detail {

class PcbXmlEncoder {
public:
    PcbXmlEncoder(xml::Writer&, const Document&, const pcb::XmlOutputContext&);
    void encode();

private:
    enum class Form { element, attribute };
    void scalar(std::string_view name, const Value&, Form = Form::element);
    void copy(const Record&, std::string_view name, std::string_view source = {}, Form = Form::element);
    void fields(const Record&, std::initializer_list<std::string_view>, Form = Form::element);
    void length(const Record&, std::string_view name, std::string_view source = {}, Form = Form::element);
    void enumeration(const Record&, std::string_view name, std::span<const std::string_view>, Form = Form::element);
    void font_size(const Record&, std::string_view source, Form = Form::element);
    void outline();
    void board_layers();
    void stack();
    void hierarchy_sheets();
    void via_styles();
    void assembly_variants();
    void groups();
    void net_classes();
    [[nodiscard]] bool needs_default_net_class() const;
    void write_default_net_class();
    void class_clearances();
    void drc_profile(const Record&, bool previous);
    void design_rules();
    void library_catalogues();
    void length_rules();
    void length_policy(const Record&, std::string_view tag, bool class_policy = false);
    void placed_components();
    void placed_marking(const Record&, geometry::Point shift, bool hidden, std::string_view label = {});
    void placed_pad(const Record& component, const Record& pad, std::int64_t internal_group);
    void placement_connections(const Record&, const PcbPlacementConnections&);
    [[nodiscard]] bool implicit_placement(const Record&, std::int64_t kind) const;
    enum class PlacedMember : std::size_t { pad, drawing, hole };
    [[nodiscard]] std::pair<std::int64_t, std::int64_t> placed_member_key(const std::optional<Record>&, PlacedMember) const;
    [[nodiscard]] std::pair<std::int64_t, std::int64_t> pad_key(const std::optional<Record>&) const;
    void pad_endpoints(const Record&);
    void ratlines();
    void nets();
    void index_differential_pairs(std::span<const Record>);
    void differential_pairs(std::span<const Record>, bool removed);
    void pair_segment(const Record&);
    void route_point_position(const Record&, bool explicit_via = true);
    void route_shield_group(const Record&, std::string_view field = "ShieldGroup");
    void trace(const Record&);
    void trace_point(const Record&, bool separate, std::array<std::int64_t, 2> membership);
    void check_differential_endpoint(const Record& route, const Record& target) const;
    void teardrops(const Record&);
    void teardrop_parameters(const Record&);
    void drawings();
    void dimensions();
    void design_checks();
    [[nodiscard]] std::array<std::int64_t, 4> dimension_endpoint(const Record&, std::string_view side) const;
    void picture(const Record&);
    [[nodiscard]] std::vector<Record> pours();
    void write_pour_fills(std::span<const Record> pours);
    void graphic_points(std::span<const Record>, std::string_view element = "Point", bool bounding_box = false);
    void panel();
    void sheet();
    void tables();
    void table_settings(const Record&);
    void table_font(const Record&, std::string_view prefix);
    [[nodiscard]] std::int64_t document_layer(const Record&, std::int64_t custom) const;
    void markings();
    void settings();
    void connectivity_check();
    void routing_settings(const Record&);
    void layer_panel(const Record& settings);
    void paths();

    std::string_view name_;
    XMLApplication profile_;
    Record root_, board_;
    PcbOutputOrder order_;
    LengthScale units_;
    ExportNotices notices_;
    const Diagnostics& options_diagnostics_;
    std::span<const std::u16string> legacy_picture_files_;
    const std::optional<std::u16string>& project_dir_override_;
    xml::Writer& out_;
    struct Placement {
        std::int64_t kind;
        std::string style;
        std::array<std::vector<std::int64_t>, 3> members;
        geometry::Point shift{};
    };
    std::vector<Placement> placements_;
    struct PairSide { Record pair; bool positive = false; };
    std::unordered_map<std::size_t, PairSide> net_pair_sides_;
    [[nodiscard]] bool current() const { return profile_.compare({5, 3, 5, 0}) >= 0; }
    [[nodiscard]] bool initial_profile() const { return profile_.compare({4, 3, 0, 5}) == 0; }
    [[nodiscard]] bool writes_empty_board_sections() const { return profile_.compare({4, 9, 5, 0}) == 0; }
};

} // namespace diptrace::detail
