#include "schematic_asc_encoder.hpp"
#include "schematic_simulation_layout.hpp"
#include "schematic_simulation_output.hpp"
#include "schematic_visibility.hpp"

#include <algorithm>

namespace diptrace::detail {
namespace {

std::int64_t connector_bus(const Record& connector, const SchematicKeyPlan& keys, bool compact_buses) {
    const auto independent = connector.integer("UnattachedBusNumber");
    if (!compact_buses) return output_key(keys.buses, connector.get("Bus"), "Index", independent);

    std::optional<Record> selected;
    for (const auto& use : connector.incoming()) {
        if (use.source.type() != "BusWire" || (use.name != "Endpoint1" && use.name != "Endpoint2")) continue;
        const auto bus = use.source.parent()->parent();
        if (!bus || !keys.buses.contains(*bus)) continue;
        if (selected && selected != bus) return -1;
        selected = bus;
    }
    return selected ? keys.buses.at(*selected) : output_key(keys.buses, connector.get("UnattachedBus"), "Index", independent);
}

} // namespace

void SchematicAscEncoder::differential_pairs(const Record& owner, const SchematicKeyPlan& keys) {
    out.begin("DifferentialPairs");
    for (const auto& pair : schematic_children(owner, "DifferentialPairs", "DifferentialPair")) {
        out.begin("DifferentialPair");
        text_value(pair.text("Name"), pair);
        out.boolean(pair.boolean("Enabled"));
        out.integer(output_key(keys.nets, pair.get("PositiveNet")));
        out.integer(output_key(keys.nets, pair.get("NegativeNet")));
        out.integer(output_ordinal(pair, "Class", "NetClass", class_count_, "ASC"));
        out.boolean(pair.boolean("CustomColor"));
        out.integer(pair.integer("WireColor"));
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::page_connectors(const Record& owner, const SchematicKeyPlan& keys) {
    out.begin("PageConnectors");
    const auto compact_buses = records_.changed(owner, "Buses");
    for (const auto& connector : records_.children(owner, "PageConnectors", "PageConnector")) {
        out.begin("PageConnector");
        text_value(connector.text("Name"), connector);
        real(connector.number("X")); real(connector.number("Y"));
        fields(connector, {"Enabled", "Selected", "Connected"});
        value("Page", output_ordinal(connector, "Sheet", "Page", page_count_, "ASC"), connector);
        value("BusNumber", connector_bus(connector, keys, compact_buses), connector);
        value("Number", keys.connectors.at(connector), connector);
        field(connector, "Region");
        value("Group", output_key(keys.groups, connector.get("GroupRef")), connector);
        field(connector, "Locked");
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::active_route(const Record& owner, const SchematicKeyPlan& keys) {
    const auto selection = output_active_route(owner, keys, "ASC");
    value("ActiveLine", selection.line, owner);
    value("ActivePoint", selection.point, owner);
}

void SchematicAscEncoder::wires(const Record& owner, bool bus, const SchematicKeyPlan& keys, bool hide_power) {
    out.begin("Lines");
    const auto owner_key = (bus ? keys.buses : keys.nets).at(owner);
    const auto lines = schematic_children(owner, "Lines", "Line");
    const auto hidden = bus ? std::nullopt : project_wire_visibility(lines, hide_power);
    if (!bus && !hidden)
        notices.add("wire-visibility-deferred", "An unavailable attachment prevents power-wire visibility projection.", owner,
                    "The represented wire visibility flags are retained.");
    for (std::size_t index = 0; index != lines.size(); ++index) {
        const auto& wire = lines[index];
        const auto first = output_wire_end(wire, true, bus, keys);
        const auto second = output_wire_end(wire, false, bus, keys);
        out.begin("Line");
        value("Connect1", first.object, wire);
        value("Connect2", second.object, wire);
        value("ConnectL1", first.point, wire);
        value("ConnectL2", second.point, wire);
        value("ConnectB1", first.owner, wire);
        value("ConnectB2", second.owner, wire);
        value("Page", output_ordinal(wire, "Sheet", "Page", page_count_, "ASC"), wire);
        value("ConnectMode1", first.mode, wire);
        value("ConnectMode2", second.mode, wire);
        value(bus ? "BusNumber" : "NetNumber", owner_key, wire);
        field(wire, "Region");
        value("Number", keys.wires.at(wire), wire);
        if (!bus) value("Hidden", hidden ? (*hidden)[index] : wire.boolean("Hidden"), wire);
        out.begin("Points");
        for (const auto& point : schematic_children(wire, "Points", "pt")) {
            out.begin("pt");
            real(point.number("X"));
            real(point.number("Y"));
            out.integer(point.integer("Dir"));
            out.end();
        }
        out.end();
        field(wire, "Selected");
        value("Group", output_key(keys.groups, wire.get("GroupRef")), wire);
        if (!bus) fields(wire, {"CanUnhide", "Arrows"});
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::nets(const Record& owner, const SchematicKeyPlan& keys) {
    out.begin("Nets");
    for (const auto& net : records_.children(owner, "Nets", "Net")) {
        if (net.integer("HiddenId") != static_cast<std::int64_t>(net.ordinal()))
            notices.add("net-hidden-id", "ASC omits the nondefault hidden net ID.", net,
                        "Net membership and attachments remain represented.");
        out.begin("Net");
        text_value(net.text("Name"), net);
        fields(net, {"Enabled", "UniteByName", "ConnectPinByName", "Locked"});
        active_route(net, keys);
        value("Number", keys.nets.at(net), net);
        fields(net, {"Width", "Clearance"});
        value("NetClass", output_ordinal(net, "Class", "NetClass", class_count_, "ASC"), net);
        fields(net, {"CustomColor", "WireColor", "Global"});
        out.begin("Parts");
        for (const auto& member : schematic_children(net, "Parts", "pt")) {
            const auto pin = output_net_member(member, keys);
            out.begin("pt"); out.integer(pin.part); out.integer(pin.pin); out.end();
        }
        out.end();
        wires(net, false, keys, owner.boolean("HidePower"));
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::buses(const Record& owner, const SchematicKeyPlan& keys) {
    out.begin("Buses");
    for (const auto& bus : records_.children(owner, "Buses", "Bus")) {
        out.begin("Bus");
        text_value(bus.text("Name"), bus);
        fields(bus, {"Enabled", "Locked"});
        out.begin("Numbers");
        for (const auto& item : schematic_children(bus, "Numbers", "pt")) field(item, "pt", "Number");
        out.end();
        active_route(bus, keys);
        value("Number", keys.buses.at(bus), bus);
        field(bus, "Region");
        out.begin("Nets");
        for (const auto& member : schematic_children(bus, "Nets", "pt"))
            value("pt", output_key(keys.nets, member.get("Net")), member);
        out.end();
        wires(bus, true, keys);
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::simulation(const Record& owner, const SchematicKeyPlan& keys) {
    const auto simulator = owner.child_count("ssimulator") ? std::optional{owner.child("ssimulator")} : std::nullopt;
    const auto& location = simulator ? *simulator : owner;
    out.begin("ssimulator");
    value("tp", simulator ? simulator->integer("tp") : 0, location);
    out.begin("signals");
    const auto signals = simulator ? schematic_children(*simulator, "signals", "signal") : std::vector<Record>{};
    count(signals.size());
    for (const auto& signal : signals) {
        const auto selection = output_signal(signal, keys);
        out.begin("signal");
        value("signal_tp", selection.type, signal);
        value("signal_num", selection.index, signal);
        fields(signal, {"signal_display_name", "signal_plotted", "signal_visible", "signal_color"});
        out.end();
    }
    out.end_section();
    for (const auto& group : simulation_layout::arguments) {
        const SimulationArguments arguments(simulator, group.name, group.fields, "ASC");
        if (group.name == "sim_digital") {
            const auto& defaults = simulation_defaults(group.name);
            bool changed = arguments.size() != group.fields.size();
            for (std::size_t index = 0; !changed && index != arguments.size(); ++index)
                changed = arguments.text(index) != std::get<std::u16string>(simulation_default(defaults, group.fields[index]));
            if (changed)
                notices.add("simulator-options", "ASC omits digital simulator arguments.", simulator->child(group.name),
                            "The saved digital arguments remain in the source design.");
            continue;
        }
        out.begin(group.name);
        count(arguments.size());
        for (std::size_t index = 0; index != arguments.size(); ++index) value("pt", arguments.text(index), location);
        out.end();
    }
    value("gndnum", simulator ? output_key(keys.nets, simulator->get("GroundNet")) : -1, location);
    if (simulator) field(*simulator, "gndname");
    else value("gndname", u"", owner);
    out.end();

    if (simulator) for (const auto& group : simulation_layout::options) {
        if (!simulator->child_count(group.name)) continue;
        const auto record = simulator->child(group.name);
        const auto& defaults = simulation_defaults(group.name);
        if (std::ranges::any_of(group.fields, [&](const auto& field) {
            const auto& fallback = simulation_default(defaults, field.name);
            return record.get(field.name, fallback) != fallback;
        }))
            notices.add("simulator-options", "ASC omits advanced simulator options.", record,
                        "The saved options remain in the source design.");
    }
}

} // namespace diptrace::detail
