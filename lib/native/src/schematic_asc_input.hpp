#pragma once

#include "schematic_saved_routes.hpp"

#include <diptrace/asc.hpp>

namespace diptrace::detail::schematic_asc {

using asc::Reader;
using Node = LibraryImport::Node;
using Fields = std::map<std::u16string_view, Reader>;
using Values = std::vector<NamedValue>;

Fields index_fields(Reader&, std::u16string_view stop_before = {});
std::optional<Reader> take(Fields&, std::u16string_view name);
Reader require(Fields&, std::u16string_view name, const Reader& owner);
void rename_field(Fields&, std::u16string_view source, std::u16string_view target);
std::int64_t integer(Fields&, std::u16string_view name, std::int64_t fallback = -1);
double number(Reader&);
std::u16string text(Fields&, std::u16string_view name);
std::optional<Reader> drawing_text(Fields&, const Reader& owner);
UnresolvedReference unresolved(std::int64_t key);

class Input {
public:
    explicit Input(const Diagnostics&);
    Document read_sections(Reader input, bool normalize = false);

private:
    void named(std::string_view type, Fields fields, Values& values);
    Values positional(Reader&, std::string_view type, std::initializer_list<std::string_view> names);
    void pages(Reader, Node schematic);
    void net_classes(Reader, Node schematic);
    void global_user_fields(Reader, Node schematic);
    void project_paths(Reader, Node schematic, bool folders);
    void groups(Reader, Node schematic);
    void page_connectors(Reader, Node schematic);
    void drawings(Reader, Node schematic);
    std::size_t drawing_points(Node, std::optional<Reader>, bool anchor_only);
    void drawing_lines(Node, std::optional<Reader>, std::u16string_view fallback);
    void tables(Reader, Node schematic);
    std::size_t table_axis(Reader, Node table, bool column);
    void table_cell(Reader&, Node cells, std::size_t rows, std::size_t index);
    void bind_layout(Node, std::string_view type, std::int64_t page, std::int64_t group);

    struct PlacedPin { Node object; std::int64_t net; SavedPinMembership membership; };
    struct PlacedSymbol { Node object; std::vector<PlacedPin> pins; };

    void placed_symbols(Reader, Node schematic);
    std::vector<PlacedPin> placed_pins(Reader, Node part);
    void symbol_drawings(Reader, Node part, std::span<const Node> groups = {}, bool cached = false);
    void symbol_user_fields(Reader, Node part);
    void model_body(Reader, Node part);
    void classifications(Reader, Node part);
    void suppliers(Reader, Node part);
    [[nodiscard]] PlacedPin* placed_pin(std::int64_t part, std::int64_t pin);
    void bind_pin_net_claims();
    void bind_pin_pads(Node part, Node pattern, bool placed);
    void cache(Reader, Node schematic);
    void cache_links(Reader, Node schematic);
    void simulation(Reader, Node schematic);
    void simulation_signals(Reader, Node simulator);
    void simulation_arguments(Reader, Node simulator, std::string_view type, std::string_view kind,
                              std::span<const std::string_view> names);
    Node cached_part(Reader, Node definition);
    void cached_pins(Reader, Node part, std::span<const Node> groups);
    std::vector<Node> local_groups(Reader, Node owner, std::string_view kind);
    Node footprint(Reader, Node owner, bool cached = false);
    void footprint_pads(Reader, Node pattern, LocalFootprint&, std::span<const Node> groups, bool cached);
    void footprint_drawings(Reader, Node pattern, LocalFootprint&, std::span<const Node> groups);
    void footprint_holes(Reader, Node pattern, LocalFootprint&, std::span<const Node> groups);
    void footprint_dimensions(Reader, Node pattern, const LocalFootprint&, std::span<const Node> groups);
    void footprint_model(Reader, Node pattern);
    void footprint_points(Node, std::string_view kind, std::optional<Reader>, bool counted = false);
    void footprint_terminals(Reader, Node);
    void paste_segments(Node, std::string_view kind, std::optional<Reader>);
    void footprint_drawing_lines(Node, std::optional<Reader> lines, std::optional<Reader> alternate,
                                 std::optional<std::u16string_view> fallback);
    void category_rows(Reader, Node, std::string_view kind, std::u16string_view tag);
    void route_owners(Reader, Node schematic, bool bus);
    std::vector<SavedWire> wires(Reader, Node owner, bool bus);
    void net_members(Reader, Node owner, std::size_t net_index);
    void bus_members(Reader, Node owner, bool numbers);
    void differential_pairs(Reader, Node schematic);

    LibraryImport rows_;
    const Diagnostics& diagnostics_;
    std::vector<Node> pages_, net_classes_;
    std::unordered_map<std::int64_t, std::optional<Node>> groups_;
    SavedConnectivity connectivity_;
    SavedRouteKeys part_keys_;
    std::vector<PlacedSymbol> parts_;
    std::vector<Node> unavailable_pin_pads_;
};

void bind_local_group(LibraryImport&, Node, std::string_view type, std::span<const Node> groups,
                      std::int64_t key, bool interior = true);

} // namespace diptrace::detail::schematic_asc
