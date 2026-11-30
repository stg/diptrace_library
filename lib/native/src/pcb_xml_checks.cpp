#include "pcb_xml_input.hpp"
#include "pcb_xml_encoder.hpp"
#include "xml_footprint_output.hpp"

#include <algorithm>

namespace diptrace::detail {
namespace {
constexpr std::string_view kinds[]{"Clearance", "MinTrace", "MinHole", "MinRing", "MaxRing", "MaxPlatedHole",
    "MaxNonPlatedHole", "ShiftedVia", "8", "Drill", "TraceLength", "TraceLength", "HiddenPad", "PrimaryGap",
    "UncoupledLength", "LengthTolerance", "PhaseTolerance", "MaxNeckLength", "DiffPairLoopback"};
constexpr std::string_view objects[]{"Trace", "BoardOutline", "Shape", "Via", "Pad", "MtHoleKeepout",
    "PlanePad", "CopperPour", "BoardCutout", "StaticVia", "PadHole", "MtHole", "ViaHole", "SMD", "Silk",
    "RouteKeepout", "JumperWire", "DiffPair", "LengthMatch", "Courtyard", "FiducialKeepout", "Teardrop",
    "PanelHoleKeepout", "PanelHole", "PausedTrace", "PausedJumperWire", "PausedVia", "PausedViaHole"};
constexpr std::string_view rules[]{"DesignRules", "NetClass1", "NetClassDetails1", "NetClass2", "NetClassDetails2", "ClassToClass"};

std::optional<Record> check_qualification(const Record& row, std::string_view role) {
    const auto value = row.get(role);
    if (const auto active = std::get_if<Record>(&value)) return *active;
    if (std::holds_alternative<UnresolvedReference>(value))
        throw ReferenceError("DIPXML requires a current named check qualification for " + std::string(role) + " at " + row.path());
    return {};
}
} // namespace

void PcbXmlEncoder::design_checks() {
    const auto rows = pcb_children(board_, "DesignErrors", "DesignError");
    if (rows.empty()) return;
    out_.begin("DesignErrors");
    for (const auto& row : rows) {
        if (!row.boolean("Enabled")) throw ReferenceError("DIPXML requires an enabled design check at " + row.path());
        out_.begin("DesignError");
        out_.attribute("Id", row.ordinal());
        const auto xy = units_.xml_point({row.number("X"), row.number("Y")});
        out_.attribute("X", xy.x);
        out_.attribute("Y", xy.y);
        const auto kind = row.integer("Type");
        const auto name = xml_label(kind, kinds);
        const auto first = std::ranges::find(kinds, name);
        out_.attribute("Type", first != std::end(kinds) && first - std::begin(kinds) != kind ? std::to_string(kind) : name);
        enumeration(row, "RuleType", rules, Form::attribute);
        length(row, "Value", {}, Form::attribute);
        length(row, "Rule", {}, Form::attribute);
        const auto rule_layer = check_qualification(row, "RuleLayer");
        out_.attribute("RuleLay", rule_layer ? static_cast<std::int64_t>(rule_layer->ordinal()) : -1);
        for (const std::string side : {"1", "2"}) {
            auto endpoint = pcb_check_output(row, side == "1", order_, notices_, PcbCheckEncoding::xml);
            const auto domain = pcb_check_domain(endpoint.type);
            if (domain == PcbCheckDomain::pad || domain == PcbCheckDomain::hole) {
                const auto value = row.get("Target" + side);
                const auto member = std::get_if<Record>(&value);
                if (member) {
                    const auto [owner, key] = placed_member_key(*member, domain == PcbCheckDomain::pad ? PlacedMember::pad : PlacedMember::hole);
                    endpoint.keys[0] = owner;
                    endpoint.keys[1] = key;
                } else if (endpoint.keys[0] >= 0 || endpoint.keys[1] >= 0) {
                    throw ReferenceError("DIPXML requires an addressable saved physical check target at " + row.path());
                }
            }
            out_.attribute("ObjectType" + side, xml_label(endpoint.type, objects));
            std::size_t index = 0;
            for (const auto key : {"Object", "SubObject", "Point", "ExtObject"}) out_.attribute(key + side, endpoint.keys[index++]);
            out_.attribute("ObjectNetClass" + side, order_.class_number(check_qualification(row, "NetClass" + side)));
        }
        out_.begin("Lays");
        for (const bool selected : pcb_check_layer_mask(row, order_.layers().size(), notices_)) scalar("Item", selected);
        out_.end();
        out_.end();
    }
    out_.end();
}

bool PcbXmlInput::check_record(Frame& row) {
    auto& f = row.fields;
    switch (row.tag) {
    case Tag::design_check: {
        auto& input = check_inputs_.back();
        (void)f.integer("Id", static_cast<std::int64_t>(check_inputs_.size() - 1));
        const auto active = f.boolean("Enabled", true);
        const auto [x, y] = point(f, "X", "Y");
        const auto measured = units_.to_shared(f.number("Value", 0.)), limit = units_.to_shared(f.number("Rule", 0.));
        const auto type = f.take("Type"), rule = f.take("RuleType");
        const auto type_value = type ? type->choice(kinds) : 0;
        const auto rule_value = rule ? rule->choice(rules) : -1;
        input.rule_layer = f.integer("RuleLay", -1);
        std::array<std::int64_t, 2> modes;
        for (std::size_t side = 0; side < modes.size(); ++side) {
            const auto suffix = std::to_string(side + 1);
            const auto selected = f.take("ObjectType" + suffix);
            modes[side] = pcb_check_from_file(selected ? selected->choice(objects) : 0);
            input.targets[side] = {f.integer("Object" + suffix, 0), f.integer("SubObject" + suffix, -1),
                f.integer("Point" + suffix, -1), f.integer("ExtObject" + suffix, -1)};
            input.net_classes[side] = f.integer("ObjectNetClass" + suffix, -1);
        }
        if (active) input.node = rows_.append("PcbDesignError", row.node, "DesignError", {{"Enabled", true}, {"X", x}, {"Y", y},
            {"Value", measured}, {"Rule", limit}, {"Type", type_value}, {"RuleType", rule_value},
            {"ObjectType1", modes[0]}, {"ObjectType2", modes[1]}});
        break;
    }
    case Tag::check_layer: {
        auto& input = check_inputs_.back();
        const auto ordinal = input.layer_position++;
        if (XMLValue(row.content, XMLRole::boolean, row.position).boolean()) input.layers.push_back(ordinal);
        break;
    }
    case Tag::design_checks: case Tag::check_layers: break;
    default: return false;
    }
    return true;
}

void PcbXmlInput::finish_checks(std::span<const Node> layers) {
    if (!rows_.child(board(), "DesignErrors")) (void)rows_.append("PcbDesignErrors", board(), "DesignErrors");
    if (check_inputs_.empty()) return;
    std::vector<const PcbImportPair*> pairs;
    for (const auto& input : pairs_) if (input.data.pair && !input.removed) pairs.push_back(&input.data);
    const auto named = [](const KeyTable& keys, std::int64_t key) -> std::optional<Node> {
        const auto found = keys.find(key);
        return found == keys.end() ? std::nullopt : std::optional{found->second};
    };
    using Domain = PcbCheckDomain;
    const PcbCheckLookup locate = [&](Domain kind, const PcbCheckTarget& saved) {
        PcbCheckSelection result;
        switch (kind) {
        case Domain::pad:
            if (const auto* pad = saved_pad(saved.object, saved.member)) result.target = pad->pad;
            break;
        case Domain::hole:
            result.target = saved_footprint_member(saved.object, saved.member, true);
            break;
        case Domain::trace:
            if (const auto* trace = saved_trace(saved.object, saved.member)) {
                result.target = saved.point < 0 ? trace->trace : pcb_owned_row(rows_, *trace->trace, "Points", "Point", saved.point);
                if (!result.target) result.use_scope(*trace->trace, "PcbTrace");
            } else if (const auto* net = saved_net(saved.object)) result.use_scope(net->node, "PcbNet");
            break;
        case Domain::drawing:
            if (saved.extended < 0) result.target = named(drawing_keys_, saved.object);
            else if (const auto* component = pcb_saved_at(placements_, saved.extended)) result.target = component->node;
            break;
        case Domain::pour: result.target = named(pour_keys_, saved.object); break;
        case Domain::outline:
            result.target = saved.point < 0 ? std::optional{board()} : pcb_owned_row(rows_, board(), "Points", "pt", saved.point);
            break;
        case Domain::teardrop:
            if (const auto* net = saved_net(saved.object)) {
                result.known_teardrop_scope = true;
                if (const auto found = net->teardrops.find(saved.member); found != net->teardrops.end())
                    result.target = net->polygons[found->second];
            }
            break;
        case Domain::center:
            if (const auto* pair = pcb_saved_at(pairs, saved.object)) {
                if (const auto* segment = pcb_saved_at((*pair)->segments, saved.member)) {
                    if (const auto* center = pcb_saved_at(segment->centers, saved.point)) result.target = center->center;
                    else result.use_scope(*segment->segment, "PcbPairSegment");
                } else result.use_scope(*(*pair)->pair, "PcbDifferentialPair");
            }
            break;
        case Domain::length:
            if (const auto* rule = pcb_saved_at(length_scopes_, saved.object); rule && rule->owner) {
                if (const auto* row = pcb_saved_at(rule->connections, saved.member)) result.target = *row;
                if (!result.target) result.use_scope(*rule->owner, "PcbLengthRule");
            }
            break;
        default: break;
        }
        return result;
    };

    PcbCheckImport importer;
    constexpr std::array net_fields{"NetClass1", "NetClass2"};
    for (const auto& input : check_inputs_) {
        const auto select = [&](const KeyTable& keys, std::int64_t key, std::string_view field) {
            if (key == -1) return;
            const auto target = named(keys, key);
            if (!target) throw xml::Error(input.position, "unresolved PCB XML design-check " + std::string(field));
            if (input.node) rows_.resolve(*input.node, field, *target);
        };
        select(layer_keys_, input.rule_layer, "RuleLayer");
        for (std::size_t side = 0; side < net_fields.size(); ++side) select(class_keys_, input.net_classes[side], net_fields[side]);
        if (!input.node) continue;
        const auto mask = rows_.append("PcbErrorLayers", *input.node, "Layers");
        for (const auto index : input.layers) {
            const auto layer = rows_.append("PcbErrorLayer", mask, "Layer");
            if (index < layers.size()) rows_.resolve(layer, "Layer", layers[index]);
            else rows_.update("PcbErrorLayer", layer, {{"Layer", UnresolvedReference{{{"Index", static_cast<std::int64_t>(index)}}}}});
        }
        try { importer.bind(rows_, *input.node, input.targets, locate); }
        catch (const ReferenceError& error) { throw xml::Error(input.position, error.what()); }
    }
    importer.report(diagnostics_, "dipxml");
}

} // namespace diptrace::detail
