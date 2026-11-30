#pragma once

#include "schematic_saved_routes.hpp"
#include <diptrace/detail/xml_fields.hpp>

#include <unordered_set>

namespace diptrace::detail {

class SchematicXmlPlacement;

// Public XML keys are temporary selectors, scoped by collection or route owner.
class SchematicXmlTopology {
public:
    using Node = LibraryImport::Node;
    using KeyMap = std::unordered_map<std::int64_t, Node>;

    SchematicXmlTopology(LibraryImport&, const LengthScale&, Node schematic, const KeyMap& sheets,
                         const KeyMap& groups, const KeyMap& classes);
    void open_owner(bool bus);
    void close_owner(XMLFields&, xml::Position);
    void open_wire();
    void close_wire(XMLFields&, xml::Position);
    void vertex(XMLFields&);
    void net_member(XMLFields&, xml::Position);
    void bus_member(XMLFields&, xml::Position);
    void connector(XMLFields&, xml::Position);
    void pair(XMLFields&, xml::Position);
    void sheet_drawing(Node, std::int64_t kind, XMLFields&, xml::Position);
    void bind(SchematicXmlPlacement&, const Diagnostics&);
    [[nodiscard]] std::optional<Node> net(std::int64_t key) const { return saved_.nets.target(key); }

private:
    enum class Domain { sheet, optional_sheet, group, net_class, net };
    struct Selection {
        Node source;
        std::string_view type, field;
        Domain domain;
        std::int64_t key;
        xml::Position at;
    };
    struct Member { Node source; std::int64_t part, pin; std::size_t net; xml::Position at; };
    struct Owner {
        bool bus;
        Node object, lines, members;
        std::optional<Node> numbers;
        std::unordered_set<std::int64_t> wire_keys{};
        std::vector<SavedWire> wires{};
    };
    struct Wire {
        SavedWire saved;
        Node vertices;
    };
    LibraryImport& rows_;
    const LengthScale& units_;
    const KeyMap &sheets_, &groups_, &classes_;
    Node nets_, buses_, connectors_, pairs_;
    std::optional<Owner> owner_;
    std::optional<Wire> wire_;
    std::vector<xml::Position> wire_positions_;
    SavedConnectivity saved_;
    std::unordered_set<std::int64_t> net_keys_, bus_keys_, connector_keys_;
    std::vector<Selection> selections_;
    std::vector<Member> net_members_;

    void location(Node, std::string_view type, XMLFields&, xml::Position, bool optional_sheet = true);
    void resolve(const Selection&);
};

} // namespace diptrace::detail
