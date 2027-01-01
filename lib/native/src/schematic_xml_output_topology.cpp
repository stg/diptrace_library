#include "schematic_xml_encoder.hpp"
#include "schematic_group_geometry.hpp"
#include "xml_footprint_output.hpp"

#include <diptrace/detail/numeric.hpp>

#include <array>

namespace diptrace::detail {
namespace {

constexpr std::string_view net_modes[]{"Pin", "Wire", "2", "Bus", "Free"};
constexpr std::string_view bus_modes[]{"Free", "Free", "Bus Wire", "3", "Bus Connector", "Free"};
constexpr std::string_view arrows[]{"None", "Forward", "Backward"};
constexpr std::string_view classes[]{"Normal", "Differential Pair"};

std::int64_t selected_net(const OutputKeys& keys, const Record& row, std::string_view name) {
    const auto target = row.target(name);
    if (!target) throw ReferenceError("DCHXML requires a live net at " + row.path() + '/' + std::string(name));
    return keys.at(*target);
}

std::int64_t net_class(const Record& row) {
    const auto index = row.integer("NetClass");
    // An unassigned class uses the model's default selector. A positive saved
    // key without a live target would instead be an unavailable reference.
    if (index >= 0 && std::holds_alternative<UnresolvedReference>(row.get("Class", Null{})))
        throw ReferenceError("DCHXML net class is unavailable at " + row.path());
    return index;
}

void report_region_omission(const ExportNotices& notices, const Record& row) {
    if (notices.enabled() && row.integer("Region") != -1)
        notices.add("schematic-xml-region-omission", "DCHXML omits saved route region indices.", row,
            "The source indices remain available in DCH or ASC.");
}

} // namespace

void SchematicXmlEncoder::net_classes() {
    out_.begin("NetClasses");
    for (const auto& entry : schematic_children(design_, "NetClasses", "NetClass")) {
        out_.begin("NetClass");
        const auto type = entry.integer("Type");
        out_.attribute("Id", keys_.ordinal(entry));
        out_.attribute("UpdateId", entry.integer("UpdateId"));
        out_.attribute("Type", xml_label(type, classes));
        for (const auto name : {"Width", "Clearance"})
            if (entry.number(name) != -1.) out_.attribute(name, units_.from_shared(entry.number(name)));
        if (type == 1) {
            if (entry.number("DifClearance") != -1.) out_.attribute("DifClearance", units_.from_shared(entry.number("DifClearance")));
            for (const auto name : {"MaxUncoupledLength", "Tolerance", "Phase", "Phase_ErrorLength"})
                out_.attribute(name, units_.from_shared(entry.number(name)));
        }
        field("Name", entry.text("Name"));
        out_.end();
    }
    out_.end();
}

void SchematicXmlEncoder::pairs() {
    auto pairs = schematic_children(design_, "DifferentialPairs", "DifferentialPair");
    std::erase_if(pairs, [&](const Record& pair) {
        if (pair.boolean("Enabled")) return false;
        notices_.add("inactive-differential-pair", "DCHXML omits an inactive differential pair.", pair,
            "Its settings remain available in the model.");
        return true;
    });
    if (pairs.empty()) return;
    out_.begin("DifferentialPairs");
    for (const auto& pair : pairs) {
        out_.begin("DifferentialPair");
        if (version_ >= 47) out_.attribute("Id", keys_.ordinal(pair));
        out_.attribute("PosNet", selected_net(keys_.nets, pair, "PositiveNet"));
        out_.attribute("NegNet", selected_net(keys_.nets, pair, "NegativeNet"));
        out_.attribute("NetClass", net_class(pair));
        if (pair.boolean("CustomColor")) {
            out_.attribute("CustomColor", true);
            out_.attribute("WireColor", pair.integer("WireColor"));
        }
        field("Name", pair.text("Name"));
        out_.end();
    }
    out_.end();
}

void SchematicXmlEncoder::wires(const Record& owner, bool bus) {
    const auto entries = schematic_children(owner, "Lines", "Line");
    if (entries.empty()) return;
    out_.begin("Wires");
    for (const auto& wire : entries) {
        report_region_omission(notices_, wire);
        out_.begin("Wire");
        out_.attribute("Id", keys_.wires.at(wire));
        location(wire, false);
        constexpr std::array connected{"Connected1", "Connected2"}, linked_bus{"Bus1", "Bus2"},
            object{"Object1", "Object2"}, subobject{"SubObject1", "SubObject2"};
        for (std::size_t side = 0; side != connected.size(); ++side) {
            const auto link = output_wire_end(wire, side == 0, bus, keys_);
            const auto choices = bus ? std::span<const std::string_view>{bus_modes} : std::span<const std::string_view>{net_modes};
            if (!bus && link.mode == 4)
                notices_.add("schematic-xml-free-endpoint", "DCHXML writes the ordinary free-endpoint spelling.", wire,
                    "The wire geometry and endpoint connectivity are retained.", Severity::info);
            out_.attribute(connected[side], link.mode < 0 ? "Free" : xml_label(link.mode, choices));
            out_.attribute(linked_bus[side], link.owner);
            out_.attribute(object[side], link.object);
            out_.attribute(subobject[side], link.point);
        }
        flag(wire, "Selected");
        if (!bus) {
            out_.attribute("HiddenPower", wire.boolean("Hidden"));
            out_.attribute("CanUnhide", wire.boolean("CanUnhide"));
            if (const auto arrow = wire.integer("Arrows"); arrow > 0)
                out_.attribute("Arrows", xml_label(arrow, arrows));
        }
        const auto points = schematic_children(wire, "Points", "pt");
        if (!points.empty()) {
            out_.begin("Points");
            for (const auto& vertex : points) {
                out_.begin("Point");
                point(vertex.number("X"), vertex.number("Y"));
                out_.attribute("Dir", vertex.integer("Dir"));
                out_.end();
            }
            out_.end();
        }
        out_.end();
    }
    out_.end();
}

void SchematicXmlEncoder::nets() {
    const auto nets = records_.children(design_, "Nets", "Net");
    if (nets.empty()) return;
    out_.begin("Nets");
    for (const auto& net : nets) {
        out_.begin("Net");
        out_.attribute("Id", keys_.nets.at(net));
        out_.attribute("NetClass", net_class(net));
        if (version_ >= 47) out_.attribute("HiddenId", net.integer("HiddenId"));
        else if (net.integer("HiddenId") != keys_.ordinal(net))
            notices_.add("net-hidden-id", "This DCHXML revision omits a nondefault net identity.", net,
                "The current identity remains available in the model.");
        if (!net.boolean("Enabled")) out_.attribute("Enabled", false);
        for (const auto name : {"Locked", "UniteByName", "ConnectPinByName", "Global", "CustomColor"}) flag(net, name);
        if (net.boolean("CustomColor") && net.integer("WireColor") != 0) out_.attribute("WireColor", net.integer("WireColor"));
        if (options_.diagnostics.report) {
            if (!std::holds_alternative<Null>(net.get("ActiveRoute")))
                notices_.add("active-route-selection", "Destination omits the active routing selection.", net,
                    "The saved wires and connectivity remain.", Severity::info);
        }
        field("Name", net.text("Name"));
        const auto members = schematic_children(net, "Parts", "pt");
        if (!members.empty()) {
            out_.begin("Pins");
            for (const auto& member : members) {
                if (!member.target("Pin")) throw ReferenceError("DCHXML net member has no available pin at " + member.path());
                const auto [part, pin] = output_net_member(member, keys_);
                out_.begin("Item");
                out_.attribute("Part", part);
                out_.attribute("Pin", pin);
                out_.end();
            }
            out_.end();
        }
        wires(net, false);
        out_.end();
    }
    out_.end();
}

void SchematicXmlEncoder::buses() {
    const auto buses = records_.children(design_, "Buses", "Bus");
    if (buses.empty()) return;
    out_.begin("Buses");
    for (const auto& bus : buses) {
        report_region_omission(notices_, bus);
        out_.begin("Bus");
        out_.attribute("Id", keys_.buses.at(bus));
        if (!bus.boolean("Enabled")) out_.attribute("Enabled", false);
        flag(bus, "Locked");
        if (options_.diagnostics.report && !std::holds_alternative<Null>(bus.get("ActiveRoute")))
            notices_.add("active-route-selection", "Destination omits the active routing selection.", bus,
                "The saved bus wires and connectivity remain.", Severity::info);
        field("Name", bus.text("Name"));
        const auto nets = schematic_children(bus, "Nets", "pt");
        const auto numbers = schematic_children(bus, "Numbers", "pt");
        if (nets.size() != numbers.size()) throw std::invalid_argument("DCHXML requires one connection number per bus net at " + bus.path());
        if (!nets.empty()) {
            out_.begin("Nets");
            for (std::size_t i = 0; i != nets.size(); ++i) {
                out_.begin("Net");
                out_.attribute("NetId", selected_net(keys_.nets, nets[i], "Net"));
                out_.attribute("ConnectionNumber", numbers[i].integer("Number"));
                out_.end();
            }
            out_.end();
        }
        wires(bus, true);
        out_.end();
    }
    out_.end();
}

void SchematicXmlEncoder::connectors() {
    const auto connectors = records_.children(design_, "PageConnectors", "PageConnector");
    if (connectors.empty()) return;
    out_.begin("BusConnectors");
    for (const auto& connector : connectors) {
        report_region_omission(notices_, connector);
        out_.begin("BusConnector");
        out_.attribute("Id", keys_.connectors.at(connector));
        location(connector, false);
        point(connector.number("X"), connector.number("Y"));
        out_.attribute("Connected", connector.boolean("Connected"));
        if (!connector.boolean("Enabled")) out_.attribute("Enabled", false);
        flag(connector, "Locked");
        flag(connector, "Selected");
        if (!std::holds_alternative<Null>(connector.get("UnattachedBus")))
            notices_.add("unattached-bus-selection", "DCHXML carries bus attachments through wires.", connector,
                "The independent bus selection remains available in the model.");
        field("Name", connector.text("Name"));
        out_.end();
    }
    out_.end();
}

void SchematicXmlEncoder::groups() {
    const auto groups = records_.children(design_, "Groups", "Group");
    if (groups.empty()) return;
    out_.begin("Groups");
    for (const auto& group : groups) {
        out_.begin("Group");
        out_.attribute("Id", keys_.groups.at(group));
        if (!group.boolean("Enabled")) out_.attribute("Enabled", false);
        flag(group, "Selected");
        if (options_.diagnostics.report) {
            auto members = group.incoming();
            std::erase_if(members, [&](const auto& member) { return records_.omits(member.source); });
            const auto origin = schematic_group_origin(members);
            const auto x = group.number("X"), y = group.number("Y");
            if (origin && round_four_decimals(origin->x) == round_four_decimals(x) &&
                    round_four_decimals(origin->y) == round_four_decimals(y)) {
                if (x != 0. || y != 0.)
                    notices_.add("schematic-group-position", "DCHXML reconstructs the schematic group origin.", group,
                        "The saved member extents determine the origin.", Severity::info);
            } else if (origin || x != 0. || y != 0.) {
                notices_.add("schematic-group-position", "DCHXML omits the stored schematic group origin.", group,
                    "The group and its member locations are retained.");
            }
        }
        out_.end();
    }
    out_.end();
}

} // namespace diptrace::detail
