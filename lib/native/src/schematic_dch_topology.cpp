#include "schematic_dch_input.hpp"
#include "schematic_schema.hpp"

#include <algorithm>
#include <unordered_map>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;
using KeyIndex = SavedRouteKeys;

UnresolvedReference unresolved_index(std::int32_t key) {
    return {{{"Index", std::int64_t{key}}}};
}

struct ComponentPins {
    std::vector<Node> pins;
    std::vector<SavedPinMembership> memberships;
};

}

void DchInput::bind_group(Node row, std::string_view type, const DchTopology& topology, std::int32_t key) {
    if (const auto found = topology.groups.find(key); found != topology.groups.end() && found->second)
        rows_.resolve(row, "GroupRef", *found->second);
    else if (key != -1)
        rows_.update(type, row, {{"GroupRef", unresolved_index(key)}});
}

void DchInput::differential_pairs(const DchPreamble& head, const DchTopology& topology) {
    const auto collection = rows_.append("DifferentialPairs", head.schematic, "DifferentialPairs");
    if (version_ < differential_classes_since) return;
    for (const auto net_class : head.net_classes)
        rows_.update("NetClass", net_class, {{"DifClearance", input_.number()},
            {"MaxUncoupledLength", input_.number()}, {"Tolerance", input_.number()},
            {"Phase", input_.number()}, {"Phase_ErrorLength", input_.number()}});
    const auto count = input_.count("differential pairs");
    if (!count) return;
    KeyIndex net_keys;
    for (std::size_t i = 0; i != topology.nets.size(); ++i) net_keys.remember(topology.nets[i].key, i);
    for (std::uint32_t i = 0; i != count; ++i) {
        const auto enabled = input_.boolean();
        auto name = text();
        const auto positive = input_.integer(), negative = input_.integer(), net_class = input_.integer();
        const auto pair = rows_.append("DifferentialPair", collection, "DifferentialPair",
            {{"Enabled", enabled}, {"Name", std::move(name)}, {"CustomColor", input_.boolean()},
             {"WireColor", std::int64_t{input_.color()}}});
        for (const auto& [field, key] : {std::pair{"PositiveNet", positive}, {"NegativeNet", negative}}) {
            if (const auto target = net_keys.find(key))
                rows_.resolve(pair, field, topology.nets[*target].object);
            else if (key != -1)
                rows_.update("DifferentialPair", pair, {{field, unresolved_index(key)}});
        }
        if (net_class >= 0 && static_cast<std::size_t>(net_class) < head.net_classes.size())
            rows_.resolve(pair, "Class", head.net_classes[static_cast<std::size_t>(net_class)]);
        else if (net_class != -1)
            rows_.update("DifferentialPair", pair, {{"Class", unresolved_index(net_class)}});
    }
}

DchTopology DchInput::topology(const DchPreamble& head, std::span<const DchPlacedSymbol> symbols,
        std::span<const DchConnector> connectors, std::span<const DchSheetDrawing> drawings, const Diagnostics* normalize) {
    KeyIndex parts;
    std::vector<ComponentPins> pin_rows;
    pin_rows.reserve(symbols.size());
    for (const auto& symbol : symbols) {
        parts.remember(symbol.component_key, pin_rows.size());
        auto pins = rows_.children(rows_.child(symbol.part, "Pins").value(), "Pin");
        std::vector<SavedPinMembership> memberships(pins.size());
        pin_rows.push_back({std::move(pins), std::move(memberships)});
    }
    DchTopology result;
    SavedConnectivity saved;
    auto& saved_nets = saved.nets.keys;
    const auto nets = rows_.append("Nets", head.schematic, "Nets");
    for (auto count = input_.count("nets"); count; --count) {
        const auto enabled = input_.boolean();
        (void)input_.boolean(); // Obsolete selection slot.
        const auto unite = input_.boolean(), connect_by_name = input_.boolean();
        const auto active_line = input_.integer(), active_point = input_.integer();
        const auto key = input_.integer();
        (void)input_.integer(); // Compatibility slot.
        auto name = text();
        const auto width = input_.number(), clearance = input_.number();
        const auto class_key = input_.integer();
        const auto net = rows_.append("Net", nets, "Net", {{"Enabled", enabled}, {"UniteByName", unite},
            {"ConnectPinByName", connect_by_name},
            {"Name", std::move(name)}, {"Global", input_.boolean()}});
        const auto has_class = class_key >= 0 && static_cast<std::size_t>(class_key) < head.net_classes.size();
        if (has_class)
            rows_.resolve(net, "Class", head.net_classes[static_cast<std::size_t>(class_key)]);
        else if (class_key != -1)
            rows_.update("Net", net, {{"Class", unresolved_index(class_key)}});
        const auto net_index = result.nets.size();
        if (normalize && normalize->report) {
            for (const auto& [field, stored] : {std::pair{"Width", width}, {"Clearance", clearance}}) {
                const auto current = has_class ? rows_.number("NetClass", head.net_classes[static_cast<std::size_t>(class_key)], field) : -1.;
                report_net_routing_copy(*normalize, "dch", net_index, field, stored, current, !has_class && class_key != -1);
            }
        }
        saved_nets.remember(key, net_index);
        result.nets.push_back({net, key});

        const auto members = rows_.append("NetMembers", net, "Parts");
        for (auto number = input_.count("net pin references"); number; --number) {
            const auto component_key = input_.integer(), pin = input_.integer();
            const auto member = rows_.append("NetMember", members, "pt", {{"Pin",
                UnresolvedReference{{{"PartIndex", std::int64_t{component_key}}, {"PinIndex", std::int64_t{pin}}}}}});
            if (const auto part = parts.find(component_key); part && pin >= 0) {
                auto& row = pin_rows[*part];
                const auto pin_index = static_cast<std::size_t>(pin);
                if (pin_index < row.pins.size()) {
                    rows_.resolve(member, "Pin", row.pins[pin_index]);
                    row.memberships[pin_index].add(net_index);
                }
            }
        }
        auto& route = saved.nets.owners.emplace_back(net, SavedRoutes(wires(head, net, false)));
        bind_saved_active_route(rows_, net, "Net", route.routes, active_line, active_point);
        rows_.update("Net", net, {{"Locked", input_.boolean()}, {"CustomColor", input_.boolean()},
            {"WireColor", std::int64_t{input_.color()}}});
    }
    for (std::size_t i = 0; i != symbols.size(); ++i)
        for (const auto& claim : symbols[i].pin_claims) {
            const auto target = saved_nets.find(claim.net_key);
            const auto& member = pin_rows[i].memberships.at(claim.ordinal);
            if (!target) rows_.update("Pin", claim.pin, {{"UnconfirmedNet", unresolved_index(claim.net_key)}});
            else if (member.multiple || member.first_net != target)
                rows_.resolve(claim.pin, "UnconfirmedNet", result.nets[*target].object);
        }

    const auto buses = rows_.append("Buses", head.schematic, "Buses");
    for (auto count = input_.count("buses"); count; --count) {
        const auto enabled = input_.boolean();
        (void)input_.boolean(); // Obsolete selection slot.
        const auto line = input_.integer(), point = input_.integer();
        const auto key = input_.integer();
        const auto region = integer();
        (void)input_.integer(); // Compatibility slot.
        const auto bus = rows_.append("Bus", buses, "Bus", {{"Enabled", enabled},
            {"Region", region}, {"Name", text()}, {"Locked", false}});
        saved.buses.keys.remember(key, result.buses.size());
        result.buses.push_back({bus, key});
        const auto entries = rows_.append("BusNets", bus, "Nets");
        for (auto members = input_.count("bus nets"); members; --members) {
            const auto net_key = input_.integer();
            const auto entry = rows_.append("BusNet", entries, "pt", {{"Net", unresolved_index(net_key)}});
            if (const auto target = saved_nets.find(net_key))
                rows_.resolve(entry, "Net", result.nets[*target].object);
        }
        auto& route = saved.buses.owners.emplace_back(bus, SavedRoutes(wires(head, bus, true)));
        bind_saved_active_route(rows_, bus, "Bus", route.routes, line, point);
        rows_.update("Bus", bus, {{"Locked", input_.boolean()}});
        const auto numbers = rows_.append("BusNumbers", bus, "Numbers");
        for (auto entries_count = input_.count("bus numbers"); entries_count; --entries_count)
            (void)rows_.append("BusNumber", numbers, "pt", {{"Number", integer()}});
    }
    const auto groups = rows_.append("SchematicGroups", head.schematic, "Groups");
    for (auto count = input_.count("schematic groups"); count; --count) {
        const auto enabled = input_.boolean(), selected = input_.boolean();
        const auto key = input_.integer();
        const auto group = rows_.append("SchematicGroup", groups, "Group", {{"Enabled", enabled},
            {"Selected", selected}, {"X", input_.number()}, {"Y", input_.number()}});
        if (key >= 0) {
            const auto [entry, added] = result.groups.emplace(key, group);
            if (!added) entry->second.reset();
        }
    }
    for (const auto& symbol : symbols) bind_group(symbol.part, "Part", result, symbol.group_key);
    saved.connectors.reserve(connectors.size());
    for (const auto& connector : connectors) {
        bind_group(connector.object, "PageConnector", result, connector.group);
        saved.connector_keys.remember(connector.key, saved.connectors.size());
        saved.connectors.push_back({connector.object, connector.bus_key});
    }
    for (const auto& drawing : drawings) {
        bind_group(drawing.object, "SheetDrawing", result, drawing.group);
        if (rows_.integer("SheetDrawing", drawing.object, "Type") != 10) continue;
        const auto net = rows_.integer("SheetDrawing", drawing.object, "NetLabelTarget");
        const auto bus = rows_.integer("SheetDrawing", drawing.object, "BusLabelTarget");
        if (net >= 0 || bus >= 0) saved.labels.push_back({drawing.object, net, bus});
    }
    for (const auto& owner : saved.nets.owners)
        for (const auto& wire : owner.routes.wires) bind_group(wire.object, "Wire", result, static_cast<std::int32_t>(wire.group));
    for (const auto& owner : saved.buses.owners)
        for (const auto& wire : owner.routes.wires) bind_group(wire.object, "BusWire", result, static_cast<std::int32_t>(wire.group));
    saved.bind(rows_, [&](std::int64_t key, std::int64_t pin) -> std::optional<Node> {
        if (const auto part = parts.find(key); part && pin >= 0 && static_cast<std::uint64_t>(pin) < pin_rows[*part].pins.size())
            return pin_rows[*part].pins[static_cast<std::size_t>(pin)];
        return {};
    }, true, "dch", normalize);
    return result;
}

std::vector<SavedWire> DchInput::wires(const DchPreamble& head, Node owner, bool bus) {
    const auto collection = rows_.append(bus ? "BusWires" : "Wires", owner, "Lines");
    const std::string_view type = bus ? "BusWire" : "Wire";
    std::vector<SavedWire> result;
    std::vector<NamedValue> fields;
    fields.reserve(6);
    for (auto count = input_.count("schematic wires"); count; --count) {
        const auto first = input_.integer(), second = input_.integer(), first_point = input_.integer(), second_point = input_.integer();
        const auto first_bus = input_.integer(), second_bus = input_.integer();
        const auto sheet = input_.integer();
        const auto first_mode = input_.integer(), second_mode = input_.integer();
        (void)input_.integer(); // Net or bus identity is supplied by the owner.
        const auto region = integer();
        const auto key = input_.integer();
        fields.assign({{"Region", region}, {"Selected", false}});
        if (!bus) {
            fields.push_back({"Hidden", input_.boolean()});
            fields.push_back({"CanUnhide", false});
            fields.push_back({"Arrows", std::int64_t{0}});
        }
        const auto wire = rows_.append(type, collection, "Line", fields);
        bind_sheet(wire, type, head, sheet);
        const auto points = rows_.append("WirePoints", wire, "Points");
        SavedWire decoded{wire, key, -1, {{{first_mode, first, first_point, first_bus},
                                         {second_mode, second, second_point, second_bus}}}, {}};
        for (auto vertices = input_.count("schematic wire points"); vertices; --vertices)
            decoded.points.push_back(rows_.append("WirePoint", points, "pt",
                {{"X", input_.number()}, {"Y", input_.number()}, {"Dir", integer()}}));
        const auto selected = input_.boolean();
        decoded.group = input_.integer();
        rows_.update(type, wire, {{"Selected", selected}});
        if (!bus) rows_.update(type, wire, {{"CanUnhide", input_.boolean()}, {"Arrows", integer()}});
        result.push_back(std::move(decoded));
    }
    return result;
}

} // namespace diptrace::detail
