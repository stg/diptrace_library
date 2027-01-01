#include "pcb_xml_encoder.hpp"
#include "pcb_import_pairs.hpp"
#include "pcb_route_output.hpp"
#include "pcb_teardrop_fields.hpp"
#include "pcb_xml_vocabulary.hpp"

namespace diptrace::detail {
namespace {

constexpr std::array pair_prefix{"Pos", "Neg"};
constexpr std::array separate_collections{"PosSeparateTraces", "NegSeparateTraces"};
constexpr std::string_view center_types[]{"Paired", "Turn", "Connection", "Unpaired"};

Record ancestor(Record row, unsigned depth) {
    while (depth--) row = row.parent().value();
    return row;
}

} // namespace

void PcbXmlEncoder::index_differential_pairs(std::span<const Record> pairs) {
    for (const auto& pair : pairs) {
        if (!pair.boolean("Enabled")) throw std::invalid_argument("DIPXML requires an active differential pair at " + pair.path());
        for (std::size_t side = 0; side < pair_net_fields.size(); ++side) {
            const auto net = pair.target(pair_net_fields[side]);
            if (!net) throw ReferenceError("DIPXML differential pair requires two current nets at " + pair.path());
            const auto [entry, inserted] = net_pair_sides_.try_emplace(net->ordinal(), PairSide{pair, side == 0});
            if (!inserted) entry->second.pair = {};
        }
    }
}

void PcbXmlEncoder::differential_pairs(std::span<const Record> pairs, bool removed) {
    if (pairs.empty() && (removed || !writes_empty_board_sections())) return;
    const auto section = removed ? "RemovedDifferentialPairs" : "DifferentialPairs";
    const auto kind = removed ? "RemovedDifferentialPair" : "DifferentialPair";
    out_.begin(section);
    for (const auto& pair : pairs) {
        if (!pair.target("PosNet") || !pair.target("NegNet"))
            throw ReferenceError("DIPXML differential pair requires two current nets at " + pair.path());
        out_.begin(kind);
        out_.attribute("Id", pair.ordinal());
        copy(pair, "PosNet", "PosNetIndex", Form::attribute);
        copy(pair, "NegNet", "NegNetIndex", Form::attribute);
        out_.attribute("NetClass", order_.class_number(pair.target("Class")));
        if (removed) copy(pair, "Enabled", {}, Form::attribute);
        else {
            enumeration(pair, "RouteMode", pcb_xml_labels::route_modes, Form::attribute);
            copy(pair, "AutoPadPoints", {}, Form::attribute);
        }
        fields(pair, {"CustomColor", "TraceColor"}, Form::attribute);
        copy(pair, "Name");
        out_.begin("PadPoints");
        for (const auto& member : pcb_children(pair, "PadPoints", "PadPoint")) {
            out_.begin("PadPoint");
            out_.attribute("Id", member.ordinal());
            for (std::size_t side = 0; side < pair_pad_fields.size(); ++side) {
                const auto [owner, pad] = pad_key(member.target(pair_pad_fields[side]));
                out_.attribute(std::string(pair_prefix[side]) + "Comp", owner);
                out_.attribute(pair_pad_fields[side], pad);
            }
            out_.end();
        }
        out_.end();
        out_.begin("Segments");
        for (const auto& segment : pcb_children(pair, "Segments", "Segment")) pair_segment(segment);
        out_.end();
        if (!removed) for (std::size_t side = 0; side < separate_collections.size(); ++side) {
            out_.begin(separate_collections[side]);
            for (const auto& route : pcb_children(pair, separate_collections[side], pair_segment_trace_fields[side])) trace(route);
            out_.end();
        }
        out_.end();
    }
    out_.end();
}

void PcbXmlEncoder::route_point_position(const Record& point, bool explicit_via) {
    const auto xy = units_.xml_point({point.number("X"), point.number("Y")});
    out_.attribute("X", xy.x);
    out_.attribute("Y", xy.y);
    copy(point, "Lay", {}, Form::attribute);
    const auto via = point.integer("ViaStyle");
    if (explicit_via || via >= 0) out_.attribute("ViaStyle", via);
}

void PcbXmlEncoder::route_shield_group(const Record& row, std::string_view field) {
    if (const auto shield = optional_integer(row, field, -1); shield != -1) {
        if (!initial_profile()) out_.attribute(field, shield);
        else notices_.add("shield-groups", "Destination omits a differential or ordinary route shield group.", row,
            "Current route geometry is retained.");
    }
}

void PcbXmlEncoder::pair_segment(const Record& segment) {
    out_.begin("Segment");
    copy(segment, "PosTrace", "PosTraceIndex", Form::attribute);
    copy(segment, "NegTrace", "NegTraceIndex", Form::attribute);
    fields(segment, {"StartPoint", "StartSegment", "EndPoint", "EndSegment"}, Form::attribute);
    out_.begin("CenterPoints");
    for (const auto& center : pcb_children(segment, "CenterPoints", "CenterPoint")) {
        out_.begin("CenterPoint");
        route_point_position(center);
        enumeration(center, "Type", center_types, Form::attribute);
        fields(center, {"PosTraceSide", "Necked", "Selected", "PhaseError", "PosTrace_StartPoint", "PosTrace_EndPoint",
            "NegTrace_StartPoint", "NegTrace_EndPoint"}, Form::attribute);
        route_shield_group(center, "PosShieldGroup");
        route_shield_group(center, "NegShieldGroup");
        if (std::ranges::any_of(pair_range_fields, [&](const auto& side) {
                return std::ranges::any_of(side, [&](const auto field) { return std::holds_alternative<UnresolvedReference>(center.get(field)); });
            })) notices_.add("unresolved-pair-range", "DIPXML retains an unavailable differential center range.", center,
                "The current trace and unavailable point index remain available for repair.");
        for (std::size_t side = 0; side < pair_side_points.size(); ++side) {
            out_.begin(pair_side_points[side]);
            for (const auto& point : pcb_children(center, pair_side_points[side], pair_point_kinds[side])) {
                out_.begin(pair_point_kinds[side]);
                route_point_position(point);
                fields(point, {"Necked", "Meander", "MeanderAngle", "Arc", "Selected"}, Form::attribute);
                route_shield_group(point);
                out_.end();
            }
            out_.end();
        }
        out_.end();
    }
    out_.end();
    out_.end();
}

void PcbXmlEncoder::check_differential_endpoint(const Record& route, const Record& target) const {
    PairSide expected;
    if (route.type() == "PcbSeparateTrace") expected = {ancestor(route, 2), route.kind() == "PosTrace"};
    else if (const auto found = net_pair_sides_.find(ancestor(route, 2).ordinal()); found != net_pair_sides_.end())
        expected = found->second;
    if (!expected.pair.valid()) throw ReferenceError("DIPXML route does not identify a unique differential pair side at " + route.path());

    Record pair;
    bool side_matches = true;
    if (target.type() == "PcbTracePoint") {
        const auto separate = ancestor(target, 2);
        pair = ancestor(separate, 2);
        side_matches = (separate.kind() == "PosTrace") == expected.positive;
    } else if (target.type() == "PcbPairCenter") pair = ancestor(target, 4);
    else {
        pair = ancestor(target, 6);
        side_matches = (target.kind() == "PosPoint") == expected.positive;
    }
    if (pair != expected.pair || !side_matches)
        throw ReferenceError("DIPXML cannot address an endpoint outside the route's differential pair side at " + route.path());
}

void PcbXmlEncoder::nets() {
    const auto nets = pcb_children(board_, "Nets", "Net");
    if (nets.empty() && !writes_empty_board_sections()) return;
    out_.begin("Nets");
    for (const auto& net : nets) {
        if (!net.boolean("Enabled")) throw std::invalid_argument("DIPXML requires an active net at " + net.path());
        out_.begin("Net");
        out_.attribute("Id", net.ordinal());
        const auto net_class = order_.class_number(net.target("Class"));
        if (net_class >= 0) out_.attribute("NetClass", net_class);
        enumeration(net, "RouteMode", pcb_xml_labels::route_modes, Form::attribute);
        for (const auto flag : {"Locked", "HideRatlines", "ShowLength", "Highlighted", "CustomColor"})
            if (optional_boolean(net, flag, false)) out_.attribute(flag, true);
        copy(net, "TraceColor", {}, Form::attribute);
        if (optional_boolean(net, "AllowLoops", false)) {
            if (current()) out_.attribute("AllowLoops", true);
            else notices_.add("net-loop-policy", "Destination omits the net's loop permission.", net,
                "Current routing geometry is retained.");
        }
        const auto hidden_id = optional_integer(net, "HiddenId", -1);
        if (!initial_profile()) out_.attribute("HiddenId", hidden_id);
        else if (hidden_id != -1)
            notices_.add("persistent-net-id", "Destination omits the persistent net identifier.", net, "Board references still target the saved net.");
        if (optional_number(net, "MeanderGap", -1.) != -1.) length(net, "MeanderGap", {}, Form::attribute);
        copy(net, "Name");
        out_.begin("Pads");
        for (const auto& member : net.child("Pads").children("Item")) {
            const auto [component, pad] = pad_key(member.target("Pad"));
            out_.begin("Item");
            out_.attribute("Comp", component);
            out_.attribute("Pad", pad);
            out_.end();
        }
        out_.end();
        out_.begin("Traces");
        for (const auto& route : net.child("Traces").children("Trace")) trace(route);
        out_.end();
        teardrops(net);
        out_.end();
        if (optional_integer(net, "ActiveLine", -1) != -1 || optional_integer(net, "ActivePoint", -1) != -1)
            notices_.add("active-route-selection", "Destination omits the active routing selection.", net,
                "The net remains editable.", Severity::info);
    }
    out_.end();
}

void PcbXmlEncoder::trace(const Record& route) {
    const bool separate = route.type() == "PcbSeparateTrace";
    const auto points = route.child("Points").children("Point");
    if (!separate && points.size() < 2) throw std::invalid_argument("DIPXML trace requires at least two points at " + route.path());
    if (!separate && points.size() == 2 && (!route.target("Target1") || !route.target("Target2"))
            && pcb_short_shared_trace(points.back().number("X") - points.front().number("X"),
                                                            points.back().number("Y") - points.front().number("Y"))) {
        const auto used = std::ranges::any_of(points, [&](const Record& point) {
            return std::ranges::any_of(point.incoming(), [&](const ReferenceUse& use) {
                return use.source != route && use.source.type() == "PcbTrace" &&
                    (use.name == "Target1" || use.name == "Target2");
            });
        });
        if (!used) throw std::invalid_argument("DIPXML would discard an unused short free-ended trace at " + route.path());
    }
    out_.begin(route.kind());
    out_.attribute("Id", route.ordinal());
    for (const auto& [target, connected, object, member, point] : {
            std::array{"Target1", "Connected1", "Object1", "SubObject1", "Point1"},
            std::array{"Target2", "Connected2", "Object2", "SubObject2", "Point2"}}) {
        const auto kind = route.text(connected);
        out_.attribute(connected, kind);
        if (kind == u"Pad") {
            const auto [component, pad] = pad_key(route.target(target));
            out_.attribute(object, component);
            out_.attribute(member, pad);
            copy(route, point, {}, Form::attribute);
        } else {
            if (kind == u"Segment" || kind == u"Separate Trace") check_differential_endpoint(route, route.target(target).value());
            fields(route, {object, member, point}, Form::attribute);
        }
    }
    if (optional_boolean(route, "Selected", false)) out_.attribute("Selected", true);
    if (route.integer("GroupId") >= 0) copy(route, "Group", "GroupId", Form::attribute);
    if (separate) copy(route, "TraceId", {}, Form::attribute);
    else out_.attribute("PairSeparateTrace", pcb_separate_trace_backlink(route));
    out_.begin("Points");
    PcbPointMembership memberships;
    bool paired = false, phase = false;
    for (const auto& point : points) {
        const auto indices = separate ? std::array<std::int64_t, 2>{-1, -1} : memberships.next(point);
        paired |= indices[0] >= 0;
        if (separate) phase |= !std::holds_alternative<Null>(point.get("PhaseFwd", Null{}))
                          || !std::holds_alternative<Null>(point.get("PhaseBack", Null{}));
        trace_point(point, separate, indices);
    }
    out_.end();
    if (paired && std::ranges::count_if(route.incoming(), [](const ReferenceUse& use) {
            return use.source.type() == "PcbPairSegment" && (use.name == "PosTrace" || use.name == "NegTrace")
                && ancestor(use.source, 2).type() == "PcbDifferentialPair";
        }) != 1) throw ReferenceError("DIPXML trace-point membership requires one active differential segment side at " + route.path());
    if (phase) notices_.add("separate-phase-calculation", "DIPXML omits calculated phase lengths on separate routes.", route,
        "The receiving editor can recalculate phase from the retained routing data.", Severity::info);
    if (!separate) {
        const auto links = pcb_children(route, "ConnectedTeardrops", "Item");
        if (!links.empty()) {
            out_.begin("ConnectedTeardrops");
            for (const auto& link : links) {
                if (!link.target("Teardrop")) throw ReferenceError("DIPXML requires a current trace teardrop at " + link.path());
                copy(link, "Item", "Index");
            }
            out_.end();
        }
    }
    out_.end();
}

void PcbXmlEncoder::trace_point(const Record& point, bool separate, std::array<std::int64_t, 2> membership) {
    out_.begin("Point");
    out_.attribute("Id", point.ordinal());
    // Older editors can assign a default via to an endpoint whose XML selector is omitted.
    route_point_position(point, /*explicit_via=*/separate || !current());
    if (const auto jumper = optional_integer(point, "Jumper", 0); jumper != 0) out_.attribute("Jumper", jumper);
    const auto meander = optional_integer(point, "Meander", 0);
    const auto angle = optional_number(point, "MeanderAngle", 0.);
    const auto necked = optional_boolean(point, "PairNecked", false);
    // Ordinary XML points omit these defaults. Separate traces write them explicitly.
    if (separate || meander != 0) out_.attribute("Meander", meander);
    if (separate || angle != 0.) out_.attribute("MeanderAngle", angle);
    if (separate || necked) out_.attribute(separate ? "Necked" : "PairNecked", necked);
    for (const auto flag : {"Arc", "Selected"})
        if (optional_boolean(point, flag, false)) out_.attribute(flag, true);
    route_shield_group(point);
    if (optional_number(point, "Width", -1.) != -1.) {
        if (!separate || current()) length(point, "Width", {}, Form::attribute);
        else copy(point, "Width", {}, Form::attribute);
    }
    if (!separate) {
        out_.attribute("PairPoint", membership[0]);
        out_.attribute("PairSubPoint", membership[1]);
        for (const auto name : {"PhaseFwd", "PhaseBack"}) {
            const bool supplied = !std::holds_alternative<Null>(point.get(name, Null{}));
            const auto value = supplied ? point.number(name) : pcb_xml_unavailable_phase;
            if (value == 0.) continue;
            const auto display = current() ? units_.from_shared(value) : value;
            if (supplied && !pcb_xml_phase_available(value, current()))
                throw std::invalid_argument("DIPXML phase length is outside its available range at " + point.path());
            out_.attribute(name, display);
        }
    }
    out_.end();
}

void PcbXmlEncoder::teardrops(const Record& net) {
    const auto polygons = pcb_children(net, "Teardrops", "Teardrop");
    if (!polygons.empty()) {
        out_.begin("Teardrops");
        for (const auto& polygon : polygons) {
            if (!polygon.target("Layer")) throw ReferenceError("DIPXML requires a teardrop copper layer at " + polygon.path());
            out_.begin("Teardrop");
            out_.attribute("Id", polygon.ordinal());
            copy(polygon, "Lay", {}, Form::attribute);
            const auto xy = units_.xml_point({optional_number(polygon, "DrawX", 0.), optional_number(polygon, "DrawY", 0.)});
            out_.attribute("DrawX", xy.x);
            out_.attribute("DrawY", xy.y);
            graphic_points(pcb_children(polygon, "Points", "pt"));
            out_.end();
        }
        out_.end();
    }
    teardrop_parameters(net);
}

void PcbXmlEncoder::teardrop_parameters(const Record& owner) {
    if (!owner.child_count("TeardropParams")) return;
    const auto params = owner.child("TeardropParams");
    if (std::ranges::all_of(pcb_teardrop_fields, [&](const auto& field) {
        return params.has(field.name) && params.get(field.name) == field.default_value;
    }) && params.field_names().size() == pcb_teardrop_fields.size()) return;
    out_.begin("TeardropParams");
    for (const auto& field : pcb_teardrop_fields) {
        if (std::holds_alternative<std::int64_t>(field.default_value))
            out_.attribute(field.name, optional_integer(params, field.name, 0));
        else out_.attribute(field.name, optional_number(params, field.name, 0.));
    }
    out_.end();
}

} // namespace diptrace::detail
