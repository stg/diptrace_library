#include "pcb_dip_lookup.hpp"
#include "pcb_import.hpp"

#include <algorithm>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

struct StackMaterial {
    std::u16string_view name;
    double thickness, constant;
    bool variable;
    double trace_width;
};

struct StackTemplate {
    std::size_t layers;
    StackMaterial core, prepreg;
};

#include "generated/pcb_stackup.inc"

void append_material(LibraryImport& rows, Node stack, const StackMaterial& material, std::optional<Node> layer = {}) {
    const auto item = rows.append("PcbLayerStackItem", stack, "LayerStackItem");
    if (layer) rows.resolve(item, "Layer", *layer);
    (void)rows.append("PcbLayerMaterial", item, "Material",
        {{"Name", std::u16string(material.name)}, {"Thickness", material.thickness}, {"Constant", material.constant},
         {"VariableThickness", material.variable}, {"TraceWidth", material.trace_width}});
}

struct SavedLengthRule {
    std::u16string name;
    double fixed, delta;
    std::optional<std::size_t> net_class;
    std::vector<PcbImportLengthConnection> connections;
};

SavedLengthRule decode_length_rule(wire::Reader& input, std::size_t classes) {
    SavedLengthRule result{input.text(), input.number(), input.number(), {}, {}};
    (void)input.boolean(); // The current aggregate is derived from the live results.
    (void)input.boolean();
    const auto index = input.integer(), kind = input.integer();
    if (kind == 1) {
        if (index < 0 || static_cast<std::size_t>(index) >= classes)
            throw wire::ReadError(input.position(), "unresolved length-rule class");
        result.net_class = static_cast<std::size_t>(index);
    } else if (kind != 0) throw wire::ReadError(input.position(), "unsupported length-rule type");
    const auto count = input.count("length connections");
    for (auto remaining = count; remaining; --remaining) {
        const auto net = input.integer();
        const std::array pads{DipPadKey{input.integer(), input.integer()}, DipPadKey{input.integer(), input.integer()}};
        result.connections.push_back({net, pads, input.number(), input.boolean()});
    }
    return result;
}

DipLengthScope attach_length_rows(LibraryImport& rows, Node owner, const SavedLengthRule& saved,
        const DipSavedPads& pads, const DipNetIndex& nets, std::optional<std::size_t> for_class,
        std::size_t offset, PcbLengthCleanup& report) {
    const auto rules = rows.append("PcbLengthConnections", owner, "Rules");
    DipLengthScope scope{owner, {}};
    scope.connections.reserve(saved.connections.size());
    const auto pad_at = [&](PcbImportKey key) { return pads.find(key); };
    for (const auto& entry : saved.connections) {
        try { scope.connections.push_back(append_pcb_length_connection(rows, rules, entry, pad_at, nets, for_class, report)); }
        catch (const ReferenceError& error) { throw wire::ReadError(offset, error.what()); }
    }
    return scope;
}
} // namespace

void report_pcb_length_cleanup(const Diagnostics& diagnostics, std::string_view format, const PcbLengthCleanup& changes) {
    if (!diagnostics.report) return;
    const auto add = [&](std::size_t count, const char* rule, const char* message) {
        if (count) diagnostics.report->notices.push_back({rule, std::string(format),
            std::string(message) + " (" + std::to_string(count) + ").", {},
            "Current settings and valid result rows retained.", Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
    };
    add(changes.discarded_classes, "obsolete-class-length-results", "Removed superseded or inactive class length results");
    add(changes.stale_pads, "stale-length-connections", "Removed length connections whose pads no longer exist");
    add(changes.stale_classes, "stale-class-length-connections", "Removed length results for nets outside their class");
}

void initialize_pcb_stack(LibraryImport& rows, Node board, Node stack) {
    const auto owner = rows.child(board, "Layers");
    const auto layers = owner ? rows.children(*owner, "Layer") : std::vector<Node>{};
    if (layers.empty()) {
        rows.update("Board", board, {{"LayerStackName", u""}});
        return;
    }
    const auto it = std::ranges::lower_bound(stack_templates, layers.size(), {}, &StackTemplate::layers);
    const auto& selection = it == std::end(stack_templates) ? stack_templates[std::size(stack_templates) - 1] : *it;
    const auto name = std::to_string(selection.layers);
    rows.update("Board", board, {{"LayerStackName", std::u16string(name.begin(), name.end()) + u" Layers Default Stackup"}});
    append_material(rows, stack, resist);
    for (std::size_t i = 0; i < layers.size(); ++i) {
        append_material(rows, stack, copper, layers[i]);
        if (i + 1 == layers.size()) break;
        if (selection.layers == 2 || i % 2) append_material(rows, stack, selection.core);
        else {
            append_material(rows, stack, selection.prepreg);
            append_material(rows, stack, selection.prepreg);
        }
    }
    append_material(rows, stack, resist);
}

void DipInput::layer_stack(const DipPreamble& head, const DipSettings& settings, std::span<const DipPlacement> placements) {
    const auto stack = rows_.append("PcbLayerStackItems", head.board, "LayerStackItems");
    if (version_ <= 42) {
        initialize_pcb_stack(rows_, head.board, stack);
        for (const auto& placement : placements) for (const auto& pad : placement.pads)
            if (pad) rows_.update("PcbPad", pad->pad, {{"SignalDelay", 0.}});
        rows_.update("PcbSettings", settings.display, {{"StackLength", false}, {"SignalDelayLength", false}});
        return;
    }
    auto name = text();
    const auto count = input_.count("layer stack items");
    if (count) rows_.update("Board", head.board, {{"LayerStackName", std::move(name)}});
    else initialize_pcb_stack(rows_, head.board, stack);
    for (auto i = count; i; --i) {
        const auto index = integer();
        auto material_name = text();
        const auto kind = integer();
        if ((kind < 2) != (index >= 0)) throw wire::ReadError(input_.position(), "invalid stackup material classification");
        std::optional<Node> layer;
        if (index >= 0) {
            if (static_cast<std::uint64_t>(index) >= head.layers.size())
                throw wire::ReadError(input_.position(), "layer stack selection is outside the copper stack");
            layer = head.layers[static_cast<std::size_t>(index)].layer;
        }
        const auto variable = input_.boolean();
        const auto thickness = input_.number(), constant = input_.number(), width = input_.number();
        append_material(rows_, stack, {material_name, thickness, constant, variable, width}, layer);
    }
    for (const auto& placement : placements) for (const auto& pad : placement.pads) {
        const auto delay = input_.number();
        if (pad) rows_.update("PcbPad", pad->pad, {{"SignalDelay", delay}});
    }
    rows_.update("PcbSettings", settings.display,
        {{"StackLength", input_.boolean()}, {"SignalDelayLength", input_.boolean()}});
}

std::vector<DipLengthScope> DipInput::length_rules(const DipPreamble& head, const DipBoardLayout& layout,
        std::span<DipPlacement> placements, std::span<const DipNetSlot> nets, const Diagnostics& diagnostics) {
    if (version_ <= 42) {
        const auto working = rows_.append("PcbLengthRule", head.board, "MainLengthRule",
            {{"Name", u""}, {"FixedLength", -1.}, {"Delta", 7.62}});
        (void)rows_.append("PcbLengthConnections", working, "Rules");
        (void)rows_.append("PcbLengthRules", head.board, "LengthRules");
        for (const auto& net : nets)
            if (net.net) rows_.update("PcbNet", *net.net, {{"Highlighted", false}});
        return {};
    }
    const DipSavedPads pads(placements, input_.position());
    const auto by_net = index_dip_nets(nets, input_.position());
    const auto main = decode_length_rule(input_, head.classes.size());
    const auto append_policy = [&](Node owner, std::string_view kind, const SavedLengthRule& saved) {
        return rows_.append("PcbLengthRule", owner, kind,
            {{"Name", saved.name}, {"FixedLength", saved.fixed}, {"Delta", saved.delta}});
    };
    const auto working = append_policy(head.board, "MainLengthRule", main);
    if (main.net_class) rows_.resolve(working, "Class", head.classes[*main.net_class].net_class);
    PcbLengthCleanup cleanup;
    (void)attach_length_rows(rows_, working, main, pads, by_net, {}, input_.position(), cleanup);

    const auto rules = rows_.append("PcbLengthRules", head.board, "LengthRules");
    const auto count = input_.count("length rules");
    std::vector<DipLengthScope> scopes(count);
    struct ClassResults { std::size_t index; SavedLengthRule rule; };
    std::vector<std::optional<ClassResults>> selected(head.classes.size());
    for (std::size_t i = 0; i != count; ++i) {
        auto saved = decode_length_rule(input_, head.classes.size());
        if (!saved.net_class) {
            const auto policy = append_policy(rules, "LengthRule", saved);
            scopes[i] = attach_length_rows(rows_, policy, saved, pads, by_net, {}, input_.position(), cleanup);
            continue;
        }
        const auto index = *saved.net_class;
        if (!rows_.boolean("PcbNetClass", head.classes[index].net_class, "CheckLength")) {
            ++cleanup.discarded_classes;
            continue;
        }
        if (selected[index]) ++cleanup.discarded_classes;
        selected[index] = ClassResults{i, std::move(saved)};
    }
    for (std::size_t i = 0; i != head.classes.size(); ++i) {
        const auto owner = head.classes[i].net_class;
        rows_.update("PcbNetClass", owner, {{"LengthDelta", input_.number()}, {"FixedLength", input_.number()}});
        if (const auto& result = selected[i]) {
            const auto record = rows_.append("PcbClassLengthResults", owner, "LengthResults");
            scopes[result->index] = attach_length_rows(rows_, record, result->rule, pads, by_net, i, input_.position(), cleanup);
        }
    }
    for (const auto& net : nets) {
        const auto highlighted = input_.boolean();
        if (net.net) rows_.update("PcbNet", *net.net, {{"Highlighted", highlighted}});
    }
    for (const auto& table : layout.tables) {
        const auto kind = integer(), units = integer();
        if (table.table) rows_.update("PcbTable", *table.table, {{"DocType", kind}, {"DocUnits", units}});
    }
    report_pcb_length_cleanup(diagnostics, "dip", cleanup);
    return scopes;
}

void DipInput::meanders(std::span<const DipNetSlot> nets, const DipPairRouting& routing) {
    if (version_ <= 43) {
        for (const auto& net : nets)
            if (net.net) rows_.update("PcbNet", *net.net, {{"MeanderGap", -1.}});
        return;
    }
    const auto read_points = [&](std::optional<Node> collection, std::string_view kind, std::size_t count, bool side) {
        const auto points = collection ? rows_.children(*collection, kind) : std::vector<Node>{};
        for (std::size_t i = 0; i < count; ++i) {
            const auto form = integer();
            const auto angle = input_.number();
            const auto arc = side && input_.boolean();
            if (points.empty()) continue;
            if (side) rows_.update("PcbPairSidePoint", points[i], {{"Meander", form}, {"MeanderAngle", angle}, {"Arc", arc}});
            else rows_.update("PcbTracePoint", points[i], {{"Meander", form}, {"MeanderAngle", angle}});
        }
    };
    const auto read_sides = [&](const DipPairSlot& pair) {
        for (const auto& segment : pair.segments) for (const auto& center : segment.centers) {
            read_points(center.sides[0].points, "PosPoint", center.sides[0].count, true);
            read_points(center.sides[1].points, "NegPoint", center.sides[1].count, true);
        }
    };
    for (const auto& net : nets) {
        const auto gap = input_.number();
        if (net.net) rows_.update("PcbNet", *net.net, {{"MeanderGap", gap}});
        for (const auto& trace : net.traces) read_points(trace.points, "Point", trace.point_count, false);
    }
    for (const auto& pair : routing.current) {
        read_sides(pair);
        for (std::size_t side = 0; side < pair.separate.size(); ++side) {
            for (const auto& item : pair.separate[side]) read_points(item.route.points, "Point", item.route.point_count, false);
            read_points({}, "Point", pair.discarded_route_points[side], false);
        }
    }
    for (const auto& pair : routing.removed) read_sides(pair);
}

} // namespace diptrace::detail
