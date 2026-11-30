#include "schematic_dch_encoder.hpp"

#include <diptrace/model.hpp>
#include <numbers>

namespace diptrace::detail {

void DchEncoder::page_connectors(const Record& schematic, const SchematicKeyPlan& keys) {
    const auto connectors = records_.children(schematic, "PageConnectors", "PageConnector");
    count(connectors.size());
    for (const auto& connector : connectors) {
        flags(connector, {"Enabled", "Selected", "Connected"});
        numbers(connector, {"X", "Y"});
        integer(ordinal_key(connector, "Sheet", "Page", page_count_));
        integer(output_key(keys.buses, connector.get("Bus"), "Index", connector.integer("UnattachedBusNumber")));
        integer(keys.connectors.at(connector));
        integer(connector.integer("Region"));
        integer(output_key(keys.groups, connector.get("GroupRef")));
        out_.text(connector.text("Name"));
        out_.boolean(connector.boolean("Locked"));
    }
}

void DchEncoder::sheet_drawings(const Record& schematic, const SchematicKeyPlan& keys) {
    const auto drawings = records_.children(schematic, "Shapes", "Shape");
    count(drawings.size());
    for (const auto& drawing : drawings) {
        flags(drawing, {"Enabled", "Selected"});
        integer(quarter_turns(drawing.number("TextAngle"), 2. * std::numbers::pi));
        integer(drawing.integer("Type"));
        rounded_integer(drawing.number("FontSize"));
        colors(drawing, {"FontColor", "Color", "BrushColor"});
        integer(drawing.integer("FontType"));
        sheet_and_group(drawing, keys);
        out_.number(drawing.number("PenWidth"));
        out_.text(drawing.text("FontName"));
        first_line(drawing);
        integer(drawing.integer("Type") == 11 ? -1 : drawing.integer("BitmapIndex"));
        points(drawing, "Points_New");
        integer(output_key(keys.nets, drawing.get("NetLabelTarget"), "Index", drawing.integer("RelatedNet")));
        integer(output_key(keys.buses, drawing.get("BusLabelTarget"), "Index", drawing.integer("RelatedBus")));
        flags(drawing, {"Locked", "VectorFont"});
        numbers(drawing, {"FontWidth", "FontScale"});
    }
}

void DchEncoder::wires(const Record& owner, bool bus, const SchematicKeyPlan& keys) {
    const auto lines = records_.children(owner, "Lines", "Line");
    count(lines.size());
    const auto owner_key = (bus ? keys.buses : keys.nets).at(owner);
    for (const auto& line : lines) {
        const auto first = output_wire_end(line, true, bus, keys);
        const auto second = output_wire_end(line, false, bus, keys);
        for (const auto value : {first.object, second.object, first.point, second.point, first.owner, second.owner})
            integer(value);
        integer(ordinal_key(line, "Sheet", "Page", page_count_));
        integer(first.mode); integer(second.mode); integer(owner_key);
        integer(line.integer("Region"));
        integer(keys.wires.at(line));
        if (!bus) out_.boolean(line.boolean("Hidden"));
        const auto vertices = records_.children(line, "Points", "pt");
        count(vertices.size());
        for (const auto& point : vertices) {
            numbers(point, {"X", "Y"});
            integer(point.integer("Dir"));
        }
        out_.boolean(line.boolean("Selected"));
        integer(output_key(keys.groups, line.get("GroupRef")));
        if (!bus) {
            out_.boolean(line.boolean("CanUnhide"));
            integer(line.integer("Arrows"));
        }
    }
}

void DchEncoder::active_route(const Record& owner, const SchematicKeyPlan& keys) {
    const auto selection = output_active_route(owner, keys, "DCH");
    integer(selection.line);
    integer(selection.point);
}

void DchEncoder::topology(const Record& schematic, const SchematicKeyPlan& keys) {
    const auto nets = records_.children(schematic, "Nets", "Net");
    count(nets.size());
    for (const auto& net : nets) {
        out_.boolean(net.boolean("Enabled"));
        out_.boolean(false); // Former selection flag.
        flags(net, {"UniteByName", "ConnectPinByName"});
        active_route(net, keys);
        integer(keys.nets.at(net));
        integer(-1); // Earlier workspace field.
        out_.text(net.text("Name"));
        numbers(net, {"Width", "Clearance"});
        integer(ordinal_key(net, "Class", "NetClass", class_count_));
        out_.boolean(net.boolean("Global"));
        const auto members = records_.children(net, "Parts", "pt");
        count(members.size());
        for (const auto& member : members) {
            const auto pin = output_net_member(member, keys);
            integer(pin.part);
            integer(pin.pin);
        }
        wires(net, false, keys);
        flags(net, {"Locked", "CustomColor"});
        colors(net, {"WireColor"});
    }
    const auto buses = records_.children(schematic, "Buses", "Bus");
    count(buses.size());
    for (const auto& bus : buses) {
        out_.boolean(bus.boolean("Enabled"));
        out_.boolean(false);
        active_route(bus, keys);
        integer(keys.buses.at(bus));
        integer(bus.integer("Region"));
        integer(-1);
        out_.text(bus.text("Name"));
        const auto entries = records_.children(bus, "Nets", "pt");
        count(entries.size());
        for (const auto& entry : entries) integer(output_key(keys.nets, entry.get("Net")));
        wires(bus, true, keys);
        out_.boolean(bus.boolean("Locked"));
        const auto entries_numbers = records_.children(bus, "Numbers", "pt");
        count(entries_numbers.size());
        for (const auto& item : entries_numbers) integer(item.integer("Number"));
    }
    const auto groups = records_.children(schematic, "Groups", "Group");
    count(groups.size());
    for (const auto& group : groups) {
        flags(group, {"Enabled", "Selected"});
        integer(keys.groups.at(group));
        numbers(group, {"X", "Y"});
    }
}

} // namespace diptrace::detail
