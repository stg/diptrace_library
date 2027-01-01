#include "pcb_dip_lookup.hpp"
#include "pcb_dip_wire.hpp"
#include "pcb_pair_pad_inference.hpp"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;
constexpr std::array side_points{"PosPoints", "NegPoints"};
constexpr std::array point_kinds{"PosPoint", "NegPoint"};
constexpr std::array point_types{"PcbPositivePoints", "PcbNegativePoints"};
constexpr std::array trace_types{"PcbPositiveTraces", "PcbNegativeTraces"};
constexpr std::array trace_collections{"PosSeparateTraces", "NegSeparateTraces"};
constexpr std::array trace_kinds{"PosTrace", "NegTrace"};
constexpr std::array net_fields{"PosNet", "NegNet"};

template<class Choices>
void select_ordinal(LibraryImport& rows, const wire::Reader& input, Node row, std::string_view field,
                    std::int64_t index, const Choices& choices, auto&& node) {
    if (index < 0) return;
    if (static_cast<std::uint64_t>(index) >= choices.size())
        throw wire::ReadError(input.position(), "differential routing selection is outside its saved collection");
    rows.resolve(row, field, node(choices[static_cast<std::size_t>(index)]));
}

void select_layer_via(LibraryImport& rows, const wire::Reader& input, const DipPreamble& head, Node point,
                      std::int64_t layer, std::int64_t via) {
    select_ordinal(rows, input, point, "Layer", layer, head.layers, [](const auto& row) { return row.layer; });
    select_ordinal(rows, input, point, "Via", via, head.vias, [](Node style) { return style; });
}

void set_error_selection(LibraryImport& rows, Node error, std::string_view field, std::int64_t index,
                         const auto& choices, auto&& node) {
    if (index < 0) return;
    if (static_cast<std::uint64_t>(index) < choices.size())
        rows.resolve(error, field, node(choices[static_cast<std::size_t>(index)]));
    else rows.update("PcbDesignError", error, {{std::string(field), UnresolvedReference{{{"Index", index}}}}});
}
} // namespace

std::vector<DipPairSlot> DipInput::read_pairs(const DipPreamble& head, std::span<const DipNetSlot> nets, bool removed) {
    const auto collection = rows_.append(removed ? "PcbRemovedDifferentialPairs" : "PcbDifferentialPairs", head.board,
        removed ? "RemovedDifferentialPairs" : "DifferentialPairs");
    const auto count = input_.count(removed ? "removed differential pairs" : "differential pairs");
    std::vector<DipPairSlot> slots;
    slots.reserve(count);
    std::unordered_map<std::int64_t, Node> by_net;
    if (count) for (const auto& net : nets) if (net.net) by_net.emplace(net.key, *net.net);
    for (auto remaining = count; remaining; --remaining) {
        const auto enabled = input_.boolean();
        auto name = text();
        const auto key = integer();
        const std::array net_keys{integer(), integer()};
        const auto class_index = integer();
        const auto custom = input_.boolean();
        const auto ink = color();
        auto& slot = slots.emplace_back(DipPairSlot{PcbImportPair{{}, net_keys, key, {}, {}, {}}});
        slot.class_index = class_index;
        std::optional<Node> segments;
        if (enabled || removed) {
            slot.pair = rows_.append(removed ? "PcbRemovedDifferentialPair" : "PcbDifferentialPair", collection,
                removed ? "RemovedDifferentialPair" : "DifferentialPair", {{"Enabled", enabled}, {"Name", std::move(name)},
                    {"CustomColor", custom}, {"TraceColor", ink}});
            for (std::size_t side = 0; side < net_keys.size(); ++side) {
                const auto net = by_net.find(net_keys[side]);
                if (net == by_net.end()) throw wire::ReadError(input_.position(), "unresolved saved differential-pair net");
                rows_.resolve(*slot.pair, net_fields[side], net->second);
            }
            select_ordinal(rows_, input_, *slot.pair, "Class", class_index, head.classes,
                [](const auto& row) { return row.net_class; });
            (void)rows_.append("PcbPairedPads", *slot.pair, "PadPoints");
            segments = rows_.append("PcbPairSegments", *slot.pair, "Segments");
        }
        for (auto pad_count = input_.count("paired pads"); pad_count; --pad_count) {
            const std::array keys{DipPadKey{integer(), integer()}, DipPadKey{integer(), integer()}};
            if (slot.pair) slot.pads.push_back(keys);
        }
        for (auto segment_count = input_.count("paired segments"); segment_count; --segment_count) {
            const std::array trace_keys{integer(), integer()};
            const auto start_point = integer(), end_point = integer(), start_segment = integer(), end_segment = integer();
            auto& segment = slot.segments.emplace_back(DipPairSegment{{}, trace_keys,
                {{{start_segment, start_point}, {end_segment, end_point}}}, {}});
            std::optional<Node> centers;
            if (segments) {
                segment.segment = rows_.append("PcbPairSegment", *segments, "Segment");
                centers = rows_.append("PcbPairCenters", *segment.segment, "CenterPoints");
            }
            for (auto center_count = input_.count("paired center points"); center_count; --center_count) {
                const auto x = input_.number(), y = input_.number();
                const auto layer = integer(), via = integer();
                (void)integer(); // Orientation is calculated from the segment geometry.
                const auto type = integer();
                auto& center = segment.centers.emplace_back(DipPairCenter{});
                for (auto& side : center.sides) side.trace_range = {integer(), integer()};
                const auto trace_side = integer();
                const auto necked = input_.boolean(), selected = input_.boolean(), phase_error = input_.boolean();
                if (centers) {
                    center.center = rows_.append("PcbPairCenter", *centers, "CenterPoint",
                        {{"X", x}, {"Y", y}, {"Type", type}, {"PosTraceSide", trace_side},
                         {"Necked", necked}, {"Selected", selected}, {"PhaseError", phase_error}});
                    select_layer_via(rows_, input_, head, *center.center, layer, via);
                }
                for (std::size_t side = 0; side < center.sides.size(); ++side) {
                    auto& saved = center.sides[side];
                    if (center.center) saved.points = rows_.append(point_types[side], *center.center, side_points[side]);
                    saved.count = input_.count("differential side points");
                    for (auto points = saved.count; points; --points) {
                        const auto px = input_.number(), py = input_.number();
                        const auto on = input_.boolean();
                        if (saved.points) (void)rows_.append("PcbPairSidePoint", *saved.points, point_kinds[side],
                            {{"X", px}, {"Y", py}, {"Selected", on}});
                    }
                }
            }
        }
    }
    return slots;
}

DipPairRouting DipInput::initial_pairs(const DipPreamble& head, const DipSettings& settings, std::span<DipNetSlot> nets) {
    DipPairRouting routing;
    const bool has_pairs = version_ >= 40;
    if (has_pairs) {
        for (const auto& saved : head.classes) {
            rows_.update("PcbNetClass", saved.net_class, {{"Phase", input_.number()}, {"Phase_ErrorLength", input_.number()}});
            const auto rows = rows_.children(*rows_.child(saved.net_class, "LayProperties"), "LayProperty");
            for (std::uint32_t i = 0; i < saved.saved_layer_count; ++i) {
                const auto width = input_.number(), gap = input_.number(), length = input_.number();
                if (i < rows.size()) rows_.update("PcbClassLayerProperty", rows[i],
                    {{"Neck_Width", width}, {"Neck_DifClearance", gap}, {"Neck_MaxLength", length}});
            }
        }
        routing.current = read_pairs(head, nets, false);
    }
    for (auto& net : nets) for (auto& trace : net.traces) {
        const auto points = trace.points ? rows_.children(*trace.points, "Point") : std::vector<Node>{};
        for (std::uint32_t i = 0; i < trace.point_count; ++i) {
            const auto center = has_pairs ? integer() : -1;
            const auto forward = has_pairs ? input_.number() : 0.;
            const auto back = has_pairs ? input_.number() : 0.;
            if (points.empty()) continue;
            const auto point = points[i];
            if (center >= 0) trace.pair_points.push_back({point, i, center});
            if (forward > dip_unavailable_phase) rows_.update("PcbTracePoint", point, {{"PhaseFwd", forward}});
            if (back > dip_unavailable_phase) rows_.update("PcbTracePoint", point, {{"PhaseBack", back}});
        }
    }
    if (!has_pairs) {
        (void)rows_.append("PcbDifferentialPairs", head.board, "DifferentialPairs");
        (void)rows_.append("PcbRemovedDifferentialPairs", head.board, "RemovedDifferentialPairs");
        return routing;
    }
    for (const auto& saved : settings.results) {
        const auto type = integer(), layer = integer(), first = integer(), second = integer();
        if (!saved.error) continue;
        rows_.update("PcbDesignError", *saved.error, {{"RuleType", type}});
        set_error_selection(rows_, *saved.error, "RuleLayer", layer, head.layers, [](const auto& row) { return row.layer; });
        const auto class_record = [](const auto& row) { return row.net_class; };
        set_error_selection(rows_, *saved.error, "NetClass1", first, head.classes, class_record);
        set_error_selection(rows_, *saved.error, "NetClass2", second, head.classes, class_record);
    }
    if (version_ != 40 || input_.remaining()) routing.removed = read_pairs(head, nets, true);
    else (void)rows_.append("PcbRemovedDifferentialPairs", head.board, "RemovedDifferentialPairs");
    return routing;
}

void DipInput::extend_pair_sides(const DipPreamble& head, const DipPairSlot& pair) {
    for (const auto& segment : pair.segments) for (const auto& center : segment.centers)
        for (std::size_t side = 0; side < center.sides.size(); ++side) {
            const auto& saved = center.sides[side];
            const auto points = saved.points ? rows_.children(*saved.points, point_kinds[side]) : std::vector<Node>{};
            for (std::uint32_t i = 0; i < saved.count; ++i) {
                const auto layer = integer(), via = integer();
                const auto necked = input_.boolean();
                if (points.empty()) continue;
                select_layer_via(rows_, input_, head, points[i], layer, via);
                rows_.update("PcbPairSidePoint", points[i], {{"Necked", necked}});
            }
        }
}

void DipInput::separate_traces(const DipPreamble& head, DipPairSlot& pair, std::size_t side) {
    const auto collection = pair.pair ? std::optional{rows_.append(trace_types[side], *pair.pair, trace_collections[side])} : std::nullopt;
    for (auto count = input_.count("separate traces"); count; --count) {
        std::array<DipRouteEnd, 2> ends;
        for (auto& end : ends) end = {-1, integer(), integer(), integer()};
        for (auto& end : ends) end.kind = integer();
        const auto selected = input_.boolean();
        const auto group = integer(), peer = integer(), key = integer();
        auto trace = read_trace_points(collection, trace_kinds[side], head, ends, selected, group, key, true);
        if (trace.trace) pair.separate[side].push_back({std::move(trace), peer});
        else pair.discarded_route_points[side] += trace.point_count;
    }
}

void DipInput::routing_extensions(const DipPreamble& head, DipPairRouting& routing, std::span<DipNetSlot> nets,
                                 std::span<DipPlacement> placements) {
    if (version_ <= 40) return;
    routing.last_checks = drc_settings(head, "LastDRC");
    for (auto& pair : routing.current) {
        const auto automatic = input_.boolean();
        const auto mode = integer();
        if (pair.pair) rows_.update("PcbDifferentialPair", *pair.pair, {{"AutoPadPoints", automatic}, {"RouteMode", mode}});
        extend_pair_sides(head, pair);
        for (std::size_t side = 0; side < pair.separate.size(); ++side) separate_traces(head, pair, side);
    }
    for (auto& net : nets) for (auto& trace : net.traces) {
        (void)integer(); // The separate route owns the ordinary peer selector.
        for (auto& end : trace.ends) end.kind = integer();
        const auto points = trace.points ? rows_.children(*trace.points, "Point") : std::vector<Node>{};
        auto member = trace.pair_points.begin();
        for (std::uint32_t i = 0; i < trace.point_count; ++i) {
            const auto subpoint = integer();
            const auto necked = input_.boolean();
            if (!points.empty()) rows_.update("PcbTracePoint", points[i], {{"PairNecked", necked}});
            if (member != trace.pair_points.end() && member->position == i) (member++)->side = subpoint;
        }
    }
    for (const auto& pair : routing.removed) extend_pair_sides(head, pair);
    bind_memberships(nets, placements);
}

void DipInput::fractional_viewport(const DipPreamble& head) {
    if (version_ >= 42) rows_.update("PcbDocument", head.document, {{"Xpos", input_.number()}, {"Ypos", input_.number()}});
}

namespace {
using PairedPads = PcbMatchedPads<DipPadSlot>;
using PadLocation = PcbPairPadLocation<DipPadSlot>;

double pair_span_limit(LibraryImport& rows, const DipPreamble& head, const DipPairSlot& pair, std::size_t offset) {
    const auto* chosen = dip_saved_at(head.classes, pair.class_index);
    if (!chosen) throw wire::ReadError(offset, "unresolved automatic differential-pair class");
    return pcb_pair_span_limit(rows, head.classes.front().net_class, chosen->net_class);
}

std::unordered_set<const DipPadSlot*> routed_pair_pads(const DipPairRouting& routing, const DipSavedPads& pads,
        const DipSavedTraces& traces, std::span<const DipNetSlot> nets) {
    std::unordered_set<const DipPadSlot*> tagged, attached;
    std::unordered_set<const DipTraceSlot*> segment_traces, peers;
    for (const auto& pair : routing.current) if (pair.pair) {
        for (const auto& row : pair.pads) for (const auto& key : row)
            if (const auto* pad = pads.find(key)) tagged.insert(pad);
        for (std::size_t side = 0; side < pair.nets.size(); ++side) {
            for (const auto& segment : pair.segments) if (segment.traces[side] >= 0)
                if (const auto* trace = traces.find(pair.nets[side], segment.traces[side])) segment_traces.insert(trace);
            for (const auto& separate : pair.separate[side]) if (separate.peer >= 0)
                if (const auto* trace = traces.find(pair.nets[side], separate.peer)) peers.insert(trace);
        }
    }
    if (!tagged.empty())
        for (const auto& net : nets) for (const auto& trace : net.traces) {
            if (!trace.trace || (peers.contains(&trace) && !segment_traces.contains(&trace))) continue;
            for (const auto& end : trace.ends) if (end.kind == 0)
                if (const auto* pad = pads.find({end.object, end.member}); tagged.contains(pad)) attached.insert(pad);
        }
    return attached;
}
} // namespace

void DipInput::bind_differential_routes(const DipPreamble& head, std::span<DipPlacement> placements,
        std::span<const DipNetSlot> nets, const DipPairRouting& routing, const Diagnostics& diagnostics) {
    const auto published = [](const DipPairSlot& pair) { return pair.pair.has_value(); };
    if (!std::ranges::any_of(routing.current, published) && !std::ranges::any_of(routing.removed, published)) return;
    const auto offset = input_.position();
    const DipSavedTraces traces(nets);
    const DipSavedPads pads(placements, offset);
    const bool refresh_members = version_ == 40 || std::ranges::any_of(routing.current,
        [](const DipPairSlot& pair) { return pair.pair && pair.pads.empty(); });
    std::unordered_map<std::int64_t, std::vector<PadLocation>> pad_locations;
    std::unordered_set<const DipPadSlot*> attached;
    if (refresh_members) {
        for (const auto& pair : routing.current) if (pair.pair)
            for (const auto net : pair.nets) pad_locations.try_emplace(net);
        attached = routed_pair_pads(routing, pads, traces, nets);
        for (const auto& component : placements) if (component.component)
            for (const auto& slot : component.pads) if (slot) {
                const auto locations = pad_locations.find(slot->net);
                if (locations == pad_locations.end()) continue;
                locations->second.push_back(pcb_pair_pad_location(rows_, *slot, *component.component, *component.pattern));
            }
    }
    PcbImportPairLinks geometry;
    const PcbImportTraceLookup trace_at = [&](std::int64_t net, std::int64_t key) { return traces.find(net, key); };
    std::size_t refreshed_pairs = 0;
    for (const auto* pairs : {&routing.current, &routing.removed}) for (const auto& pair : *pairs) {
        if (!pair.pair) continue;
        const bool current = pairs == &routing.current;
        std::vector<PairedPads> previous;
        previous.reserve(pair.pads.size());
        for (const auto& row : pair.pads) previous.push_back({pads.find(row[0]), pads.find(row[1])});
        const auto matches = [&](const PairedPads& row) {
            return row[0] && row[1] && row[0]->net == pair.nets[0] && row[1]->net == pair.nets[1];
        };
        const bool automatic = !refresh_members || !current || version_ == 40
            || rows_.boolean("PcbDifferentialPair", *pair.pair, "AutoPadPoints");
        const bool infer = refresh_members && current && (automatic || !std::ranges::all_of(previous, matches));
        std::vector<PairedPads> inferred;
        std::vector<std::int64_t> current_positions;
        if (infer) {
            const auto& positive = pad_locations.at(pair.nets[0]);
            const auto& negative = pad_locations.at(pair.nets[1]);
            if (!positive.empty() && !negative.empty())
                inferred = infer_pcb_pair_members<DipPadSlot>(positive, negative, previous, attached, pair_span_limit(rows_, head, pair, offset));
            if (!automatic) rows_.update("PcbDifferentialPair", *pair.pair, {{"AutoPadPoints", true}});
            if (!automatic || previous != inferred) ++refreshed_pairs;
            current_positions = remap_pcb_pair_pads<DipPadSlot>(previous, inferred);
        }
        const auto& retained = infer ? inferred : previous;
        std::vector<Node> paired_rows;
        const auto pad_points = rows_.child(*pair.pair, "PadPoints");
        for (std::size_t i = 0; i < retained.size(); ++i) {
            const auto row = rows_.append("PcbPairedPad", *pad_points, "PadPoint");
            paired_rows.push_back(row);
            for (std::size_t side = 0; side < retained[i].size(); ++side) {
                const auto* pad = retained[i][side];
                if (!infer && ((!pad && pair.pads[i][side] != DipPadKey{-1, -1}) || (pad && pad->net != pair.nets[side])))
                    throw wire::ReadError(offset, "unresolved or contradictory paired pad");
                if (pad) rows_.resolve(row, pair_pad_fields[side], pad->pad);
            }
        }
        try {
            geometry.bind(rows_, pair, current, paired_rows, current_positions, trace_at);
        } catch (const ReferenceError& error) { throw wire::ReadError(offset, error.what()); }
    }
    try { geometry.finish(rows_, "dip", diagnostics); }
    catch (const ReferenceError& error) { throw wire::ReadError(offset, error.what()); }
    if (refreshed_pairs && diagnostics.report)
        diagnostics.report->notices.push_back({"automatic-pair-members", "dip",
            "Regenerated automatic differential-pair members and their endpoint references (" + std::to_string(refreshed_pairs) + ").",
            {}, "Calculated membership follows current pads, routing and class rules.", Severity::info, Operation::import_,
            diagnostics.file, diagnostics.label});
}

} // namespace diptrace::detail
