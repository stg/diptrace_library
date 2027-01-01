#pragma once

#include "schematic_saved_routes.hpp"

#include <diptrace/conversion.hpp>
#include <diptrace/detail/dch_compatibility.hpp>
#include <diptrace/detail/library_import.hpp>
#include <diptrace/wire.hpp>

#include <array>
#include <unordered_map>

namespace diptrace::text { class Layout; }

namespace diptrace::detail {

struct DchLabelContext {
    std::int64_t font_size = 2;
    std::u16string_view font_name;
    const text::Layout* text_layout = nullptr;
};

// Old label choices survive only in the decoder until they are modernized.
struct DchLabelSlot {
    std::int32_t mode;
    std::int32_t alignment;
    std::u16string user_field;
};

struct DchPreamble {
    using Node = LibraryImport::Node;
    Node document;
    Node schematic;
    Node components;
    std::vector<Node> pages;
    std::vector<Node> net_classes;
    std::optional<std::array<DchLabelSlot, 2>> legacy_labels;
    std::uint32_t component_count;
};

struct DchPlacedLabel {
    std::int32_t mode = 0, alignment = 0, user_field = -1;
    double x = 0., y = 0.;
};

struct DchPinClaim {
    LibraryImport::Node pin;
    std::int32_t net_key;
    std::uint32_t ordinal;
};

struct DchPlacedSymbol {
    LibraryImport::Node part;
    std::int32_t component_key, group_key;
    std::vector<DchPinClaim> pin_claims;
    std::optional<std::array<DchPlacedLabel, 2>> legacy_labels;
};

struct DchFootprint {
    LibraryImport::Node pattern;
    // Physical-coordinate extensions contain no independent point counts.
    std::vector<std::uint32_t> drawing_vertices;
    struct DimensionLinks {
        LibraryImport::Node dimension;
        std::array<LibraryEndpoint, 2> endpoints;
        bool enabled;
    };
    std::vector<DimensionLinks> dimension_links;
};

struct DchCachedDefinition {
    LibraryImport::Node definition, symbol;
    DchFootprint footprint;
};

struct DchSavedKey {
    LibraryImport::Node object;
    std::int32_t key;
};

struct DchConnector {
    LibraryImport::Node object;
    std::int32_t key, group, bus_key;
};

struct DchSheetDrawing {
    LibraryImport::Node object;
    std::int32_t group;
};

struct DchTopology {
    std::vector<DchSavedKey> nets;
    std::vector<DchSavedKey> buses;
    std::unordered_map<std::int32_t, std::optional<LibraryImport::Node>> groups;
};

// One borrowed input and one transaction for the full schematic.
// Consumers of subsequent blocks continue with the same cursor and rows.
class DchInput {
public:
    explicit DchInput(std::span<const std::uint8_t> bytes, std::vector<DchCompatibilitySpan>* compatibility = nullptr,
                      DchFootprintLayouts* footprint_layouts = nullptr);
    [[nodiscard]] int version() const noexcept { return version_; }
    [[nodiscard]] wire::Reader& cursor() noexcept { return input_; }
    [[nodiscard]] LibraryImport& rows() noexcept { return rows_; }
    [[nodiscard]] std::u16string text();
    // Complete wire decode used before schematic-wide import modernization.
    [[nodiscard]] Document read_records(const Diagnostics& diagnostics = {}, const DchLabelContext& labels = {});
    [[nodiscard]] DchPreamble preamble(const Diagnostics& diagnostics = {});
    [[nodiscard]] DchPlacedSymbol placed_symbol(const DchPreamble& preamble);
    [[nodiscard]] DchFootprint placed_footprint(LibraryImport::Node part);
    [[nodiscard]] std::vector<DchConnector> page_connectors(const DchPreamble& preamble);
    [[nodiscard]] std::vector<DchSheetDrawing> sheet_drawings(const DchPreamble& preamble, const Diagnostics& diagnostics = {});
    [[nodiscard]] DchTopology topology(const DchPreamble& preamble, std::span<const DchPlacedSymbol> symbols,
        std::span<const DchConnector> connectors, std::span<const DchSheetDrawing> drawings,
        const Diagnostics* normalize = nullptr);
    void page_layouts(const DchPreamble& preamble);
    void tables(const DchPreamble& preamble, const DchTopology& topology);
    [[nodiscard]] LibraryImport::Node settings(const DchPreamble& preamble);
    void early_extensions(const DchPreamble& preamble, std::span<const DchPlacedSymbol> symbols);
    [[nodiscard]] std::vector<DchCachedDefinition> library_cache(const DchPreamble& preamble,
        const Diagnostics& diagnostics = {});
    void common_extensions(const DchPreamble& preamble, LibraryImport::Node settings, const DchTopology& topology,
        std::span<const DchPlacedSymbol> symbols, std::span<const DchCachedDefinition> definitions);
    void drawing_extensions(const DchPreamble& preamble, std::span<const DchFootprint> placed,
        std::span<const DchCachedDefinition> definitions);
    void project_extensions(const DchPreamble& preamble, LibraryImport::Node settings,
        std::span<const DchCachedDefinition> definitions, std::int64_t legacy_marking_size = 2);
    [[nodiscard]] LibraryImport::Node simulation(const DchPreamble& preamble, const DchTopology& topology,
        std::span<const DchPlacedSymbol> symbols);
    void recent_extensions(const DchPreamble& preamble, LibraryImport::Node settings, LibraryImport::Node simulator,
        const DchTopology& topology, std::span<const DchCachedDefinition> definitions);
    void modernize_labels(const DchPreamble& preamble, LibraryImport::Node settings,
        std::span<const DchPlacedSymbol> symbols, const DchLabelContext& context = {});
    void modernize_geometry(std::span<const DchPlacedSymbol> symbols,
        std::span<const DchCachedDefinition> definitions);
    void modernize_cache(const DchPreamble& preamble, std::span<const DchPlacedSymbol> symbols);
    void modernize_user_fields(const DchPreamble& head, std::span<const DchPlacedSymbol> symbols);
    void modernize_symbol_text(const DchPreamble& preamble, std::span<const DchPlacedSymbol> symbols);
    [[nodiscard]] Document finish_records();
    [[nodiscard]] Document finish_design(const DchPreamble& preamble, std::span<const DchPlacedSymbol> symbols,
                                         const Diagnostics& diagnostics = {});

private:
    void compatibility_field(DchCompatibilityField field, std::size_t begin) {
        if (compatibility_) compatibility_->push_back({field, begin, input_.position()});
    }

    void bind_hierarchy(const DchPreamble& preamble, std::span<const DchPlacedSymbol> symbols);

    static constexpr int differential_classes_since = 35;
    static constexpr int fractional_viewport_since = 36;
    static constexpr int drawing_extensions_since = 40;
    static constexpr int file_backed_pictures_since = 42;
    static constexpr int variable_paths_since = 45;
    void bind_sheet(LibraryImport::Node row, std::string_view type, const DchPreamble& head, std::int32_t slot);
    void bind_group(LibraryImport::Node row, std::string_view type, const DchTopology& topology, std::int32_t key);
    [[nodiscard]] bool unicode_text() const noexcept { return version_ >= 32; }
    void placed_pins(DchPlacedSymbol& symbol);
    void symbol_drawings(LibraryImport::Node part, bool placed);
    void shift_label_anchors(LibraryImport::Node part, geometry::Point center);
    [[nodiscard]] DchFootprint footprint_parameters(LibraryImport::Node owner, DchFootprintOffsets* layout);
    void footprint_user_fields(LibraryImport::Node pattern);
    void default_pad_points(LibraryImport::Node pattern);
    void footprint_pads(LibraryImport::Node pattern);
    void footprint_graphics(DchFootprint& footprint, DchFootprintOffsets* layout);
    void footprint_drawings(DchFootprint& footprint, geometry::Point size, DchFootprintOffsets* layout);
    void footprint_dimensions(DchFootprint& footprint);
    void bind_footprint_dimensions(const DchFootprint& footprint);
    void footprint_model(LibraryImport::Node pattern);
    void footprint_classification(LibraryImport::Node pattern);
    void component_classification(std::string_view type, LibraryImport::Node symbol);
    void classifications(LibraryImport::Node owner, std::string_view kind);
    void cached_pins(LibraryImport::Node symbol);
    void discard_obsolete_groups(std::size_t member_collections);
    [[nodiscard]] DchCachedDefinition cached_definition(LibraryImport::Node slot, DchFootprintOffsets* layout);
    void synthesize_definition(LibraryImport::Node slot, LibraryImport::Node part);
    void restore_cached_symbol_size(LibraryImport::Node symbol);
    void differential_pairs(const DchPreamble& preamble, const DchTopology& topology);
    [[nodiscard]] Tuple marking_values(unsigned integers, bool placed);
    void drawing_text_properties(std::string_view type, LibraryImport::Node shape);
    LibraryImport::Node drawing_groups(LibraryImport::Node owner, std::string_view collection);
    void extended_footprint(const DchFootprint& footprint, bool placed, DchFootprintOffsets* layout);
    void extended_symbol(LibraryImport::Node symbol, bool placed);
    void supplier(LibraryImport::Node symbol, bool placed);
    void advanced_simulation(LibraryImport::Node simulator);
    void recent_fonts(const DchPreamble& preamble, LibraryImport::Node settings,
        std::span<const DchCachedDefinition> definitions);
    std::vector<SavedWire> wires(const DchPreamble& preamble, LibraryImport::Node owner, bool bus);
    [[nodiscard]] std::int64_t integer() { return input_.integer(); }
    wire::Reader input_;
    int version_;
    LibraryImport rows_;
    std::vector<LibraryImport::Node> recovered_pin_pads_;
    std::vector<LibraryImport::Node> unavailable_pin_pads_;
    std::vector<DchCompatibilitySpan>* compatibility_;
    DchFootprintLayouts* footprint_layouts_;
};

} // namespace diptrace::detail
