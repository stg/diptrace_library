#pragma once

#include "xml_cached_symbol.hpp"
#include "xml_footprint_input.hpp"

#include <unordered_map>

namespace diptrace::detail {

// Embedded library data is parsed into the current PCB cache in the same
// transaction as the board. Style names only select definitions during import.
class PcbXmlLibrary final : public xml::Events {
public:
    using Node = LibraryImport::Node;
    struct PlacementTemplate { Node node; const XmlFootprintMemberOrdinals* members; };
    PcbXmlLibrary(XmlSource, LibraryImport&, Node board, LengthUnit, const Diagnostics&);
    void start(std::string_view, std::span<const xml::Attribute>, xml::Position) override;
    void end(std::string_view, xml::Position) override;
    void text(std::string_view, xml::Position) override;
    [[nodiscard]] bool complete() const { return complete_; }
    [[nodiscard]] PlacementTemplate placement_template(std::u16string_view, xml::Position, std::optional<std::int64_t> type);
    void finish();

private:
    enum class Tag { library, pattern_library, patterns, components, component, folders, folder, scalar };
    struct Frame { Tag tag; std::string name; XMLFields fields; xml::Position position; std::string text{}; };
    struct Resources { LibraryXMLResources components, patterns; };
    struct Pattern {
        Node node;
        XmlFootprintMemberOrdinals members;
        bool used = false, placed = false, supplies_placed_groups = false;
    };
    struct Slot { Node node; std::vector<XmlCachedVariant> variants{}; };
    using Pads = std::unordered_map<std::int64_t, Node>;

    static Resources read_resources(XmlSource, LibraryImport&, Node cache, LengthUnit, const Diagnostics&);
    [[nodiscard]] Pads attach_pattern(const XmlCachedVariant&);
    void finish_slot(const Slot&);
    void bind_pins(Node part, const Pads&, xml::Position);

    LibraryImport& rows_;
    const Diagnostics& diagnostics_;
    Node cache_, slots_, links_;
    Resources resources_;
    bool pattern_width_, component_width_;
    bool complete_ = false;
    std::size_t resource_depth_ = 0;
    std::vector<Frame> frames_;
    std::vector<Slot> parts_;
    std::map<std::u16string, Pattern, std::less<>> patterns_;
    std::set<std::u16string> used_styles_;
    std::optional<Node> patterns_collection_, folders_, current_pattern_;
    std::unique_ptr<XmlFootprintInput> footprint_;
    std::optional<XmlCachedSymbol> symbol_;
};

} // namespace diptrace::detail
