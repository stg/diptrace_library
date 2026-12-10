#pragma once

#include "xml_footprint_input.hpp"
#include "xml_cached_symbol.hpp"
#include "schematic_symbol_import.hpp"

namespace diptrace::detail {

// Decodes the embedded symbol and footprint definitions into the schematic
// cache. Saved style names select those definitions during import.
class SchematicXmlLibrary {
public:
    using Node = LibraryImport::Node;
    SchematicXmlLibrary(XmlSource, LibraryImport&, Node cache, LengthUnit, const Diagnostics&);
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
    struct Selection { Node definition; std::size_t index; };
    [[nodiscard]] std::optional<Selection> definition(std::u16string_view style, std::int64_t variant) const;
    void record_placement(Selection, Node part);
    void consolidate_placement_datasheets(std::size_t cache_count);
    void bind_hierarchy(std::span<const Node> pages, const PlacedPartLookup& lookup);

private:
    struct Resources { LibraryXMLResources components, patterns; };
    struct Pattern { Node node; bool used = false; };
    struct Component { std::size_t first_variant, count; };
    enum class DatasheetUse { unused, matching, different };
    static Resources read_resources(XmlSource, LibraryImport&, Node, LengthUnit, const Diagnostics&);
    void attach_footprint(const XmlCachedVariant& variant);

    LibraryImport& rows_;
    Node cache_;
    const Diagnostics& diagnostics_;
    Resources resources_;
    bool pattern_width_, component_width_;
    std::optional<Node> patterns_, pattern_, slot_;
    std::set<std::u16string> used_styles_;
    std::map<std::u16string, Pattern, std::less<>> pattern_keys_;
    std::map<std::u16string, Component, std::less<>> component_keys_;
    std::size_t first_variant_ = 0;
    std::vector<std::size_t> slot_starts_;
    std::vector<XmlCachedVariant> variants_;
    std::vector<DatasheetUse> datasheet_uses_;
    std::unique_ptr<XmlFootprintInput> current_;
    std::optional<XmlCachedSymbol> symbol_;
};

} // namespace diptrace::detail
