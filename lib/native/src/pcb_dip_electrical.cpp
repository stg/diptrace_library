#include "pcb_dip_lookup.hpp"
#include "pcb_net_members.hpp"
#include "pcb_teardrop_fields.hpp"

#include <algorithm>
#include <iterator>
#include <unordered_map>
#include <unordered_set>

namespace diptrace::detail {
using Node = LibraryImport::Node;

DipSavedPads::DipSavedPads(std::span<DipPlacement> placements, std::size_t offset) : offset_(offset) {
    std::unordered_set<std::int64_t> local;
    for (auto& slot : placements) if (slot.component) {
        components_.insert(slot.key);
        local.clear();
        for (auto& pad : slot.pads) if (pad) {
            if (!local.insert(pad->key).second) throw wire::ReadError(offset_, "ambiguous pad key in a saved placement");
            pads_.push_back({{slot.key, pad->key}, &*pad});
        }
    }
    std::ranges::sort(pads_, {}, &Entry::key);
}

DipPadSlot* DipSavedPads::find(DipPadKey key) const {
    const auto found = std::ranges::lower_bound(pads_, key, {}, &Entry::key);
    if (found == pads_.end() || found->key != key) return nullptr;
    if (const auto next = std::next(found); next != pads_.end() && next->key == key)
        throw wire::ReadError(offset_, "ambiguous saved PCB pad reference");
    return found->pad;
}

DipNetIndex index_dip_nets(std::span<const DipNetSlot> nets, std::size_t offset) {
    DipNetIndex index;
    for (const auto& slot : nets) if (slot.net && !index.emplace(slot.key, *slot.net).second)
        throw wire::ReadError(offset, "ambiguous saved PCB net key");
    return index;
}

DipSavedTraces::DipSavedTraces(std::span<const DipNetSlot> nets) {
    for (const auto& net : nets) for (const auto& trace : net.traces) if (trace.trace)
        slots_.emplace_back(std::pair{net.key, trace.key}, &trace);
    std::ranges::sort(slots_, {}, &Entry::first);
}

const DipTraceSlot* DipSavedTraces::find(std::int64_t net, std::int64_t trace) const {
    const auto key = std::pair{net, trace};
    const auto found = std::ranges::lower_bound(slots_, key, {}, &Entry::first);
    return found != slots_.end() && found->first == key ? found->second : nullptr;
}

namespace {
void bind_memberships(LibraryImport& rows, std::span<DipNetSlot> slots, const DipSavedPads& pads,
        const DipNetIndex& nets, std::span<const DipPlacement> placements, std::size_t offset) {
    for (auto& slot : slots) if (slot.net) {
        auto recovered = recover_pcb_members(slot.traces, slot.key,
            [&](std::int64_t key) { return pads.has_component(key); },
            [&](const PcbImportKey& key) { return pads.find(key); });
        if (recovered) slot.saved_members = std::move(*recovered);
    }
    for (const auto& placement : placements) for (const auto& pad : placement.pads)
        if (pad && pad->net >= 0 && !nets.contains(pad->net))
            throw wire::ReadError(offset, "unresolved saved pad net key");

    std::unordered_set<const DipPadSlot*> listed;
    for (auto& slot : slots) if (slot.net) {
        for (const auto& key : slot.saved_members) {
            if (const auto error = bind_pcb_net_member(rows, *slot.members, pads.find(key), slot.key, listed))
                throw wire::ReadError(offset, error);
        }
        // Keep no duplicate membership selectors after binding this stage.
        std::vector<DipPadKey>().swap(slot.saved_members);
    }
    for (const auto& placement : placements) for (const auto& pad : placement.pads)
        if (pad && pad->net >= 0 && !listed.contains(&*pad))
            rows.resolve(pad->pad, "DirectNet", nets.at(pad->net));
}
} // namespace

std::vector<DipNetSlot> DipInput::electrical(const DipPreamble& head, std::span<DipPlacement> placements) {
    const DipSavedPads pads(placements, input_.position());
    const auto ratlines = rows_.append("PcbRatlines", head.board, "Ratlines");
    for (auto count = input_.count("connections"); count; --count) {
        const auto enabled = input_.boolean();
        const auto x1 = input_.number(), y1 = input_.number(), x2 = input_.number(), y2 = input_.number();
        const auto first = integer(), second = integer(), pad1 = integer(), pad2 = integer();
        const auto hidden = version_ > 33 && input_.boolean();
        (void)append_pcb_ratline(rows_, ratlines, {x1, y1, x2, y2, {{{first, pad1}, {second, pad2}}}, enabled, hidden},
            [&](PcbImportKey key) { return pads.find(key); });
    }
    const auto nets = rows_.append("PcbNets", head.board, "Nets");
    std::vector<DipNetSlot> slots;
    for (auto count = input_.count("nets"); count; --count) slots.push_back(read_net(nets, head));
    const auto by_key = index_dip_nets(slots, input_.position());
    for (const auto& layer : head.layers) if (layer.net >= 0) {
        const auto net = by_key.find(layer.net);
        if (net == by_key.end()) throw wire::ReadError(input_.position(), "unresolved saved plane net");
        rows_.resolve(layer.layer, "Net", net->second);
    }
    if (version_ <= 40) detail::bind_memberships(rows_, slots, pads, by_key, placements, input_.position());
    return slots;
}

void DipInput::bind_memberships(std::span<DipNetSlot> nets, std::span<DipPlacement> placements) {
    detail::bind_memberships(rows_, nets, DipSavedPads(placements, input_.position()),
        index_dip_nets(nets, input_.position()), placements, input_.position());
}

DipNetSlot DipInput::read_net(Node nets, const DipPreamble& head) {
    DipNetSlot slot;
    const auto enabled = input_.boolean();
    (void)input_.boolean();
    const auto active_point = integer(), active_line = integer();
    (void)integer();
    const auto key = integer(), route = integer();
    const auto width = input_.number(), clearance = input_.number();
    auto name = text();
    (void)input_.take(2 * wire::number_bytes); // Compatibility dimensions belong to the selected style.
    (void)input_.boolean();
    const auto hidden = input_.boolean(), locked = input_.boolean(), length = input_.boolean(), custom = input_.boolean();
    const auto shade = color(), net_class = integer();
    std::optional<Node> traces;
    if (enabled) {
        slot.key = key;
        slot.routing_copy = {width, clearance};
        slot.net = rows_.append("PcbNet", nets, "Net", {{"Enabled", true}, {"Name", std::move(name)},
            {"ActivePoint", active_point}, {"ActiveLine", active_line}, {"RouteMode", route},
            {"HideRatlines", hidden}, {"Locked", locked},
            {"ShowLength", length}, {"CustomColor", custom}, {"TraceColor", shade}});
        if (net_class >= 0) {
            if (static_cast<std::uint64_t>(net_class) >= head.classes.size())
                throw wire::ReadError(input_.position(), "net class is outside the saved class list");
            rows_.resolve(*slot.net, "Class", head.classes[static_cast<std::size_t>(net_class)].net_class);
        }
        slot.members = rows_.append("PcbNetMembers", *slot.net, "Pads");
        traces = rows_.append("PcbTraces", *slot.net, "Traces");
    }
    for (auto count = input_.count("net pads"); count; --count) {
        const auto component = integer(), pad = integer();
        if (enabled) slot.saved_members.emplace_back(component, pad);
    }
    std::unordered_set<std::int64_t> trace_keys;
    for (auto count = input_.count("traces"); count; --count) {
        auto trace = read_trace(traces, head);
        if (enabled && !trace_keys.insert(trace.key).second)
            throw wire::ReadError(input_.position(), "ambiguous saved trace key");
        slot.traces.push_back(trace);
    }
    return slot;
}

DipTraceSlot DipInput::read_trace(std::optional<Node> traces, const DipPreamble& head) {
    std::array<DipRouteEnd, 2> ends;
    for (auto& end : ends) end = {free_end, integer(), integer(), integer()};
    for (auto& end : ends) end.kind = input_.boolean() ? 1 : pad_end;
    for (auto& end : ends) if (input_.boolean()) end.kind = free_end;
    const auto selected = input_.boolean();
    const auto group = integer(), key = integer();
    return read_trace_points(traces, "Trace", head, ends, selected, group, key, false);
}

DipTraceSlot DipInput::read_trace_points(std::optional<Node> traces, std::string_view kind, const DipPreamble& head,
        std::array<DipRouteEnd, 2> ends, bool selected, std::int64_t group, std::int64_t key, bool separate) {
    const auto count = input_.count("trace points");
    DipTraceSlot slot{{}, {}, ends, key, group, count};
    if (traces) {
        slot.trace = rows_.append(separate ? "PcbSeparateTrace" : "PcbTrace", *traces, kind, {{"Selected", selected}});
        slot.points = rows_.append("PcbTracePoints", *slot.trace, "Points");
    }
    for (auto remaining = count; remaining; --remaining) {
        const auto x = input_.number(), y = input_.number();
        const auto layer = integer();
        (void)integer(); // Direction is reconstructed from the geometry.
        const auto width = input_.number();
        (void)input_.number();
        (void)input_.boolean();
        const auto jumper = integer();
        const auto arc = input_.boolean();
        const auto via = integer();
        (void)input_.number();
        (void)integer();
        (void)integer();
        const auto point_selected = input_.boolean();
        const auto necked = separate && input_.boolean();
        if (!slot.points) continue;
        const auto point = rows_.append("PcbTracePoint", *slot.points, "Point",
            {{"X", x}, {"Y", y}, {"Width", width}, {"Jumper", jumper}, {"Arc", arc}, {"Selected", point_selected}});
        if (separate) rows_.update("PcbTracePoint", point, {{"PairNecked", necked}});
        if (layer >= 0) {
            if (static_cast<std::uint64_t>(layer) >= head.layers.size())
                throw wire::ReadError(input_.position(), "trace point layer is outside the saved copper stack");
            rows_.resolve(point, "Layer", head.layers[static_cast<std::size_t>(layer)].layer);
        }
        if (via >= 0) {
            if (static_cast<std::uint64_t>(via) >= head.vias.size())
                throw wire::ReadError(input_.position(), "trace point via is outside the saved style list");
            rows_.resolve(point, "Via", head.vias[static_cast<std::size_t>(via)]);
        }
    }
    return slot;
}

void DipInput::teardrop_parameters(std::optional<Node> owner) {
    std::array<NamedValue, pcb_teardrop_fields.size()> values;
    auto next = values.begin();
    for (const auto& field : pcb_teardrop_fields) {
        auto value = std::holds_alternative<std::int64_t>(field.default_value) ? Value{integer()} : Value{input_.number()};
        if (owner) *next++ = {std::string(field.name), std::move(value)};
    }
    if (owner && !default_pcb_teardrop_fields(values))
        (void)rows_.append("TeardropParameters", *owner, "TeardropParams", values);
}

void DipInput::teardrops(const DipPreamble& head, std::span<const DipPlacement> placements,
                         std::span<DipNetSlot> nets, const Diagnostics& diagnostics) {
    if (version_ < 49) return;
    for (const auto& placement : placements)
        for (const auto& slot : placement.pads) teardrop_parameters(slot ? std::optional{slot->pad} : std::nullopt);
    std::size_t stale = 0;
    std::vector<std::pair<Node, std::size_t>> pending;
    for (auto& net : nets) {
        teardrop_parameters(net.net);
        pending.clear();
        for (const auto& trace : net.traces) {
            const auto members = trace.trace ? std::optional{rows_.append("PcbTraceTeardrops", *trace.trace, "ConnectedTeardrops")}
                                             : std::nullopt;
            for (auto count = input_.count("trace teardrop selections"); count; --count) {
                const auto index = integer();
                if (members && index >= 0) pending.emplace_back(*members, static_cast<std::size_t>(index));
            }
        }

        const auto collection = net.net ? std::optional{rows_.append("PcbTeardrops", *net.net, "Teardrops")} : std::nullopt;
        for (auto count = input_.count("net teardrops"); count; --count) {
            const auto layer = integer();
            const auto x = input_.number(), y = input_.number();
            std::optional<Node> points;
            if (collection) {
                if (layer < 0 || static_cast<std::size_t>(layer) >= head.layers.size())
                    throw wire::ReadError(input_.position(), "unresolved teardrop copper layer");
                const auto polygon = rows_.append("PcbTeardrop", *collection, "Teardrop", {{"DrawX", x}, {"DrawY", y}});
                rows_.resolve(polygon, "Layer", head.layers[static_cast<std::size_t>(layer)].layer);
                net.teardrops.emplace_back(polygon);
                points = rows_.append("Points", polygon, "Points");
            }
            for (auto vertices = input_.count("teardrop polygon points"); vertices; --vertices) {
                const auto px = input_.number(), py = input_.number();
                if (points) (void)rows_.append("Point", *points, "pt", {{"X", px}, {"Y", py}});
            }
        }
        for (const auto& [members, index] : pending) {
            if (index < net.teardrops.size()) {
                const auto member = rows_.append("PcbTraceTeardrop", members, "Item");
                rows_.resolve(member, "Teardrop", *net.teardrops[index]);
            } else ++stale;
        }
    }
    if (stale && diagnostics.report) diagnostics.report->notices.push_back({"stale-trace-teardrops", "dip",
        "Removed trace selections whose supplied teardrops no longer exist (" + std::to_string(stale) + ").", {},
        "Valid polygon geometry and trace selections are retained.", Severity::info, Operation::import_,
        diagnostics.file, diagnostics.label});
}

void DipInput::normalize_traces(std::span<DipNetSlot> nets, DipPairRouting& pairs, const Diagnostics& diagnostics) {
    std::vector<PcbImportNetRoutes> routes;
    routes.reserve(nets.size());
    for (auto& net : nets) routes.push_back({net.key, net.traces, net.teardrops});
    const auto removed = normalize_pcb_routes(rows_, routes, TraceCoordinates::dip_wire_grid, "dip", diagnostics);
    if (removed.empty()) return;
    for (auto* collection : {&pairs.current, &pairs.removed}) for (auto& pair : *collection)
        if (pair.pair) clear_removed_pcb_pair_traces(pair, removed);
}

void DipInput::bind_trace_endpoints(std::span<DipPlacement> placements, std::span<const DipNetSlot> nets,
                                   const DipPairRouting& routing, const Diagnostics& diagnostics) {
    const auto offset = input_.position();
    const DipSavedPads pads(placements, offset);
    const DipSavedTraces ordinary(nets);

    PcbImportPairScopes scopes;
    try {
        for (const auto& pair : routing.current) if (pair.pair) scopes.add(pair);
    } catch (const ReferenceError& error) { throw wire::ReadError(offset, error.what()); }
    constexpr std::array targets{"Target1", "Target2"};
    // Only paths used as targets need a positional point lookup during import.
    std::unordered_map<const DipTraceSlot*, std::vector<Node>> trace_points;
    const auto route_point = [&](const DipTraceSlot& slot, std::int64_t index) -> std::optional<Node> {
        const auto found = trace_points.find(&slot);
        const auto& points = found != trace_points.end() ? found->second
            : trace_points.emplace(&slot, rows_.children(*slot.points, "Point")).first->second;
        if (const auto* point = dip_saved_at(points, index)) return *point;
        return {};
    };
    std::size_t recovered_separate_ends = 0;
    const auto bind = [&](const DipTraceSlot& trace, std::int64_t net, std::optional<PcbImportPairScopes::Side> scope,
                          std::int64_t peer = -1) {
        for (std::size_t i = 0; i < trace.ends.size(); ++i) {
            const auto& end = trace.ends[i];
            if (unconnected(end)) continue;
            std::optional<Node> target;
            if (end.kind == pad_end) {
                if (const auto* pad = pads.find({end.object, end.member})) target = pad->pad;
            } else if (end.kind == trace_end) {
                if (const auto* found = ordinary.find(end.object, end.member)) target = route_point(*found, end.point);
            } else if (end.kind == segment_end || end.kind == separate_end) {
                try { target = scopes.target(rows_, end, net, scope); }
                catch (const ReferenceError& error) { throw wire::ReadError(offset, error.what()); }
            } else throw wire::ReadError(offset, "unknown saved trace endpoint kind");
            if (!target && scope && peer >= 0) {
                target = scopes.recover_separate_endpoint(rows_, trace, i, *scope, ordinary.find(net, peer));
                if (target) ++recovered_separate_ends;
            }
            if (!target) throw wire::ReadError(offset, "unresolved saved trace endpoint");
            rows_.resolve(*trace.trace, targets[i], *target);
        }
    };
    for (const auto& net : nets) for (const auto& trace : net.traces) if (trace.trace) bind(trace, net.key, {});
    for (const auto& pair : routing.current) if (pair.pair)
        for (std::size_t side = 0; side < pair.nets.size(); ++side)
            for (const auto& member : pair.separate[side])
                bind(member.route, pair.nets[side], PcbImportPairScopes::Side{&pair, side}, member.peer);
    report_recovered_separate_endpoints(recovered_separate_ends, "dip", diagnostics);
}

} // namespace diptrace::detail
