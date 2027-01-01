#include "pcb_asc_routes.hpp"

#include "pcb_dip_encoder.hpp"
#include "pcb_import_connections.hpp"
#include "pcb_net_members.hpp"
#include "pcb_route_output.hpp"

#include <limits>

namespace diptrace::detail::pcb_asc {
namespace {
constexpr auto unavailable_phase = -100'000.;

std::vector<PcbImportKey> member_keys(std::optional<Reader> input) {
    if (!input) return {};
    std::vector<PcbImportKey> members;
    while (input->next_kind() == Kind::open) {
        input->begin(u"pt");
        const auto component = input->strict_integer(), pad = input->strict_integer();
        input->end();
        members.emplace_back(component, pad);
    }
    input->end();
    return members;
}

PcbImportRouteEnd endpoint(Fields& fields, std::size_t side, std::size_t at, bool separate) {
    const std::u16string suffix = side == 0 ? u"1" : u"2";
    const auto read = [&](std::u16string_view property) {
        return read_field(require(fields, std::u16string(property) + suffix, at), &Reader::strict_integer);
    };
    const auto mode = read(u"ConnectMode");
    const auto object = read(u"Connect");
    const bool normal_columns = side == 0 || separate;
    const auto member = read(normal_columns ? u"ConnectL" : u"ConnectP");
    const auto point = read(normal_columns ? u"ConnectP" : u"ConnectL");
    if (mode != free_end && mode != 7 && mode != pad_end && mode != trace_end && mode != segment_end && mode != separate_end)
        throw asc::Error(at, "unknown PCB ASC trace connection mode");
    return {mode, object, member, point};
}

void import_notice(const Diagnostics& diagnostics, std::string rule, std::string message, std::string retained) {
    if (diagnostics.report) diagnostics.report->notices.push_back({std::move(rule), "asc", std::move(message),
        {}, std::move(retained), Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
}
} // namespace

void bind_route_position(LibraryImport& rows, Node node, std::string_view field, std::int64_t selector,
                         std::span<const Node> choices, std::size_t at) {
    if (selector == -1) return;
    if (selector < 0 || static_cast<std::uint64_t>(selector) >= choices.size())
        throw asc::Error(at, "unavailable PCB ASC routing selector: " + std::string(field));
    rows.resolve(node, field, choices[static_cast<std::size_t>(selector)]);
}

void read_ratlines(LibraryImport& rows, Node board, PlacedPads& pads, std::optional<Reader> input, const Diagnostics& diagnostics) {
    if (!input) return;
    const auto collection = rows.append("PcbRatlines", board, "Ratlines");
    std::size_t stale = 0;
    while (input->next_kind() == Kind::open) {
        input->begin(u"Connection");
        const auto enabled = input->boolean();
        const auto x1 = length(*input), y1 = length(*input), x2 = length(*input), y2 = length(*input);
        const auto component1 = input->strict_integer(), component2 = input->strict_integer();
        const auto pad1 = input->strict_integer(), pad2 = input->strict_integer();
        const auto hidden = input->boolean();
        input->end();
        if (!append_pcb_ratline(rows, collection, {x1, y1, x2, y2, {{{component1, pad1}, {component2, pad2}}}, enabled, hidden},
                [&](const PcbImportKey& key) { return pads.find(key.first, key.second); }))
            ++stale;
    }
    input->end();
    if (stale) import_notice(diagnostics, "stale-ratlines", "Removed saved ratlines whose selected pads are absent.",
        "Current electrical data and valid ratlines remain.");
}

RouteInput::RouteInput(LibraryImport& rows, PlacedPads& pads, std::span<const Node> layers, std::span<const Node> vias,
        const std::unordered_map<std::int64_t, Node>& groups, const Diagnostics& diagnostics, bool active_pairs)
    : rows_(rows), pads_(pads), layers_(layers), vias_(vias), groups_(groups), diagnostics_(diagnostics), active_pairs_(active_pairs) {}

void RouteInput::read(Node net, std::int64_t net_key, std::optional<Reader> members, std::optional<Reader> lines,
                      std::optional<Reader> polygons_input) {
    const auto list = rows_.append("PcbNetMembers", net, "Pads");
    auto& slot = nets_.emplace_back(Net{net_key, list, members ? members->position() : 0, member_keys(members), {}, {}, {}});
    polygons(slot, net, polygons_input);
    traces(slot, net, lines);
}

void RouteInput::polygons(Net& net, Node owner, std::optional<Reader> input) {
    if (!input) return;
    const auto collection = rows_.append("PcbTeardrops", owner, "Teardrops");
    while (input->next_kind() == Kind::open) {
        input->begin(u"Teardrop");
        auto fields = index_fields(*input);
        input->end();
        auto coordinates = take(fields, u"Points");
        const auto layer = key(fields, u"Layer");
        Values values;
        for (const auto field : {u"DrawX", u"DrawY"})
            if (const auto number = take(fields, field)) values.push_back({unicode::to_utf8(field), read_field(*number, length)});
        reject_remaining(fields);
        const auto polygon = rows_.append("PcbTeardrop", collection, "Teardrop", values);
        bind_route_position(rows_, polygon, "Layer", layer, layers_, input->position());
        net.polygons.push_back(polygon);
        if (!coordinates) continue;
        const auto points = rows_.append("Points", polygon, "Points");
        while (coordinates->next_kind() == Kind::open) {
            coordinates->begin(u"Point");
            const auto x = length(*coordinates), y = length(*coordinates);
            coordinates->end();
            (void)rows_.append("Point", points, "pt", {{"X", x}, {"Y", y}});
        }
        coordinates->end();
    }
    input->end();
}

void RouteInput::traces(Net& net, Node owner, std::optional<Reader> input) {
    const auto collection = rows_.append("PcbTraces", owner, "Traces");
    if (!input) return;
    std::unordered_set<std::int64_t> keys;
    while (input->next_kind() == Kind::open) {
        input->begin(u"Line");
        const auto at = input->position();
        auto fields = index_fields(*input);
        input->end();
        // The separate trace owns the link.
        (void)key(fields, u"PairLine_Link");
        auto polygons = take(fields, u"Teardrops_Connected");
        auto route = trace(collection, "Trace", fields, at, false);
        if (!keys.insert(route.key).second) throw asc::Error(at, "repeated PCB ASC trace key");
        net.trace_positions.push_back(at);
        net.traces.push_back(std::move(route));
        if (!polygons) continue;
        const auto selectors = rows_.append("PcbTraceTeardrops", *net.traces.back().trace, "ConnectedTeardrops");
        while (polygons->next_kind() == Kind::open) {
            polygons->begin(u"pt");
            const auto index = polygons->strict_integer();
            polygons->end();
            if (index < 0) continue;
            if (static_cast<std::uint64_t>(index) >= net.polygons.size()) { ++stale_polygons_; continue; }
            rows_.resolve(rows_.append("PcbTraceTeardrop", selectors, "Item"), "Teardrop",
                *net.polygons[static_cast<std::size_t>(index)]);
        }
        polygons->end();
    }
    input->end();
}

PcbImportTrace RouteInput::trace(Node owner, std::string_view kind, Fields& fields, std::size_t at, bool separate) {
    const auto number = key(fields, u"OldNumber");
    if (number < 0) throw asc::Error(at, "invalid PCB ASC trace key");
    const std::array ends{endpoint(fields, 0, at, separate), endpoint(fields, 1, at, separate)};
    const auto group = key(fields, u"Group");
    for (const auto flag : {u"ConnectedToLine1", u"ConnectedToLine2", u"FreeEnd1", u"FreeEnd21", u"FreeEnd2"})
        if (const auto saved = take(fields, flag)) (void)read_field(*saved, &Reader::boolean);
    Values values;
    if (const auto selected = take(fields, u"Selected")) values.push_back({"Selected", read_field(*selected, &Reader::boolean)});
    auto points = require(fields, u"Points", at);
    reject_remaining(fields);
    const auto route = rows_.append(separate ? "PcbSeparateTrace" : "PcbTrace", owner, kind, values);
    const auto vertices = rows_.append("PcbTracePoints", route, "Points");
    PcbImportTrace result{route, vertices, ends, number, group, 0};
    while (points.next_kind() == Kind::open) point(result, points, vertices, separate);
    points.end();
    return result;
}

void RouteInput::point(PcbImportTrace& trace, Reader& input, Node vertices, bool separate) {
    input.begin(separate ? u"Point" : u"pt");
    const auto at = input.position();
    const auto x = length(input), y = length(input);
    const auto layer = input.strict_integer();
    (void)input.strict_integer(); // Derived incoming direction.
    const auto width = length(input);
    (void)length(input); // The via style owns the diameter and ring.
    if (separate) (void)input.boolean();
    else (void)length(input);
    const auto jumper = input.strict_integer();
    if (!separate) (void)input.boolean(); // Through/blind choice belongs to the via style.
    const auto arc = input.boolean();
    const auto via = input.strict_integer();
    (void)length(input); // Via hole diameter.
    (void)input.strict_integer(); // Via span.
    (void)input.strict_integer();
    const auto selected = input.boolean();
    const auto center = separate ? -1 : input.strict_integer();
    const auto phase_forward = separate ? unavailable_phase : length(input);
    const auto phase_back = separate ? unavailable_phase : length(input);
    const auto subpoint = separate ? -1 : input.strict_integer();
    const auto necked = input.boolean();
    const auto meander = input.strict_integer();
    const auto meander_angle = length(input);
    input.end();
    if (trace.point_count == std::numeric_limits<std::uint32_t>::max()) throw asc::Error(at, "too many PCB ASC trace points");
    const auto ordinal = trace.point_count++;
    Values values{{"X", x}, {"Y", y}, {"Width", width}, {"Jumper", jumper}, {"Arc", arc}, {"Selected", selected},
        {"PairNecked", necked}, {"Meander", meander}, {"MeanderAngle", meander_angle}};
    if (phase_forward > unavailable_phase) values.push_back({"PhaseFwd", phase_forward});
    if (phase_back > unavailable_phase) values.push_back({"PhaseBack", phase_back});
    const auto vertex = rows_.append("PcbTracePoint", vertices, "Point", values);
    if (active_pairs_ && center >= 0) trace.pair_points.push_back({vertex, ordinal, center, subpoint});
    bind_route_position(rows_, vertex, "Layer", layer, layers_, at);
    bind_route_position(rows_, vertex, "Via", via, vias_, at);
}

std::optional<Node> find_saved_route(const SavedRouteKeys& targets, PcbImportKey key) {
    const auto saved = std::ranges::lower_bound(targets, key, {}, &SavedRouteKeys::value_type::first);
    if (saved != targets.end() && saved->first == key) return saved->second;
    return {};
}

void RouteInput::bind(const std::unordered_map<std::int64_t, Node>& saved_nets, std::span<const Node> classes,
        SavedRouteTargets* targets, bool keep_teardrops) {
    std::vector<PcbImportNetRoutes> nets;
    nets.reserve(nets_.size());
    std::size_t recovered = 0;
    for (auto& net : nets_) {
        auto replacement = recover_pcb_members(net.traces, net.key,
            [&](std::int64_t component) { return pads_.has_component(component); },
            [&](const PcbImportKey& key) { return pads_.find(key.first, key.second); });
        if (replacement) { net.saved_members = std::move(*replacement); ++recovered; }
        nets.push_back({net.key, net.traces, net.polygons});
    }
    if (recovered) import_notice(diagnostics_, "missing-route-placement",
        "Rebuilt saved net membership for traces with a missing placement.", "Surviving pad targets and route geometry remain.");
    for (const auto& net : nets_)
        for (const auto& [component, pad] : net.saved_members)
            if (const auto error = bind_pcb_net_member(rows_, net.members, pads_.find(component, pad), net.key, listed_))
                throw asc::Error(net.at, error);

    if (stale_polygons_) import_notice(diagnostics_, "stale-trace-teardrops",
        "Removed trace selectors for absent teardrop polygons.", "Surviving polygon geometry and trace selections remain.");
    // Separate traces can attach to short ordinary paths. They keep those
    // paths live even though they are outside the ordinary nets' arrays.
    std::vector<PcbImportKey> separate_targets;
    for (const auto& pair : pairs_) for (const auto& side : pair.data.separate)
        for (const auto& member : side) for (const auto& end : member.route.ends)
            if (end.kind == trace_end) separate_targets.emplace_back(end.object, end.member);
    const auto removed = normalize_pcb_routes(rows_, nets, TraceCoordinates::asc_lengths, "asc", diagnostics_, separate_targets);
    std::map<PcbImportKey, const PcbImportTrace*> index;
    for (const auto& net : nets_) for (const auto& trace : net.traces) if (trace.trace)
        index.emplace(PcbImportKey{net.key, trace.key}, &trace);
    const PcbImportTraceLookup trace_at = [&](std::int64_t net, std::int64_t trace) {
        const auto found = index.find({net, trace});
        return found == index.end() ? nullptr : found->second;
    };
    PcbImportPairScopes scopes;
    bind_pairs(removed, saved_nets, classes, trace_at, scopes);

    std::unordered_map<const PcbImportTrace*, std::vector<Node>> trace_points;
    std::size_t recovered_separate_ends = 0;
    const auto bind_endpoints = [&](const PcbImportTrace& trace, std::int64_t net, std::size_t at,
                                    std::optional<PcbImportPairScopes::Side> scope, std::int64_t peer = -1) {
        if (!trace.trace) return;
        if (trace.group >= 0) {
            const auto selected = groups_.find(trace.group);
            if (selected == groups_.end()) throw asc::Error(at, "unavailable PCB ASC trace group");
            rows_.resolve(*trace.trace, "Group", selected->second);
        }
        for (std::size_t side = 0; side < trace.ends.size(); ++side) {
            const auto& end = trace.ends[side];
            if (unconnected(end)) continue;
            std::optional<Node> target;
            if (end.kind == pad_end) {
                if (const auto* pad = pads_.find(end.object, end.member)) target = pad->pad;
            } else if (end.kind == trace_end) {
                const auto route = trace_at(end.object, end.member);
                if (route && end.point >= 0 && static_cast<std::uint64_t>(end.point) < route->point_count) {
                    auto saved = trace_points.find(route);
                    if (saved == trace_points.end())
                        saved = trace_points.emplace(route, rows_.children(*route->points, "Point")).first;
                    target = saved->second[static_cast<std::size_t>(end.point)];
                }
            } else {
                try { target = scopes.target(rows_, end, net, scope); }
                catch (const ReferenceError& error) { throw asc::Error(at, error.what()); }
            }
            if (!target && scope && peer >= 0) {
                target = scopes.recover_separate_endpoint(rows_, trace, side, *scope, trace_at(net, peer));
                if (target) ++recovered_separate_ends;
            }
            if (!target) throw asc::Error(at, "unavailable PCB ASC trace endpoint");
            rows_.resolve(*trace.trace, side == 0 ? "Target1" : "Target2", *target);
        }
    };
    for (const auto& net : nets_)
        for (std::size_t i = 0; i < net.traces.size(); ++i) bind_endpoints(net.traces[i], net.key, net.trace_positions[i], {});
    for (const auto& pair : pairs_) if (!pair.archived)
        for (std::size_t side = 0; side < pair.data.nets.size(); ++side)
            for (std::size_t i = 0; i < pair.data.separate[side].size(); ++i)
                bind_endpoints(pair.data.separate[side][i].route, pair.data.nets[side], pair.trace_positions[side][i],
                    PcbImportPairScopes::Side{&pair.data, side}, pair.data.separate[side][i].peer);
    report_recovered_separate_endpoints(recovered_separate_ends, "asc", diagnostics_);
    // Keep only the keyed target handles needed by the later board pass.
    // Raw route and pair construction data can now be released.
    if (targets) {
        targets->traces.reserve(index.size());
        for (const auto& [key, route] : index) targets->traces.emplace_back(key, *route->trace);
        if (keep_teardrops) {
            for (const auto& net : nets_) for (std::size_t i = 0; i < net.polygons.size(); ++i)
                if (const auto polygon = net.polygons[i])
                    targets->teardrops.emplace_back(PcbImportKey{net.key, i}, *polygon);
            std::ranges::sort(targets->teardrops, {}, &SavedRouteKeys::value_type::first);
        }
    }
}

void RoutingOutput::routes(const Record& net) {
    write_polygons(net);
    begin("Lines");
    for (const auto& trace : pcb_children(net, "Traces", "Trace")) write_trace(trace, "Line", false);
    out.end();
}

void RoutingOutput::ratlines(const Record& board) {
    begin("Connections");
    for (const auto& row : pcb_children(board, "Ratlines", "Ratline")) {
        const auto pad_number = [&](std::string_view field) {
            const auto pad = row.target(field);
            return pad ? static_cast<std::int64_t>(pad->ordinal()) + 1 : -1;
        };
        begin("Connection");
        out.boolean(row.boolean("Enabled"));
        for (const auto name : {"X1", "Y1", "X2", "Y2"}) real(row.number(name));
        out.integer(row.integer("ComponentIndex1")); out.integer(row.integer("ComponentIndex2"));
        out.integer(pad_number("Pad1")); out.integer(pad_number("Pad2"));
        out.boolean(optional_boolean(row, "Hidden", false));
        out.end();
    }
    out.end();
}

void RoutingOutput::write_trace(const Record& trace, std::string_view saved_kind, bool separate) {
    begin(saved_kind);
    const std::array modes{pcb_route_mode(trace, "Connected1"), pcb_route_mode(trace, "Connected2")};
    for (const auto side : {1, 2}) {
        const auto suffix = std::to_string(side);
        field(trace, "Connect" + suffix, "Object" + suffix);
        const bool normal_columns = side == 1 || separate;
        field(trace, (normal_columns ? "ConnectL" : "ConnectP") + suffix, "SubObject" + suffix);
        field(trace, (normal_columns ? "ConnectP" : "ConnectL") + suffix, "Point" + suffix);
        if (separate) value("ConnectMode" + suffix, modes[side - 1], trace);
    }
    if (!separate) {
        value("ConnectedToLine1", modes[0] == trace_end, trace);
        value("ConnectedToLine2", modes[1] == trace_end, trace);
        value("FreeEnd1", modes[0] == free_end, trace);
        value("FreeEnd21", modes[1] == free_end, trace);
        if (trace.has("Selected")) field(trace, "Selected");
    }
    value("Group", trace.integer("GroupId"), trace);
    value("OldNumber", static_cast<std::int64_t>(trace.ordinal()), trace);
    if (separate) {
        field(trace, "NetLine_Link", "TraceId");
        if (trace.has("Selected")) field(trace, "Selected");
    } else {
        value("PairLine_Link", pcb_separate_trace_backlink(trace), trace);
        value("ConnectMode1", modes[0], trace);
        value("ConnectMode2", modes[1], trace);
    }
    begin("Points");
    const auto vertices = trace.child("Points").children("Point");
    const bool has_arc = vertices.size() > 2 && std::any_of(vertices.begin() + 1, vertices.end() - 1,
        [](const Record& point) { return optional_boolean(point, "Arc", false); });
    PcbPointMembership membership;
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        const auto& point = vertices[i];
        if (optional_integer(point, "ShieldGroup", -1) != -1)
            notices.add("trace-shield-group", "PCB ASC omits a trace point shield group.", point, "Current route geometry remains.");
        const auto style = pcb_via_shape(point.target("Via"));
        const bool arc = optional_boolean(point, "Arc", false);
        const bool follows_line = i && !arc && !optional_boolean(vertices[i - 1], "Arc", false);
        begin(separate ? "Point" : "pt");
        real(point.number("X")); real(point.number("Y"));
        out.integer(point.integer("Lay")); out.integer(follows_line ? pcb_incoming_direction(point, vertices[i - 1], has_arc) : 0);
        real(optional_number(point, "Width", -1.)); real(style.size);
        if (separate) out.boolean(style.through);
        else real((style.size - style.hole) / 2.);
        out.integer(optional_integer(point, "Jumper", 0));
        if (!separate) out.boolean(style.through);
        out.boolean(arc);
        out.integer(style.style); real(style.hole); out.integer(style.first); out.integer(style.last);
        out.boolean(optional_boolean(point, "Selected", false));
        if (!separate) {
            const auto [center, side] = membership.next(point);
            out.integer(center);
            for (const auto name : {"PhaseFwd", "PhaseBack"}) {
                const auto phase = point.get(name, Null{});
                real(std::holds_alternative<Null>(phase) ? unavailable_phase : point.number(name));
            }
            out.integer(side);
        } else if (point.has("PhaseFwd") || point.has("PhaseBack")) {
            notices.add("separate-trace-phase", "PCB ASC omits calculated phase lengths on separate traces.", point,
                "Current differential geometry is retained.", Severity::info);
        }
        out.boolean(optional_boolean(point, "PairNecked", false));
        out.integer(optional_integer(point, "Meander", 0)); real(optional_number(point, "MeanderAngle", 0.));
        out.end();
    }
    out.end();
    if (!separate) {
        begin("Teardrops_Connected");
        for (const auto& selector : pcb_children(trace, "ConnectedTeardrops", "Item")) field(selector, "pt", "Index");
        out.end();
    }
    out.end();
}

void RoutingOutput::write_polygons(const Record& net) {
    begin("Teardrops");
    for (const auto& polygon : pcb_children(net, "Teardrops", "Teardrop")) {
        begin("Teardrop");
        field(polygon, "Layer", "Lay");
        for (const auto name : {"DrawX", "DrawY"}) if (polygon.has(name)) field(polygon, name);
        if (polygon.child_count("Points")) {
            begin("Points");
            for (const auto& point : pcb_children(polygon, "Points", "pt")) {
                begin("Point"); real(point.number("X")); real(point.number("Y")); out.end();
            }
            out.end();
        }
        out.end();
    }
    out.end();
}
} // namespace diptrace::detail::pcb_asc
