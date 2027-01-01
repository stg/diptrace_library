#include "schematic_schema.hpp"
#include "model_leaf_detach.hpp"

#include <diptrace/schematic.hpp>
#include <diptrace/validation.hpp>

#include <algorithm>
#include <array>

namespace diptrace::detail {
bool wire_endpoint_is_free(bool bus, std::int64_t mode) noexcept {
    return mode < 0 || (bus ? mode == 0 || mode == 1 || mode == 5 : mode == 4);
}

namespace {
struct EndpointNames {
    std::string_view target, start, free_mode;
    std::array<std::string_view, 4> projections;
};
constexpr EndpointNames first{"Endpoint1", "SegmentStart1", "FreeMode1",
    {"ConnectMode1", "Connect1", "ConnectL1", "ConnectB1"}};
constexpr EndpointNames second{"Endpoint2", "SegmentStart2", "FreeMode2",
    {"ConnectMode2", "Connect2", "ConnectL2", "ConnectB2"}};
constexpr std::array<std::string_view, 4> selectors{"Mode", "Object", "Point", "Owner"};

std::int64_t selector(const UnresolvedReference& value, std::string_view name, std::int64_t fallback = -1) {
    for (const auto& item : value.selector) if (item.name == name) {
        if (const auto* integer = std::get_if<std::int64_t>(&item.value)) return *integer;
        throw ReferenceError("wire endpoint selectors require integer values");
    }
    return fallback;
}

std::optional<Record> route_owner(const ValidationView& view, const Record& wire) {
    const auto lines = view.parent(wire);
    if (!lines || view.kind(*lines) != "Lines") return {};
    return view.parent(*lines);
}

void validate_active_route_target(const ValidationView& view, const Record& owner, const Record& target) {
    const auto points = target.type() == "WirePoint" ? view.parent(target) : std::nullopt;
    const auto wire = target.type() != "WirePoint" ? std::optional{target}
        : points && view.kind(*points) == "Points" ? view.parent(*points) : std::nullopt;
    if (!wire || wire->type() != (owner.type() == "Net" ? "Wire" : "BusWire") || route_owner(view, *wire) != owner)
        throw ReferenceError("the active route must belong to its net or bus");
}

void validate_active_route(const ValidationView& view, const Record& owner) {
    const auto selection = view.get(owner, "ActiveRoute");
    if (const auto* missing = std::get_if<UnresolvedReference>(&selection)) {
        if (missing->selector.size() != 2
                || !std::ranges::any_of(missing->selector, [](const auto& item) { return item.name == "Line"; })
                || !std::ranges::any_of(missing->selector, [](const auto& item) { return item.name == "Point"; }))
            throw ReferenceError("an unavailable active route requires line and point selectors");
        (void)selector(*missing, "Line");
        (void)selector(*missing, "Point");
    }
    if (view.has(owner, "UnavailableActivePoint")) {
        const auto* target = std::get_if<Record>(&selection);
        if (!target || target->type() == "WirePoint")
            throw ReferenceError("an unavailable active point requires a selected wire");
    }
}

Value active_route_projection(const Record& owner, const ComputedField& field) {
    const auto selection = owner.get("ActiveRoute");
    const auto point = field.name == "ActivePoint";
    if (const auto* target = std::get_if<Record>(&selection)) {
        if (target->type() == "WirePoint")
            return static_cast<std::int64_t>(point ? target->ordinal() : target->parent()->parent()->ordinal());
        return point ? owner.get("UnavailableActivePoint", std::int64_t{-1}) : Value{static_cast<std::int64_t>(target->ordinal())};
    }
    if (const auto* missing = std::get_if<UnresolvedReference>(&selection)) return selector(*missing, point ? "Point" : "Line");
    return std::int64_t{-1};
}

bool in_collection(const ValidationView& view, const Record& record, std::string_view collection) {
    const auto parent = view.parent(record);
    return parent && view.kind(*parent) == collection;
}

bool is_bus_wire_attachment(const ReferenceUse& use) {
    return use.source.type() == "BusWire" && (use.name == first.target || use.name == second.target);
}

void validate_connector_bus(const ValidationView& view, const Record& connector) {
    if (view.integer(connector, "UnattachedBusNumber") != -1
            && std::ranges::any_of(view.incoming(connector), is_bus_wire_attachment))
        throw ReferenceError("a wired connector derives its bus from its attachments");
}

void validate_connector_attachment(const ValidationView& view, const Record& wire, const Record& owner,
                                   const Record& connector, const EndpointNames& end) {
    if (view.integer(connector, "UnattachedBusNumber") != -1)
        throw ReferenceError("clear the connector's independent bus assignment before attaching a wire");
    const auto current = wire.get(end.target);
    const auto* attachment = std::get_if<Record>(&current);
    const auto lines = wire.parent();
    // A contradictory imported graph stays inspectable. Only a new attachment
    // or a change of bus must prove that it introduces no conflict.
    if (attachment && *attachment == connector && lines && lines->parent() == owner) return;
    for (const auto& use : view.incoming(connector))
        if (is_bus_wire_attachment(use) && route_owner(view, use.source) != owner)
            throw ReferenceError("a page connector cannot attach to several buses");
}

Value connector_bus_projection(const Record& connector, const ComputedField& field) {
    const auto index = field.name == "BusNumber";
    std::optional<Record> owner;
    for (const auto& use : connector.incoming()) if (is_bus_wire_attachment(use)) {
        const auto bus = use.source.parent()->parent();
        if (owner && owner != bus)
            return index ? Value{std::int64_t{-1}} : Value{UnresolvedReference{}};
        owner = bus;
    }
    if (owner) return index ? Value{static_cast<std::int64_t>(owner->ordinal())} : Value{*owner};
    return connector.get(index ? "UnattachedBusNumber" : "UnattachedBus");
}

void validate_endpoint(const ValidationView& view, const Record& wire, const EndpointNames& end) {
    const bool bus = wire.type() == "BusWire";
    const auto value = view.get(wire, end.target);
    const auto start = view.target(wire, end.start);
    if (view.has(wire, end.free_mode)) {
        if (!wire_endpoint_is_free(bus, view.integer(wire, end.free_mode)) || !std::holds_alternative<Null>(value))
            throw ReferenceError("free wire mode requires an unattached endpoint");
    }
    if (std::holds_alternative<Null>(value)) {
        if (start) throw ReferenceError("a segment start requires an attached endpoint");
        return;
    }
    const auto owner = route_owner(view, wire);
    if (!owner) throw ReferenceError("wire attachment requires a route owner");
    if (const auto* missing = std::get_if<UnresolvedReference>(&value)) {
        if (start || wire_endpoint_is_free(bus, selector(*missing, "Mode")))
            throw ReferenceError("an unavailable wire endpoint requires its own attachment selectors");
        for (const auto& item : missing->selector) {
            if (std::find(selectors.begin(), selectors.end(), item.name) == selectors.end())
                throw ReferenceError("unknown wire endpoint selector");
            (void)selector(*missing, item.name);
        }
        // Moving a wire to a different owner can reinterpret local wire keys.
        const auto former = wire.parent();
        if (former && former->parent() != owner) throw ReferenceError("resolve unavailable wire endpoints before changing owner");
        return;
    }
    const auto& target = std::get<Record>(value);
    if (target.type() == "Pin") {
        const auto pins = view.parent(target);
        const auto part = pins ? view.parent(*pins) : std::nullopt;
        if (bus || start || !pins || view.kind(*pins) != "Pins" || !part || !in_collection(view, *part, "Components"))
            throw ReferenceError("a net wire must attach to a placed schematic pin");
        return;
    }
    if (target.type() == "PageConnector") {
        if (!bus || start || !in_collection(view, target, "PageConnectors"))
            throw ReferenceError("a page connector is an attachment for a bus wire");
        validate_connector_attachment(view, wire, *owner, target, end);
        return;
    }
    const auto points = view.parent(target);
    const auto target_wire = points ? view.parent(*points) : std::nullopt;
    if (!start || !points || view.parent(*start) != points || !target_wire || (!bus && *target_wire == wire))
        throw ReferenceError("wire segment requires two vertices on another route");
    const auto target_owner = route_owner(view, *target_wire);
    if (!target_owner || (bus && (target_wire->type() != "BusWire" || owner != target_owner))
        || (!bus && target_wire->type() == "Wire" && owner != target_owner))
        throw ReferenceError("wire segment is outside its net or bus domain");
    const auto vertices = view.children(*points, "pt");
    const auto a = std::find(vertices.begin(), vertices.end(), *start);
    const auto b = std::find(vertices.begin(), vertices.end(), target);
    if (a == vertices.end() || b == vertices.end() || (a - b != 1 && b - a != 1))
        throw ReferenceError("wire segment vertices must remain adjacent");
}

void validate_wire(const ValidationView& view, const Record& wire) {
    validate_endpoint(view, wire, first);
    validate_endpoint(view, wire, second);
}

void validate_first(const ValidationView& view, const Record& wire, const Record&) { validate_endpoint(view, wire, first); }
void validate_second(const ValidationView& view, const Record& wire, const Record&) { validate_endpoint(view, wire, second); }

Value wire_projection(const Record& wire, const ComputedField& field) {
    const auto& end = field.name.ends_with("1") ? first : second;
    const auto property = std::find(end.projections.begin(), end.projections.end(), field.name) - end.projections.begin();
    const bool bus = wire.type() == "BusWire";
    const auto linked = wire.get(end.target);
    if (const auto* missing = std::get_if<UnresolvedReference>(&linked))
        return selector(*missing, selectors[static_cast<std::size_t>(property)]);
    if (std::holds_alternative<Null>(linked))
        return property == 0 ? wire.get(end.free_mode, std::int64_t{bus ? 0 : -1}) : Value{std::int64_t{-1}};
    const auto& target = std::get<Record>(linked);
    if (target.type() == "Pin") {
        if (property == 0) return std::int64_t{0};
        if (property == 1) return static_cast<std::int64_t>(target.parent()->parent()->ordinal());
        if (property == 2) return static_cast<std::int64_t>(target.ordinal());
        return std::int64_t{-1};
    }
    if (target.type() == "PageConnector") {
        if (property == 0) return std::int64_t{4};
        return property == 1 ? static_cast<std::int64_t>(target.ordinal()) : std::int64_t{-1};
    }
    const auto route = target.parent()->parent().value();
    if (property == 0) return std::int64_t{bus ? 2 : route.type() == "BusWire" ? 3 : 1};
    if (property == 1) return static_cast<std::int64_t>(route.ordinal());
    if (property == 3) return static_cast<std::int64_t>(route.parent()->parent()->ordinal());
    const auto start = wire.target(end.start).value();
    return static_cast<std::int64_t>(std::max(target.ordinal(), start.ordinal()));
}
}

void declare_wire_endpoints(RecordDefinition& row) {
    row.validate = validate_wire;
    for (const auto* end : {&first, &second}) {
        const auto validator = end == &first ? validate_first : validate_second;
        row.fields.push_back({std::string(end->free_mode), FieldKind::integer, false});
        row.references.push_back({std::string(end->target), {"Pin", "WirePoint", "PageConnector"}, "Schematic", false, {}, validator});
        row.references.push_back({std::string(end->start), {"WirePoint"}, "Schematic", false, {}, validator});
        for (const auto field : end->projections)
            row.computed.push_back({std::string(field), Calculation::function, {}, {}, 0, Null{}, wire_projection});
    }
}

void declare_active_route(RecordDefinition& row) {
    row.validate = validate_active_route;
    row.references.push_back({"ActiveRoute", {row.name == "Bus" ? "BusWire" : "Wire", "WirePoint"},
        "Schematic", false, {}, validate_active_route_target});
    row.fields.push_back({"UnavailableActivePoint", FieldKind::integer, false});
    for (const auto field : {"ActiveLine", "ActivePoint"})
        row.computed.push_back({field, Calculation::function, {}, {}, 0, Null{}, active_route_projection});
}

void declare_net_routing_dimensions(RecordDefinition& row) {
    for (const auto name : {"Width", "Clearance"})
        row.computed.push_back({name, Calculation::related_property, "NetClass", name, 0, -1., nullptr,
            [](const ValidationView& view, const Record& net) -> std::optional<Record> {
                const auto selection = view.get(net, "Class");
                if (const auto* target = std::get_if<Record>(&selection)) return *target;
                return {};
            }, true});
}

void report_net_routing_copy(const Diagnostics& diagnostics, std::string_view format, std::size_t net,
        std::string_view field, double saved, double current, bool unresolved_class) {
    if (!diagnostics.report || saved == current) return;
    const auto path = "/Schematic[1]/Nets[1]/Net[" + std::to_string(net + 1) + "]/" + std::string(field);
    if (!unresolved_class) {
        diagnostics.report->notices.push_back({"schematic-net-class-routing-copy", std::string(format),
            "Restored the net's routing value from its class assignment.", {path},
            "Edit the class rules or assign a different class to change the value.", Severity::info, Operation::import_,
            diagnostics.file, diagnostics.label});
    } else {
        diagnostics.report->notices.push_back({"schematic-net-class-routing-unavailable", std::string(format),
            "The net's routing value has no available class.", {path},
            "Resolve the class reference to supply its routing rule.", Severity::warning, Operation::import_,
            diagnostics.file, diagnostics.label});
    }
}

void declare_page_connector_bus(RecordDefinition& row) {
    row.validate = validate_connector_bus;
    row.references.push_back({"UnattachedBus", {"Bus"}, "Schematic", false,
        SelectionScope{false, "Schematic", {}, {"Buses"}, "Bus", true}, nullptr,
        IndexedChoice{"UnattachedBusNumber", 0, -1, false, NamedValue{"Connected", true}}});
    for (const auto field : {"Bus", "BusNumber"})
        row.computed.push_back({field, Calculation::function, {}, {}, 0, Null{}, connector_bus_projection});
}

void validate_wire_points(const ValidationView& view, const Record& collection) {
    // Inserting or moving a third vertex also needs preflight, even when
    // neither of the referenced vertices is itself being moved.
    for (const auto& vertex : view.children(collection, "pt"))
        for (const auto& use : view.incoming(vertex)) {
            if (use.name == first.target) validate_endpoint(view, use.source, first);
            if (use.name == second.target) validate_endpoint(view, use.source, second);
        }
}

} // namespace diptrace::detail

namespace diptrace::schematic {
namespace {
std::vector<Record> routes_in(const Record& owner, std::string_view collection, std::string_view kind) {
    return owner.child_count(collection) ? owner.child(collection).children(kind) : std::vector<Record>{};
}

void check_unresolved_route_scope(const Record& wire, bool net_points_change) {
    const bool bus = wire.type() == "BusWire";
    for (const auto field : {detail::first.target, detail::second.target}) {
        const auto value = wire.get(field);
        const auto* missing = std::get_if<UnresolvedReference>(&value);
        if (!missing) continue;
        const auto mode = detail::selector(*missing, "Mode");
        // Local segment selectors refer to the net's points. Pin, connector
        // and bus selectors don't depend on ordinary wire point positions.
        if (net_points_change && mode == 1)
            throw ReferenceError("unresolved wire segment prevents removing points from its net");
        if (bus ? mode != 2 && mode != 4 : mode != 0 && mode != 1 && mode != 3)
            throw ReferenceError("unresolved wire endpoint has an unknown point collection");
    }
}
} // namespace

std::vector<RemovedRoutePoint> coalesce_routes(Document& document, bool enabled_only) {
    if (document.schema() != schema()) throw std::invalid_argument("route coalescing requires a schematic document");
    const auto root = document.root();
    if (!root.child_count("Schematic")) return {};
    const auto design = root.child("Schematic");
    const auto nets = routes_in(design, "Nets", "Net");
    std::vector<bool> changed(nets.size());
    std::vector<RemovedRoutePoint> removed;
    std::vector<Record> leaves;
    std::vector<std::size_t> candidates;
    for (std::size_t index = 0; index < nets.size(); ++index) {
        const auto& net = nets[index];
        if (enabled_only && !net.boolean("Enabled")) continue;
        const auto before = removed.size();
        for (const auto& wire : routes_in(net, "Lines", "Line")) {
            if (!wire.child_count("Points")) continue;
            const auto collection = wire.child("Points");
            if (collection.child_count("pt") < 3) continue;
            auto points = collection.children("pt");
            for (std::size_t begin = 0; begin < points.size();) {
                const auto x = points[begin].number("X");
                const auto y = points[begin].number("Y");
                auto end = begin + 1;
                while (end < points.size() && points[end].number("X") == x && points[end].number("Y") == y) ++end;
                if (end - begin >= 3) {
                    candidates.clear();
                    for (auto i = std::max(begin, std::size_t{1}); i < std::min(end, points.size() - 1); ++i)
                        if (points[i].integer("Dir") == 0 && points[i].incoming().empty()) candidates.push_back(i);
                    const auto keep_count = end - begin - candidates.size();
                    const auto spare = keep_count < 2 ? 2 - keep_count : 0;
                    for (auto i = spare; i < candidates.size(); ++i) {
                        const auto position = candidates[i];
                        leaves.push_back(points[position]);
                        removed.push_back({wire, std::move(points[position]), position});
                    }
                }
                begin = end;
            }
        }
        changed[index] = before != removed.size();
    }
    if (!removed.empty()) {
        for (std::size_t index = 0; index < nets.size(); ++index)
            for (const auto& wire : routes_in(nets[index], "Lines", "Line"))
                check_unresolved_route_scope(wire, changed[index]);
        for (const auto& bus : routes_in(design, "Buses", "Bus"))
            for (const auto& wire : routes_in(bus, "Lines", "Line"))
                check_unresolved_route_scope(wire, false);

        // Every resolved segment carries both adjacent point identities.
        // Dropping a point with no users can neither remove nor separate them.
        detail::LeafDetach::apply(leaves);
    }
    return removed;
}
} // namespace diptrace::schematic
