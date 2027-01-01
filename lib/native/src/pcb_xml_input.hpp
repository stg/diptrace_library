#pragma once

#include "pcb_import.hpp"
#include "pcb_import_checks.hpp"
#include "pcb_import_connections.hpp"
#include "pcb_import_pairs.hpp"
#include "xml_grid_input.hpp"

#include <diptrace/detail/pattern_revision.hpp>
#include <diptrace/detail/xml_fields.hpp>
#include <diptrace/detail/xml_source.hpp>

#include <map>
#include <unordered_map>

namespace diptrace::detail {

class PcbXmlLibrary;
struct XmlFootprintMemberOrdinals;

enum class PcbXmlTag {
    source, board, scalar, settings, grid, origin, assembly, widths, routing, layer_panel, visibility,
    markings, global_caption, user_captions, user_caption, related, connectivity, sheet, border, panel, tabs_x, tabs_y, tab,
    project, folders, libraries, path, hierarchy, hierarchy_sheet, blocks, block,
    outline, outline_points, outline_point, groups, group, variants, variant,
    layers, layer, non_signals, non_signal, stack, stack_row, material, vias, via,
    net_classes, net_class, class_properties, class_property, class_details, allowed_vias, allowed_via,
    autorouting, route_layers, route_layer,
    class_matrix, class_cells, class_cell, cell_layers, cell_layer,
    drc, drc_clearances, drc_clearance, drc_details, drc_sizes, drc_size,
    drawings, drawing, graphic_points, graphic_point, drawing_lines, drawing_line, picture_file,
    picture_vector, picture_polygons, picture_polygon, picture_points, picture_point,
    pours, pour, pour_fills, dimensions, dimension, tables, table, table_update, table_columns, table_column,
    table_component_rows, table_component_row, table_row_member,
    components, component, component_path, component_pads, component_pad,
    component_category, component_classifications, component_classification, classification_name,
    placement_hierarchy, hierarchy_step, assembly_exclusions, assembly_exclusion,
    internal_pairs, internal_pair, internal_policies, internal_policy, internal_members, internal_member,
    internal_ratlines, internal_ratline,
    component_marking, marking_side, component_users, component_user,
    pad_mask, pad_segments, pad_segment, pad_layers, pad_layer, pad_thermals, pad_thermal, pad_teardrop, net_teardrop,
    nets, net, net_pads, net_pad, teardrops, teardrop, teardrop_points, teardrop_point,
    traces, trace, trace_points, trace_point, trace_teardrops, trace_teardrop,
    pairs, removed_pairs, pair, removed_pair, paired_pads, paired_pad, pair_segments, pair_segment,
    pair_centers, pair_center, pair_side_points, pair_side_point, pair_routes, pair_route,
    ratlines, ratline, main_length_rule, length_rules, length_rule, length_connections, length_connection,
    design_checks, design_check, check_layers, check_layer, empty_collection
};

class PcbXmlInput final : private xml::Events {
    using Node = LibraryImport::Node;
    using Tag = PcbXmlTag;
    using KeyTable = std::unordered_map<std::int64_t, Node>;
    using KeyPositions = std::unordered_map<std::int64_t, std::size_t>;
    struct Frame {
        Tag tag;
        std::string name;
        XMLFields fields;
        xml::Position position;
        Node node;
        std::string content;
        std::int64_t key = -1;
    };
    struct Selection { Node node; std::int64_t key; xml::Position position; };
    struct SavedViaSpan { Node via; std::int64_t first, last; xml::Position position; };
    struct NamedLayerRule { Node node; std::u16string name; xml::Position position; };
    struct ClassInput {
        Node node;
        xml::Position position;
        std::int64_t key = -1;
        std::vector<NamedLayerRule> properties{};
        bool uniform = true, differential = false;
    };
    struct CellLayerInput { std::int64_t key; xml::Position position; Value clearance; };
    struct ClassCellInput {
        xml::Position position;
        std::int64_t first = -1, second = -1;
        std::optional<Value> uniform{};
        std::vector<CellLayerInput> layers{};
    };
    struct DrcLayerInput {
        xml::Position position;
        std::int64_t key = -1;
        std::vector<NamedValue> values{}, details{};
    };
    struct DrcInput {
        Node node;
        xml::Position position;
        bool uniform = true;
        std::vector<DrcLayerInput> clearances{}, sizes{};
    };
    using DrawingLayer = std::variant<std::monostate, std::int64_t, std::u16string>;
    struct DrawingInput {
        Node node;
        xml::Position position;
        std::int64_t key, family, group, net;
        DrawingLayer layer;
        bool enabled;
    };
    struct PourInput {
        Node node;
        xml::Position position;
        std::int64_t key, group, net;
        std::optional<std::int64_t> layer;
        bool enabled, regions_done;
    };
    struct DimensionInput {
        Node node;
        xml::Position position;
        std::array<LibraryEndpoint, 2> ends;
        std::int64_t group, layer, non_signal;
    };
    struct TableInput {
        Node node;
        xml::Position position;
        bool enabled = true;
        std::int64_t group = -1, layer = 0, non_signal = 0, variant = 0;
        std::vector<std::pair<Node, std::int64_t>> members{};
    };
    struct PlacedPadOptions {
        struct Layer { std::int64_t key; xml::Position position; };
        struct Thermal { Layer layer; std::int64_t type, spoke; double width; };
        std::vector<NamedValue> mask{}, teardrop{};
        std::optional<std::vector<std::array<double, 4>>> top_segments{}, bottom_segments{};
        std::optional<std::vector<Layer>> hidden{}, blind{};
        std::vector<Thermal> thermals{};
    };
    struct PlacementPad {
        std::int64_t key = -1, net = -1, shield = -1;
        double delay = 0.;
        std::optional<bool> standard{};
        std::optional<std::u16string> note{};
        xml::Position position{};
        std::unique_ptr<PlacedPadOptions> options{};
    };
    struct PlacementLinks {
        struct PadPair { std::int64_t first, last; xml::Position position; };
        struct Policy { std::vector<std::int64_t> pads{}; xml::Position position; bool connect_all = false; };
        std::vector<std::int64_t> hierarchy{}, exclusions{};
        std::vector<PadPair> pairs{};
        std::vector<Policy> policies{};
    };
    struct PlacementInput {
        Node node;
        xml::Position position;
        std::u16string style{};
        std::optional<std::int64_t> type{};
        std::optional<std::int64_t> origin_common{}, origin_courtyard{};
        std::int64_t group = -1;
        std::optional<std::int64_t> via{};
        std::vector<PlacementPad> overrides{};
        KeyPositions pads{};
        std::size_t pad_begin = 0, pad_end = 0;
        const XmlFootprintMemberOrdinals* members = nullptr;
        std::unique_ptr<PlacementLinks> links{};
    };
    struct SavedPad { Node pad; std::int64_t net; xml::Position position; };
    struct NetMember { std::int64_t component, pad; xml::Position position; };
    struct TraceInput { xml::Position position; std::vector<std::int64_t> teardrops{}; };
    struct RoutePoint { Node node; std::int64_t layer, via; xml::Position position; };
    struct NetInput {
        Node node;
        xml::Position position;
        std::int64_t key = -1;
        PcbNetRoutingCopy routing_copy{};
        std::vector<NetMember> members{};
        KeyPositions teardrops{};
        std::vector<std::optional<Node>> polygons{};
        KeyPositions trace_keys{};
        std::vector<PcbImportTrace> routes{};
        std::vector<TraceInput> trace_inputs{};
    };
    struct PairInput {
        Node node;
        xml::Position position;
        bool removed, enabled = true;
        std::int64_t class_key = -1;
        PcbImportPair data{};
        std::array<std::vector<xml::Position>, 2> trace_positions{};
    };
    struct LengthEntry { PcbImportLengthConnection connection; xml::Position position; };
    struct LengthInput {
        xml::Position position;
        bool main, by_class = false;
        std::int64_t class_key = -1;
        std::vector<NamedValue> limits{};
        std::vector<LengthEntry> connections{};
    };
    struct CheckInput {
        xml::Position position;
        std::optional<Node> node{};
        std::array<PcbCheckTarget, 2> targets{};
        std::int64_t rule_layer = -1;
        std::array<std::int64_t, 2> net_classes{-1, -1};
        std::size_t layer_position = 0;
        std::vector<std::size_t> layers{};
    };
    struct Design { Node root, board; };
    enum class Measure { number, length, stroke, integer, boolean, text };
    struct Property { std::string_view source, target; Measure how; };

    LibraryImport rows_;
    const Diagnostics& diagnostics_;
    LengthScale units_;
    XmlSource input_;
    std::unique_ptr<PcbXmlLibrary> library_;
    std::optional<XmlGridInput> grid_input_;
    std::vector<Frame> stack_;
    std::optional<Design> design_;
    bool legacy_xml_43_ = false, current_xml_fields_ = true, minimum_routing_priority_ = true;
    KeyTable layer_keys_, non_signal_keys_, via_keys_, net_keys_, class_keys_, group_keys_;
    KeyTable drawing_keys_, pour_keys_;
    std::vector<std::int64_t> copper_keys_;
    std::vector<Selection> layer_nets_, stack_layers_, net_classes_, allowed_vias_;
    std::vector<SavedViaSpan> via_spans_;
    std::optional<ClassInput> current_class_;
    std::vector<ClassInput> classes_;
    std::optional<Node> class_matrix_;
    std::vector<ClassCellInput> class_cells_;
    std::vector<DrcInput> drc_profiles_;
    std::vector<DrawingInput> drawings_;
    std::vector<PourInput> pours_;
    std::optional<std::pair<std::string, xml::Position>> encoded_pour_fills_;
    std::vector<DimensionInput> dimensions_;
    std::vector<TableInput> tables_;
    std::size_t normalized_document_layers_ = 0, unavailable_document_layers_ = 0;
    KeyPositions component_keys_;
    std::vector<PlacementInput> placements_;
    std::map<std::int64_t, std::optional<Node>> hierarchy_blocks_;
    std::vector<SavedPad> pads_;
    std::vector<NetInput> nets_;
    KeyPositions net_positions_;
    std::vector<PairInput> pairs_;
    std::vector<PcbImportRatline> ratlines_;
    std::vector<LengthInput> length_inputs_;
    std::vector<PcbImportLengthScope> length_scopes_;
    std::vector<CheckInput> check_inputs_;
    PcbImportTrace* active_route_ = nullptr;
    PcbImportSeparateTrace* active_separate_ = nullptr;
    std::array<std::int64_t, 2> pair_ordinals_{};
    std::vector<Selection> teardrop_layers_;
    std::vector<RoutePoint> route_points_;
    std::optional<double> default_trace_width_, default_trace_clearance_;
    std::vector<bool> visibility_;

public:
    explicit PcbXmlInput(const Diagnostics& diagnostics);
    ~PcbXmlInput() override;
    [[nodiscard]] Document decode(XmlSource input);

private:
    void start(std::string_view, std::span<const xml::Attribute>, xml::Position) override;
    void end(std::string_view, xml::Position) override;
    void text(std::string_view, xml::Position) override;
    void source(XMLFields&, xml::Position);
    void finish_board();
    Node root() const { return design_->root; }
    Node board() const { return design_->board; }
    bool settings(Frame&, const Frame& parent);
    bool rule_record(Frame&);
    void begin_design_rule(Tag, Node, xml::Position);
    bool design_rule_record(Frame&);
    bool graphic_record(Frame&);
    bool placement_record(Frame&, const Frame& parent);
    bool pad_options_record(Frame&, const Frame& parent);
    PlacedPadOptions& pad_options();
    void apply_pad_options(Node, const PlacedPadOptions&);
    void drawing_record(Frame&);
    void pour_record(Frame&);
    void dimension_record(Frame&);
    bool table_record(Frame&);
    void table_update(XMLFields&, Node);
    void add_title_blocks(Node sheet);
    void board_record(Frame&);
    void finish_rules(std::span<const Node> layers);
    void finish_design_rules(std::span<const Node> layers);
    void finish_class_clearances(std::span<const Node> layers, const KeyPositions&);
    void finish_drc(const DrcInput&, std::span<const Node> layers, const KeyPositions&);
    void finish_graphics(std::span<const Node> layers, std::span<const Node> non_signals);
    void finish_pour_fills();
    void finish_dimensions(std::span<const Node> non_signals);
    void finish_tables(std::span<const Node> non_signals);
    void bind_document_layer(Node, std::string_view type, std::int64_t layer, std::int64_t saved,
        std::span<const Node> layers, std::int64_t custom, std::int64_t fallback);
    void report_document_layers() const;
    void finish_placements(std::span<const Node> layers);
    void finish_placement_links();
    PlacementLinks& placement_links();
    bool placement_link_record(Frame&);
    void apply_placement_pad(SavedPad&, const PlacementPad&);
    void finish_net_members();
    bool electrical_record(Frame&);
    bool route_record(Frame&);
    bool connection_record(Frame&);
    void finish_connections();
    bool check_record(Frame&);
    void finish_checks(std::span<const Node> layers);
    const NetInput* saved_net(std::int64_t) const;
    const PcbImportTrace* saved_trace(std::int64_t net, std::int64_t trace) const;
    bool pair_record(Frame&);
    void begin_pair_record(Tag, Node, std::string_view name, xml::Position);
    void read_route_coordinates(Frame&, std::string_view type);
    void finish_routes();
    void bind_pairs(std::span<const PcbImportKey> removed, const PcbImportTraceLookup&, PcbImportPairScopes&);
    SavedPad* saved_pad(std::int64_t component, std::int64_t pad);
    std::optional<Node> saved_footprint_member(std::int64_t component, std::int64_t member, bool hole);
    bool finish_static_via(PlacementInput&, Node pattern, std::optional<Node> style, std::span<const Node> layers, bool common_fiducials);
    bool bind_graphic_links(Node, std::int64_t group, std::int64_t net, xml::Position);
    std::optional<Node> drawing_layer(const DrawingInput&, std::span<const Node>, const KeyTable&, std::string_view type);
    void resolved(const Selection&, const KeyTable&, std::string_view field, std::string_view domain);
    void remember(KeyTable&, Frame&, std::int64_t key, std::string_view domain, bool allow_negative = false);
    Node begin_record(std::string_view type, Node parent, std::string_view kind, std::initializer_list<std::string_view> required);
    void transfer(Frame&, Node, std::string_view type, std::initializer_list<Property>);
    void fields(Frame&, Node, std::string_view type, Measure, std::initializer_list<std::string_view>);
    Value value(const XMLValue&, Measure) const;
    static std::optional<double> font_size(XMLFields&);
    double panel_length(double value) const;
    geometry::Point point(XMLFields&, std::string_view x, std::string_view y, bool required = false) const;
};

// The decoder remains internal while other PCB XML record families are integrated.

} // namespace diptrace::detail
