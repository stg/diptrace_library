#pragma once

#include "schematic_saved_routes.hpp"
#include <diptrace/detail/xml_fields.hpp>
#include <diptrace/units.hpp>

namespace diptrace::detail {

class SchematicXmlLibrary;
struct XMLClassification;

class SchematicXmlPlacement {
public:
    using Node = LibraryImport::Node;
    using KeyMap = std::unordered_map<std::int64_t, Node>;
    struct Pin {
        Node node;
        std::int64_t net_key;
        SavedPinMembership membership{};
    };

    SchematicXmlPlacement(LibraryImport& rows, LengthScale units, Node collection, bool current_defaults)
        : rows_(rows), units_(units), collection_(collection), current_defaults_(current_defaults) {}

    void open(xml::Position at);
    void close(XMLFields&);
    void path(XMLFields&);
    void marking(std::string_view field, XMLFields&);
    void user_field(XMLFields&);
    void category(XMLFields&);
    void classification(XMLClassification value);
    void pin_override(XMLFields&);

    void bind(SchematicXmlLibrary* library, const KeyMap& sheets, const KeyMap& groups, std::span<const Node> pages,
              std::size_t cache_count);
    void bind_nets(const SavedRouteCollection& nets);
    [[nodiscard]] std::optional<Node> part(std::int64_t key) const;
    [[nodiscard]] Pin* pin(std::int64_t part_key, std::int64_t index);

private:
    struct PinOverride { std::int64_t net_key; bool no_connect; };
    struct Entry {
        Node node, users, categories;
        xml::Position at;
        std::u16string style{};
        std::int64_t variant = 0, sheet = 0, group = -1;
        std::optional<std::int64_t> block_id{};
        int turns = 0;
        std::vector<std::string_view> inherited{};
        std::vector<PinOverride> overrides{};
        std::vector<Pin> pins{};
    };

    void instantiate(Entry&, Node definition, std::optional<Node> primary_pattern);
    void instantiate_pins(Entry&, Node symbol, const std::vector<Node>& pads, bool shared_pattern);
    void instantiate_drawings(Entry&, Node symbol);

    LibraryImport& rows_;
    LengthScale units_;
    Node collection_;
    bool current_defaults_;
    std::vector<Entry> entries_;
    std::unordered_map<std::int64_t, std::size_t> keys_;
};

} // namespace diptrace::detail
