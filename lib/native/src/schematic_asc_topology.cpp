#include "schematic_asc_input.hpp"
#include "schematic_schema.hpp"

namespace diptrace::detail::schematic_asc {
namespace {

std::optional<Node> at(std::span<const Node> records, std::int64_t index) {
    if (!std::in_range<std::size_t>(index) || static_cast<std::size_t>(index) >= records.size()) return {};
    return records[static_cast<std::size_t>(index)];
}

void bind_index(LibraryImport& rows, Node source, std::string_view type, std::string_view field,
                std::int64_t key, std::optional<Node> target) {
    if (target) rows.resolve(source, field, *target);
    else rows.update(type, source, {{std::string(field), unresolved(key)}});
}

} // namespace

void Input::route_owners(Reader input, Node schematic, bool bus) {
    auto& routes = bus ? connectivity_.buses : connectivity_.nets;
    const std::string_view type = bus ? "Bus" : "Net";
    const auto collection = rows_.append(bus ? "Buses" : "Nets", schematic, bus ? "Buses" : "Nets");
    while (input.next_kind() == asc::Kind::open) {
        input.begin(bus ? u"Bus" : u"Net");
        auto values = positional(input, type, {"Name"});
        auto fields = index_fields(input);
        const auto key = integer(fields, u"Number");
        const auto active_line = integer(fields, u"ActiveLine"), active_point = integer(fields, u"ActivePoint");
        const auto net_class = bus ? 0 : integer(fields, u"NetClass", 0);
        const auto selected_class = bus ? std::optional<Node>{} : at(net_classes_, net_class);
        auto lines = require(fields, u"Lines", input);
        auto members = require(fields, bus ? u"Nets" : u"Parts", input);
        auto numbers = bus ? std::optional{require(fields, u"Numbers", input)} : std::nullopt;
        if (!bus) {
            const auto ordinal = routes.owners.size();
            values.push_back({"HiddenId", static_cast<std::int64_t>(ordinal)});
            for (const auto& [field, tag] : {std::pair{"Width", u"Width"}, {"Clearance", u"Clearance"}}) {
                if (auto copy = take(fields, tag)) {
                    const auto saved = number(*copy);
                    copy->end();
                    if (diagnostics_.report) {
                        const auto current = selected_class ? rows_.number("NetClass", *selected_class, field) : -1.;
                        report_net_routing_copy(diagnostics_, "asc", ordinal, field, saved, current, !selected_class && net_class != -1);
                    }
                }
            }
        }
        named(type, std::move(fields), values);
        input.end();
        const auto owner = rows_.append(type, collection, type, values);
        if (bus) {
            bus_members(members, owner, false);
            bus_members(*numbers, owner, true);
        } else {
            net_members(members, owner, routes.owners.size());
            if (net_class != -1) bind_index(rows_, owner, type, "Class", net_class, selected_class);
        }
        SavedRoutes saved(wires(lines, owner, bus));
        bind_saved_active_route(rows_, owner, type, saved, active_line, active_point);
        routes.keys.remember(key, routes.owners.size());
        routes.owners.push_back({owner, std::move(saved)});
    }
    input.end();
}

void Input::net_members(Reader input, Node net, std::size_t net_index) {
    const auto collection = rows_.append("NetMembers", net, "Parts");
    while (input.next_kind() == asc::Kind::open) {
        input.begin(u"pt");
        const auto part = input.integer(), pin = input.integer();
        input.end();
        const auto member = rows_.append("NetMember", collection, "pt", {{"Pin",
            UnresolvedReference{{{"PartIndex", part}, {"PinIndex", pin}}}}});
        if (auto* target = placed_pin(part, pin)) {
            rows_.resolve(member, "Pin", target->object);
            target->membership.add(net_index);
        }
    }
    input.end();
}

void Input::bind_pin_net_claims() {
    for (const auto& part : parts_)
        for (const auto& pin : part.pins) {
            if (pin.net < 0) continue;
            const auto target = connectivity_.nets.keys.find(pin.net);
            if (!target) rows_.update("Pin", pin.object, {{"UnconfirmedNet", unresolved(pin.net)}});
            else if (pin.membership.multiple || pin.membership.first_net != target)
                rows_.resolve(pin.object, "UnconfirmedNet", connectivity_.nets.owners[*target].object);
        }
}

void Input::bus_members(Reader input, Node bus, bool numbers) {
    const auto collection = rows_.append(numbers ? "BusNumbers" : "BusNets", bus, numbers ? "Numbers" : "Nets");
    while (input.next_kind() == asc::Kind::open) {
        input.begin(u"pt");
        const auto key = input.integer();
        input.end();
        if (numbers) {
            (void)rows_.append("BusNumber", collection, "pt", {{"Number", key}});
        } else {
            const auto entry = rows_.append("BusNet", collection, "pt", {{"Net", unresolved(key)}});
            if (const auto net = connectivity_.nets.target(key)) rows_.resolve(entry, "Net", *net);
        }
    }
    input.end();
}

std::vector<SavedWire> Input::wires(Reader input, Node owner, bool bus) {
    const std::string_view type = bus ? "BusWire" : "Wire";
    const auto collection = rows_.append(bus ? "BusWires" : "Wires", owner, "Lines");
    std::vector<SavedWire> result;
    Values values;
    while (input.next_kind() == asc::Kind::open) {
        input.begin(u"Line");
        auto fields = index_fields(input);
        const auto key = integer(fields, u"Number");
        const auto page = integer(fields, u"Page"), group = integer(fields, u"Group");
        (void)integer(fields, bus ? u"BusNumber" : u"NetNumber");
        auto points = require(fields, u"Points", input);
        const auto first = SavedWire::End{integer(fields, u"ConnectMode1", bus ? 0 : -1),
            integer(fields, u"Connect1"), integer(fields, u"ConnectL1"), integer(fields, u"ConnectB1")};
        const auto second = SavedWire::End{integer(fields, u"ConnectMode2", bus ? 0 : -1),
            integer(fields, u"Connect2"), integer(fields, u"ConnectL2"), integer(fields, u"ConnectB2")};
        values.clear();
        named(type, std::move(fields), values);
        input.end();
        const auto wire = rows_.append(type, collection, "Line", values);
        bind_layout(wire, type, page, group);
        const auto vertices = rows_.append("WirePoints", wire, "Points");
        SavedWire route{wire, key, group, {first, second}, {}};
        while (points.next_kind() == asc::Kind::open) {
            points.begin(u"pt");
            const auto x = number(points), y = number(points);
            const auto direction = points.integer();
            points.end();
            route.points.push_back(rows_.append("WirePoint", vertices, "pt", {{"X", x}, {"Y", y}, {"Dir", direction}}));
        }
        points.end();
        result.push_back(std::move(route));
    }
    input.end();
    return result;
}

void Input::differential_pairs(Reader input, Node schematic) {
    const auto collection = rows_.append("DifferentialPairs", schematic, "DifferentialPairs");
    while (input.next_kind() == asc::Kind::open) {
        input.begin(u"DifferentialPair");
        auto values = positional(input, "DifferentialPair", {"Name", "Enabled"});
        const auto positive = input.integer(), negative = input.integer(), net_class = input.integer();
        auto style = positional(input, "DifferentialPair", {"CustomColor", "WireColor"});
        input.end();
        for (auto& value : style) values.push_back(std::move(value));
        const auto pair = rows_.append("DifferentialPair", collection, "DifferentialPair", values);
        if (positive != -1)
            bind_index(rows_, pair, "DifferentialPair", "PositiveNet", positive, connectivity_.nets.target(positive));
        if (negative != -1)
            bind_index(rows_, pair, "DifferentialPair", "NegativeNet", negative, connectivity_.nets.target(negative));
        if (net_class != -1)
            bind_index(rows_, pair, "DifferentialPair", "Class", net_class, at(net_classes_, net_class));
    }
    input.end();
}

} // namespace diptrace::detail::schematic_asc
