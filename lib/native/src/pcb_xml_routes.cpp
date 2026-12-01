#include "pcb_xml_input.hpp"
#include "pcb_xml_vocabulary.hpp"

#include <limits>

namespace diptrace::detail {

void PcbXmlInput::read_route_coordinates(Frame& row, std::string_view type) {
    auto& f = row.fields;
    const auto layer = f.integer("Lay", -1), via = f.integer("ViaStyle", -1);
    if (layer != -1 || via != -1) route_points_.push_back({row.node, layer, via, row.position});
    const auto [x, y] = point(f, "X", "Y", true);
    rows_.update(type, row.node, {{"X", x}, {"Y", y}});
}

bool PcbXmlInput::route_record(Frame& row) {
    auto& f = row.fields;
    switch (row.tag) {
    case Tag::trace: case Tag::pair_route: {
        constexpr std::string_view kinds[]{"Pad", "Trace", "2", "3", "4", "Segment", "Separate Trace", "Free"};
        const bool separate = row.tag == Tag::pair_route;
        auto& route = *active_route_;
        const auto saved_count = separate ? pairs_.back().data.separate[row.name.front() == 'P' ? 0 : 1].size() : nets_.back().routes.size();
        const auto ordinal = static_cast<std::int64_t>(saved_count - 1);
        route.key = f.integer("Id", ordinal);
        if (route.key < 0) route.key = ordinal;
        if (!separate && !nets_.back().trace_keys.emplace(route.key, saved_count - 1).second)
            throw xml::Error(row.position, "duplicate PCB XML trace Id");
        for (std::size_t side = 0; side < route.ends.size(); ++side) {
            const auto suffix = std::to_string(side + 1);
            const auto connected = f.take("Connected" + suffix);
            const auto kind = connected ? connected->choice(kinds) : free_end;
            if (kind != free_end && kind != 7 && kind != pad_end && kind != trace_end && kind != segment_end && kind != separate_end)
                throw xml::Error(row.position, "unsupported PCB XML connection mode");
            route.ends[side] = {kind, f.integer("Object" + suffix, -1), f.integer("SubObject" + suffix, -1), f.integer("Point" + suffix, -1)};
        }
        route.group = f.integer("Group", -1);
        if (separate) active_separate_->peer = f.integer("TraceId", -1);
        else (void)f.integer("PairSeparateTrace", -1); // The separate trace owns this relationship.
        rows_.update(separate ? "PcbSeparateTrace" : "PcbTrace", row.node, {{"Selected", f.boolean("Selected", false)}});
        if (!route.points) route.points = rows_.append("PcbTracePoints", row.node, "Points");
        active_route_ = nullptr;
        active_separate_ = nullptr;
        break;
    }
    case Tag::trace_points:
        active_route_->points = row.node;
        break;
    case Tag::trace_point: {
        const bool separate = active_separate_ != nullptr;
        auto& route = *active_route_;
        if (route.point_count == std::numeric_limits<std::uint32_t>::max())
            throw xml::Error(row.position, "too many PCB XML trace points");
        const auto ordinal = route.point_count++;
        (void)f.integer("Id", ordinal);
        if (!separate) {
            const auto center = f.integer("PairPoint", -1), side = f.integer("PairSubPoint", 0);
            if (center >= 0) route.pair_points.push_back({row.node, ordinal, center, side});
        }
        read_route_coordinates(row, "PcbTracePoint");
        transfer(row, row.node, "PcbTracePoint", {
            {"Width", "Width", !separate || current_xml_fields_ ? Measure::length : Measure::number}, {"Jumper", "Jumper", Measure::integer},
            {"Meander", "Meander", Measure::integer}, {"ShieldGroup", "ShieldGroup", Measure::integer},
            {"Arc", "Arc", Measure::boolean}, {"Selected", "Selected", Measure::boolean},
            {separate ? "Necked" : "PairNecked", "PairNecked", Measure::boolean}, {"MeanderAngle", "MeanderAngle", Measure::number}});
        for (const auto field : {"PhaseFwd", "PhaseBack"}) {
            const auto item = f.take(field);
            if (separate && !item) continue;
            const auto saved = item ? item->number() : 0.;
            const auto length = current_xml_fields_ ? units_.to_shared(saved) : saved;
            if (pcb_xml_phase_available(length, current_xml_fields_))
                rows_.update("PcbTracePoint", row.node, {{field, length}});
        }
        break;
    }
    case Tag::trace_teardrop:
        nets_.back().trace_inputs.back().teardrops.push_back(XMLValue(row.content, XMLRole::number, row.position).integer());
        break;
    case Tag::traces: case Tag::trace_teardrops: break;
    default: return false;
    }
    return true;
}

void PcbXmlInput::finish_routes() {
    for (const auto& point : route_points_) {
        resolved({point.node, point.layer, point.position}, layer_keys_, "Layer", "trace copper layer");
        resolved({point.node, point.via, point.position}, via_keys_, "Via", "trace via style");
    }

    std::vector<PcbImportNetRoutes> routes;
    routes.reserve(nets_.size());
    for (auto& net : nets_) {
        routes.push_back({net.key, net.routes, net.polygons});
    }
    const PcbImportTraceLookup trace_at = [&](std::int64_t net_key, std::int64_t trace_key) -> const PcbImportTrace* {
        return saved_trace(net_key, trace_key);
    };

    std::size_t stale = 0;
    for (const auto& net : nets_) for (std::size_t i = 0; i < net.routes.size(); ++i) {
        const auto& trace = net.routes[i];
        const auto& source = net.trace_inputs[i];
        for (const auto& end : trace.ends) if (end.kind == trace_end) {
            const auto target = trace_at(end.object, end.member);
            if (!target || end.point < 0 || static_cast<std::uint64_t>(end.point) >= target->point_count)
                throw xml::Error(source.position, "unresolved XML trace point endpoint");
        }
        const auto selections = rows_.child(*trace.trace, "ConnectedTeardrops");
        for (const auto key : source.teardrops) {
            const auto found = net.teardrops.find(key);
            if (found == net.teardrops.end()) { stale += key >= 0; continue; }
            rows_.resolve(rows_.append("PcbTraceTeardrop", *selections, "Item"), "Teardrop", *net.polygons[found->second]);
        }
    }
    if (stale && diagnostics_.report) diagnostics_.report->notices.push_back({"stale-trace-teardrops", "dipxml",
        "Removed trace selections whose supplied teardrops no longer exist.", {},
        "Valid polygon geometry and trace selections are retained.", Severity::info, Operation::import_,
        diagnostics_.file, diagnostics_.label});
    const auto removed = normalize_pcb_routes(rows_, routes, TraceCoordinates::shared_lengths, "dipxml", diagnostics_);
    PcbImportPairScopes scopes(PcbImportPairScopes::SeparateTraceAddress::saved_id);
    bind_pairs(removed, trace_at, scopes);

    constexpr std::array targets{"Target1", "Target2"};
    std::unordered_map<const PcbImportTrace*, std::vector<Node>> points;
    const auto bind = [&](const PcbImportTrace& trace, std::int64_t net, xml::Position at,
                          std::optional<PcbImportPairScopes::Side> scope) {
        if (!trace.trace) return;
        if (trace.group >= 0) resolved({*trace.trace, trace.group, at}, group_keys_, "Group", "trace group");
        for (std::size_t side = 0; side < trace.ends.size(); ++side) {
            const auto& end = trace.ends[side];
            if (unconnected(end)) continue;
            if (end.kind == pad_end) {
                const auto pad = saved_pad(end.object, end.member);
                if (!pad) throw xml::Error(at, "unresolved XML pad reference");
                rows_.resolve(*trace.trace, targets[side], pad->pad);
            } else if (end.kind == trace_end) {
                const auto target = trace_at(end.object, end.member);
                if (!target || !target->points) throw xml::Error(at, "unresolved XML trace point endpoint");
                auto found = points.find(target);
                if (found == points.end()) found = points.emplace(target, rows_.children(*target->points, "Point")).first;
                const auto* point = pcb_saved_at(found->second, end.point);
                if (!point) throw xml::Error(at, "unresolved XML trace point endpoint");
                rows_.resolve(*trace.trace, targets[side], *point);
            } else {
                std::optional<Node> target;
                try { target = scopes.target(rows_, end, net, scope); }
                catch (const ReferenceError& error) { throw xml::Error(at, error.what()); }
                if (!target) throw xml::Error(at, "unresolved XML differential-route endpoint");
                rows_.resolve(*trace.trace, targets[side], *target);
            }
        }
    };
    for (const auto& net : nets_) for (std::size_t i = 0; i < net.routes.size(); ++i)
        bind(net.routes[i], net.key, net.trace_inputs[i].position, {});
    for (const auto& input : pairs_) if (input.data.pair && !input.removed)
        for (std::size_t side = 0; side < input.data.separate.size(); ++side)
            for (std::size_t i = 0; i < input.data.separate[side].size(); ++i)
                bind(input.data.separate[side][i].route, input.data.nets[side], input.trace_positions[side][i],
                    PcbImportPairScopes::Side{&input.data, side});
}

} // namespace diptrace::detail
