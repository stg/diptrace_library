#include "schematic_xml_topology.hpp"
#include "schematic_xml_placement.hpp"

namespace diptrace::detail {
namespace {

constexpr std::string_view wire_ends[]{"Pin", "Wire", "2", "Bus", "Free"};
constexpr std::string_view bus_ends[]{"Free", "Free", "Bus Wire", "3", "Bus Connector", "Free"};
constexpr std::string_view arrows[]{"None", "Forward", "Backward"};
// DCHXML does not carry the drawing's saved region index.
constexpr std::int64_t unassigned_region = -1;

std::int64_t choice(XMLFields& fields, std::string_view field, std::span<const std::string_view> names,
                    std::int64_t fallback) {
    if (const auto value = fields.take(field)) return value->choice(names);
    return fallback;
}

SavedWire::End endpoint(XMLFields& fields, bool bus, bool second) {
    const auto mode = second ? "Connected2" : "Connected1";
    const auto selection = fields.take(mode);
    // DCHXML uses one Free spelling for net wire ends. The native editor
    // reopens it as the ordinary disconnected endpoint.
    std::int64_t code = bus ? 0 : -1;
    if (selection) code = bus ? selection->choice(bus_ends) : selection->choice(wire_ends, "Free");
    return {code,
        fields.integer(second ? "Object2" : "Object1", -1), fields.integer(second ? "SubObject2" : "SubObject1", -1),
        fields.integer(second ? "Bus2" : "Bus1", -1)};
}

UnresolvedReference missing(std::int64_t key) { return {{{"Index", key}}}; }

} // namespace

SchematicXmlTopology::SchematicXmlTopology(LibraryImport& rows, const LengthScale& units, Node schematic,
        const KeyMap& sheets, const KeyMap& groups, const KeyMap& classes)
    : rows_(rows), units_(units), sheets_(sheets), groups_(groups), classes_(classes),
      nets_(rows_.child(schematic, "Nets").value()), buses_(rows_.child(schematic, "Buses").value()),
      connectors_(rows_.child(schematic, "PageConnectors").value()), pairs_(rows_.child(schematic, "DifferentialPairs").value()) {}

void SchematicXmlTopology::open_owner(bool bus) {
    if (bus) {
        const auto row = rows_.append("Bus", buses_, "Bus",
            {{"Name", u""}, {"Enabled", true}, {"Locked", false}, {"Region", unassigned_region}});
        owner_.emplace(Owner{true, row, rows_.append("BusWires", row, "Lines"), rows_.append("BusNets", row, "Nets"),
            rows_.append("BusNumbers", row, "Numbers")});
    } else {
        const auto row = rows_.append("Net", nets_, "Net");
        owner_.emplace(Owner{false, row, rows_.append("Wires", row, "Lines"), rows_.append("NetMembers", row, "Parts"), {}});
    }
}

void SchematicXmlTopology::close_owner(XMLFields& fields, xml::Position at) {
    auto& owner = *owner_;
    auto& routes = owner.bus ? saved_.buses : saved_.nets;
    auto& keys = owner.bus ? bus_keys_ : net_keys_;
    const auto ordinal = static_cast<std::int64_t>(routes.owners.size());
    const auto key = fields.integer("Id", ordinal);
    if (!keys.insert(key).second) throw xml::Error(at, owner.bus ? "duplicate XML bus Id" : "duplicate XML net Id");
    const auto type = owner.bus ? "Bus" : "Net";
    rows_.update(type, owner.object, {{"Name", fields.text("Name", u"")}, {"Enabled", fields.boolean("Enabled", true)},
        {"Locked", fields.boolean("Locked", false)}});
    if (!owner.bus) {
        rows_.update("Net", owner.object, {{"UniteByName", fields.boolean("UniteByName", false)},
            {"ConnectPinByName", fields.boolean("ConnectPinByName", false)}, {"HiddenId", fields.integer("HiddenId", ordinal)},
            {"CustomColor", fields.boolean("CustomColor", false)}, {"WireColor", fields.integer("WireColor", 0)},
            {"Global", fields.boolean("Global", false)}});
        selections_.push_back({owner.object, type, "Class", Domain::net_class, fields.integer("NetClass", 0), at});
    }
    for (std::size_t position = 0; position != owner.wires.size(); ++position) {
        for (const auto& end : owner.wires[position].ends)
            if (end.mode == (owner.bus ? 2 : 1) && end.owner >= 0 && end.owner != key)
                throw xml::Error(wire_positions_[position], "local XML wire attachment selects a different owner");
    }
    routes.keys.remember(key, routes.owners.size());
    routes.owners.push_back({owner.object, SavedRoutes{std::move(owner.wires)}});
    wire_positions_.clear();
    owner_.reset();
}

void SchematicXmlTopology::open_wire() {
    const auto bus = owner_->bus;
    std::vector<NamedValue> values{{"Region", unassigned_region}, {"Selected", false}};
    if (!bus) values.insert(values.end(), {{"Hidden", false}, {"CanUnhide", false}, {"Arrows", std::int64_t{0}}});
    const auto row = rows_.append(bus ? "BusWire" : "Wire", owner_->lines, "Line", values);
    wire_.emplace(Wire{SavedWire{row, 0, -1, {}, {}}, rows_.append("WirePoints", row, "Points")});
}

void SchematicXmlTopology::close_wire(XMLFields& fields, xml::Position at) {
    const auto bus = owner_->bus;
    auto& row = wire_->saved;
    row.key = fields.integer("Id", static_cast<std::int64_t>(owner_->wires.size()));
    if (!owner_->wire_keys.insert(row.key).second) throw xml::Error(at, "duplicate XML wire Id within its owner");
    row.ends = {endpoint(fields, bus, false), endpoint(fields, bus, true)};
    const auto type = bus ? "BusWire" : "Wire";
    rows_.update(type, row.object, {{"Selected", fields.boolean("Selected", false)}});
    if (!bus) rows_.update(type, row.object, {{"Hidden", fields.boolean("HiddenPower", false)},
        {"CanUnhide", fields.boolean("CanUnhide", false)}, {"Arrows", choice(fields, "Arrows", arrows, 0)}});
    location(row.object, type, fields, at);
    owner_->wires.push_back(std::move(row));
    wire_positions_.push_back(at);
    wire_.reset();
}

void SchematicXmlTopology::vertex(XMLFields& fields) {
    const auto point = units_.from_xml({fields.required("X").number(), fields.required("Y").number()});
    wire_->saved.points.push_back(rows_.append("WirePoint", wire_->vertices, "pt",
        {{"X", point.x}, {"Y", point.y}, {"Dir", fields.integer("Dir", 0)}}));
}

void SchematicXmlTopology::net_member(XMLFields& fields, xml::Position at) {
    const auto part = fields.required("Part").integer(), pin = fields.required("Pin").integer();
    const auto node = rows_.append("NetMember", owner_->members, "pt",
        {{"Pin", UnresolvedReference{{{"PartIndex", part}, {"PinIndex", pin}}}}});
    net_members_.push_back({node, part, pin, saved_.nets.owners.size(), at});
}

void SchematicXmlTopology::bus_member(XMLFields& fields, xml::Position at) {
    const auto key = fields.required("NetId").integer();
    const auto row = rows_.append("BusNet", owner_->members, "pt", {{"Net", missing(key)}});
    selections_.push_back({row, "BusNet", "Net", Domain::net, key, at});
    (void)rows_.append("BusNumber", owner_->numbers.value(), "pt", {{"Number", fields.required("ConnectionNumber").integer()}});
}

void SchematicXmlTopology::connector(XMLFields& fields, xml::Position at) {
    const auto key = fields.integer("Id", static_cast<std::int64_t>(saved_.connectors.size()));
    if (!connector_keys_.insert(key).second) throw xml::Error(at, "duplicate XML bus connector Id");
    const auto p = units_.from_xml({fields.number("X", 0.), fields.number("Y", 0.)});
    const auto row = rows_.append("PageConnector", connectors_, "PageConnector", {{"Name", fields.text("Name", u"")},
        {"X", p.x}, {"Y", p.y}, {"Enabled", fields.boolean("Enabled", true)}, {"Locked", fields.boolean("Locked", false)},
        {"Selected", fields.boolean("Selected", false)}, {"Connected", fields.boolean("Connected", false)},
        {"Region", unassigned_region}});
    location(row, "PageConnector", fields, at);
    saved_.connector_keys.remember(key, saved_.connectors.size());
    saved_.connectors.push_back({row, -1});
}

void SchematicXmlTopology::pair(XMLFields& fields, xml::Position at) {
    (void)fields.integer("Id", 0);
    const auto row = rows_.append("DifferentialPair", pairs_, "DifferentialPair", {{"Name", fields.text("Name", u"")},
        {"Enabled", true}, {"CustomColor", fields.boolean("CustomColor", false)}, {"WireColor", fields.integer("WireColor", 0)}});
    selections_.push_back({row, "DifferentialPair", "PositiveNet", Domain::net, fields.required("PosNet").integer(), at});
    selections_.push_back({row, "DifferentialPair", "NegativeNet", Domain::net, fields.required("NegNet").integer(), at});
    selections_.push_back({row, "DifferentialPair", "Class", Domain::net_class, fields.integer("NetClass", 0), at});
}

void SchematicXmlTopology::sheet_drawing(Node row, std::int64_t kind, XMLFields& fields, xml::Position at) {
    location(row, "SheetDrawing", fields, at, false);
    const auto net = fields.integer("NetId", -1), bus = fields.integer("BusId", -1);
    if (kind == 10 && (net >= 0 || bus >= 0)) saved_.labels.push_back({row, net, bus});
    else rows_.update("SheetDrawing", row, {{"NetLabelTarget", net}, {"BusLabelTarget", bus}});
}

void SchematicXmlTopology::location(Node row, std::string_view type, XMLFields& fields, xml::Position at, bool optional_sheet) {
    selections_.push_back({row, type, "Sheet", optional_sheet ? Domain::optional_sheet : Domain::sheet, fields.integer("Sheet", 0), at});
    const auto group = fields.integer("Group", -1);
    if (group >= 0) selections_.push_back({row, type, "GroupRef", Domain::group, group, at});
}

void SchematicXmlTopology::resolve(const Selection& row) {
    if (row.domain == Domain::optional_sheet && row.key == -1) return;
    if (row.domain == Domain::net_class && row.key < 0) {
        if (row.key != -1 || row.type != "Net") rows_.update(row.type, row.source, {{std::string(row.field), missing(row.key)}});
        return;
    }
    std::optional<Node> target;
    if (row.domain == Domain::net) target = net(row.key);
    else {
        const auto& keys = row.domain == Domain::group ? groups_ : row.domain == Domain::net_class ? classes_ : sheets_;
        if (const auto found = keys.find(row.key); found != keys.end()) target = found->second;
    }
    if (!target) throw xml::Error(row.at, "unresolved schematic XML selection: " + std::string(row.field));
    rows_.resolve(row.source, row.field, *target);
}

void SchematicXmlTopology::bind(SchematicXmlPlacement& placement, const Diagnostics& diagnostics) {
    for (const auto& selection : selections_) resolve(selection);
    for (const auto& member : net_members_) {
        auto* target = placement.pin(member.part, member.pin);
        if (!target) throw xml::Error(member.at, "unresolved XML net member pin");
        rows_.resolve(member.source, "Pin", target->node);
        target->membership.add(member.net);
    }
    placement.bind_nets(saved_.nets);
    saved_.bind(rows_, [&](std::int64_t part, std::int64_t pin) -> std::optional<Node> {
        const auto* target = placement.pin(part, pin);
        return target ? std::optional{target->node} : std::nullopt;
    }, false, "dchxml", &diagnostics);
}

} // namespace diptrace::detail
