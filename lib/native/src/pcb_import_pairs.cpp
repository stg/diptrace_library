#include "pcb_import_pairs.hpp"
#include "pcb_pair_pad_inference.hpp"

namespace diptrace::detail {
using Node = LibraryImport::Node;

void PcbImportPairLinks::bind(LibraryImport& rows, const PcbImportPair& pair, bool current,
        std::span<const Node> paired_pads, std::span<const std::int64_t> remapped_pads,
        const PcbImportTraceLookup& trace_at) {
    for (const auto& segment : pair.segments) {
        for (std::size_t i = 0; i < segment.ends.size(); ++i) {
            const auto [owner, index] = segment.ends[i];
            if (index < 0) continue;
            std::optional<Node> target;
            if (owner < 0) {
                const auto* remapped = pcb_saved_at(remapped_pads, index);
                const auto position = remapped ? *remapped : index;
                if (position < 0) continue;
                if (const auto* pad = pcb_saved_at(paired_pads, position)) target = *pad;
            } else if (const auto* other = pcb_saved_at(pair.segments, owner)) {
                if (const auto* center = pcb_saved_at(other->centers, index)) target = center->center;
            }
            if (!target) throw ReferenceError("unresolved saved segment end");
            rows.resolve(*segment.segment, pair_segment_end_fields[i], *target);
        }
        for (std::size_t side = 0; side < segment.traces.size(); ++side) {
            const auto key = segment.traces[side];
            const auto* trace = key < 0 ? nullptr : trace_at(pair.nets[side], key);
            if (key >= 0 && !trace) throw ReferenceError("unresolved saved segment trace");
            auto points = trace ? rows.children(*trace->points, "Point") : std::vector<Node>{};
            if (trace) {
                rows.resolve(*segment.segment, pair_segment_trace_fields[side], *trace->trace);
                if (current && !trace->pair_points.empty()) {
                    const auto [member, inserted] = memberships_.emplace(trace, SegmentSide{&segment, side});
                    if (!inserted) member->second.segment = nullptr;
                }
            }
            for (const auto& center : segment.centers)
                for (std::size_t end = 0; end < center.sides[side].trace_range.size(); ++end) {
                    const auto index = center.sides[side].trace_range[end];
                    if (index < 0) continue;
                    const auto* field = pair_range_fields[side][end];
                    if (const auto* point = pcb_saved_at(points, index)) rows.resolve(*center.center, field, *point);
                    else {
                        if (!trace) throw ReferenceError("unresolved saved center range scope");
                        rows.update("PcbPairCenter", *center.center, {{field, UnresolvedReference{{{"Index", index}}}}});
                        ++unavailable_ranges_;
                    }
                }
        }
    }
    for (std::size_t side = 0; side < pair.separate.size(); ++side) for (const auto& member : pair.separate[side]) {
        if (member.peer < 0) continue;
        const auto* trace = trace_at(pair.nets[side], member.peer);
        if (!trace) throw ReferenceError("unresolved saved separate-trace peer");
        rows.resolve(*member.route.trace, "NetTrace", *trace->trace);
    }
}

void PcbImportPairLinks::finish(LibraryImport& rows, std::string_view format, const Diagnostics& diagnostics) const {
    for (const auto& [trace, scope] : memberships_) {
        if (!scope.segment) throw ReferenceError("paired point does not identify one segment side");
        for (const auto& member : trace->pair_points) {
            const auto* center = pcb_saved_at(scope.segment->centers, member.center);
            if (!center || !center->center) throw ReferenceError("unresolved saved point center");
            auto target = *center->center;
            if (member.side >= 0 && rows.integer("PcbPairCenter", target, "Type") != pair_connection_center) {
                const auto& saved = center->sides[scope.side].points;
                const auto points = saved ? rows.children(*saved, pair_point_kinds[scope.side]) : std::vector<Node>{};
                const auto* point = pcb_saved_at(points, member.side);
                if (!point) throw ReferenceError("unresolved saved side-point membership");
                target = *point;
            }
            rows.resolve(member.point, "PairTarget", target);
        }
    }
    if (unavailable_ranges_ && diagnostics.report)
        diagnostics.report->notices.push_back({"unresolved-pair-range", std::string(format),
            "Differential center ranges refer to unavailable trace points (" + std::to_string(unavailable_ranges_) + ").", {},
            "The saved range selectors remain available for repair.", Severity::warning, Operation::import_,
            diagnostics.file, diagnostics.label});
}

void PcbImportPairScopes::add(const PcbImportPair& pair) {
    for (std::size_t side = 0; side < pair.nets.size(); ++side) {
        const auto [scope, inserted] = net_sides_.emplace(pair.nets[side], Side{&pair, side});
        if (!inserted) scope->second.pair = nullptr;
        if (address_ != SeparateTraceAddress::saved_id || pair.separate[side].empty()) continue;
        auto& keys = separate_[&pair][side];
        for (const auto& member : pair.separate[side])
            if (!keys.emplace(member.route.key, &member.route).second)
                throw ReferenceError("ambiguous saved separate trace key");
    }
}

std::optional<Node> PcbImportPairScopes::target(LibraryImport& rows, const PcbImportRouteEnd& end,
        std::int64_t net, std::optional<Side> scope) {
    if (!scope) {
        const auto found = net_sides_.find(net);
        if (found == net_sides_.end() || !found->second.pair)
            throw ReferenceError("differential endpoint does not identify one pair side");
        scope = found->second;
    }
    if (end.kind == segment_end) {
        const auto* segment = pcb_saved_at(scope->pair->segments, end.object);
        const auto* center = segment ? pcb_saved_at(segment->centers, end.member) : nullptr;
        if (center) {
            if (end.point < 0) return center->center;
            if (const auto& points = center->sides[scope->index].points) {
                const auto members = rows.children(*points, pair_point_kinds[scope->index]);
                if (const auto* point = pcb_saved_at(members, end.point)) return *point;
            }
        }
    } else {
        const PcbImportTrace* trace = nullptr;
        if (address_ == SeparateTraceAddress::position) {
            if (const auto* member = pcb_saved_at(scope->pair->separate[scope->index], end.member))
                trace = &member->route;
        } else if (const auto keyed = separate_.find(scope->pair); keyed != separate_.end()) {
            const auto& choices = keyed->second[scope->index];
            if (const auto found = choices.find(end.member); found != choices.end()) trace = found->second;
        }
        if (trace && trace->points) {
            auto points = points_.find(trace);
            if (points == points_.end()) points = points_.emplace(trace, rows.children(*trace->points, "Point")).first;
            if (const auto* point = pcb_saved_at(points->second, end.point)) return *point;
        }
    }
    return {};
}

std::optional<Node> PcbImportPairScopes::recover_separate_endpoint(LibraryImport& rows, const PcbImportTrace& trace,
        std::size_t endpoint, Side scope, const PcbImportTrace* peer) {
    const auto& end = trace.ends[endpoint];
    if (address_ != SeparateTraceAddress::position || end.kind != segment_end || end.member != -1 || end.point != -1
            || !trace.points || !peer || !peer->points)
        return {};
    const auto* segment = pcb_saved_at(scope.pair->segments, end.object);
    if (!segment || !segment->segment || segment->centers.empty()) return {};

    const auto vertices = rows.children(*trace.points, "Point");
    const auto peer_vertices = rows.children(*peer->points, "Point");
    if (vertices.empty() || peer_vertices.empty()) return {};
    const auto position = endpoint == 0 ? 0 : vertices.size() - 1;
    const auto point = vertices[position];
    for (std::size_t i = 0; i < peer->ends.size(); ++i) {
        const auto& link = peer->ends[i];
        if (link.kind != separate_end || link.point != static_cast<std::int64_t>(position)) continue;
        const auto* selected = pcb_saved_at(scope.pair->separate[scope.index], link.member);
        if (!selected || &selected->route != &trace) continue;
        const auto peer_point = i == 0 ? peer_vertices.front() : peer_vertices.back();
        if (rows.number("PcbTracePoint", point, "X") == rows.number("PcbTracePoint", peer_point, "X")
                && rows.number("PcbTracePoint", point, "Y") == rows.number("PcbTracePoint", peer_point, "Y"))
            return point;
    }
    return {};
}

void report_recovered_separate_endpoints(std::size_t count, std::string_view format, const Diagnostics& diagnostics) {
    if (!count || !diagnostics.report) return;
    diagnostics.report->notices.push_back({"incomplete-differential-endpoint", std::string(format),
        "Recovered separate trace endpoints with incomplete segment selectors (" + std::to_string(count) + ").", {},
        "Each ordinary peer identifies the coincident endpoint on its separate trace. The missing segment point is unavailable.",
        Severity::warning, Operation::import_, diagnostics.file, diagnostics.label});
}

void clear_removed_pcb_pair_traces(PcbImportPair& pair, std::span<const PcbImportKey> removed) {
    if (removed.empty()) return;
    const auto was_removed = [&](std::int64_t net, std::int64_t slot) {
        return std::ranges::binary_search(removed, PcbImportKey{net, slot});
    };
    for (std::size_t side = 0; side < pair.nets.size(); ++side) {
        for (auto& segment : pair.segments) if (segment.traces[side] >= 0 && was_removed(pair.nets[side], segment.traces[side])) {
            segment.traces[side] = -1;
            for (auto& center : segment.centers) center.sides[side].trace_range = {-1, -1};
        }
        for (auto& member : pair.separate[side]) {
            if (member.peer >= 0 && was_removed(pair.nets[side], member.peer)) member.peer = -1;
            for (auto& end : member.route.ends) if (end.kind == trace_end && was_removed(end.object, end.member))
                end = {free_end, -1, -1, -1};
        }
    }
}

double pcb_pair_span_limit(LibraryImport& rows, Node default_class, Node selected_class) {
    const auto first_rule = [&](Node net_class) -> std::optional<Node> {
        const auto properties = rows.child(net_class, "LayProperties");
        if (properties)
            for (const auto& rule : rows.children(*properties, "LayProperty")) return rule;
        return {};
    };
    const auto primary = first_rule(default_class), selected = first_rule(selected_class);
    const auto number = [&](std::string_view type, Node row, std::string_view field, double fallback) {
        return rows.assembler().has(row, rows.field(type, field)) ? rows.number(type, row, field) : fallback;
    };
    const auto size = [&](std::string_view local, std::string_view fallback) {
        constexpr auto type = "PcbClassLayerProperty";
        const auto value = selected ? number(type, *selected, local, -1.) : -1.;
        return value > 0. ? value : primary ? number(type, *primary, fallback, 0.) : 0.;
    };
    const auto uncoupled = number("PcbNetClass", selected_class, "MaxUncoupledLength", 0.);
    return std::max(2*uncoupled, 20*(size("Width", "Width") + size("DifClearance", "Clearance")));
}

} // namespace diptrace::detail
