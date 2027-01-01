#pragma once

#include "xml_footprint_input.hpp"
#include "xml_cached_symbol.hpp"
#include "schematic_symbol_import.hpp"

namespace diptrace::detail {

enum class UnattachedPatternContext { ordinary, net_port, secondary };
[[nodiscard]] bool is_unattached_schematic_pattern(const Record&,
    UnattachedPatternContext = UnattachedPatternContext::ordinary);
void append_unattached_schematic_pad_slots(LibraryImport&, LibraryImport::Node pads);

// Decodes embedded symbol and footprint definitions for placement. The
// declared design-cache prefix also owns reusable document cache entries.
class SchematicXmlLibrary {
public:
    using Node = LibraryImport::Node;
    SchematicXmlLibrary(XmlSource, LibraryImport&, Node cache, LengthUnit, const Diagnostics&, bool current_defaults);
    [[nodiscard]] XmlFootprintInput* current_pattern() const { return current_.get(); }
    void open_pattern();
    void finish_pattern(xml::Position at);
    [[nodiscard]] XmlCachedSymbol* current_symbol() { return symbol_ ? &*symbol_ : nullptr; }
    void open_component();
    void finish_component(XMLFields& fields, xml::Position at);
    void open_symbol(xml::Position at);
    void finish_symbol();
    void folder(std::u16string name);
    void finish();
    struct Selection { Node definition; std::size_t index; std::optional<Node> primary_pattern; bool multipart; };
    [[nodiscard]] std::optional<Selection> definition(std::u16string_view style, std::int64_t variant) const;
    void record_placement(Selection, Node part, std::size_t cache_count);
    void bind_hierarchy(std::span<const Node> pages, const PlacedPartLookup& lookup);
    void finish_cache(std::size_t cache_count);

private:
    struct Resources { LibraryXMLResources components, patterns; };
    struct Pattern { Node node; bool used = false; };
    struct Component { std::size_t first_variant, count; };
    enum class DatasheetUse { unused, recoverable, independent };
    struct PlacementUse {
        DatasheetUse datasheet = DatasheetUse::unused;
        bool reconstructable = false;
        bool always_reconstructable = true;
        bool all_numbers_match = true;
    };
    static Resources read_resources(XmlSource, LibraryImport&, Node, LengthUnit, const Diagnostics&);
    void attach_footprint(const XmlCachedVariant& variant, bool secondary);
    void consolidate_placement_datasheets(std::size_t cache_count);
    void separate_component_styles(std::size_t cache_count);
    bool reconstructs_style(const XmlCachedVariant&, Node placement);
    std::vector<bool> reconstructable_multipart_styles(std::size_t cache_count);
    bool reconstructs_classification(Node symbol, Node placement);

    LibraryImport& rows_;
    Node cache_;
    const Diagnostics& diagnostics_;
    Resources resources_;
    bool pattern_width_, component_width_, current_defaults_;
    std::optional<Node> patterns_, pattern_, slot_;
    std::set<std::u16string> used_styles_;
    std::map<std::u16string, Pattern, std::less<>> pattern_keys_;
    std::map<std::u16string, Component, std::less<>> component_keys_;
    std::size_t first_variant_ = 0;
    std::vector<std::size_t> slot_starts_;
    std::vector<XmlCachedVariant> variants_;
    std::vector<PlacementUse> placement_uses_;
    std::vector<std::pair<Node, std::size_t>> multipart_placements_;
    std::unique_ptr<XmlFootprintInput> current_;
    std::optional<XmlCachedSymbol> symbol_;
};

} // namespace diptrace::detail
