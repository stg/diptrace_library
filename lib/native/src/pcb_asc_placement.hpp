#pragma once

#include "asc_field_output.hpp"
#include "pcb_asc_values.hpp"
#include "pcb_import_placement.hpp"
#include "pcb_import_dimensions.hpp"

#include <unordered_map>
#include <unordered_set>

namespace diptrace::detail { class PcbCachePadLayout; struct PcbPlacementConnections; }

namespace diptrace::detail::pcb_asc {

inline constexpr std::pair<std::u16string_view, std::u16string_view> pad_aliases[]{
    {u"Angle", u"PadAngle"}, {u"PadWidth", u"PadWidth_New"}, {u"PadHeight", u"PadHeight_New"},
    {u"PadShape", u"PadShape_New"}, {u"CustomSwell", u"CustomSwell_New"}, {u"CustomShrink", u"CustomShrink_New"},
    {u"TopMask_State", u"DisableTopMask"}, {u"BotMask_State", u"DisableBottomMask"},
    {u"TopPaste_State", u"DisableTopPaste"}, {u"BotPaste_State", u"DisableBottomPaste"},
};
inline constexpr std::pair<std::u16string_view, std::u16string_view> teardrop_fields[]{
    {u"Teardrop_PadVia", u"PadVia"}, {u"Teardrop_Smd", u"Smd"}, {u"Teardrop_Trace", u"Trace"},
    {u"Teardrop_TJunction", u"TJunc"}, {u"Teardrop_PadVia_Width", u"PadViaWidth"},
    {u"Teardrop_PadVia_Length", u"PadViaLength"}, {u"Teardrop_Smd_Width", u"SmdWidth"},
    {u"Teardrop_Smd_Length", u"SmdLength"}, {u"Teardrop_Trace_Length", u"TraceLength"},
    {u"Teardrop_TJunction_Length", u"TJuncLength"},
};
Fields take_teardrop_fields(Fields&);
void read_teardrop_fields(LibraryImport&, Node owner, Fields&);

struct SavedPad {
    Node pad;
    std::int64_t net;
};

class PlacedPads {
public:
    struct Placement { Node component, pattern; std::size_t begin, end; };

    void add(std::int64_t component, std::int64_t key, SavedPad);
    void add_placement(std::int64_t key, Placement, std::optional<LocalFootprint>);
    [[nodiscard]] bool has_component(std::int64_t key) const { return components_.contains(key); }
    SavedPad* find(std::int64_t component, std::int64_t key);
    [[nodiscard]] std::optional<Node> saved_check_hole(std::int64_t component, std::int64_t member) const;
    [[nodiscard]] std::optional<Node> dimension_target(PcbDimensionTarget, std::int64_t component, std::int64_t member) const;
    std::vector<SavedPad> rows;
    std::vector<Placement> placements;

private:
    std::optional<std::size_t> component_index(std::int64_t) const;
    std::map<std::pair<std::int64_t, std::int64_t>, std::optional<std::size_t>> keys_;
    std::unordered_map<std::int64_t, std::optional<std::size_t>> components_;
    std::vector<LocalFootprint> board_targets_;
};

class FootprintRows {
protected:
    explicit FootprintRows(LibraryImport& rows) : rows_(rows) {}
    void model(Node, std::optional<Reader>);
    void terminals(Node, std::optional<Reader>);
    void points(Node, std::optional<Reader>, std::string_view, std::u16string_view row = u"pt");
    void paste(Node, std::optional<Reader>, std::string_view);
    LibraryImport& rows_;
};

class PlacementInput : private FootprintRows {
public:
    PlacementInput(LibraryImport&, std::span<const Node> layers, std::span<const Node> vias, std::span<const Node> variants,
        const std::unordered_map<std::int64_t, Node>& groups, const PcbHierarchyBlocks&, const Diagnostics&);
    PlacedPads read(Node board, std::optional<Reader>, bool keep_footprints);

private:
    void component(Reader&, Node);
    void read_pads(Node, std::int64_t component, std::optional<Reader>, std::vector<Node>& matching_slots, LocalFootprint*);
    void read_drawings(Node, std::optional<Reader>, LocalFootprint*);
    void read_holes(Node, std::optional<Reader>, LocalFootprint*);
    void dimensions(Node, Reader, LocalFootprint&);
    void thermals(Node, std::optional<Reader>);
    void pad_layers(Node pad, std::optional<Reader>, std::string_view kind, std::string_view type);
    void user_fields(Node, std::optional<Reader>);
    void choices(Node, std::optional<Reader>);
    void classifications(Node, std::string_view kind, std::optional<Reader>);
    void internal_connections(Node, std::span<const Node>, std::optional<Reader>, std::optional<Reader>);
    void place_properties(Fields, Values& component, Values& pattern);
    void named(Fields, std::string_view type, Values&);
    void bind_layer(Node, std::int64_t, std::size_t);

    std::span<const Node> layers_, vias_, variants_;
    const std::unordered_map<std::int64_t, Node>& groups_;
    const PcbHierarchyBlocks& blocks_;
    const Diagnostics& diagnostics_;
    bool show_fiducials_ = true;
    bool keep_footprints_ = false;
    PlacedPads pads_;
    PcbDimensionImport imported_dimensions_;
    // Addresses are scoped to one active component until its local links resolve.
    std::unordered_map<std::int64_t, std::size_t> pad_slots_;
    std::unordered_map<std::u16string_view, const FieldDefinition*> component_fields_, pattern_fields_;
    std::size_t unavailable_blocks_ = 0, unavailable_variants_ = 0, inconsistent_policies_ = 0;
    bool normalized_objects_ = false;
};

class PlacementOutput : protected AscFieldOutput {
protected:
    using AscFieldOutput::AscFieldOutput;
    void placements(const Record& board);
    void teardrops(const Record& owner);
    void cached_component(const Record& slot);

private:
    struct CacheRows;
    void cached_symbol(const Record&, const Record& pattern, const PcbCachePadLayout&);
    void cached_footprint(const Record&, const Record& primary_symbol, const PcbCachePadLayout&);
    void cached_pad(const Record&, const Record& pattern, std::size_t key, const CacheRows& groups);
    void cached_drawing(const Record&, const Record& pattern, const CacheRows& groups);
    void cached_dimensions(const Record&, const CacheRows& groups, const CacheRows& shapes, const CacheRows& holes,
                           const PcbCachePadLayout&);
    void cached_user_fields(const Record&, bool symbol);
    CacheRows cached_groups(const Record&, std::string_view collection, std::string_view item);
    std::int64_t cached_group_key(const Record&, const CacheRows&);
    void cached_lines(const std::vector<Record>& lines);
    void component(const Record&, bool show_fiducials);
    void pad(const Record&, const Record& pattern, std::size_t key, std::int64_t connection, geometry::Point shift);
    void drawing(const Record&, const Record& pattern, geometry::Point shift);
    void hole(const Record&, geometry::Point shift);
    void dimensions(const Record& pattern, geometry::Point shift);
    void model(const Record& pattern, bool cached = false);
    void terminals(const Record&);
    void points(const Record&, std::string_view kind, std::string_view saved, std::string_view row = "pt",
                geometry::Point shift = {});
    void paste(const Record&, std::string_view kind);
    void classifications(const Record&, std::string_view kind, std::string_view row, std::string_view saved = {});
    void internal_connections(const Record&, const PcbPlacementConnections&);
    void owned_fields(const Record&, std::initializer_list<std::string_view> excluded,
        std::span<const std::pair<std::string_view, std::string_view>> aliases = {},
        std::span<const NamedValue> overrides = {});
};

} // namespace diptrace::detail::pcb_asc
