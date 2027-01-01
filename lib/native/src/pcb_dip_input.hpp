#pragma once

#include "binary_dimension_input.hpp"
#include "pcb_import.hpp"
#include "pcb_import_checks.hpp"
#include "pcb_import_connections.hpp"
#include "pcb_import_pairs.hpp"

#include <diptrace/conversion.hpp>
#include <diptrace/detail/library_import.hpp>
#include <diptrace/text.hpp>
#include <diptrace/units.hpp>
#include <diptrace/wire.hpp>
#include <array>
#include <map>

namespace diptrace::detail {

struct PcbDimensionImport;

// File keys are held by the parser until their owners and targets exist.
struct DipLayerSelection {
    LibraryImport::Node layer;
    std::int64_t key, net;
};

struct DipClassSelection {
    LibraryImport::Node net_class;
    // Later blocks repeat a value for each saved row, including uniform copies.
    std::uint32_t saved_layer_count;
};

struct DipPreamble {
    LibraryImport::Node document, board;
    std::vector<DipLayerSelection> layers;
    std::vector<std::pair<std::int64_t, LibraryImport::Node>> non_signals;
    std::uint32_t legacy_picture_count;
    std::array<std::int64_t, 4> legacy_markings;
    std::vector<LibraryImport::Node> vias = {};
    std::vector<DipClassSelection> classes = {};
    std::uint32_t component_count = 0;
    std::map<std::int64_t, std::optional<LibraryImport::Node>> hierarchy_blocks = {};
};

struct DipPadSlot {
    LibraryImport::Node pad;
    // Net starts as the saved key and is reconciled before later bindings.
    std::int64_t key, net;
};

struct DipDrawingSlot {
    std::optional<LibraryImport::Node> drawing;
    std::uint32_t saved_vertices = 0;
};

struct DipLegacyMarkings {
    std::array<std::int64_t, 4> choices;
    std::array<double, 4> positions;
    std::array<std::int64_t, 2> user_fields;
    double extra_rotation_degrees;
};

// Positional slots are consumed by later wire blocks and never published.
struct DipPlacement {
    std::optional<LibraryImport::Node> component, pattern;
    std::int64_t key = -1, group = -1;
    std::uint32_t user_fields = 0;
    std::optional<DipLegacyMarkings> legacy_markings;
    std::vector<std::optional<DipPadSlot>> pads;
    std::vector<DipDrawingSlot> drawings;
    std::vector<std::optional<LibraryImport::Node>> holes;
    std::vector<BinaryDimension> dimensions;
};

using DipPadKey = PcbImportKey;
using DipRouteEnd = PcbImportRouteEnd;
using DipTraceSlot = PcbImportTrace;

struct DipNetSlot {
    std::optional<LibraryImport::Node> net, members;
    std::int64_t key = -1;
    PcbNetRoutingCopy routing_copy;
    std::vector<DipPadKey> saved_members;
    std::vector<DipTraceSlot> traces;
    std::vector<std::optional<LibraryImport::Node>> teardrops;
};

struct DipBoardDrawingSlot {
    std::optional<LibraryImport::Node> drawing;
    std::int64_t key, group;
};

struct DipTableSlot {
    std::optional<LibraryImport::Node> table;
    std::uint32_t columns, rows;
    std::uint32_t documentation_columns = 0;
};

struct DipBoardLayout {
    LibraryImport::Node sheet;
    std::map<std::int64_t, LibraryImport::Node> groups;
    std::vector<DipBoardDrawingSlot> drawings;
    std::vector<DipTableSlot> tables;
};

struct DipPourSlot {
    std::optional<LibraryImport::Node> pour;
    std::int64_t key;
};
struct DipBoardDimension {
    BinaryDimension measure;
    std::int64_t group;
};

struct DipDrcSettings {
    LibraryImport::Node rules;
    std::uint32_t clearance_rows, size_rows;
};

using DipCheckTarget = PcbCheckTarget;

struct DipCheckSlot {
    std::optional<LibraryImport::Node> error;
    std::array<DipCheckTarget, 2> targets;
};

struct DipSettings {
    LibraryImport::Node display;
    DipDrcSettings checks;
    std::vector<DipCheckSlot> results;
};

using DipPairCenter = PcbImportPairCenter;
using DipPairSegment = PcbImportPairSegment;
using DipPairedPad = PcbImportPairedPad;
using DipSeparateTrace = PcbImportSeparateTrace;

struct DipPairSlot : PcbImportPair {
    // Inactive separate routes still supply one meander and shield per saved point.
    std::array<std::size_t, 2> discarded_route_points = {};
    std::int64_t class_index = -1;
};

struct DipPairRouting {
    std::vector<DipPairSlot> current, removed;
    std::optional<DipDrcSettings> last_checks;
};

using DipLengthScope = PcbImportLengthScope;

struct DipCacheDirectory {
    LibraryImport::Node links;
    std::optional<LibraryImport::Node> slots;
    std::uint32_t saved_slots = 0;
    std::vector<std::int64_t> active_keys = {};
};

struct DipCachedDefinition {
    LibraryImport::Node definition, symbol, pattern;
    std::vector<std::optional<LibraryImport::Node>> pads, holes;
    std::vector<DipDrawingSlot> drawings;
    std::vector<BinaryDimension> dimensions;
};

// Internal stages assemble the final model directly in its native pools.
class DipInput {
public:
    explicit DipInput(std::span<const std::uint8_t>);
    DipPreamble preamble();
    std::vector<DipPlacement> placements(const DipPreamble&, const Diagnostics& = {});
    std::vector<DipNetSlot> electrical(const DipPreamble&, std::span<DipPlacement>);
    DipBoardLayout board_layout(const DipPreamble&, std::span<const DipPlacement>, std::span<const DipNetSlot>);
    std::vector<DipPourSlot> copper_pours(const DipPreamble&, const DipBoardLayout&, std::span<const DipNetSlot>);
    std::vector<DipBoardDimension> board_dimensions(const DipPreamble&);
    DipSettings settings(const DipPreamble&, const DipBoardLayout&, LengthUnit fallback = LengthUnit::mm);
    void placement_metadata(std::span<const DipPlacement>, std::span<const DipPourSlot>);
    DipCacheDirectory begin_cache(const DipPreamble&, const Diagnostics& = {});
    std::vector<DipCachedDefinition> cache_definitions(const DipCacheDirectory&, const Diagnostics& = {});
    void normalize_secondary_footprints(const DipCacheDirectory&);
    void modernize_legacy_cache(const DipPreamble&, const DipCacheDirectory&, std::span<const DipPlacement>,
        const Diagnostics&);
    DipPairRouting initial_pairs(const DipPreamble&, const DipSettings&, std::span<DipNetSlot>);
    void routing_extensions(const DipPreamble&, DipPairRouting&, std::span<DipNetSlot>,
        std::span<DipPlacement>);
    void fractional_viewport(const DipPreamble&);
    void layer_stack(const DipPreamble&, const DipSettings&, std::span<const DipPlacement>);
    std::vector<DipLengthScope> length_rules(const DipPreamble&, const DipBoardLayout&, std::span<DipPlacement>,
        std::span<const DipNetSlot>, const Diagnostics& = {});
    void meanders(std::span<const DipNetSlot>, const DipPairRouting&);
    void mask_extensions(const DipSettings&, const DipPairRouting&, std::span<const DipPlacement>,
        std::span<const DipCachedDefinition>);
    void grid_and_clearance(const DipSettings&, std::span<const DipPlacement>);
    void global_markings(const DipPreamble&);
    void placed_geometry(const DipPlacement&);
    void placed_internal_connections(const DipPlacement&);
    void board_drawing_extensions(const DipBoardLayout&);
    void cached_geometry(std::span<const DipCachedDefinition>, const Diagnostics& = {});
    void display_extensions(const DipPreamble&, const DipSettings&, const DipPairRouting&, const Diagnostics& = {});
    void cached_pin_rotations(std::span<const DipCachedDefinition>);
    void teardrops(const DipPreamble&, std::span<const DipPlacement>, std::span<DipNetSlot>, const Diagnostics& = {});
    void project_extensions(const DipPreamble&, DipBoardLayout&, std::span<const DipPlacement>,
        std::span<const DipCachedDefinition>, const Diagnostics& = {});
    void suppliers(const DipBoardLayout&, std::span<const DipPlacement>, std::span<const DipCachedDefinition>);
    void resource_paths(const DipPreamble&, const DipBoardLayout&, std::span<const DipPlacement>,
        const DipCacheDirectory&, const Diagnostics& = {});
    void column_titles(const DipBoardLayout&);
    void recent_extensions(const DipPreamble&, const DipBoardLayout&, std::span<const DipPlacement>,
        std::span<const DipNetSlot>, const DipPairRouting&, std::span<const DipPourSlot>,
        std::span<const DipBoardDimension> dimensions, std::span<const DipCachedDefinition>);
    void require_end() const;
    void normalize_traces(std::span<DipNetSlot>, DipPairRouting&, const Diagnostics& = {});
    void bind_trace_endpoints(std::span<DipPlacement>, std::span<const DipNetSlot>, const DipPairRouting&,
        const Diagnostics& = {});
    void bind_differential_routes(const DipPreamble&, std::span<DipPlacement>, std::span<const DipNetSlot>,
        const DipPairRouting&, const Diagnostics& = {});
    void bind_footprint_dimensions(std::span<DipPlacement>, std::span<DipCachedDefinition>, PcbDimensionImport&);
    void bind_board_dimensions(const DipPreamble&, const DipBoardLayout&, std::span<const DipPlacement>,
        std::span<const DipNetSlot>, std::span<const DipPourSlot>, std::span<DipBoardDimension>, PcbDimensionImport&);
    void bind_design_checks(const DipPreamble&, const DipBoardLayout&, std::span<DipPlacement>,
        std::span<const DipNetSlot>, std::span<const DipPourSlot>, const DipPairRouting&,
        std::span<const DipLengthScope>, const DipSettings&, const Diagnostics& = {});
    void bind_route_groups(const DipBoardLayout&, std::span<const DipNetSlot>, const DipPairRouting&);
    void rebase_legacy_placements(std::span<const DipPlacement>, const Diagnostics& = {});
    void modernize_legacy_markings(const DipPreamble&, std::span<const DipPlacement>, const text::Layout&,
                                  const Diagnostics& = {});
    void modernize_thermal_spokes(const DipPreamble&, std::span<const DipPlacement>,
        std::span<const DipNetSlot>, std::span<const DipPourSlot>, const Diagnostics& = {});
    [[nodiscard]] int version() const noexcept { return version_; }
    [[nodiscard]] std::size_t empty_geometric_lines() const noexcept { return empty_geometric_lines_; }
    [[nodiscard]] std::size_t inactive_drawing_strokes() const noexcept { return inactive_drawing_strokes_; }
    [[nodiscard]] wire::Reader& cursor() noexcept { return input_; }
    [[nodiscard]] LibraryImport& rows() noexcept { return rows_; }

private:
    wire::Reader input_;
    const int version_;
    LibraryImport rows_;
    std::size_t empty_geometric_lines_{};
    std::size_t inactive_drawing_strokes_{};

    std::int64_t integer() { return input_.integer(); }
    std::int64_t color() { return input_.color(); }
    [[nodiscard]] bool unicode_text() const noexcept { return version_ >= 38; }
    std::u16string text();
    void outline(LibraryImport::Node board);
    std::vector<DipLayerSelection> copper_layers(LibraryImport::Node board);
    void hierarchy(DipPreamble&);
    void routing_rules(DipPreamble&);
    void layer_properties(LibraryImport::Node properties, const DipPreamble&, std::uint32_t count, bool uniform);
    void class_clearances(const DipPreamble&);
    DipPlacement placement(LibraryImport::Node components, const DipPreamble&, std::size_t& unavailable_blocks);
    void placed_pads(DipPlacement&, const DipPreamble&);
    std::vector<DipDrawingSlot> footprint_drawings(std::optional<LibraryImport::Node>, geometry::Point size,
        bool bottom, bool cached);
    std::vector<std::optional<LibraryImport::Node>> footprint_holes(std::optional<LibraryImport::Node>, bool cached);
    std::vector<BinaryDimension> footprint_dimensions(std::optional<LibraryImport::Node>, bool cached);
    void placed_model(std::optional<LibraryImport::Node> pattern);
    void bind_cache_links(const DipCacheDirectory&, std::span<const LibraryImport::Node> slots);
    DipCachedDefinition cached_definition(LibraryImport::Node slot, bool shares_primary_pads, const Diagnostics&);
    std::vector<std::optional<LibraryImport::Node>> cached_pads(LibraryImport::Node pattern);
    void cached_pins(LibraryImport::Node symbol);
    void cached_symbol_drawings(LibraryImport::Node symbol);
    DipNetSlot read_net(LibraryImport::Node nets, const DipPreamble&);
    // The later endpoint modes supersede the legacy flags from revision 41.
    void bind_memberships(std::span<DipNetSlot>, std::span<DipPlacement>);
    DipTraceSlot read_trace(std::optional<LibraryImport::Node> traces, const DipPreamble&);
    DipTraceSlot read_trace_points(std::optional<LibraryImport::Node> traces, std::string_view kind,
        const DipPreamble&, std::array<DipRouteEnd, 2>, bool selected, std::int64_t group, std::int64_t key, bool separate);
    std::vector<DipPairSlot> read_pairs(const DipPreamble&, std::span<const DipNetSlot>, bool removed);
    void extend_pair_sides(const DipPreamble&, const DipPairSlot&);
    void separate_traces(const DipPreamble&, DipPairSlot&, std::size_t side);
    std::vector<DipBoardDrawingSlot> board_drawings(const DipPreamble&, std::span<const DipNetSlot>);
    std::map<std::int64_t, LibraryImport::Node> board_groups(LibraryImport::Node board);
    LibraryImport::Node sheet_layout(LibraryImport::Node board);
    std::vector<DipTableSlot> board_tables(const DipPreamble&, const DipBoardLayout&);
    void bind_board_group(LibraryImport::Node, const std::map<std::int64_t, LibraryImport::Node>&, std::int64_t key);
    void bind_non_signal(const DipPreamble&, LibraryImport::Node, std::string_view type,
        std::int64_t key, std::int64_t family, std::int64_t active_family, std::int64_t fallback);
    LibraryImport::Node display_settings(const DipPreamble&, const DipBoardLayout&, LengthUnit fallback);
    void routing_settings(const DipPreamble&, LibraryImport::Node display);
    DipDrcSettings drc_settings(const DipPreamble&, std::string_view kind);
    void same_net_rules(const DipDrcSettings&);
    void pad_mask_states(std::optional<LibraryImport::Node>, std::string_view type, bool extended);
    void pad_shape_extensions(std::optional<LibraryImport::Node>, std::string_view type);
    void default_pad_extensions(std::optional<LibraryImport::Node>, std::string_view type);
    void drawing_text_extensions(std::optional<LibraryImport::Node>, std::string_view type);
    void footprint_drawing_extensions(const DipDrawingSlot&, std::string_view type);
    void model_extensions(std::optional<LibraryImport::Node> pattern);
    void teardrop_parameters(std::optional<LibraryImport::Node> owner);
    void panel_settings(LibraryImport::Node board);
    void shield_groups(const DipPreamble&, std::span<const DipPlacement>, std::span<const DipNetSlot>,
        const DipPairRouting&, std::span<const DipPourSlot>, std::span<const DipCachedDefinition>);
    void font_properties(const DipPreamble&, const DipBoardLayout&, std::span<const DipPlacement>,
        std::span<const DipBoardDimension>, std::span<const DipCachedDefinition>);
    std::vector<DipCheckSlot> check_results(const DipPreamble&, LibraryImport::Node drc);
};

void declare_board_dimension_attachments(RecordDefinition&);
void validate_radius_trace_boundary(const ValidationView&, const Record&);
void validate_dimension_vertex_collection(const ValidationView&, const Record&);
void declare_check_targets(RecordDefinition&);
void validate_unavailable_check_scope(const ValidationView&, const Record&);

} // namespace diptrace::detail
