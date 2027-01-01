#include "pcb_xml_input.hpp"
#include "pcb_dip_wire.hpp"
#include "pcb_routing_priority.hpp"

#include <algorithm>
#include <map>

namespace diptrace::detail {
namespace {

constexpr std::string_view same_net_clearances[]{"SameTraceToTrace", "SameSmdToVia", "SameSmdToPad", "SameSmdToSmd"};
constexpr std::string_view size_limits[]{"MinTrace", "MinDrill", "MinRing", "MaxRing", "MaxPlatedHole", "MaxNonPlatedHole"};

std::size_t rule_position(const std::unordered_map<std::int64_t, std::size_t>& keys, std::int64_t key,
                          xml::Position at, std::string_view domain) {
    const auto target = keys.find(key);
    if (target == keys.end()) throw xml::Error(at, "unresolved PCB XML " + std::string(domain));
    return target->second;
}

} // namespace

bool PcbXmlInput::rule_record(Frame& row) {
    using enum Measure;
    const auto node = row.node;
    auto& f = row.fields;
    const std::int64_t default_priority = minimum_routing_priority_ ? 1 : 0;
    const auto optional_collection = [&](std::string_view type, std::string_view kind) {
        if (!rows_.child(node, kind)) (void)rows_.append(type, node, kind);
    };
    switch (row.tag) {
    case Tag::net_class: {
        constexpr std::string_view kinds[]{"Normal", "Differential Pair"};
        const auto saved_type = f.take("Type");
        const auto type = saved_type ? saved_type->choice(kinds) : 0;
        auto& current = *current_class_;
        current.key = f.required("Id").integer();
        remember(class_keys_, row, current.key, "net class");
        current.uniform = f.boolean("AllLayers", true);
        current.differential = type == 1;
        rows_.update("PcbNetClass", node, {{"Name", f.text("Name", u"")}, {"Type", type}, {"HiddenID", f.integer("UpdateId", -1)},
            {"AllLayers", current.uniform}, {"AllVias", f.boolean("AllVias", true)}, {"CheckLength", f.boolean("CheckLength", false)},
            {"PerformDRC", f.boolean("PerformDRC", false)}});
        constexpr std::pair<std::string_view, double> lengths[]{{"Phase", 6.}, {"Phase_ErrorLength", 15.},
            {"LengthDelta", 7.62}, {"FixedLength", -1.}, {"MaxUncoupledLength", 30.}, {"Tolerance", 6.}};
        std::vector<NamedValue> values;
        for (const auto& [name, fallback] : lengths) {
            const auto supplied = f.take(name);
            values.push_back({std::string(name), supplied ? units_.to_shared(supplied->number()) : fallback});
        }
        rows_.update("PcbNetClass", node, values);
        if (!f.has("Autorouting")) rows_.update("PcbNetClass", node, {{"RouteAllLayers", true},
            {"PriorityValue", default_priority}, {"MaxViasValue", std::int64_t{10'000}}, {"MaxIncorrectWayValue", 30'000.}});
        optional_collection("PcbAllowedVias", "AllowedVias");
        optional_collection("PcbRouteLayers", "RouteLayers");
        classes_.push_back(std::move(current));
        current_class_.reset();
        break;
    }
    case Tag::class_property: {
        constexpr std::pair<std::string_view, double> lengths[]{{"Width", -1.}, {"Clearance", -1.}, {"DifClearance", -1.},
            {"Neck_Width", -1.}, {"Neck_DifClearance", -1.}, {"Neck_MaxLength", -1.}, {"MinWidth", .03}, {"MaxWidth", 300.}};
        current_class_->properties.push_back({node, f.text("LayerName", u""), row.position});
        std::vector<NamedValue> values;
        for (const auto& [name, fallback] : lengths) {
            const auto supplied = f.take(name);
            values.push_back({std::string(name), supplied ? units_.to_shared(supplied->number()) : fallback});
        }
        rows_.update("PcbClassLayerProperty", node, values);
        break;
    }
    case Tag::class_details: {
        std::vector<NamedValue> values;
        for (const auto& group : class_clearance_columns) for (const auto name : group) if (!name.empty()) {
            const auto supplied = f.take(name);
            if (supplied) values.push_back({std::string(name), units_.to_shared(supplied->number())});
        }
        if (!values.empty()) rows_.update("PcbClassClearanceDetails", node, values);
        break;
    }
    case Tag::allowed_via: {
        const auto key = XMLValue(row.content, XMLRole::number, row.position).integer();
        if (key < 0) throw xml::Error(row.position, "PCB XML allowed via requires a current style");
        allowed_vias_.push_back({node, key, row.position});
        break;
    }
    case Tag::autorouting:
        rows_.update("PcbNetClass", node, {{"RoutePriority", f.boolean("RoutePriority", false)},
            {"RouteMaxVias", f.boolean("RouteMaxVias", false)}, {"RouteMaxIncorrectWay", f.boolean("RouteMaxIncorrectWay", false)},
            {"RouteAllLayers", f.boolean("RouteAllLayers", true)}, {"PriorityValue", f.integer("PriorityValue", default_priority)},
            {"MaxViasValue", f.integer("MaxViasValue", 10'000)}, {"MaxIncorrectWayValue", f.number("MaxIncorrectWayValue", 30'000.)}});
        if (minimum_routing_priority_) normalize_pcb_routing_priority(rows_, node, diagnostics_, "dipxml");
        break;
    case Tag::route_layer:
        rows_.update("PcbRouteLayer", node, {{"Enabled", XMLValue(row.content, XMLRole::boolean, row.position).boolean()}});
        break;
    default: return false;
    }
    return true;
}

void PcbXmlInput::finish_rules(std::span<const Node> layers) {
    if (!classes_.empty()) rows_.resolve(board(), "DefaultClass", classes_.front().node);
    for (const auto& link : net_classes_) resolved(link, class_keys_, "Class", "net class");
    for (const auto& link : allowed_vias_) resolved(link, via_keys_, "Via", "allowed via style");

    std::unordered_map<std::u16string, std::size_t> layer_positions;
    for (std::size_t i = 0; i < layers.size(); ++i)
        layer_positions.emplace(std::get<std::u16string>(rows_.get("PcbCopperLayer", layers[i], "Name")), i);
    std::vector<Node> copies;
    bool initialized = false;
    constexpr auto row_type = "PcbClassLayerProperty";
    for (std::size_t index = 0; index < classes_.size(); ++index) {
        const auto& input = classes_[index];
        const auto route_layers = rows_.children(*rows_.child(input.node, "RouteLayers"), "Item");
        if (!route_layers.empty() && route_layers.size() != layers.size())
            throw xml::Error(input.position, "PCB XML routing flags require one entry per copper layer");
        for (std::size_t layer = 0; layer < route_layers.size(); ++layer) rows_.resolve(route_layers[layer], "Layer", layers[layer]);

        if (!rows_.child(input.node, "LayProperties")) {
            // An omitted table asks the editor for initial rules. An explicit
            // empty table leaves the class without rules.
            const auto properties = rows_.append("PcbClassLayerProperties", input.node, "LayProperties");
            const auto count = input.uniform ? std::size_t{1} : layers.size();
            const auto width = default_trace_width_.value_or(0.);
            const auto clearance = default_trace_clearance_.value_or(0.);
            for (std::size_t i = 0; i < count; ++i) {
                const auto primary = index == 0 && i == 0;
                const auto rule = rows_.append(row_type, properties, "LayProperty", {
                    {"Width", primary || input.differential ? width : -1.},
                    {"Clearance", primary || input.differential ? clearance : -1.},
                    {"DifClearance", input.differential ? clearance : -1.}, {"MinWidth", .03}, {"MaxWidth", 300.}});
                if (!input.uniform) rows_.resolve(rule, "Layer", layers[i]);
                (void)rows_.append("PcbClassClearanceDetails", rule, "ClearanceDetails");
            }
            initialized = true;
            continue;
        }
        if (!input.uniform && !input.properties.empty() &&
                (input.properties.size() != layers.size() || layer_positions.size() != layers.size()))
            throw xml::Error(input.position, "PCB XML properties require one rule per named copper layer");
        std::vector<bool> assigned(input.uniform ? 0 : layers.size());
        for (std::size_t ordinal = 0; ordinal < input.properties.size(); ++ordinal) {
            const auto& property = input.properties[ordinal];
            if (input.uniform && ordinal > 0) { copies.push_back(property.node); continue; }
            std::size_t position = 0;
            if (!input.uniform) {
                const auto selected = layer_positions.find(property.name);
                if (selected == layer_positions.end() || assigned[selected->second])
                    throw xml::Error(property.position, "unavailable or duplicate PCB XML rule layer name");
                position = selected->second;
                assigned[position] = true;
                rows_.resolve(property.node, "Layer", layers[position]);
            }
            const bool defaults = index == 0 && position == 0;
            const auto fill = [&](std::string_view name, const std::optional<double>& preference) {
                if (preference && rows_.number(row_type, property.node, name) <= 0.)
                    rows_.update(row_type, property.node, {{std::string(name), *preference}});
            };
            if (defaults || input.differential) {
                fill("Width", default_trace_width_);
                fill("Clearance", default_trace_clearance_);
            }
            if (input.differential) fill("DifClearance", default_trace_clearance_);
        }
    }
    if (!copies.empty()) rows_.assembler().erase_closed_subtrees(copies);
    if (initialized && diagnostics_.report)
        diagnostics_.report->notices.push_back({"pcb-xml-class-layer-defaults", "dipxml", "Initialized missing net-class layer rules.",
            {}, "Explicitly empty rule tables remain empty.", Severity::info, Operation::import_, diagnostics_.file, diagnostics_.label});
}

void PcbXmlInput::begin_design_rule(Tag tag, Node node, xml::Position at) {
    switch (tag) {
    case Tag::class_matrix: class_matrix_ = node; break;
    case Tag::class_cell: class_cells_.push_back({at}); break;
    case Tag::drc: drc_profiles_.push_back({node, at}); break;
    case Tag::drc_clearance: drc_profiles_.back().clearances.push_back({at}); break;
    case Tag::drc_size: drc_profiles_.back().sizes.push_back({at}); break;
    default: break;
    }
}

bool PcbXmlInput::design_rule_record(Frame& row) {
    auto& f = row.fields;
    const auto inherited_clearance = [&](double length) -> Value {
        return length == -1. ? Value{Null{}} : Value{units_.to_shared(length)};
    };
    switch (row.tag) {
    case Tag::class_matrix:
        rows_.update("Board", board(), {{"ClassToClass", f.boolean("Enabled", false)}});
        break;
    case Tag::class_cell: {
        auto& cell = class_cells_.back();
        cell.first = f.required("NetClass1").integer();
        cell.second = f.required("NetClass2").integer();
        if (const auto supplied = f.take("Clearance")) {
            if (!cell.layers.empty()) throw xml::Error(row.position, "PCB XML class clearance mixes uniform and per-layer values");
            cell.uniform = inherited_clearance(supplied->number());
        }
        break;
    }
    case Tag::cell_layer:
        class_cells_.back().layers.push_back({f.required("Id").integer(), row.position,
            inherited_clearance(f.number("Clearance", -1.))});
        break;
    case Tag::drc: {
        constexpr auto type = "PcbDesignRules";
        auto& profile = drc_profiles_.back();
        profile.uniform = f.required("AllLayers").boolean();
        std::vector<NamedValue> values{{"AllLayers", profile.uniform}, {"Name", f.text("Name", u"")}};
        for (const std::string_view name : {"CheckClearance", "CheckSize", "CheckJumpers", "CheckCopperPours", "CheckClassToClass",
                "CheckSilk", "CheckLength", "CheckKeepouts", "CheckSameNet", "CheckSameComponentPads", "CheckCourtyard"}) {
            const auto spelling = name == "CheckCopperPours" && legacy_xml_43_ ? "CheckCoperPours" : name;
            if (const auto flag = f.take(spelling)) values.push_back({std::string(name), flag->boolean()});
        }
        if (const auto clearance = f.take("SilkClearance")) values.push_back({"SilkClearance", units_.to_shared(clearance->number())});
        const auto show = f.take("ShowList"), done = f.take("DRCDone"), mode = f.take("RealTimeMode");
        if (row.name == "DRC") {
            if (show) values.push_back({"ShowList", show->boolean()});
            if (done) values.push_back({"DRCDone", done->boolean()});
            if (mode) values.push_back({"RealTimeMode", mode->integer()});
        }
        rows_.update(type, profile.node, values);
        break;
    }
    case Tag::drc_clearance: {
        auto& layers = drc_profiles_.back().clearances;
        auto& layer = layers.back();
        layer.key = f.integer("Lay", static_cast<std::int64_t>(layers.size() - 1));
        for (const auto name : same_net_clearances)
            layer.values.push_back({std::string(name), units_.to_shared(f.number(name, 0.))});
        break;
    }
    case Tag::drc_details: {
        auto& details = drc_profiles_.back().clearances.back().details;
        for (const auto& group : drc_clearance_columns) for (const auto name : group) if (!name.empty())
            if (const auto supplied = f.take(name)) details.push_back({std::string(name), units_.to_shared(supplied->number())});
        break;
    }
    case Tag::drc_size: {
        auto& layers = drc_profiles_.back().sizes;
        auto& layer = layers.back();
        layer.key = f.integer("Lay", static_cast<std::int64_t>(layers.size() - 1));
        for (const auto name : size_limits)
            if (const auto supplied = f.take(name)) layer.values.push_back({std::string(name), units_.to_shared(supplied->number())});
        break;
    }
    case Tag::class_cells: case Tag::cell_layers: case Tag::drc_clearances: case Tag::drc_sizes: break;
    default: return false;
    }
    return true;
}

void PcbXmlInput::finish_design_rules(std::span<const Node> layers) {
    if (class_cells_.empty() && drc_profiles_.empty()) return;
    KeyPositions positions;
    positions.reserve(copper_keys_.size());
    for (std::size_t i = 0; i < copper_keys_.size(); ++i) positions.emplace(copper_keys_[i], i);
    if (!class_cells_.empty()) finish_class_clearances(layers, positions);
    for (const auto& profile : drc_profiles_) finish_drc(profile, layers, positions);
}

void PcbXmlInput::finish_class_clearances(std::span<const Node> layers, const KeyPositions& layer_positions) {
    KeyPositions classes;
    classes.reserve(classes_.size());
    for (std::size_t i = 0; i < classes_.size(); ++i) classes.emplace(classes_[i].key, i);
    std::map<std::pair<std::size_t, std::size_t>, const ClassCellInput*> ordered;
    for (const auto& cell : class_cells_) {
        auto first = rule_position(classes, cell.first, cell.position, "clearance class");
        auto second = rule_position(classes, cell.second, cell.position, "clearance class");
        if (first < second) std::swap(first, second);
        if (!ordered.emplace(std::pair{first, second}, &cell).second)
            throw xml::Error(cell.position, "duplicate symmetric PCB XML class clearance");
    }
    for (const auto& [pair, cell] : ordered) {
        const bool uniform = cell->uniform.has_value();
        const auto target = rows_.append("PcbClassClearance", *class_matrix_, "Cell", {{"AllLayers", uniform}});
        rows_.resolve(target, "Class1", classes_[pair.first].node);
        rows_.resolve(target, "Class2", classes_[pair.second].node);
        if (uniform) {
            rows_.update("PcbClassClearance", target, {{"Clearance", *cell->uniform}});
            continue;
        }
        std::vector<const CellLayerInput*> selected(layers.size());
        for (const auto& entry : cell->layers) {
            const auto index = rule_position(layer_positions, entry.key, entry.position, "class clearance layer");
            if (selected[index]) throw xml::Error(entry.position, "duplicate PCB XML class clearance layer");
            selected[index] = &entry;
        }
        const auto collection = rows_.append("PcbLayerClearances", target, "LayerClearances");
        for (std::size_t i = 0; i < layers.size(); ++i) {
            const auto clearance = selected[i] ? selected[i]->clearance : Value{Null{}};
            const auto entry = rows_.append("PcbLayerClearance", collection, "LayerClearance", {{"Clearance", clearance}});
            rows_.resolve(entry, "Layer", layers[i]);
        }
    }
}

void PcbXmlInput::finish_drc(const DrcInput& profile, std::span<const Node> layers, const KeyPositions& positions) {
    const auto append = [&](const std::vector<DrcLayerInput>& source, std::string_view collection_type,
                            std::string_view collection_kind, std::string_view type, std::string_view kind) {
        const auto collection = rows_.append(collection_type, profile.node, collection_kind);
        if (source.empty()) return;
        // Uniform XML uses slot zero, even when the first copper key differs.
        // Older exports may also carry unused copies for the other layers.
        std::vector<const DrcLayerInput*> ordered(profile.uniform ? std::max<std::size_t>(1, layers.size()) : layers.size());
        for (const auto& layer : source) {
            const auto index = profile.uniform && layer.key == 0 ? 0 : rule_position(positions, layer.key, layer.position, "DRC layer");
            if (ordered[index]) throw xml::Error(layer.position, "duplicate PCB XML DRC layer");
            ordered[index] = &layer;
        }
        if (profile.uniform) ordered.resize(1);
        if (std::ranges::find(ordered, nullptr) != ordered.end())
            throw xml::Error(profile.position, profile.uniform ? "uniform PCB XML DRC requires its first layer rule"
                : "PCB XML DRC requires a rule per copper layer");
        for (std::size_t i = 0; i < ordered.size(); ++i) {
            const auto& layer = *ordered[i];
            const auto target = rows_.append(type, collection, kind, layer.values);
            if (!profile.uniform) rows_.resolve(target, "Layer", layers[i]);
            if (kind == "LayClearance") (void)rows_.append("PcbDrcClearanceDetails", target, "ClearanceDetails", layer.details);
        }
    };
    append(profile.clearances, "PcbDrcLayerClearances", "LayClearances", "PcbDrcLayerClearance", "LayClearance");
    append(profile.sizes, "PcbDrcLayerSizes", "LaySizes", "PcbDrcLayerSize", "LaySize");
}

} // namespace diptrace::detail
