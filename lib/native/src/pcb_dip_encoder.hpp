#pragma once

#include <diptrace/detail/library_output.hpp>
#include <diptrace/detail/text_model.hpp>
#include <diptrace/formats.hpp>
#include <diptrace/pcb.hpp>
#include <diptrace/wire.hpp>
#include <array>

namespace diptrace::detail {

std::vector<Record> pcb_children(const Record&, std::string_view collection, std::string_view kind);
std::int64_t dip_output_quarters(double angle);
std::u16string pcb_picture_path(const Record&, std::span<const std::u16string>, const ExportNotices&);
void report_omitted_placed_pattern_prefix(const Record& component, const Record& pattern, const ExportNotices&);

template<class Emit>
void footprint_slots(const Record& pattern, std::string_view collection, std::string_view kind, Emit emit) {
    emit(Record{});
    for (const auto& record : pcb_children(pattern, collection, kind)) emit(record);
    emit(Record{});
}

struct PcbCaptionDrawing {
    std::u16string text;
    CaptionAnchor anchor;
    std::int64_t layer, mode;
};

struct PcbPlacementOutput {
    Record component, pattern;
    geometry::Point position, dimensions, shift{0., 0.};
    double angle;
    std::int64_t kind;
    bool hide_markings;
    geometry::Point body_center{};
    std::optional<double> marking_axes_angle{};
    bool marking_include_fiducials = true;
    text::Style caption_style{};
    std::vector<PcbCaptionDrawing> captions{};
    std::vector<std::pair<std::size_t, geometry::Point>> marking_positions{};

    [[nodiscard]] std::optional<geometry::Point> marking_position(const Record& drawing) const;
    [[nodiscard]] geometry::Point marking_shift() const;
};

void plan_pcb_captions(std::span<PcbPlacementOutput> placements, const Record& board,
                       text::Style defaults, const text::Layout* layout, const ExportNotices& notices,
                       std::optional<text::VectorProfile> dip_profile = {});

template<class Authored, class Generated>
void placed_drawing_slots(const PcbPlacementOutput& placed, Authored authored, Generated generated) {
    authored(Record{});
    for (const auto& shape : pcb_children(placed.pattern, "Shapes", "Shape")) authored(shape);
    for (const auto& caption : placed.captions) generated(caption);
    authored(Record{});
}
struct PcbPlacementConnections {
    struct Group {
        std::vector<std::size_t> members;
        std::optional<bool> connect_all;
    };

    explicit PcbPlacementConnections(const Record& component, geometry::Point shift = {});
    [[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> ratlines(std::span<const std::size_t> members) const;

    std::vector<Record> pads;
    std::vector<std::pair<std::size_t, std::size_t>> authored_pairs;
    std::vector<Group> groups;
    std::vector<std::int64_t> pad_group;
    geometry::Point shift;
};

// Reserve a saved vacancy only when a live pad would otherwise acquire an
// unavailable selector. The editable pad collection stays dense.
class PcbCachePadLayout {
public:
    explicit PcbCachePadLayout(const Record& pattern, std::span<const Record> definitions = {});
    [[nodiscard]] std::size_t saved_size() const { return pad_count_ + gaps_.size() + 2; }
    [[nodiscard]] std::int64_t key(std::int64_t current) const;
    [[nodiscard]] bool occupied(std::int64_t saved) const;

    template<class Emit>
    void visit(const Record& pattern, Emit emit) const {
        emit(Record{}, std::size_t{0});
        std::size_t saved = 1;
        auto gap = gaps_.begin();
        for (const auto& pad : pcb_children(pattern, "Pads", "Pad")) {
            while (gap != gaps_.end() && gap->saved == static_cast<std::int64_t>(saved)) {
                emit(Record{}, saved++);
                ++gap;
            }
            emit(pad, saved++);
        }
        emit(Record{}, saved);
    }

private:
    struct Gap { std::int64_t saved, preceding_pads; };
    std::size_t pad_count_;
    std::vector<Gap> gaps_;
};

struct PcbCacheSlotOutput {
    Record slot;
    std::vector<Record> definitions;
    PcbCachePadLayout pads;
};

std::vector<Record> pcb_cache_definitions_for_output(const Record& slot, const ExportNotices& notices);
PcbPlacementOutput pcb_placement_output(const Record& component, const Record& board, bool show_fiducials, const ExportNotices&,
                                        Format format = Format::dip);

// Shared ordering for DIP sections that refer to the board's layer and class
// lists. DIP reserves class zero for the selected default.
class PcbOutputOrder {
public:
    explicit PcbOutputOrder(const Record& board);
    [[nodiscard]] std::int64_t class_number(const std::optional<Record>& target) const;
    [[nodiscard]] std::int64_t length_policy_number(Record target) const;
    [[nodiscard]] std::vector<Record> layer_rows(const Record& owner, std::string_view collection,
                                                 std::string_view kind, bool uniform = false) const;
    [[nodiscard]] std::vector<Record> class_layer_rows(const Record& net_class) const;
    [[nodiscard]] const std::vector<Record>& layers() const { return layers_; }
    [[nodiscard]] const std::vector<Record>& classes() const { return classes_; }
    [[nodiscard]] const std::vector<Record>& length_classes() const { return length_classes_; }

private:
    std::vector<Record> layers_, classes_, length_classes_;
    std::optional<Record> class_list_;
    std::size_t default_class_ = 0;
};

struct PcbCheckOutput {
    std::int64_t type;
    std::array<std::int64_t, 4> keys;
};

enum class PcbCheckEncoding { binary, xml };
PcbCheckOutput pcb_check_output(const Record&, bool first, const PcbOutputOrder&, const ExportNotices&, PcbCheckEncoding);
std::vector<bool> pcb_check_layer_mask(const Record&, std::size_t copper_layers, const ExportNotices&);
bool equal_pcb_drc_profiles(const Record& current, const Record& previous, const PcbOutputOrder&);

// These section methods append to a common stream. Only a complete encoder
// may expose that stream as a DIP document.
class DipEncoder {
public:
    explicit DipEncoder(const Document& document, const pcb::DipOutputContext& options = {}, std::ostream* stream = nullptr);
    void prefix();
    void placed_components();
    void electrical();
    void initial_pairs();
    void routing_extensions();
    void fractional_viewport();
    void layer_stack();
    void length_rules();
    void meanders();
    void teardrops();
    void base_board();
    void board_drawing_extensions();
    void settings();
    void check_qualifications();
    void mask_settings();
    void grid_settings();
    void global_markings();
    void display_extensions();
    void placement_metadata();
    void library_cache();
    void cache_masks();
    void cache_geometry();
    void cache_pin_rotations();
    void project_extensions();
    void suppliers();
    void resource_paths();
    void column_titles();
    void recent_extensions();
    void placed_masks();
    void placed_extensions();
    [[nodiscard]] std::vector<std::uint8_t> finish() && { return std::move(out_).finish(); }

private:
    void integers(const Record&, std::initializer_list<std::string_view>, std::int64_t fallback = 0);
    void flags(const Record&, std::initializer_list<std::string_view>, bool fallback = false);
    void numbers(const Record&, std::initializer_list<std::string_view>, double fallback = 0.);
    void texts(const Record&, std::initializer_list<std::string_view>);
    void integer(std::int64_t);
    void count(std::size_t);
    void color(const Record&, std::string_view);
    void rounded_integer(double);
    void integral_number(const Record&, std::string_view);
    void outline();
    void hierarchy();
    void routing_rules();
    void class_clearances();
    void trace(const Record&, bool separate);
    void differential_pair(const Record&);
    void differential_sides(const Record&, bool tuning);
    void trace_phases(const Record&);
    void trace_relationships(const Record&);
    void meander_point(const Record&);
    void length_policy(const Record&, bool class_policy);
    void teardrop_parameters(const Record&);
    const std::vector<PcbPlacementOutput>& placements();
    void plan_captions();
    void placement_header(const PcbPlacementOutput&);
    void placed_pad(const Record&, geometry::Point shift, const std::optional<std::vector<Record>>& via_layers);
    void footprint_drawing(const Record&, geometry::Point dimensions, geometry::Point shift, bool placed,
                           std::optional<geometry::Point> position = {});
    void footprint_compatibility_point(const Record&, geometry::Point position, geometry::Point dimensions);
    void caption_drawing(const PcbPlacementOutput&, const PcbCaptionDrawing&);
    void caption_extension(const PcbPlacementOutput&, const PcbCaptionDrawing&);
    void placed_hole(const Record&, geometry::Point shift);
    void dimension_properties(const Record&, geometry::Point shift, bool board = false,
                              const PcbCachePadLayout* cached_pads = nullptr);
    void board_drawings();
    void board_groups();
    void sheet_layout();
    void board_tables();
    void copper_pours();
    void board_dimensions();
    std::int64_t non_signal_number(const Record&) const;
    void drawing_text_extensions(const Record&);
    void display_settings();
    void routing_settings();
    void drc_profile(const Record&);
    [[nodiscard]] Record last_drc_profile() const;
    void initial_checks();
    void model_base(const Record&);
    void model_extensions(const Record&);
    void placement_geometry(const PcbPlacementOutput&, const PcbPlacementConnections&);
    void placement_connections(const PcbPlacementConnections&);
    void pad_geometry(const Record&);
    void pad_shape_extension(const Record&);
    void default_pad_extension(const Record&);
    void paste_geometry(const Record&);
    void pad_mask_states(const Record&, bool extended);
    void footprint_drawing_extension(const Record&, geometry::Point shift, std::optional<geometry::Point> position = {});

    const std::vector<PcbCacheSlotOutput>& cache_slots();
    void cached_definition(const Record&, const Record& pin_pattern, const PcbCachePadLayout& pin_layout,
                           const PcbCachePadLayout& own_layout);
    void cached_symbol(const Record&, const Record& pin_pattern, const PcbCachePadLayout&);
    void cached_parameters(const Record&);
    void cached_footprint(const Record&, const PcbCachePadLayout&);
    void classification(const Record&, std::string_view prefix);
    void possible_names(const Record&);
    void user_fields(const Record&);
    void named_text_rows(const Record&, std::string_view collection, std::string_view kind, std::string_view field);
    void local_groups(const Record&, std::string_view collection);
    std::int64_t cached_group(const Record&) const;
    void documentation_table(const Record&, std::span<const std::int64_t> component_positions,
                             std::size_t active_components, std::size_t variants);
    void panel_settings();
    void shield_groups();
    void font_properties();
    void variable_path(const Record&, std::string_view field, std::string_view literal, bool eligible = true);

    int version_;
    Record root_, board_;
    PcbOutputOrder order_;
    pcb::DipOutputContext options_;
    std::u16string project_dir_;
    std::u16string caption_family_;
    ExportNotices notices_;
    std::vector<PcbPlacementOutput> placements_;
    std::vector<PcbCacheSlotOutput> cache_slots_;
    wire::Writer out_;
};

} // namespace diptrace::detail
