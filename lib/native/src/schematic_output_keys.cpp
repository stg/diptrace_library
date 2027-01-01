#include "schematic_output_keys.hpp"
#include "schematic_output_records.hpp"

#include <diptrace/detail/library_output.hpp>
#include <diptrace/model.hpp>
#include <algorithm>
#include <unordered_set>

namespace diptrace::detail {
std::vector<Record> schematic_children(const Record& owner, std::string_view collection, std::string_view kind) {
    return owner.child_count(collection) ? owner.child(collection).children(kind) : std::vector<Record>{};
}

std::int64_t selector_integer(const UnresolvedReference& missing, std::string_view name) {
    for (const auto& field : missing.selector)
        if (field.name == name) return std::get<std::int64_t>(field.value);
    return -1;
}

std::int64_t output_key(const OutputKeys& keys, const Value& selection, std::string_view selector, std::int64_t fallback) {
    if (const auto* target = std::get_if<Record>(&selection)) return keys.at(*target);
    if (const auto* missing = std::get_if<UnresolvedReference>(&selection)) return selector_integer(*missing, selector);
    return fallback;
}

std::int64_t output_ordinal(const Record& record, std::string_view binding, std::string_view field,
                            std::size_t size, std::string_view format) {
    const auto encoded = record.integer(field);
    if (encoded >= 0 && static_cast<std::uint64_t>(encoded) < size
            && std::holds_alternative<UnresolvedReference>(record.get(binding)))
        throw ReferenceError(std::string(format) + " cannot keep an unavailable ordinal at " + record.path() + '/' + std::string(binding));
    return encoded;
}

SchematicSourcePadKeys schematic_source_pad_keys(std::span<const Record> pads) {
    SchematicSourcePadKeys keys;
    for (const auto& pad : pads)
        if (pad.has("Id")) keys.emplace(pad.integer("Id"), pad.ordinal());
    if (keys.empty()) {
        for (std::size_t ordinal = 1; ordinal + 1 < pads.size(); ++ordinal)
            keys.emplace(static_cast<std::int64_t>(ordinal), ordinal);
    }
    return keys;
}

std::int64_t output_pin_number(const Record& pin, const SchematicKeyPlan& keys, bool* unbound_pad) {
    if (unbound_pad) *unbound_pad = false;
    if (const auto repaired = keys.repaired_connector(pin)) return keys.parts.at(*repaired);
    const auto connector = pin.get("Connector");
    if (const auto* port = std::get_if<Record>(&connector)) return keys.parts.at(*port);
    if (const auto number = keys.replacement_pad_number(pin)) return *number;
    const auto pad = pin.get("Pad");
    if (const auto* target = std::get_if<Record>(&pad)) return keys.ordinal(*target);
    const auto number = pin.integer("Number");
    if (unbound_pad) *unbound_pad = number >= 0;
    return number;
}

bool selects_interior_schematic_pad(std::int64_t number, std::size_t pad_count) noexcept {
    return number > 0 && pad_count > 2 && static_cast<std::uint64_t>(number) < pad_count - 1;
}

std::int64_t output_unavailable_pad_number(const Record& pin, std::int64_t number, std::size_t pad_count,
                                           const ExportNotices& notices) {
    if (!selects_interior_schematic_pad(number, pad_count)) return number;
    notices.add("unresolved-pad-assignment", "An unavailable pin pad key would select another pad in this format.",
        pin, "The exported pin is unassigned. The source selector is retained in memory.");
    return -1;
}

std::int64_t output_hierarchy_page(const Record& part, const SchematicKeyPlan& keys, std::size_t pages, std::string_view format) {
    if (const auto projected = keys.projected_hierarchy_page(part)) return keys.ordinal(*projected);
    return output_ordinal(part, "HierarchyPage", "Number1", pages, format);
}

std::int64_t output_page_hidden_id(const Record& part, const SchematicKeyPlan& keys) {
    const auto current = part.get("PageHiddenId", Null{});
    const auto* id = std::get_if<std::int64_t>(&current);
    if (!id && !std::holds_alternative<Null>(current))
        throw std::invalid_argument("schematic page identity requires an integer");
    if (const auto projected = keys.projected_hierarchy_page(part)) {
        const auto link = part.get("HierarchyPage");
        const auto* page = std::get_if<Record>(&link);
        if (!id || (page ? *id == page->integer("PageHiddenId") : *id == 0))
            return projected->integer("PageHiddenId");
    }
    return id ? *id : 0;
}

WireSelectors output_wire_end(const Record& wire, bool first, bool bus, const SchematicKeyPlan& keys) {
    const auto endpoint = wire.get(first ? "Endpoint1" : "Endpoint2");
    if (const auto* missing = std::get_if<UnresolvedReference>(&endpoint))
        return {selector_integer(*missing, "Mode"), selector_integer(*missing, "Object"),
                selector_integer(*missing, "Point"), selector_integer(*missing, "Owner")};
    const auto* target = std::get_if<Record>(&endpoint);
    if (!target)
        return {wire.integer(first ? "ConnectMode1" : "ConnectMode2"), -1, -1, -1};
    if (target->type() == "Pin")
        return {0, keys.parts.at(*target->parent()->parent()), keys.ordinal(*target), -1};
    if (target->type() == "PageConnector") return {4, keys.connectors.at(*target), -1, -1};
    const auto host = *target->parent()->parent();
    const auto owner = *host.parent()->parent();
    const auto start = *wire.target(first ? "SegmentStart1" : "SegmentStart2");
    const auto other_bus = host.type() == "BusWire";
    return {bus ? 2 : other_bus ? 3 : 1, keys.wires.at(host),
        static_cast<std::int64_t>(std::max(start.ordinal(), target->ordinal())),
        (other_bus ? keys.buses : keys.nets).at(owner)};
}

RouteSelection output_active_route(const Record& owner, const SchematicKeyPlan& keys, std::string_view format) {
    const auto selection = owner.get("ActiveRoute");
    if (const auto* target = std::get_if<Record>(&selection)) {
        const bool vertex = target->type() == "WirePoint";
        const auto wire = vertex ? *target->parent()->parent() : *target;
        const auto point = vertex ? static_cast<std::int64_t>(target->ordinal())
            : optional_integer(owner, "UnavailableActivePoint", -1);
        if (!vertex && point >= 0 && wire.child_count("Points")
                && static_cast<std::uint64_t>(point) < wire.child("Points").child_count("pt"))
            throw ReferenceError(std::string(format) + " cannot keep an unavailable active point at " + owner.path());
        return {keys.wires.at(wire), point};
    }
    return {output_key(keys.wires, selection, "Line"), output_key(keys.wires, selection, "Point")};
}

PartPinSelection output_net_member(const Record& member, const SchematicKeyPlan& keys) {
    const auto pin = member.get("Pin");
    if (const auto* target = std::get_if<Record>(&pin))
        return {keys.parts.at(*target->parent()->parent()), keys.ordinal(*target)};
    return {output_key(keys.parts, pin, "PartIndex"), member.integer("PinIndex")};
}

SignalSelection output_signal(const Record& signal, const SchematicKeyPlan& keys) {
    const auto selection = signal.get("SignalTarget");
    if (const auto* target = std::get_if<Record>(&selection)) {
        const auto net = target->type() == "Net";
        return {net ? 1 : 0, (net ? keys.nets : keys.parts).at(*target)};
    }
    if (const auto* missing = std::get_if<UnresolvedReference>(&selection))
        return {selector_integer(*missing, "Type"), selector_integer(*missing, "Index")};
    return {0, -1};
}

namespace {
using Reserved = std::unordered_set<std::int64_t>;
using LocalReservations = std::unordered_map<Record, Reserved, RecordHash>;
using ConnectorClaims = std::unordered_map<std::int64_t, std::vector<std::u16string>>;

void reserve(Reserved& values, std::int64_t key) {
    if (key >= 0) values.insert(key);
}
void reserve(Reserved& values, const Value& selection, std::string_view selector = "Index") {
    if (const auto* missing = std::get_if<UnresolvedReference>(&selection))
        reserve(values, selector_integer(*missing, selector));
}
void reserve(LocalReservations& values, const Record& owner, std::int64_t key) {
    if (key >= 0) values[owner].insert(key);
}

bool would_bind_connector(const ConnectorClaims* claims, const Record& part, std::int64_t key) {
    if (!claims) return false;
    const auto found = claims->find(key);
    return found != claims->end() && part.integer("PartType") == 3
        && std::ranges::find(found->second, part.text("RefDes")) != found->second.end();
}

void assign(OutputKeys& keys, std::span<const Record> order, const Reserved& reserved,
            const ConnectorClaims* connectors = nullptr) {
    std::int64_t key = 0;
    for (const auto& record : order) {
        while (reserved.contains(key) || would_bind_connector(connectors, record, key)) ++key;
        keys.emplace(record, key++);
    }
}
}

std::int64_t SchematicKeyPlan::ordinal(const Record& row) const {
    return static_cast<std::int64_t>(records_ ? records_->ordinal(row) : row.ordinal());
}

std::optional<std::int64_t> SchematicKeyPlan::replacement_pad_number(const Record& pin) const {
    return records_ ? records_->replacement_pad_number(pin) : std::nullopt;
}

std::optional<Record> SchematicKeyPlan::repaired_connector(const Record& pin) const {
    const auto found = repaired_connectors_.find(pin);
    return found != repaired_connectors_.end() ? std::optional{found->second} : std::nullopt;
}

std::optional<Record> SchematicKeyPlan::projected_hierarchy_page(const Record& part) const {
    const auto found = hierarchy_pages_.find(part);
    return found != hierarchy_pages_.end() ? std::optional{found->second} : std::nullopt;
}

SchematicKeyPlan::SchematicKeyPlan(const Record& schematic, const SchematicOutputRecords* records,
                                   const ExportNotices* notices, bool include_component_styles) : records_(records) {
    const auto children = [records](const Record& owner, std::string_view collection, std::string_view kind) {
        return records ? records->children(owner, collection, kind) : schematic_children(owner, collection, kind);
    };
    const auto placed = children(schematic, "Components", "Part");
    const auto net_rows = children(schematic, "Nets", "Net");
    const auto bus_rows = children(schematic, "Buses", "Bus");
    const auto connector_rows = children(schematic, "PageConnectors", "PageConnector");
    const auto group_rows = children(schematic, "Groups", "Group");
    Reserved part_keys, net_keys, bus_keys, connector_keys, group_keys;
    LocalReservations route_keys;
    ConnectorClaims connector_claims;
    // A name-only association is usable only when it identifies one retained
    // enabled connector. Existing live associations remain authoritative.
    std::unordered_map<std::u16string, std::optional<Record>> named_connectors;
    for (const auto& part : placed) {
        if (part.integer("PartType") != 3 || !part.boolean("Enabled")) continue;
        auto [entry, inserted] = named_connectors.try_emplace(part.text("RefDes"), part);
        if (!inserted) entry->second.reset();
    }

    const auto hierarchy = [&](const Record& part, bool placed_part) {
        if (!part.boolean("Enabled") || part.integer("PartType") != 4) return;
        std::optional<Record> page;
        for (const auto& pin : children(part, "Pins", "Pin")) {
            if (!pin.boolean("Enabled")) continue;
            auto connector = pin.get("Connector");
            if (!std::holds_alternative<Record>(connector)) {
                auto label = pin.get("StringNumber", Null{});
                auto* signature = std::get_if<std::u16string>(&label);
                if (placed_part && signature) {
                    const auto found = named_connectors.find(*signature);
                    if (found != named_connectors.end() && found->second) {
                        connector = *found->second;
                        repaired_connectors_.emplace(pin, *found->second);
                        if (notices) notices->add("hierarchy-connector-selection", "A hierarchy pin selects its uniquely named connector.",
                            pin, "The current pin selector stays in the model.", Severity::info);
                    }
                }
                const auto key = pin.integer("Number");
                if (key >= 0 && !std::holds_alternative<Record>(connector))
                    connector_claims[key].push_back(signature ? std::move(*signature) : std::u16string{});
            }
            if (placed_part && !page)
                if (const auto* port = std::get_if<Record>(&connector)) {
                    const auto sheet = port->get("Sheet");
                    if (const auto* available = std::get_if<Record>(&sheet)) page = *available;
                }
        }
        if (!page) return;
        const auto original = part.get("HierarchyPage");
        if (const auto* current = std::get_if<Record>(&original); current && *current == *page) return;
        hierarchy_pages_.emplace(part, *page);
        if (notices) notices->add("hierarchy-page-selection", "The first connected hierarchy pin supplies the saved child sheet.",
            part, "The current sheet selection stays in the model.",
            std::holds_alternative<Record>(original) ? Severity::warning : Severity::info);
    };

    for (const auto& part : placed) {
        reserve(group_keys, part.get("GroupRef"));
        hierarchy(part, true);
        for (const auto& pin : children(part, "Pins", "Pin"))
            reserve(net_keys, pin.get("UnconfirmedNet"));
    }
    if (schematic.child_count("CacheLib")) {
        const auto cache = schematic.child("CacheLib");
        const auto cached_hierarchy = [&](std::string_view collection) {
            for (const auto& slot : schematic_children(cache, collection, "Slot"))
                for (const auto& definition : slot.children("Definition"))
                    if (definition.child_count("Part")) hierarchy(definition.child("Part"), false);
        };
        cached_hierarchy("Slots");
        if (include_component_styles) cached_hierarchy("ComponentStyles");
    }
    for (const auto& connector : connector_rows) {
        reserve(group_keys, connector.get("GroupRef"));
        reserve(bus_keys, connector.get("UnattachedBus"));
    }
    for (const auto& shape : children(schematic, "Shapes", "Shape")) {
        reserve(group_keys, shape.get("GroupRef"));
        reserve(net_keys, shape.get("NetLabelTarget"));
        reserve(bus_keys, shape.get("BusLabelTarget"));
    }
    for (const auto& table : children(schematic, "Tables", "Table"))
        reserve(group_keys, table.get("GroupRef"));
    for (const auto& pair : schematic_children(schematic, "DifferentialPairs", "DifferentialPair")) {
        reserve(net_keys, pair.get("PositiveNet"));
        reserve(net_keys, pair.get("NegativeNet"));
    }
    if (schematic.child_count("ssimulator")) {
        const auto simulator = schematic.child("ssimulator");
        reserve(net_keys, simulator.get("GroundNet"));
        for (const auto& signal : schematic_children(simulator, "signals", "signal")) {
            const auto selection = signal.get("SignalTarget");
            if (const auto* missing = std::get_if<UnresolvedReference>(&selection)) {
                const auto kind = selector_integer(*missing, "Type");
                if (kind == 0 || kind == 1) reserve(kind == 0 ? part_keys : net_keys, selector_integer(*missing, "Index"));
            }
        }
    }

    const auto reserve_routes = [&](const Record& owner, bool bus) {
        const auto active = owner.get("ActiveRoute");
        if (const auto* missing = std::get_if<UnresolvedReference>(&active))
            reserve(route_keys, owner, selector_integer(*missing, "Line"));
        for (const auto& wire : schematic_children(owner, "Lines", "Line")) {
            reserve(group_keys, wire.get("GroupRef"));
            for (const auto name : {"Endpoint1", "Endpoint2"}) {
                const auto selection = wire.get(name);
                const auto* missing = std::get_if<UnresolvedReference>(&selection);
                if (!missing) continue;
                const auto mode = selector_integer(*missing, "Mode");
                const auto object = selector_integer(*missing, "Object");
                if (mode == (bus ? 2 : 1)) reserve(route_keys, owner, object);
                else if (bus && mode == 4) reserve(connector_keys, object);
                else if (!bus && mode == 0) reserve(part_keys, object);
                else if (!bus && mode == 3) reserve(bus_keys, selector_integer(*missing, "Owner"));
            }
        }
    };
    for (const auto& net : net_rows) {
        reserve_routes(net, false);
        for (const auto& member : schematic_children(net, "Parts", "pt"))
            reserve(part_keys, member.get("Pin"), "PartIndex");
    }
    for (const auto& bus : bus_rows) {
        reserve_routes(bus, true);
        for (const auto& entry : schematic_children(bus, "Nets", "pt"))
            reserve(net_keys, entry.get("Net"));
    }

    parts.reserve(placed.size());
    nets.reserve(net_rows.size());
    buses.reserve(bus_rows.size());
    connectors.reserve(connector_rows.size());
    groups.reserve(group_rows.size());
    assign(parts, placed, part_keys, &connector_claims);
    assign(nets, net_rows, net_keys);
    assign(buses, bus_rows, bus_keys);
    assign(connectors, connector_rows, connector_keys);
    assign(groups, group_rows, group_keys);
    const Reserved empty;
    for (const auto& collection : {&net_rows, &bus_rows})
        for (const auto& owner : *collection) {
            const auto reserved = route_keys.find(owner);
            assign(wires, schematic_children(owner, "Lines", "Line"), reserved == route_keys.end() ? empty : reserved->second);
        }
}

} // namespace diptrace::detail
