#include "pcb_dip_encoder.hpp"
#include "pcb_dip_wire.hpp"
#include "pcb_import_pairs.hpp"
#include "pcb_route_output.hpp"
#include "pcb_teardrop_fields.hpp"

#include <diptrace/detail/library_output.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace diptrace::detail {
namespace {

constexpr std::array side_points{"PosPoints", "NegPoints"};
constexpr std::array point_kinds{"PosPoint", "NegPoint"};
constexpr std::array separate_collections{"PosSeparateTraces", "NegSeparateTraces"};
constexpr std::array separate_kinds{"PosTrace", "NegTrace"};
constexpr std::array center_ranges{"PosTrace_StartPoint", "PosTrace_EndPoint", "NegTrace_StartPoint", "NegTrace_EndPoint"};
constexpr std::array missing_ranges{"UnresolvedPosStartPointIndex", "UnresolvedPosEndPointIndex",
    "UnresolvedNegStartPointIndex", "UnresolvedNegEndPointIndex"};

std::int64_t saved_pad(const std::optional<Record>& pad) {
    // Placed pad arrays start with a generated compatibility slot.
    return pad ? static_cast<std::int64_t>(pad->ordinal()) + 1 : -1;
}

template<class Visit>
void point_membership(const Record& trace, Visit visit) {
    PcbPointMembership membership;
    for (const auto& point : trace.child("Points").children("Point")) {
        const auto [center, side] = membership.next(point);
        visit(point, center, side);
    }
}

} // namespace

PcbViaShape pcb_via_shape(const std::optional<Record>& style) {
    if (!style) return {};
    return {optional_number(*style, "Size", 0.), optional_number(*style, "HoleSize", 0.), style->boolean("Through"),
            style->integer("Lay1"), style->integer("Lay2"), static_cast<std::int64_t>(style->ordinal())};
}

std::int64_t pcb_route_mode(const Record& trace, std::string_view field) {
    const auto name = trace.text(field);
    if (name == u"Free") return -1;
    if (name == u"Pad") return 0;
    if (name == u"Trace") return 1;
    if (name == u"Segment") return 5;
    if (name == u"Separate Trace") return 6;
    throw ReferenceError("PCB trace endpoint has no connection code");
}

int pcb_incoming_direction(const Record& point, const Record& previous, bool fixed_tolerance) {
    const auto dx = point.number("X") - previous.number("X");
    const auto dy = point.number("Y") - previous.number("Y");
    const auto tolerance = fixed_tolerance ? .05 : std::min(std::hypot(dx, dy) / 30., .5);
    const std::array residual{std::abs(dx), std::abs(dy), std::abs(dx - dy), std::abs(dx + dy)};
    constexpr std::array code{2, 1, 3, 4};
    for (std::size_t i = 0; i < residual.size(); ++i)
        if (residual[i] < tolerance) return code[i];
    return 0;
}

std::array<std::int64_t, 2> PcbPointMembership::next(const Record& point) {
    const auto target = point.target("PairTarget");
    if (target && target->type() == "PcbPairCenter" && optional_integer(*target, "Type", 0) == pair_connection_center)
        return {static_cast<std::int64_t>(target->ordinal()), ++consecutive_};
    consecutive_ = 0;
    if (!target) return {-1, -1};
    if (target->type() == "PcbPairCenter") return {static_cast<std::int64_t>(target->ordinal()), -1};
    return {static_cast<std::int64_t>(target->parent()->parent()->ordinal()), static_cast<std::int64_t>(target->ordinal())};
}

std::int64_t pcb_separate_trace_backlink(const Record& trace) {
    std::int64_t peer = -1;
    for (const auto& use : trace.incoming()) {
        if (use.source.type() == "PcbPairSegment" && (use.name == "PosTrace" || use.name == "NegTrace")) return -1;
        if (use.name == "NetTrace" && use.source.type() == "PcbSeparateTrace")
            peer = static_cast<std::int64_t>(use.source.ordinal());
    }
    return peer;
}

void DipEncoder::trace(const Record& route, bool separate) {
    integers(route, {"Object1", "SubObject1", "Point1", "Object2", "SubObject2", "Point2"}, -1);
    const std::array ends{pcb_route_mode(route, "Connected1"), pcb_route_mode(route, "Connected2")};
    if (separate) {
        for (const auto end : ends) integer(end);
    } else {
        // Authoritative modes for ordinary traces are written in the routing
        // extension. Earlier compatibility slots distinguish pad/trace/free.
        for (const auto kind : {1, -1})
            for (const auto end : ends) out_.boolean(end == kind);
    }
    flags(route, {"Selected"});
    integer(route.integer("GroupId"));
    if (separate) integer(route.integer("TraceId"));
    count(route.ordinal());

    const auto points = route.child("Points").children("Point");
    count(points.size());
    const bool has_arc = points.size() > 2 && std::any_of(points.begin() + 1, points.end() - 1,
        [](const Record& point) { return optional_boolean(point, "Arc", false); });
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto& point = points[i];
        const auto via = pcb_via_shape(point.target("Via"));
        const bool arc = optional_boolean(point, "Arc", false);
        const bool follows_line = i && !arc && !optional_boolean(points[i - 1], "Arc", false);
        numbers(point, {"X", "Y"});
        integer(point.integer("Lay"));
        integer(follows_line ? pcb_incoming_direction(point, points[i - 1], has_arc) : 0);
        numbers(point, {"Width"}, -1.);
        out_.number(via.size);
        out_.boolean(via.through);
        integers(point, {"Jumper"});
        out_.boolean(arc);
        integer(via.style);
        out_.number(via.hole);
        integer(via.first);
        integer(via.last);
        flags(point, {"Selected"});
        if (separate) flags(point, {"PairNecked"});
    }
}

void DipEncoder::electrical() {
    const auto ratlines = board_.child_count("Ratlines")
        ? board_.child("Ratlines").children("Ratline") : std::vector<Record>{};
    count(ratlines.size());
    for (const auto& row : ratlines) {
        flags(row, {"Enabled"}, true);
        numbers(row, {"X1", "Y1", "X2", "Y2"});
        integers(row, {"ComponentIndex1", "ComponentIndex2"}, -1);
        for (const auto field : {"Pad1", "Pad2"}) integer(saved_pad(row.target(field)));
        flags(row, {"Hidden"});
    }

    const auto nets = board_.child("Nets").children("Net");
    const auto styles = board_.child_count("ViaStyles") ? board_.child("ViaStyles") : Record{};
    const auto via = pcb_via_shape(styles.valid() && styles.child_count("ViaStyle")
        ? std::optional{styles.child("ViaStyle")} : std::nullopt);
    count(nets.size());
    for (const auto& net : nets) {
        flags(net, {"Enabled"}, true);
        out_.boolean(false); // Highlight is a transient editor choice.
        integers(net, {"ActivePoint", "ActiveLine"}, -1);
        integer(-1);
        count(net.ordinal());
        integers(net, {"RouteMode"});
        numbers(net, {"Width", "Clearance"}, -1.);
        texts(net, {"Name"});
        out_.number(via.size);
        out_.number((via.size - via.hole) / 2.);
        out_.boolean(via.through);
        flags(net, {"HideRatlines", "Locked", "ShowLength", "CustomColor"});
        color(net, "TraceColor");
        integer(order_.class_number(net.target("Class")));
        const auto members = net.child("Pads").children("Item");
        count(members.size());
        for (const auto& member : members) {
            const auto pad = member.target("Pad");
            if (!pad) throw ReferenceError("DIP net member needs a current placed pad");
            integer(member.integer("ComponentIndex"));
            integer(saved_pad(pad));
        }
        const auto traces = net.child("Traces").children("Trace");
        count(traces.size());
        for (const auto& row : traces) trace(row, false);
    }
}

void DipEncoder::differential_pair(const Record& pair) {
    if (!pair.target("PosNet") || !pair.target("NegNet"))
        throw ReferenceError("DIP differential pair requires two current nets");
    flags(pair, {"Enabled"}, true);
    texts(pair, {"Name"});
    count(pair.ordinal());
    integers(pair, {"PosNetIndex", "NegNetIndex"});
    integer(order_.class_number(pair.target("Class")));
    flags(pair, {"CustomColor"});
    color(pair, "TraceColor");

    const auto pads = pcb_children(pair, "PadPoints", "PadPoint");
    count(pads.size());
    for (const auto& pad : pads) {
        integers(pad, {"PosComponentIndex"}, -1);
        integer(saved_pad(pad.target("PosPad")));
        integers(pad, {"NegComponentIndex"}, -1);
        integer(saved_pad(pad.target("NegPad")));
    }
    const auto segments = pcb_children(pair, "Segments", "Segment");
    count(segments.size());
    for (const auto& segment : segments) {
        integers(segment, {"PosTraceIndex", "NegTraceIndex", "StartPoint", "EndPoint", "StartSegment", "EndSegment"}, -1);
        const auto centers = pcb_children(segment, "CenterPoints", "CenterPoint");
        count(centers.size());
        for (std::size_t i = 0; i < centers.size(); ++i) {
            const auto& center = centers[i];
            numbers(center, {"X", "Y"});
            integers(center, {"Lay", "ViaStyle"}, -1);
            integer(i ? pcb_incoming_direction(center, centers[i - 1]) : 0);
            integers(center, {"Type"});
            for (const auto field : center_ranges) integer(center.integer(field));
            if (std::ranges::any_of(missing_ranges, [&](auto field) { return center.has(field); }))
                notices_.add("unresolved-pair-range", "Retained an unavailable differential center range.", center,
                    "The current owning trace and unavailable point index remain.");
            integers(center, {"PosTraceSide"}, -1);
            flags(center, {"Necked", "Selected", "PhaseError"});
            for (std::size_t side = 0; side < side_points.size(); ++side) {
                const auto rows = pcb_children(center, side_points[side], point_kinds[side]);
                count(rows.size());
                for (const auto& point : rows) {
                    numbers(point, {"X", "Y"});
                    flags(point, {"Selected"});
                }
            }
        }
    }
}

void DipEncoder::trace_phases(const Record& trace) {
    static const auto unavailable_ticks = wire::number_ticks(dip_unavailable_phase);
    point_membership(trace, [&](const Record& point, std::int64_t center, std::int64_t) {
        integer(center);
        for (const auto field : {"PhaseFwd", "PhaseBack"}) {
            const auto value = point.get(field, Null{});
            if (std::holds_alternative<Null>(value)) out_.number(dip_unavailable_phase);
            else {
                const auto phase = point.number(field);
                if (wire::number_ticks(phase) <= unavailable_ticks)
                    throw std::invalid_argument("phase is outside the DIP available range");
                out_.number(phase);
            }
        }
    });
}

void DipEncoder::initial_pairs() {
    for (const auto& net_class : order_.classes()) {
        numbers(net_class, {"Phase", "Phase_ErrorLength"});
        for (const auto& rule : order_.class_layer_rows(net_class))
            numbers(rule, {"Neck_Width", "Neck_DifClearance", "Neck_MaxLength"}, -1.);
    }

    const auto current = pcb_children(board_, "DifferentialPairs", "DifferentialPair");
    count(current.size());
    for (const auto& pair : current) differential_pair(pair);
    for (const auto& net : board_.child("Nets").children("Net"))
        for (const auto& route : net.child("Traces").children("Trace")) trace_phases(route);
    check_qualifications();
    const auto removed = pcb_children(board_, "RemovedDifferentialPairs", "RemovedDifferentialPair");
    count(removed.size());
    for (const auto& pair : removed) differential_pair(pair);
}

void DipEncoder::trace_relationships(const Record& trace) {
    integer(pcb_separate_trace_backlink(trace));
    for (const auto field : {"Connected1", "Connected2"}) integer(pcb_route_mode(trace, field));
    point_membership(trace, [&](const Record& point, std::int64_t, std::int64_t side) {
        integer(side);
        flags(point, {"PairNecked"});
    });
}

void DipEncoder::differential_sides(const Record& pair, bool tuning) {
    for (const auto& segment : pcb_children(pair, "Segments", "Segment"))
        for (const auto& center : pcb_children(segment, "CenterPoints", "CenterPoint"))
            for (std::size_t i = 0; i < side_points.size(); ++i)
                for (const auto& point : pcb_children(center, side_points[i], point_kinds[i])) {
                    if (tuning) {
                        meander_point(point);
                        flags(point, {"Arc"});
                    } else {
                        integers(point, {"Lay", "ViaStyle"}, -1);
                        flags(point, {"Necked"});
                    }
                }
}

void DipEncoder::routing_extensions() {
    if (!board_.child_count("LastDRC")) {
        const auto has_current = board_.child_count("DRC") != 0;
        notices_.add("pcb-previous-rules-default", has_current
            ? "DIP initializes the missing previous design-rule settings from the current rules."
            : "DIP supplies defaults for the missing previous design-rule settings.",
            board_, "The saved profile will be available after reopening.", Severity::info);
    }
    drc_profile(last_drc_profile());
    for (const auto& pair : pcb_children(board_, "DifferentialPairs", "DifferentialPair")) {
        flags(pair, {"AutoPadPoints"});
        integers(pair, {"RouteMode"});
        differential_sides(pair, false);
        for (std::size_t i = 0; i < separate_collections.size(); ++i) {
            const auto routes = pcb_children(pair, separate_collections[i], separate_kinds[i]);
            count(routes.size());
            for (const auto& route : routes) trace(route, true);
        }
    }
    for (const auto& net : board_.child("Nets").children("Net"))
        for (const auto& route : net.child("Traces").children("Trace")) trace_relationships(route);
    for (const auto& pair : pcb_children(board_, "RemovedDifferentialPairs", "RemovedDifferentialPair"))
        differential_sides(pair, false);
}

void DipEncoder::meander_point(const Record& point) {
    integers(point, {"Meander"});
    numbers(point, {"MeanderAngle"});
}

void DipEncoder::meanders() {
    for (const auto& net : board_.child("Nets").children("Net")) {
        numbers(net, {"MeanderGap"}, -1.);
        for (const auto& route : net.child("Traces").children("Trace"))
            for (const auto& point : route.child("Points").children("Point")) meander_point(point);
    }
    for (const auto& pair : pcb_children(board_, "DifferentialPairs", "DifferentialPair")) {
        differential_sides(pair, true);
        for (std::size_t i = 0; i < separate_collections.size(); ++i)
            for (const auto& route : pcb_children(pair, separate_collections[i], separate_kinds[i]))
                for (const auto& point : route.child("Points").children("Point")) meander_point(point);
    }
    for (const auto& pair : pcb_children(board_, "RemovedDifferentialPairs", "RemovedDifferentialPair"))
        differential_sides(pair, true);
}

void DipEncoder::fractional_viewport() {
    numbers(root_, {"Xpos", "Ypos"});
}

void DipEncoder::layer_stack() {
    texts(board_, {"LayerStackName"});
    const auto stack = pcb_children(board_, "LayerStackItems", "LayerStackItem");
    count(stack.size());
    for (const auto& item : stack) {
        const auto record = item.child("Material");
        const auto layer = item.integer("Lay"), type = record.integer("Type");
        if ((type < 2) != (layer >= 0))
            throw ReferenceError("DIP layer stack material classification disagrees with its layer");
        integer(layer);
        texts(record, {"Name"});
        integer(type);
        flags(record, {"VariableThickness"});
        numbers(record, {"Thickness", "Constant", "TraceWidth"});
    }
    for (const auto& placed : placements())
        footprint_slots(placed.pattern, "Pads", "Pad", [&](const Record& pad) {
            numbers(pad, {"SignalDelay"});
        });
    const auto settings = board_.child_count("Settings") ? board_.child("Settings") : Record{};
    flags(settings, {"StackLength", "SignalDelayLength"});
}

void DipEncoder::length_policy(const Record& policy, bool class_policy) {
    texts(policy, {"Name"});
    numbers(policy, {"FixedLength"}, -1.);
    numbers(policy, {class_policy ? "LengthDelta" : "Delta"}, 7.62);
    auto results = policy;
    if (class_policy) results = policy.child_count("LengthResults") ? policy.child("LengthResults") : Record{};
    const bool error = results.valid() && results.boolean("AnyError");
    out_.boolean(error);
    out_.boolean(error);
    const auto net_class = class_policy ? std::optional{policy} :
        policy.valid() && policy.kind() == "MainLengthRule" ? policy.target("Class") : std::nullopt;
    integer(order_.class_number(net_class));
    integer(net_class ? 1 : 0);

    const auto rows = pcb_children(results, "Rules", "Rule");
    count(rows.size());
    for (const auto& row : rows) {
        integer(row.integer("NetId"));
        integer(row.integer("ComponentIndex1"));
        integer(saved_pad(row.target("Pad1")));
        integer(row.integer("ComponentIndex2"));
        integer(saved_pad(row.target("Pad2")));
        numbers(row, {"Length"});
        flags(row, {"Error"});
    }
}

void DipEncoder::length_rules() {
    const auto main = board_.child_count("MainLengthRule") ? board_.child("MainLengthRule") : Record{};
    length_policy(main, false);
    const auto explicit_rules = pcb_children(board_, "LengthRules", "LengthRule");
    for (const auto& net_class : order_.classes())
        if (net_class.child_count("LengthResults") && !optional_boolean(net_class, "CheckLength", false))
            notices_.add("obsolete-class-length-results", "Omitted calculated results for a class with length checks disabled.",
                net_class.child("LengthResults"), "The source results remain and can be recalculated when checks are enabled.",
                Severity::info);
    count(order_.length_classes().size() + explicit_rules.size());
    for (const auto& net_class : order_.length_classes()) length_policy(net_class, true);
    for (const auto& policy : explicit_rules) length_policy(policy, false);
    for (const auto& net_class : order_.classes()) {
        numbers(net_class, {"LengthDelta"}, 7.62);
        numbers(net_class, {"FixedLength"}, -1.);
    }
    for (const auto& net : board_.child("Nets").children("Net")) flags(net, {"Highlighted"});
    for (const auto& table : pcb_children(board_, "Tables", "Table")) integers(table, {"DocType", "DocUnits"});
}

void DipEncoder::teardrop_parameters(const Record& owner) {
    const bool live = owner.valid();
    const auto params = live && owner.child_count("TeardropParams") ? owner.child("TeardropParams") : Record{};
    for (const auto& field : pcb_teardrop_fields) {
        if (const auto preset = std::get_if<double>(&field.default_value)) {
            const auto implicit = live ? *preset : 0.;
            out_.number(params.valid() ? optional_number(params, field.name, 0.) : implicit);
        } else integer(params.valid() ? optional_integer(params, field.name, 0) : 0);
    }
}

void DipEncoder::teardrops() {
    for (const auto& placed : placements())
        footprint_slots(placed.pattern, "Pads", "Pad", [&](const Record& pad) { teardrop_parameters(pad); });
    for (const auto& net : board_.child("Nets").children("Net")) {
        teardrop_parameters(net);
        for (const auto& route : net.child("Traces").children("Trace")) {
            const auto links = pcb_children(route, "ConnectedTeardrops", "Item");
            count(links.size());
            for (const auto& link : links) {
                if (!link.target("Teardrop")) throw ReferenceError("DIP teardrop membership needs a current polygon");
                integer(link.integer("Index"));
            }
        }
        const auto polygons = pcb_children(net, "Teardrops", "Teardrop");
        count(polygons.size());
        for (const auto& polygon : polygons) {
            if (!polygon.target("Layer")) throw ReferenceError("DIP teardrop needs a copper layer");
            integer(polygon.integer("Lay"));
            numbers(polygon, {"DrawX", "DrawY"});
            const auto points = pcb_children(polygon, "Points", "pt");
            count(points.size());
            for (const auto& point : points) numbers(point, {"X", "Y"});
        }
    }
}

} // namespace diptrace::detail
