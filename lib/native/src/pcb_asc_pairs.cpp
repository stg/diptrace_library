#include "pcb_asc_routes.hpp"

#include "pcb_dip_encoder.hpp"
#include "pcb_pair_pad_inference.hpp"
#include "pcb_route_output.hpp"

namespace diptrace::detail::pcb_asc {
namespace {
constexpr std::array side_names{"Pos", "Neg"};
constexpr std::array side_owners{"PcbPositivePoints", "PcbNegativePoints"};
constexpr std::array trace_owners{"PcbPositiveTraces", "PcbNegativeTraces"};
constexpr std::array trace_collections{"PosSeparateTraces", "NegSeparateTraces"};
constexpr std::array saved_trace_collections{u"SeparateLines_Pos", u"SeparateLines_Neg"};
constexpr std::array saved_trace_kinds{u"Line_Pos", u"Line_Neg"};
constexpr std::array trace_kinds{"PosTrace", "NegTrace"};
constexpr std::array<std::u16string_view, 2> pair_nets{u"PosNet", u"NegNet"};

bool flag(Fields& fields, std::u16string_view name, bool fallback) {
    const auto field = take(fields, name);
    return field ? read_field(*field, &Reader::boolean) : fallback;
}

void append_named(LibraryImport& rows, Fields& fields, std::string_view type, Values& values) {
    for (const auto& [name, field] : fields) {
        const FieldDefinition* definition;
        try { definition = &rows.definition(type, unicode::to_utf8(name)); }
        catch (const std::out_of_range&) { throw asc::Error(field.position(), "unmapped PCB ASC differential field: " + unicode::to_utf8(name)); }
        add_field(values, *definition, field);
    }
}

std::vector<PcbImportPairedPad> read_paired_pads(Reader input) {
    const auto count = input.count();
    std::vector<PcbImportPairedPad> pads;
    for (std::uint32_t i = 0; i < count; ++i) {
        input.begin(u"pt");
        PcbImportPairedPad row;
        for (auto& [component, pad] : row) {
            component = input.strict_integer();
            pad = input.strict_integer();
        }
        input.end();
        pads.push_back(row);
    }
    input.end();
    return pads;
}
} // namespace

void RouteInput::pair_records(Node board, std::optional<Reader> input, bool archived) {
    if (!input) return;
    const auto kind = archived ? "RemovedDifferentialPair" : "DifferentialPair";
    const auto collection = rows_.append(archived ? "PcbRemovedDifferentialPairs" : "PcbDifferentialPairs",
        board, archived ? "RemovedDifferentialPairs" : "DifferentialPairs");
    while (input->next_kind() == Kind::open) {
        input->begin(archived ? u"RemovedDifferentialPair" : u"DifferentialPair");
        const auto at = input->position();
        const auto name = input->text();
        auto fields = index_fields(*input);
        input->end();
        const auto enabled = flag(fields, u"Enabled", true);
        if (!enabled && !archived) continue;
        const auto type = archived ? "PcbRemovedDifferentialPair" : "PcbDifferentialPair";
        const auto class_key = key(fields, u"NetClass");
        const auto saved_number = key(fields, u"Number");
        const auto automatic = !archived && flag(fields, u"PadPoints_Auto", true);
        PcbImportPair data;
        data.key = saved_number;
        for (std::size_t side = 0; side < data.nets.size(); ++side)
            data.nets[side] = read_field(require(fields, pair_nets[side], at), &Reader::strict_integer);
        data.pads = read_paired_pads(require(fields, u"PadPoints", at));
        auto segments = require(fields, u"Segments", at);
        std::array<std::optional<Reader>, 2> separate_sources;
        if (!archived) for (std::size_t side = 0; side < separate_sources.size(); ++side)
            separate_sources[side] = take(fields, saved_trace_collections[side]);
        Values values{{"Name", std::u16string(name)}, {"Enabled", enabled}};
        if (!archived) values.push_back({"AutoPadPoints", automatic});
        append_named(rows_, fields, type, values);
        const auto pair = rows_.append(type, collection, kind, values);
        data.pair = pair;
        pair_segments(data, pair, segments);
        auto& saved = pairs_.emplace_back(Pair{std::move(data), class_key, at, archived, automatic});
        for (std::size_t side = 0; side < separate_sources.size(); ++side)
            if (separate_sources[side]) separate(saved.data, pair, side, *separate_sources[side]);
    }
    input->end();
}

void RouteInput::separate(PcbImportPair& data, Node pair, std::size_t side, Reader input) {
    const auto collection = rows_.append(trace_owners[side], pair, trace_collections[side]);
    while (input.next_kind() == Kind::open) {
        input.begin(saved_trace_kinds[side]);
        const auto at = input.position();
        auto fields = index_fields(input);
        input.end();
        const auto peer = key(fields, u"NetLine_Link");
        auto route = trace(collection, trace_kinds[side], fields, at, true);
        data.separate[side].push_back({std::move(route), peer});
        pairs_.back().trace_positions[side].push_back(at);
    }
    input.end();
}

void RouteInput::pair_segments(PcbImportPair& pair, Node owner, Reader input) {
    const auto collection = rows_.append("PcbPairSegments", owner, "Segments");
    while (input.next_kind() == Kind::open) {
        input.begin(u"Segment");
        auto fields = index_fields(input);
        input.end();
        auto& saved = pair.segments.emplace_back();
        saved.traces = {key(fields, u"PosLine"), key(fields, u"NegLine")};
        saved.ends = {{{key(fields, u"StartSegment"), key(fields, u"StartPoint")},
                       {key(fields, u"EndSegment"), key(fields, u"EndPoint")}}};
        auto centers = require(fields, u"CenterPoints", input.position());
        reject_remaining(fields);
        const auto node = rows_.append("PcbPairSegment", collection, "Segment");
        saved.segment = node;
        pair_centers(saved, node, centers);
    }
    input.end();
}

void RouteInput::pair_centers(PcbImportPairSegment& segment, Node owner, Reader input) {
    constexpr std::array range_names{
        std::array{u"PosLine_StartPoint", u"PosLine_EndPoint"},
        std::array{u"NegLine_StartPoint", u"NegLine_EndPoint"}};
    const auto collection = rows_.append("PcbPairCenters", owner, "CenterPoints");
    while (input.next_kind() == Kind::open) {
        input.begin(u"CenterPoint");
        const auto at = input.position();
        auto fields = index_fields(input);
        input.end();
        const auto layer = key(fields, u"Layer"), via = key(fields, u"ViaStyle");
        (void)key(fields, u"Orientation");
        rename(fields, u"PosLineSide", u"PosTraceSide");
        auto& saved = segment.centers.emplace_back();
        std::array side_sources{require(fields, u"PosPoints", at), require(fields, u"NegPoints", at)};
        for (std::size_t side = 0; side < saved.sides.size(); ++side)
            saved.sides[side].trace_range = {key(fields, range_names[side][0]), key(fields, range_names[side][1])};
        Values values{{"Type", key(fields, u"Type", 0)}};
        append_named(rows_, fields, "PcbPairCenter", values);
        const auto center = rows_.append("PcbPairCenter", collection, "CenterPoint", values);
        bind_route_position(rows_, center, "Layer", layer, layers_, at);
        bind_route_position(rows_, center, "Via", via, vias_, at);
        saved.center = center;
        for (std::size_t side = 0; side < saved.sides.size(); ++side)
            pair_side_points(saved.sides[side], center, side, side_sources[side]);
    }
    input.end();
}

void RouteInput::pair_side_points(PcbImportPairSide& saved, Node center, std::size_t side, Reader input) {
    const auto count = input.count();
    const auto collection = rows_.append(side_owners[side], center, diptrace::detail::pair_side_points[side]);
    saved.points = collection;
    saved.count = count;
    for (std::uint32_t i = 0; i < count; ++i) {
        input.begin(u"pt");
        const auto x = length(input), y = length(input);
        const auto selected = input.boolean();
        const auto layer = input.strict_integer(), via = input.strict_integer();
        const auto necked = input.boolean();
        const auto meander = input.strict_integer();
        const auto angle = length(input);
        const auto arc = input.boolean();
        input.end();
        const auto point = rows_.append("PcbPairSidePoint", collection, pair_point_kinds[side], {{"X", x}, {"Y", y},
            {"Selected", selected}, {"Necked", necked}, {"Meander", meander}, {"MeanderAngle", angle}, {"Arc", arc}});
        bind_route_position(rows_, point, "Layer", layer, layers_, input.position());
        bind_route_position(rows_, point, "Via", via, vias_, input.position());
    }
    input.end();
}

void RouteInput::bind_pairs(std::span<const PcbImportKey> removed, const std::unordered_map<std::int64_t, Node>& nets,
        std::span<const Node> classes, const PcbImportTraceLookup& trace_at, PcbImportPairScopes& scopes) {
    if (pairs_.empty()) return;
    using Location = PcbPairPadLocation<SavedPad>;
    using Matched = PcbMatchedPads<SavedPad>;
    const auto pad_at = [&](const PcbImportKey& key) { return pads_.find(key.first, key.second); };
    const bool refresh = std::ranges::any_of(pairs_, [](const Pair& pair) { return !pair.archived && pair.data.pads.empty(); });
    for (auto& pair : pairs_) clear_removed_pcb_pair_traces(pair.data, removed);

    std::unordered_map<std::int64_t, std::vector<Location>> locations;
    std::unordered_set<const SavedPad*> attached;
    if (refresh) {
        std::unordered_set<const PcbImportTrace*> segment_traces, peers;
        std::unordered_set<const SavedPad*> tagged;
        for (const auto& entry : pairs_) if (!entry.archived) {
            const auto& pair = entry.data;
            for (const auto& row : pair.pads) for (const auto& key : row)
                if (const auto* pad = pad_at(key)) tagged.insert(pad);
            for (std::size_t side = 0; side < pair.nets.size(); ++side) {
                const auto net = pair.nets[side];
                locations.try_emplace(net);
                for (const auto& segment : pair.segments)
                    if (const auto* route = trace_at(net, segment.traces[side])) segment_traces.insert(route);
                for (const auto& separate : pair.separate[side])
                    if (const auto* route = trace_at(net, separate.peer)) peers.insert(route);
            }
        }
        if (!tagged.empty()) for (const auto& net : nets_) for (const auto& route : net.traces) {
            if (!route.trace || (peers.contains(&route) && !segment_traces.contains(&route))) continue;
            for (const auto& end : route.ends) if (end.kind == pad_end)
                if (const auto* pad = pads_.find(end.object, end.member); tagged.contains(pad)) attached.insert(pad);
        }
        for (const auto& placement : pads_.placements)
            for (auto index = placement.begin; index < placement.end; ++index) {
                const auto& pad = pads_.rows[index];
                if (const auto found = locations.find(pad.net); found != locations.end())
                    found->second.push_back(pcb_pair_pad_location(rows_, pad, placement.component, placement.pattern));
            }
    }

    PcbImportPairLinks links;
    std::size_t refreshed = 0;
    for (auto& entry : pairs_) {
        const auto& pair = entry.data;
        const auto owner = *pair.pair;
        for (std::size_t side = 0; side < pair.nets.size(); ++side) {
            const auto found = nets.find(pair.nets[side]);
            if (found == nets.end()) throw asc::Error(entry.at, "unavailable PCB ASC differential-pair net");
            rows_.resolve(owner, pair_net_fields[side], found->second);
        }
        bind_route_position(rows_, owner, "Class", entry.class_key, classes, entry.at);
        std::vector<Matched> saved;
        saved.reserve(pair.pads.size());
        for (const auto& keys : pair.pads) saved.push_back({pad_at(keys[0]), pad_at(keys[1])});
        const auto valid = [&](const Matched& row) {
            return row[0] && row[1] && row[0]->net == pair.nets[0] && row[1]->net == pair.nets[1];
        };
        const bool infer = refresh && !entry.archived && (entry.automatic || !std::ranges::all_of(saved, valid));
        std::vector<Matched> inferred;
        std::vector<std::int64_t> remapped;
        if (infer) {
            const auto& positive = locations.at(pair.nets[0]);
            const auto& negative = locations.at(pair.nets[1]);
            if (!positive.empty() && !negative.empty()) {
                const auto selected = pcb_saved_at(classes, entry.class_key);
                if (!selected) throw asc::Error(entry.at, "automatic PCB ASC pair requires a selected net class");
                inferred = infer_pcb_pair_members<SavedPad>(positive, negative, saved, attached,
                    pcb_pair_span_limit(rows_, classes.front(), *selected));
            }
            if (!entry.automatic) rows_.update("PcbDifferentialPair", owner, {{"AutoPadPoints", true}});
            if (!entry.automatic || saved != inferred) ++refreshed;
            remapped = remap_pcb_pair_pads<SavedPad>(saved, inferred);
        }

        const auto collection = rows_.append("PcbPairedPads", owner, "PadPoints");
        std::vector<Node> pad_rows;
        const auto& targets = infer ? inferred : saved;
        for (std::size_t i = 0; i < targets.size(); ++i) {
            const auto paired = rows_.append("PcbPairedPad", collection, "PadPoint");
            pad_rows.push_back(paired);
            for (std::size_t side = 0; side < targets[i].size(); ++side) {
                if (const auto* pad = targets[i][side]) {
                    if (pad->net != pair.nets[side]) throw asc::Error(entry.at, "paired pad belongs to another PCB ASC net");
                    rows_.resolve(paired, pair_pad_fields[side], pad->pad);
                } else if (!infer && pair.pads[i][side] != PcbImportKey{-1, -1})
                    throw asc::Error(entry.at, "unavailable PCB ASC paired pad");
            }
        }
        try {
            links.bind(rows_, pair, !entry.archived, pad_rows, remapped, trace_at);
            if (!entry.archived) scopes.add(pair);
        } catch (const ReferenceError& error) { throw asc::Error(entry.at, error.what()); }
    }
    try { links.finish(rows_, "asc", diagnostics_); }
    catch (const ReferenceError& error) { throw asc::Error(pairs_.front().at, error.what()); }
    if (refreshed && diagnostics_.report)
        diagnostics_.report->notices.push_back({"automatic-pair-members", "asc",
            "Regenerated automatic differential-pair members and their endpoint references.", {},
            "Calculated membership follows current pads, routing and class rules.",
            Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});
}

void RoutingOutput::pairs(const Record& board, const PcbOutputOrder& order, bool archived) {
    const auto section = archived ? "RemovedDifferentialPairs" : "DifferentialPairs";
    const auto kind = archived ? "RemovedDifferentialPair" : "DifferentialPair";
    if (!board.child_count(section)) return;
    begin(section);
    for (const auto& pair : pcb_children(board, section, kind)) {
        begin(kind); text_value(std::get<std::u16string>(pair.get("Name", u"")), pair);
        for (const auto field_name : {"Enabled", "CustomColor", "TraceColor"})
            if (pair.has(field_name)) field(pair, field_name);
        if (!archived) {
            if (pair.has("AutoPadPoints")) field(pair, "PadPoints_Auto", "AutoPadPoints");
            if (pair.has("RouteMode")) field(pair, "RouteMode");
        }
        value("Number", static_cast<std::int64_t>(pair.ordinal()), pair);
        value("NetClass", order.class_number(pair.target("Class")), pair);
        field(pair, "PosNet", "PosNetIndex");
        field(pair, "NegNet", "NegNetIndex");
        const auto pads = pcb_children(pair, "PadPoints", "PadPoint");
        begin("PadPoints"); count(pads.size());
        for (const auto& row : pads) {
            begin("pt");
            for (std::size_t side = 0; side < pair_pad_fields.size(); ++side) {
                const auto pad = row.target(pair_pad_fields[side]);
                out.integer(row.integer(std::string(side_names[side]) + "ComponentIndex"));
                out.integer(pad ? static_cast<std::int64_t>(pad->ordinal()) + 1 : -1);
            }
            out.end();
        }
        out.end();
        pair_segments(pair);
        if (!archived) for (std::size_t side = 0; side < side_names.size(); ++side) {
            begin("SeparateLines_" + std::string(side_names[side]));
            for (const auto& trace : pcb_children(pair, trace_collections[side], trace_kinds[side]))
                write_trace(trace, "Line_" + std::string(side_names[side]), true);
            out.end();
        }
        out.end();
    }
    out.end();
}

void RoutingOutput::pair_segments(const Record& pair) {
    begin("Segments");
    for (const auto& segment : pcb_children(pair, "Segments", "Segment")) {
        begin("Segment");
        field(segment, "PosLine", "PosTraceIndex");
        field(segment, "NegLine", "NegTraceIndex");
        fields(segment, {"StartPoint", "EndPoint", "StartSegment", "EndSegment"});
        pair_centers(segment);
        out.end();
    }
    out.end();
}

void RoutingOutput::pair_centers(const Record& segment) {
    begin("CenterPoints");
    const auto centers = pcb_children(segment, "CenterPoints", "CenterPoint");
    for (std::size_t i = 0; i < centers.size(); ++i) {
        const auto& row = centers[i];
        begin("CenterPoint");
        fields(row, {"X", "Y", "ViaStyle"});
        field(row, "Layer", "Lay");
        value("Orientation", std::int64_t{i ? pcb_incoming_direction(row, centers[i - 1]) : 0}, row);
        for (const auto field_name : {"Type", "Necked", "Selected", "PhaseError"})
            if (row.has(field_name)) field(row, field_name);
        if (row.has("PosTraceSide")) field(row, "PosLineSide", "PosTraceSide");
        for (const auto name : {"PosShieldGroup", "NegShieldGroup"})
            if (optional_integer(row, name, -1) != -1)
                notices.add("pair-shield-group", "PCB ASC omits differential-center shield-group membership.", row,
                    "Current differential geometry is retained.");
        bool unavailable = false;
        for (std::size_t side = 0; side < side_names.size(); ++side) {
            const std::string prefix = side_names[side];
            for (std::size_t end = 0; end < pair_segment_end_fields.size(); ++end) {
                const auto suffix = std::string(pair_segment_end_fields[end]) + "Point";
                field(row, prefix + "Line_" + suffix, prefix + "Trace_" + suffix);
                unavailable |= std::holds_alternative<UnresolvedReference>(row.get(pair_range_fields[side][end]));
            }
            pair_side_points(row, side);
        }
        if (unavailable)
            notices.add("unresolved-pair-range", "PCB ASC retains a differential range whose point is unavailable.", row,
                "The current trace and saved range index remain available for repair.");
        out.end();
    }
    out.end();
}

void RoutingOutput::pair_side_points(const Record& center, std::size_t side) {
    const auto points = pcb_children(center, diptrace::detail::pair_side_points[side], pair_point_kinds[side]);
    begin(diptrace::detail::pair_side_points[side]); count(points.size());
    for (const auto& point : points) {
        if (optional_integer(point, "ShieldGroup", -1) != -1)
            notices.add("pair-shield-group", "PCB ASC omits differential side-point shield-group membership.", point,
                "Current differential geometry is retained.");
        begin("pt");
        real(point.number("X")); real(point.number("Y")); out.boolean(optional_boolean(point, "Selected", false));
        out.integer(point.integer("Lay")); out.integer(point.integer("ViaStyle"));
        out.boolean(optional_boolean(point, "Necked", false));
        out.integer(optional_integer(point, "Meander", 0));
        real(optional_number(point, "MeanderAngle", 0.));
        out.boolean(optional_boolean(point, "Arc", false));
        out.end();
    }
    out.end_section();
}
} // namespace diptrace::detail::pcb_asc
