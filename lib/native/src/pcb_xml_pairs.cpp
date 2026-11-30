#include "pcb_xml_input.hpp"
#include "pcb_pair_pad_inference.hpp"

namespace diptrace::detail {
namespace {
constexpr std::array pair_names{"PcbDifferentialPair", "PcbRemovedDifferentialPair"};
constexpr std::array pair_prefix{"Pos", "Neg"};
constexpr std::array end_prefix{"Start", "End"};
constexpr auto segment_type = "PcbPairSegment", center_type = "PcbPairCenter", side_type = "PcbPairSidePoint";

std::size_t pair_side(std::string_view name) { return name.front() == 'P' ? 0 : 1; }
} // namespace

void PcbXmlInput::begin_pair_record(Tag tag, Node node, std::string_view name, xml::Position at) {
    switch (tag) {
    case Tag::pair: case Tag::removed_pair:
        pairs_.push_back({node, at, tag == Tag::removed_pair});
        break;
    case Tag::pair_segment:
        pairs_.back().data.segments.emplace_back().segment = node;
        break;
    case Tag::pair_center:
        pairs_.back().data.segments.back().centers.emplace_back().center = node;
        break;
    case Tag::pair_route: {
        const auto side = pair_side(name);
        auto& pair = pairs_.back();
        active_separate_ = &pair.data.separate[side].emplace_back(PcbImportSeparateTrace{{node, {}, {}, -1, -1, 0}});
        active_route_ = &active_separate_->route;
        pair.trace_positions[side].push_back(at);
        break;
    }
    default: break;
    }
}

bool PcbXmlInput::pair_record(Frame& row) {
    auto& f = row.fields;
    switch (row.tag) {
    case Tag::pair: case Tag::removed_pair: {
        auto& pair = pairs_.back();
        const auto type = pair_names[pair.removed];
        pair.enabled = f.boolean("Enabled", true);
        pair.data.key = f.integer("Id", pair_ordinals_[pair.removed]++);
        for (std::size_t side = 0; side < pair.data.nets.size(); ++side)
            pair.data.nets[side] = f.required(pair_net_fields[side]).integer();
        pair.class_key = f.integer("NetClass", -1);
        rows_.update(type, row.node, {{"Name", f.text("Name", u"")}, {"Enabled", pair.enabled},
            {"CustomColor", f.boolean("CustomColor", false)}, {"TraceColor", f.integer("TraceColor", 0)}});
        if (!pair.removed) {
            constexpr std::string_view modes[]{"Ratlines", "Correct Traces", "Full Reroute", "Dont Route"};
            const auto mode = f.take("RouteMode");
            rows_.update(type, row.node, {{"AutoPadPoints", f.boolean("AutoPadPoints", true)}, {"RouteMode", mode ? mode->choice(modes) : 0}});
        }
        if (!rows_.child(row.node, "PadPoints")) (void)rows_.append("PcbPairedPads", row.node, "PadPoints");
        break;
    }
    case Tag::paired_pad: {
        auto& pads = pairs_.back().data.pads;
        (void)f.integer("Id", static_cast<std::int64_t>(pads.size()));
        PcbImportPairedPad pad;
        for (std::size_t side = 0; side < pad.size(); ++side) {
            const std::string prefix = pair_prefix[side];
            pad[side] = {f.integer(prefix + "Comp", -1), f.integer(prefix + "Pad", -1)};
        }
        pads.push_back(pad);
        break;
    }
    case Tag::pair_segment: {
        auto& segments = pairs_.back().data.segments;
        auto& segment = segments.back();
        (void)f.integer("Id", static_cast<std::int64_t>(segments.size() - 1));
        for (std::size_t side = 0; side < segment.traces.size(); ++side)
            segment.traces[side] = f.integer(pair_segment_trace_fields[side], -1);
        for (std::size_t end = 0; end < segment.ends.size(); ++end) {
            const std::string prefix = end_prefix[end];
            segment.ends[end] = {f.integer(prefix + "Segment", -1), f.integer(prefix + "Point", -1)};
        }
        if (!rows_.child(row.node, "CenterPoints")) (void)rows_.append("PcbPairCenters", row.node, "CenterPoints");
        break;
    }
    case Tag::pair_center: {
        constexpr std::string_view kinds[]{"Paired", "Turn", "Connection", "Unpaired"};
        auto& centers = pairs_.back().data.segments.back().centers;
        (void)f.integer("Id", static_cast<std::int64_t>(centers.size() - 1));
        auto& center = centers.back();
        for (std::size_t side = 0; side < center.sides.size(); ++side) {
            const std::string prefix = pair_prefix[side];
            center.sides[side].trace_range = {f.integer(prefix + "Trace_StartPoint", -1), f.integer(prefix + "Trace_EndPoint", -1)};
        }
        read_route_coordinates(row, center_type);
        const auto kind = f.take("Type");
        rows_.update(center_type, row.node, {{"Type", kind ? kind->choice(kinds) : 0}});
        fields(row, row.node, center_type, Measure::integer, {"PosTraceSide", "PosShieldGroup", "NegShieldGroup"});
        fields(row, row.node, center_type, Measure::boolean, {"Necked", "Selected", "PhaseError"});
        break;
    }
    case Tag::pair_side_points:
        pairs_.back().data.segments.back().centers.back().sides[pair_side(row.name)].points = row.node;
        break;
    case Tag::pair_side_point: {
        auto& side = pairs_.back().data.segments.back().centers.back().sides[pair_side(row.name)];
        (void)f.integer("Id", side.count++);
        read_route_coordinates(row, side_type);
        fields(row, row.node, side_type, Measure::boolean, {"Necked", "Selected", "Arc"});
        fields(row, row.node, side_type, Measure::integer, {"Meander", "ShieldGroup"});
        fields(row, row.node, side_type, Measure::number, {"MeanderAngle"});
        break;
    }
    case Tag::pairs: case Tag::removed_pairs: case Tag::paired_pads: case Tag::pair_segments:
    case Tag::pair_centers: case Tag::pair_routes: break;
    default: return false;
    }
    return true;
}

void PcbXmlInput::bind_pairs(std::span<const PcbImportKey> removed, const PcbImportTraceLookup& trace_at,
                             PcbImportPairScopes& scopes) {
    if (pairs_.empty()) return;
    using Location = PcbPairPadLocation<SavedPad>;
    using Matched = PcbMatchedPads<SavedPad>;
    const auto current = [](const PairInput& pair) { return pair.enabled && !pair.removed; };
    const auto pad_at = [&](const PcbImportKey& key) { return saved_pad(key.first, key.second); };
    const bool refresh = std::ranges::any_of(pairs_, [&](const auto& pair) { return current(pair) && pair.data.pads.empty(); });
    std::unordered_map<std::int64_t, std::vector<Location>> locations;
    std::unordered_set<const SavedPad*> attached;
    for (auto& input : pairs_) clear_removed_pcb_pair_traces(input.data, removed);
    if (refresh) {
        std::unordered_set<const PcbImportTrace*> segment_traces, peers;
        std::unordered_set<const SavedPad*> tagged;
        for (const auto& input : pairs_) if (current(input)) {
            const auto& pair = input.data;
            for (const auto& row : pair.pads) for (const auto& key : row)
                if (const auto* pad = pad_at(key)) tagged.insert(pad);
            for (std::size_t side = 0; side < pair.nets.size(); ++side) {
                const auto net = pair.nets[side];
                locations.try_emplace(net);
                for (const auto& segment : pair.segments) if (segment.traces[side] >= 0)
                    if (const auto* trace = trace_at(net, segment.traces[side])) segment_traces.insert(trace);
                for (const auto& separate : pair.separate[side]) if (separate.peer >= 0)
                    if (const auto* trace = trace_at(net, separate.peer)) peers.insert(trace);
            }
        }
        if (!tagged.empty()) for (const auto& net : nets_) for (const auto& trace : net.routes) {
            if (!trace.trace || (peers.contains(&trace) && !segment_traces.contains(&trace))) continue;
            for (const auto& end : trace.ends) if (end.kind == pad_end)
                if (const auto* pad = saved_pad(end.object, end.member); tagged.contains(pad)) attached.insert(pad);
        }
        for (const auto& placement : placements_) {
            const auto pattern = *rows_.child(placement.node, "Pattern");
            for (auto index = placement.pad_begin; index < placement.pad_end; ++index) {
                const auto& pad = pads_[index];
                if (const auto net = locations.find(pad.net); net != locations.end())
                    net->second.push_back(pcb_pair_pad_location(rows_, pad, placement.node, pattern));
            }
        }
    }

    PcbImportPairLinks links;
    std::vector<Node> inactive;
    std::size_t refreshed = 0;
    for (auto& input : pairs_) {
        auto& pair = input.data;
        for (const auto& pads : pair.pads) for (const auto& [component, key] : pads)
            if (PcbImportKey{component, key} != PcbImportKey{-1, -1} && !saved_pad(component, key))
                throw xml::Error(input.position, "unresolved XML paired pad");
        for (const auto& side : pair.separate) for (const auto& trace : side) for (const auto& end : trace.route.ends)
            if (end.kind == pad_end && !saved_pad(end.object, end.member)) throw xml::Error(input.position, "unresolved XML pad reference");
        if (!input.enabled && !input.removed) {
            inactive.push_back(input.node);
            continue;
        }
        pair.pair = input.node;
        for (std::size_t side = 0; side < pair.nets.size(); ++side) {
            const auto net = net_keys_.find(pair.nets[side]);
            if (net == net_keys_.end()) throw xml::Error(input.position, "unresolved saved differential-pair net");
            rows_.resolve(input.node, pair_net_fields[side], net->second);
        }
        resolved({input.node, input.class_key, input.position}, class_keys_, "Class", "pair net class");
        std::vector<Matched> saved;
        saved.reserve(pair.pads.size());
        for (const auto& keys : pair.pads) saved.push_back({pad_at(keys[0]), pad_at(keys[1])});
        const auto valid = [&](const Matched& row) {
            return row[0] && row[1] && row[0]->net == pair.nets[0] && row[1]->net == pair.nets[1];
        };
        const bool automatic = current(input) && rows_.boolean("PcbDifferentialPair", input.node, "AutoPadPoints");
        const bool infer = refresh && current(input) && (automatic || !std::ranges::all_of(saved, valid));
        std::vector<Matched> inferred;
        std::vector<std::int64_t> remapped;
        if (infer) {
            const auto& positive = locations.at(pair.nets[0]);
            const auto& negative = locations.at(pair.nets[1]);
            if (!positive.empty() && !negative.empty()) {
                const auto selected = class_keys_.find(input.class_key);
                if (selected == class_keys_.end()) throw xml::Error(input.position, "unresolved automatic differential-pair class");
                const auto classes = *rows_.child(board(), "NetClasses");
                const auto primary = rows_.children(classes, "NetClass").front();
                inferred = infer_pcb_pair_members<SavedPad>(positive, negative, saved, attached, pcb_pair_span_limit(rows_, primary, selected->second));
            }
            if (!automatic) rows_.update("PcbDifferentialPair", input.node, {{"AutoPadPoints", true}});
            if (!automatic || saved != inferred) ++refreshed;
            remapped = remap_pcb_pair_pads<SavedPad>(saved, inferred);
        }

        std::vector<Node> paired_rows;
        const auto collection = *rows_.child(input.node, "PadPoints");
        const auto& targets = infer ? inferred : saved;
        for (const auto& pads : targets) {
            const auto paired = rows_.append("PcbPairedPad", collection, "PadPoint");
            paired_rows.push_back(paired);
            for (std::size_t side = 0; side < pads.size(); ++side) if (const auto* pad = pads[side]) {
                if (pad->net != pair.nets[side]) throw xml::Error(input.position, "contradictory saved paired-pad net");
                rows_.resolve(paired, pair_pad_fields[side], pad->pad);
            }
        }
        try {
            links.bind(rows_, pair, !input.removed, paired_rows, remapped, trace_at);
            if (!input.removed) scopes.add(pair);
        } catch (const ReferenceError& error) { throw xml::Error(input.position, error.what()); }
    }
    try { links.finish(rows_, "dipxml", diagnostics_); }
    catch (const ReferenceError& error) { throw xml::Error(pairs_.front().position, error.what()); }
    if (!inactive.empty()) {
        rows_.assembler().erase_closed_subtrees(inactive);
        if (diagnostics_.report) diagnostics_.report->notices.push_back({"inactive-differential-pairs", "dipxml",
            "Discarded inactive differential-pair records.", {}, "Active and removed pair data are retained.",
            Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});
    }
    if (refreshed && diagnostics_.report) diagnostics_.report->notices.push_back({"automatic-pair-members", "dipxml",
        "Regenerated automatic differential-pair members and their endpoint references.", {},
        "Calculated membership follows current pads, routing and class rules.", Severity::info, Operation::import_,
        diagnostics_.file, diagnostics_.label});
}

} // namespace diptrace::detail
