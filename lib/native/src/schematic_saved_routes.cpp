#include "schematic_saved_routes.hpp"
#include "schematic_schema.hpp"

#include <algorithm>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

struct BusCleanup {
    std::vector<bool> branches;
    bool whole = false;
    bool keep_routes = false;
    bool keep_bus = false;
};

bool possible_canceled_end(std::int64_t mode, bool beside_routes) {
    return mode == -1 || mode == 0 || mode == 1 || mode == 5 || (beside_routes && (mode == 2 || mode == 4));
}

BusCleanup canceled_routes(LibraryImport& rows, const SavedRouteOwner& bus) {
    BusCleanup result;
    const auto& routes = bus.routes;
    if (routes.wires.empty() || !rows.boolean("Bus", bus.object, "Enabled")) return result;
    const bool surviving = std::ranges::any_of(routes.wires, [](const auto& wire) { return wire.points.size() >= 2; });
    if (!surviving)
        if (const auto members = rows.child(bus.object, "Nets"); members && !rows.children(*members).empty()) return result;
    for (const auto& wire : routes.wires)
        result.branches.push_back(wire.points.size() == 1 && std::ranges::all_of(wire.ends,
            [surviving](const auto& end) { return possible_canceled_end(end.mode, surviving); }));
    if (!surviving) {
        result.whole = std::ranges::all_of(result.branches, [](bool candidate) { return candidate; });
        if (!result.whole) result.branches.clear();
    } else if (routes.active && result.branches[*routes.active]) {
        result.keep_routes = true;
    }
    return result;
}

UnresolvedReference missing_index(std::int64_t key) {
    return {{{"Index", key}}};
}
}

void SavedRouteKeys::remember(std::int64_t key, std::size_t position) {
    if (key < 0) return;
    const auto [entry, added] = positions_.emplace(key, position);
    if (!added) entry->second.reset();
}

std::optional<std::size_t> SavedRouteKeys::find(std::int64_t key) const {
    const auto entry = positions_.find(key);
    return entry == positions_.end() ? std::nullopt : entry->second;
}

SavedRoutes::SavedRoutes(std::vector<SavedWire> rows) : wires(std::move(rows)) {
    for (std::size_t i = 0; i != wires.size(); ++i) keys.remember(wires[i].key, i);
}

std::optional<Node> SavedRouteCollection::target(std::int64_t key) const {
    if (const auto position = keys.find(key)) return owners[*position].object;
    return {};
}

void SavedConnectivity::bind(LibraryImport& rows, const PinLookup& pins, bool clamp_segments,
                             std::string_view format, const Diagnostics* normalize) const {
    std::vector<BusCleanup> cleanup;
    if (normalize) {
        cleanup.reserve(buses.owners.size());
        for (const auto& bus : buses.owners) cleanup.push_back(canceled_routes(rows, bus));
    }
    bool unknown_bus = false;
    bool unknown_attachment_scope = false;
    for (const auto& label : labels) {
        if (label.net >= 0) {
            if (const auto net = nets.target(label.net))
                rows.resolve(label.object, "NetLabelTarget", *net);
            else rows.update("SheetDrawing", label.object, {{"NetLabelTarget", missing_index(label.net)}});
        } else rows.update("SheetDrawing", label.object, {{"NetLabelTarget", label.net}});
        if (label.bus >= 0) {
            if (const auto position = buses.keys.find(label.bus)) {
                rows.resolve(label.object, "BusLabelTarget", buses.owners[*position].object);
                if (normalize) cleanup[*position].keep_bus = true;
            } else {
                rows.update("SheetDrawing", label.object, {{"BusLabelTarget", missing_index(label.bus)}});
                unknown_bus = true;
            }
        } else rows.update("SheetDrawing", label.object, {{"BusLabelTarget", label.bus}});
    }

    using WireAddress = std::pair<std::size_t, std::size_t>;
    std::vector<std::vector<WireAddress>> connector_wires(connectors.size());
    const auto bind_routes = [&](const SavedRouteCollection& routes, bool bus) {
        for (std::size_t j = 0; j != routes.owners.size(); ++j) {
            const auto& owner = routes.owners[j].routes;
            for (std::size_t i = 0; i != owner.wires.size(); ++i) {
                const auto& wire = owner.wires[i];
                auto* planned = bus && normalize ? &cleanup[j] : nullptr;
                if (planned && !planned->branches.empty() && planned->branches[i])
                    for (const auto field : {"Sheet", "GroupRef"})
                        if (rows.assembler().unresolved(wire.object, rows.field("BusWire", field)))
                            planned->keep_routes = true;
                for (std::size_t side = 0; side != wire.ends.size(); ++side) {
                    const auto& end = wire.ends[side];
                    if (wire_endpoint_is_free(bus, end.mode)) {
                        bind_saved_wire_end(rows, wire, bus, side);
                        continue;
                    }
                    WireTargets links;
                    const bool local = end.mode == (bus ? 2 : 1);
                    const bool cross_bus = !bus && end.mode == 3;
                    const auto bus_index = cross_bus ? buses.keys.find(end.owner) : std::nullopt;
                    std::optional<std::size_t> segment;
                    if (!bus && end.mode == 0) {
                        links.target = pins(end.object, end.point);
                    } else if (bus && end.mode == 4) {
                        if (const auto connector = connector_keys.find(end.object)) {
                            links.target = connectors[*connector].object;
                            connector_wires[*connector].emplace_back(j, i);
                        }
                    } else if (local || cross_bus) {
                        const auto* scope = local ? &owner : bus_index ? &buses.owners[*bus_index].routes : nullptr;
                        if (scope) segment = scope->keys.find(end.object);
                        if (segment && (bus || scope != &owner || *segment != i))
                            links = saved_wire_segment(scope->wires[*segment], end.point, clamp_segments);
                    }
                    if (!links.target) {
                        if (cross_bus) {
                            unknown_bus = true;
                            if (normalize && bus_index) cleanup[*bus_index].keep_routes = true;
                        } else if (local && planned) {
                            if (planned->branches.empty() || !planned->branches[i] || !segment || !planned->branches[*segment])
                                planned->keep_routes = true;
                        } else if (!local) unknown_attachment_scope = true;
                    }
                    bind_saved_wire_end(rows, wire, bus, side, links);
                }
            }
        }
    };
    bind_routes(nets, false);
    bind_routes(buses, true);
    for (std::size_t index = 0; index != connectors.size(); ++index) {
        const auto& connector = connectors[index];
        const auto& attached = connector_wires[index];
        if (!attached.empty()) {
            if (std::ranges::any_of(attached, [&](const auto& wire) { return wire.first != attached.front().first; }))
                unknown_attachment_scope = true;
        } else if (connector.bus >= 0 && rows.boolean("PageConnector", connector.object, "Connected")) {
            if (const auto bus = buses.keys.find(connector.bus)) {
                rows.resolve(connector.object, "UnattachedBus", buses.owners[*bus].object);
                if (normalize) cleanup[*bus].keep_bus = true;
            } else {
                rows.update("PageConnector", connector.object, {{"UnattachedBus", missing_index(connector.bus)}});
                unknown_attachment_scope = true;
            }
        } else {
            rows.update("PageConnector", connector.object, {{"UnattachedBus", connector.bus}});
        }
    }

    std::vector<Node> discarded;
    std::size_t discarded_buses = 0;
    if (normalize && !unknown_attachment_scope) {
        for (std::size_t index = 0; index != cleanup.size(); ++index) {
            const auto& planned = cleanup[index];
            const auto& bus = buses.owners[index];
            if (planned.whole && !planned.keep_bus && !planned.keep_routes && !unknown_bus) {
                discarded.push_back(bus.object);
                ++discarded_buses;
            } else if (!planned.whole && !planned.keep_routes) {
                for (std::size_t wire = 0; wire != planned.branches.size(); ++wire)
                    if (planned.branches[wire]) discarded.push_back(bus.routes.wires[wire].object);
            }
        }
    }
    for (std::size_t i = 0; i != connectors.size(); ++i) {
        const auto& attached = connector_wires[i];
        if (attached.empty()) continue;
        const auto& connector = connectors[i];
        const bool detached = !discarded.empty() && std::ranges::all_of(attached, [&](const auto& wire) {
            const auto& planned = cleanup[wire.first];
            return !planned.whole && !planned.keep_routes && !planned.branches.empty() && planned.branches[wire.second];
        });
        if (detached && rows.boolean("PageConnector", connector.object, "Connected")) {
            rows.resolve(connector.object, "UnattachedBus", buses.owners[attached.front().first].object);
        } else {
            rows.update("PageConnector", connector.object, {{"UnattachedBus", std::int64_t{-1}}});
        }
    }
    rows.assembler().erase_closed_subtrees(discarded);
    if (!discarded.empty() && normalize->report)
        normalize->report->notices.push_back({"bus-modernization", std::string(format),
            "Removed " + std::to_string(discarded.size() - discarded_buses) + " canceled bus branches and "
                + std::to_string(discarded_buses) + " isolated buses.", {},
            "No electrical membership or retained route was removed.",
            Severity::info, Operation::import_, normalize->file, normalize->label});
}

void bind_saved_active_route(LibraryImport& rows, Node owner, std::string_view type, SavedRoutes& routes,
                             std::int64_t line, std::int64_t point) {
    routes.active = routes.keys.find(line);
    if (routes.active) {
        const auto& selected = routes.wires[*routes.active];
        if (point >= 0 && static_cast<std::uint64_t>(point) < selected.points.size()) {
            rows.resolve(owner, "ActiveRoute", selected.points[static_cast<std::size_t>(point)]);
        } else {
            rows.resolve(owner, "ActiveRoute", selected.object);
            if (point != -1) rows.update(type, owner, {{"UnavailableActivePoint", point}});
        }
    } else if (line != -1 || point != -1) {
        rows.update(type, owner, {{"ActiveRoute", UnresolvedReference{{{"Line", line}, {"Point", point}}}}});
    }
}

WireTargets saved_wire_segment(const SavedWire& wire, std::int64_t point, bool clamp) {
    if (wire.points.size() < 2) return {};
    const auto maximum = static_cast<std::int64_t>(wire.points.size() - 1);
    if (clamp) point = std::clamp(point, std::int64_t{1}, maximum);
    if (point <= 0 || point > maximum) return {};
    const auto index = static_cast<std::size_t>(point);
    return {wire.points[index], wire.points[index - 1]};
}

void bind_saved_wire_end(LibraryImport& rows, const SavedWire& wire, bool bus, std::size_t side, const WireTargets& links) {
    constexpr std::array endpoint_fields{"Endpoint1", "Endpoint2"};
    constexpr std::array start_fields{"SegmentStart1", "SegmentStart2"};
    constexpr std::array mode_fields{"FreeMode1", "FreeMode2"};
    const std::string_view type = bus ? "BusWire" : "Wire";
    const auto& end = wire.ends[side];
    if (wire_endpoint_is_free(bus, end.mode)) {
        if (end.mode != (bus ? 0 : -1)) rows.update(type, wire.object, {{mode_fields[side], end.mode}});
        return;
    }
    if (links.target) {
        rows.resolve(wire.object, endpoint_fields[side], *links.target);
        if (links.start) rows.resolve(wire.object, start_fields[side], *links.start);
        return;
    }
    const bool pin = !bus && end.mode == 0;
    const bool connector = bus && end.mode == 4;
    const bool local = end.mode == (bus ? 2 : 1);
    UnresolvedReference missing{{{"Mode", end.mode}, {"Object", end.object}}};
    if (!connector) missing.selector.push_back({"Point", end.point});
    if (!pin && !connector && !local) missing.selector.push_back({"Owner", end.owner});
    rows.update(type, wire.object, {{endpoint_fields[side], std::move(missing)}});
}

} // namespace diptrace::detail
