#include "pcb_dip_input.hpp"
#include "pcb_import_placement.hpp"
#include "pcb_import.hpp"
#include "binary_grid_input.hpp"
#include "pcb_dip_wire.hpp"
#include "pcb_markings.hpp"
#include "pcb_static_via.hpp"

#include <diptrace/detail/binary_header.hpp>
#include <diptrace/detail/design_refdes.hpp>
#include <diptrace/detail/dimension_model.hpp>
#include <diptrace/detail/text_model.hpp>
#include <diptrace/pcb.hpp>
#include <diptrace/validation.hpp>
#include <algorithm>
#include <cmath>

namespace diptrace::detail {
namespace {

void board_reference(RecordDefinition& row, std::string_view name, std::string_view type,
                     const char* collection, const char* kind, ReferenceValidation validate = nullptr) {
    row.references.push_back({std::string(name), {std::string(type)}, "Board", false,
        SelectionScope{false, "Board", {}, {collection}, kind, true}, validate});
}

void ordinal_view(RecordDefinition& row, const char* name, const char* target) {
    row.computed.push_back({name, Calculation::reference_ordinal, target, "Index", 0, std::int64_t{-1}});
}

void validate_enabled_net(const ValidationView& view, const Record&, const Record& net) {
    if (!view.boolean(net, "Enabled")) throw ReferenceError("PCB net assignment requires an enabled net");
}

void declare_layer_net(RecordDefinition& row) {
    board_reference(row, "Net", "PcbNet", "Nets", "Net", validate_enabled_net);
    ordinal_view(row, "NetNumber", "Net");
}

void declare_board_selections(RecordDefinition& row) {
    row.reference_inputs.push_back("Enabled");
    board_reference(row, "DefaultClass", "PcbNetClass", "NetClasses", "NetClass");
    const auto last_cache_link = [](const Record& board, const ComputedField&) -> Value {
        if (!board.child_count("DesignCache_Links")) return std::int64_t{-1};
        return static_cast<std::int64_t>(board.child("DesignCache_Links").child_count("Link")) - 1;
    };
    row.computed.push_back({"DesignCache_Count", Calculation::function, {}, {}, 0, std::int64_t{-1}, last_cache_link});
}

void declare_pcb_global_field(RecordDefinition& row) {
    row.computed.push_back({"Value", Calculation::function, {}, {}, 0, u"",
        [](const Record& field, const ComputedField&) -> Value {
            return pcb_marking_field_key(field.text("Name"));
        }});
}

void declare_cache_link(RecordDefinition& row) {
    row.references.push_back({"Slot", {"LibrarySlot"}, "Board", false,
        SelectionScope{false, "Board", {}, {"CacheLib", "Slots"}, "Slot", true}, nullptr,
        IndexedChoice{"SlotIndex", 0, -1}});
}

void declare_cached_slot(RecordDefinition& row) {
    row.references.push_back({"PinDefinition", {"LibraryDefinition"}, "LibrarySlot", false,
        SelectionScope{false, "LibrarySlot", {}, {}, "Definition"}});
}

void declare_cache_group(RecordDefinition& row) {
    const bool symbol = row.name == "LibraryPin" || row.name == "LibrarySymbolDrawing";
    const auto owner = symbol ? "CachedPart" : "Pattern";
    const auto groups = symbol ? "Groups" : "Pattern_Groups";
    row.references.push_back({"Group", {"PcbLocalGroup"}, owner, false,
        SelectionScope{false, owner, {}, {groups}, "pt", true}});
    ordinal_view(row, "GroupId", "Group");
    row.computed.push_back({"UnresolvedGroupId", Calculation::reference_selector, "Group", "Index", 0, Null{}});
    if (row.name == "LibraryHole") row.reference_inputs.push_back("Enabled");
}

void declare_cached_symbol(RecordDefinition& row) {
    row.reference_inputs.push_back("PartType");
}

bool cached_pin_accepts_pad(const ValidationView& view, const Record& pin) {
    const auto pins = view.parent(pin);
    const auto symbol = pins ? view.parent(*pins) : std::nullopt;
    return symbol && view.integer(*symbol, "PartType") == 0 && view.boolean(pin, "Enabled");
}

void declare_cached_pin(RecordDefinition& row) {
    declare_cache_group(row);
    auto number = IndexedChoice{"Number", 1, -1, false, {}, false};
    number.condition = cached_pin_accepts_pad;
    row.references.push_back({"Pad", {"LibraryPad"}, "LibrarySlot", false,
        SelectionScope{false, "LibrarySlot", "PinDefinition", {"Pattern", "Pads"}, "Pad", true}, nullptr,
        std::move(number)});
}

void declare_cached_drawing(RecordDefinition& row) {
    row.reference_inputs.push_back("Type");
    declare_cache_group(row);
    row.references.push_back({"Pad", {"LibraryPad"}, "Pattern", false,
        SelectionScope{false, "Pattern", {}, {"Pads"}, "Pad", true}});
    row.computed.push_back({"PadId", Calculation::reference_ordinal, "Pad", "Index", 1, std::int64_t{-1}});
}

void declare_cached_dimension(RecordDefinition& row) {
    declare_cache_group(row);
    declare_dimension_endpoints(row, "LibraryPad", "LibraryHole", "LibraryPatternDrawing", 1, "Pattern");
}

void validate_internal_pad(const ValidationView& view, const Record& record, const Record& pad) {
    const auto collection = view.parent(record), pads = view.parent(pad);
    const auto owner = collection ? view.parent(*collection) : std::nullopt;
    const auto pattern = pads ? view.parent(*pads) : std::nullopt;
    if (!owner || !pattern || (view.kind(*collection) == "IntConRecords" || record.type() == "PcbInternalConnectionPolicy"
            ? owner != view.parent(*pattern) : owner != pattern))
        throw ReferenceError("internal connection must select a pad in its component or footprint");
}

void declare_internal_connection(RecordDefinition& row) {
    for (const auto pad : {"Pad1", "Pad2"})
        row.references.push_back({pad, {"LibraryPad", "PcbPad"}, {}, false, {}, validate_internal_pad});
    row.computed.push_back({"X", Calculation::reference_ordinal, "Pad1", "Index", 1, std::int64_t{-1}});
    row.computed.push_back({"Y", Calculation::reference_ordinal, "Pad2", "Index", 1, std::int64_t{-1}});
}

void declare_internal_policy(RecordDefinition& row) {
    row.references.push_back({"Pad", {"PcbPad"}, "PcbComponent", false,
        SelectionScope{false, "PcbComponent", {}, {"Pattern", "Pads"}, "Pad"}, validate_internal_pad});
}

void validate_via_span(const ValidationView& view, const Record& style) {
    const auto first = view.target(style, "SpanFrom"), last = view.target(style, "SpanTo");
    if ((first.has_value() != last.has_value()) ||
        (!first && (!std::holds_alternative<Null>(view.get(style, "SpanFrom")) ||
                    !std::holds_alternative<Null>(view.get(style, "SpanTo")))))
        throw ReferenceError("via span requires two live layers or the full stack");
    if (first) {
        const auto owner = view.parent(*first);
        if (!owner || owner != view.parent(*last)) throw ReferenceError("via span requires one copper stack");
        const auto layers = view.children(*owner, "Layer");
        if (std::ranges::find(layers, *first) >= std::ranges::find(layers, *last))
            throw ReferenceError("via span requires distinct layers in stack order");
    }
}

Value via_span(const Record& style, const ComputedField& field) {
    const auto first = style.target("SpanFrom"), last = style.target("SpanTo");
    if (field.name == "Through") return !first;
    if (first) return Tuple{*first, *last};
    return Null{};
}

Value via_endpoint(const Record& style, const ComputedField& field) {
    auto layer = style.target(field.source);
    if (!layer) {
        const auto styles = style.parent();
        const auto board = styles ? styles->parent() : std::nullopt;
        if (board && board->child_count("Layers")) {
            const auto layers = board->child("Layers");
            if (const auto count = layers.child_count("Layer"))
                layer = layers.child("Layer", field.source == "SpanFrom" ? 0 : count - 1);
        }
    }
    if (field.property == "ordinal") return layer ? static_cast<std::int64_t>(layer->ordinal()) : std::int64_t{-1};
    if (layer) return *layer;
    return Null{};
}

void validate_via_target(const ValidationView& view, const Record& style, const Record&) {
    validate_via_span(view, style);
}

void declare_via_span(RecordDefinition& row) {
    row.validate = validate_via_span;
    for (const auto name : {"SpanFrom", "SpanTo"})
        board_reference(row, name, "PcbCopperLayer", "Layers", "Layer", validate_via_target);
    row.computed.push_back({"Span", Calculation::function, {}, {}, 0, Null{}, via_span});
    row.computed.push_back({"Through", Calculation::function, {}, {}, 0, true, via_span});
    row.computed.push_back({"FromLayer", Calculation::function, "SpanFrom", {}, 0, Null{}, via_endpoint});
    row.computed.push_back({"ToLayer", Calculation::function, "SpanTo", {}, 0, Null{}, via_endpoint});
    row.computed.push_back({"Lay1", Calculation::function, "SpanFrom", "ordinal", 0, std::int64_t{-1}, via_endpoint});
    row.computed.push_back({"Lay2", Calculation::function, "SpanTo", "ordinal", 0, std::int64_t{-1}, via_endpoint});
}

void validate_unique_rule_target(const ValidationView& view, const Record& source, const Record& target) {
    const auto owner = view.parent(source);
    for (const auto& use : view.incoming(target))
        if ((use.name == "Layer" || use.name == "Via") && use.source != source && view.parent(use.source) == owner)
            throw ReferenceError("rule table already has this target");
}

void declare_rule_layer(RecordDefinition& row) {
    board_reference(row, "Layer", "PcbCopperLayer", "Layers", "Layer", validate_unique_rule_target);
    ordinal_view(row, "Lay", "Layer");
    if (row.name == "PcbClassLayerProperty")
        row.computed.push_back({"LayerName", Calculation::reference_property, "Layer", "Name", 0, u""});
}

void declare_allowed_via(RecordDefinition& row) {
    board_reference(row, "Via", "PcbViaStyle", "ViaStyles", "ViaStyle", validate_unique_rule_target);
    ordinal_view(row, "Id", "Via");
}

void validate_class_pair(const ValidationView& view, const Record& cell, const Record& target) {
    const auto first = view.target(cell, "Class1"), last = view.target(cell, "Class2");
    if (!first || !last) return;
    for (const auto& use : view.incoming(target)) if (use.source != cell && (use.name == "Class1" || use.name == "Class2")) {
        const auto a = view.target(use.source, "Class1"), b = view.target(use.source, "Class2");
        if ((a == first && b == last) || (a == last && b == first))
            throw ReferenceError("class clearance already has this unordered class pair");
    }
}

void declare_class_clearance(RecordDefinition& row) {
    for (const auto name : {"Class1", "Class2"})
        board_reference(row, name, "PcbNetClass", "NetClasses", "NetClass", validate_class_pair);
    ordinal_view(row, "NetClass1", "Class1");
    ordinal_view(row, "NetClass2", "Class2");
}

void declare_board_group(RecordDefinition& row) {
    board_reference(row, "Group", "PcbGroup", "Groups", "Group",
        [](const ValidationView& view, const Record&, const Record& group) {
            if (!view.boolean(group, "Enabled")) throw ReferenceError("board group must be enabled");
        });
    ordinal_view(row, "GroupId", "Group");
}

void declare_placement_selections(RecordDefinition& row) {
    row.reference_inputs.push_back("Enabled");
    board_reference(row, "Layer", "PcbCopperLayer", "Layers", "Layer");
    board_reference(row, "Via", "PcbViaStyle", "ViaStyles", "ViaStyle");
    ordinal_view(row, "ConnectedLayer", "Layer");
    ordinal_view(row, "ViaStyle", "Via");
    declare_board_group(row);
    declare_static_via_component(row);
    row.validate = [](const ValidationView& view, const Record& component) {
        validate_pcb_refdes(view, component);
        validate_static_via_component(view, component);
    };
}

void declare_placement_drawing(RecordDefinition& row) {
    row.reference_inputs.push_back("Type");
    row.references.push_back({"Pad", {"PcbPad"}, "PcbPattern", false,
        SelectionScope{false, "PcbPattern", {}, {"Pads"}, "Pad", true}});
    row.references.push_back({"UserField", {"PcbUserField"}, "PcbComponent", false,
        SelectionScope{false, "PcbComponent", {}, {"UserFields"}, "UserField", true}, nullptr,
        IndexedChoice{"TextShow", pcb_first_user_marking, 0, false, NamedValue{"Type", std::int64_t{7}}}});
    row.projection_dependents = pcb_marking_dependents;
    row.computed.push_back({"PadId", Calculation::reference_ordinal, "Pad", "Index", 1, std::int64_t{-1}});
}

void declare_placement_dimension(RecordDefinition& row) {
    declare_dimension_endpoints(row, "PcbPad", "Hole", "PcbPatternDrawing", 1, "PcbPattern");
}

std::int64_t unavailable_hierarchy_id(const Value& value) {
    if (const auto* choice = std::get_if<UnresolvedReference>(&value); choice && choice->selector.size() == 1) {
        const auto& selector = choice->selector.front();
        if (const auto* id = std::get_if<std::int64_t>(&selector.value); id && selector.name == "Id") return *id;
    }
    throw ReferenceError("a PCB hierarchy step requires a block or an unavailable block ID");
}

void declare_hierarchy_step(RecordDefinition& row) {
    row.references.push_back({"Block", {"SchematicHierarchyBlock"}, "Board", false});
    row.validate = [](const ValidationView& view, const Record& step) {
        const auto selected = view.get(step, "Block");
        if (!std::holds_alternative<Record>(selected)) (void)unavailable_hierarchy_id(selected);
    };
    row.computed.push_back({"Id", Calculation::function, "Block", "Id", 0, std::int64_t{-1},
        [](const Record& step, const ComputedField&) -> Value {
            const auto selected = step.get("Block");
            if (const auto* block = std::get_if<Record>(&selected)) return block->integer("Id");
            return unavailable_hierarchy_id(selected);
        }});
}

void validate_length_net_consumers(const ValidationView&, const Record&);

std::optional<Record> class_top_rule(const ValidationView& view, const Record& board,
        const std::optional<Record>& net_class) {
    if (!net_class) return {};
    const auto properties = view.children(*net_class, "LayProperties");
    if (properties.empty()) return {};
    const auto rules = view.children(properties.front(), "LayProperty");
    if (rules.empty()) return {};
    if (view.has(*net_class, "AllLayers") && view.boolean(*net_class, "AllLayers")) return rules.front();
    const auto stack = view.children(board, "Layers");
    if (stack.empty()) return {};
    const auto copper = view.children(stack.front(), "Layer");
    if (copper.empty()) return {};
    for (const auto& rule : rules)
        if (view.target(rule, "Layer") == copper.front()) return rule;
    return {};
}

std::optional<Record> net_top_rule(const ValidationView& view, const Record& net, const char* field) {
    const auto collection = view.parent(net);
    if (!collection) return {};
    const auto board = view.parent(*collection);
    if (!board) return {};
    const auto assigned = view.get(net, "Class");
    if (const auto* net_class = std::get_if<Record>(&assigned)) {
        const auto selected = class_top_rule(view, *board, *net_class);
        if (selected && view.has(*selected, field) && view.number(*selected, field) > 0.) return selected;
    }
    const auto fallback = view.get(*board, "DefaultClass");
    if (const auto* net_class = std::get_if<Record>(&fallback)) {
        const auto selected = class_top_rule(view, *board, *net_class);
        if (selected && view.has(*selected, field)) return selected;
    }
    return {};
}

void declare_net_class(RecordDefinition& row) {
    row.reference_inputs.push_back("Enabled");
    board_reference(row, "Class", "PcbNetClass", "NetClasses", "NetClass");
    ordinal_view(row, "NetClass", "Class");
    row.computed.push_back({"Width", Calculation::related_property, "PcbClassLayerProperty",
        "Width", 0, -1., nullptr,
        [](const ValidationView& view, const Record& net) { return net_top_rule(view, net, "Width"); }, true});
    row.computed.push_back({"Clearance", Calculation::related_property, "PcbClassLayerProperty",
        "Clearance", 0, -1., nullptr,
        [](const ValidationView& view, const Record& net) { return net_top_rule(view, net, "Clearance"); }, true});
    row.validate = validate_length_net_consumers;
}

template<class Parent>
std::optional<Record> owner_above(std::optional<Record> row, unsigned depth, Parent parent) {
    for (; depth && row; --depth) row = parent(*row);
    return row;
}

void require_placed_pad(const ValidationView& view, const Record& pad) {
    const auto parent = [&](const Record& row) { return view.parent(row); };
    const auto component = owner_above(pad, 3, parent);
    const auto board = owner_above(pad, 5, parent);
    if (!component || component->type() != "PcbComponent" || !board || board->type() != "Board"
            || !view.boolean(*component, "Enabled"))
        throw ReferenceError("PCB pad assignment requires an enabled placed component");
}

bool member_edge(const ReferenceUse& use) {
    return use.name == "Pad" && use.source.type() == "PcbNetMember";
}

std::optional<Record> pad_net_in(const ValidationView& view, const Record& pad) {
    if (const auto direct = view.target(pad, "DirectNet")) return direct;
    for (const auto& use : view.incoming(pad)) if (member_edge(use))
        return owner_above(use.source, 2, [&](const Record& row) { return view.parent(row); });
    return {};
}

void validate_trace_endpoint(const ValidationView&, const Record&, const Record&);
template<bool Positive> void validate_paired_pad(const ValidationView&, const Record&, const Record&);

bool trace_endpoint_use(const ReferenceUse& use) {
    return (use.source.type() == "PcbTrace" || use.source.type() == "PcbSeparateTrace")
        && (use.name == "Target1" || use.name == "Target2");
}

void validate_pad_consumers(const ValidationView& view, const Record& pad) {
    const auto incoming = view.incoming(pad);
    for (const auto& use : incoming) {
        if (trace_endpoint_use(use)) validate_trace_endpoint(view, use.source, pad);
        if (use.source.type() == "PcbPairedPad") {
            if (use.name == "PosPad") validate_paired_pad<true>(view, use.source, pad);
            else if (use.name == "NegPad") validate_paired_pad<false>(view, use.source, pad);
        }
        if (use.source.type() == "PcbLengthConnection") {
            const auto selected = view.target(use.source, "Net");
            if (!selected || selected != pad_net_in(view, pad))
                throw ReferenceError("pad net changes must preserve length connections");
        }
    }
}

void validate_direct_net(const ValidationView& view, const Record& pad, const Record& net) {
    validate_enabled_net(view, pad, net);
    require_placed_pad(view, pad);
    if (std::ranges::any_of(view.incoming(pad), member_edge))
        throw ReferenceError("a listed pad already has its assignment through the net member");
}

void validate_member_pad(const ValidationView& view, const Record& member, const Record& pad) {
    require_placed_pad(view, pad);
    const auto parent = [&](const Record& row) { return view.parent(row); };
    const auto net = owner_above(member, 2, parent);
    const auto board = owner_above(member, 4, parent);
    if (!net || net->type() != "PcbNet" || !board || board->type() != "Board")
        throw ReferenceError("PCB net member requires an attached net");
    validate_enabled_net(view, member, *net);
    if (view.target(pad, "DirectNet"))
        throw ReferenceError("pad already has a direct net assignment");
    for (const auto& use : view.incoming(pad))
        if (member_edge(use) && use.source != member)
            throw ReferenceError("pad already has a net member");
    validate_pad_consumers(view, pad);
}

Value pad_net(const Record& pad, const ComputedField& field) {
    auto net = pad.target("DirectNet");
    if (!net) for (const auto& use : pad.incoming()) if (member_edge(use)) {
        net = owner_above(use.source, 2, [](const Record& row) { return row.parent(); });
        break;
    }
    if (field.name == "NetNumber") return net ? static_cast<std::int64_t>(net->ordinal()) : std::int64_t{-1};
    if (net) return *net;
    return Null{};
}

Value pad_component(const Record& source, const ComputedField& field) {
    const auto component = owner_above(source.target(field.source), 3, [](const Record& row) { return row.parent(); });
    if (field.property == "Index") return component ? static_cast<std::int64_t>(component->ordinal()) : std::int64_t{-1};
    if (component) return *component;
    return Null{};
}

void declare_pad_net(RecordDefinition& row) {
    row.reference_inputs.push_back("PadShape_New");
    board_reference(row, "DirectNet", "PcbNet", "Nets", "Net", validate_direct_net);
    row.computed.push_back({"Net", Calculation::function, {}, {}, 0, Null{}, pad_net});
    row.computed.push_back({"NetNumber", Calculation::function, {}, {}, 0, std::int64_t{-1}, pad_net});
    row.validate = [](const ValidationView& view, const Record& pad) {
        validate_pad_consumers(view, pad);
        validate_static_via_pad(view, pad);
    };
    declare_static_via_pad(row);
}

void declare_net_member(RecordDefinition& row) {
    row.references.push_back({"Pad", {"PcbPad"}, "Board", false, {}, validate_member_pad});
    row.validate = [](const ValidationView& view, const Record& member) {
        if (!view.target(member, "Pad")) throw ReferenceError("PCB net member requires a resolved pad");
    };
    ordinal_view(row, "PadIndex", "Pad");
    row.computed.push_back({"ComponentIndex", Calculation::function, "Pad", "Index", 0, std::int64_t{-1}, pad_component});
}

void validate_ratline_pad(const ValidationView& view, const Record&, const Record& pad) {
    require_placed_pad(view, pad);
}

void declare_pad_targets(RecordDefinition& row, ReferenceValidation validator) {
    for (const std::string suffix : {"1", "2"}) {
        const auto name = "Pad" + suffix;
        row.references.push_back({name, {"PcbPad"}, "Board", false, {}, validator});
        row.computed.push_back({"PadIndex" + suffix, Calculation::reference_ordinal, name, "Index", 0, std::int64_t{-1}});
        row.computed.push_back({"Component" + suffix, Calculation::function, name, {}, 0, Null{}, pad_component});
        row.computed.push_back({"ComponentIndex" + suffix, Calculation::function, name, "Index", 0,
            std::int64_t{-1}, pad_component});
    }
}

void declare_ratline(RecordDefinition& row) { declare_pad_targets(row, validate_ratline_pad); }

void require_teardrop_net(const ValidationView& view, const Record& polygon) {
    const auto parent = [&](const Record& row) { return view.parent(row); };
    const auto net = owner_above(polygon, 2, parent), board = owner_above(net, 2, parent);
    if (!net || net->type() != "PcbNet" || !board || board->type() != "Board" || !view.boolean(*net, "Enabled"))
        throw ReferenceError("teardrop layer requires an enabled attached PCB net");
}

void declare_teardrop(RecordDefinition& row) {
    board_reference(row, "Layer", "PcbCopperLayer", "Layers", "Layer",
        [](const ValidationView& view, const Record& polygon, const Record&) { require_teardrop_net(view, polygon); });
    ordinal_view(row, "Lay", "Layer");
}

void declare_trace_teardrop(RecordDefinition& row) {
    row.references.push_back({"Teardrop", {"PcbTeardrop"}, "PcbNet", false,
        SelectionScope{false, "PcbNet", {}, {"Teardrops"}, "Teardrop"},
        [](const ValidationView& view, const Record&, const Record& polygon) { require_teardrop_net(view, polygon); }});
    ordinal_view(row, "Index", "Teardrop");
}

void declare_stack_layer(RecordDefinition& row) {
    board_reference(row, "Layer", "PcbCopperLayer", "Layers", "Layer");
    ordinal_view(row, "Lay", "Layer");
}

void declare_material(RecordDefinition& row) {
    row.computed.push_back({"Type", Calculation::function, {}, {}, 0, std::int64_t{2},
        [](const Record& material, const ComputedField&) -> Value {
            const auto item = material.parent();
            const auto layer = item ? item->target("Layer") : std::nullopt;
            return layer ? layer->get("Type", std::int64_t{0}) : Value{std::int64_t{2}};
        }});
}

void declare_length_result(RecordDefinition& row) {
    row.computed.push_back({"AnyError", Calculation::function, {}, {}, 0, false,
        [](const Record& policy, const ComputedField&) -> Value {
            return policy.child_count("Rules") && std::ranges::any_of(policy.child("Rules").children("Rule"),
                [](const Record& connection) { return std::get<bool>(connection.get("Error", false)); });
        }});
}

void declare_length_rule(RecordDefinition& row) {
    const auto validate = [](const ValidationView& view, const Record& policy, const Record&) {
        if (view.kind(policy) != "MainLengthRule") throw ReferenceError("only the working length rule selects a class");
    };
    board_reference(row, "Class", "PcbNetClass", "NetClasses", "NetClass", validate);
    ordinal_view(row, "NetClass", "Class");
    declare_length_result(row);
}

void validate_length_connection(const ValidationView& view, const Record& connection) {
    const auto net = view.target(connection, "Net");
    const auto parent = [&](const Record& row) { return view.parent(row); };
    const auto policy = owner_above(connection, 2, parent);
    if (net && policy && policy->type() == "PcbClassLengthResults" && view.target(*net, "Class") != parent(*policy))
        throw ReferenceError("length result net belongs to a different class");
    for (const auto name : {"Pad1", "Pad2"}) if (const auto pad = view.target(connection, name)) {
        require_placed_pad(view, *pad);
        if (!net || net != pad_net_in(view, *pad)) throw ReferenceError("length connection pad belongs to a different net");
    }
}

void validate_length_net_consumers(const ValidationView& view, const Record& net) {
    for (const auto& use : view.incoming(net)) if (use.source.type() == "PcbLengthConnection")
        validate_length_connection(view, use.source);
}

void declare_length_connection(RecordDefinition& row) {
    board_reference(row, "Net", "PcbNet", "Nets", "Net", validate_enabled_net);
    ordinal_view(row, "NetId", "Net");
    declare_pad_targets(row, validate_ratline_pad);
    row.validate = validate_length_connection;
}

void declare_trace_point(RecordDefinition& row) {
    board_reference(row, "Layer", "PcbCopperLayer", "Layers", "Layer");
    board_reference(row, "Via", "PcbViaStyle", "ViaStyles", "ViaStyle");
    ordinal_view(row, "Lay", "Layer");
    ordinal_view(row, "ViaStyle", "Via");
}

std::optional<Record> trace_net_in(const ValidationView& view, const Record& trace) {
    const auto owner = owner_above(trace, 2, [&](const Record& row) { return view.parent(row); });
    if (trace.type() == "PcbTrace" && owner && owner->type() == "PcbNet") return owner;
    if (trace.type() == "PcbSeparateTrace" && owner && owner->type() == "PcbDifferentialPair")
        return view.target(*owner, view.kind(trace) == "PosTrace" ? "PosNet" : "NegNet");
    return {};
}

std::optional<Record> attached_pair(const ValidationView& view, const Record& row, unsigned depth) {
    const auto parent = [&](const Record& candidate) { return view.parent(candidate); };
    const auto pair = owner_above(row, depth, parent);
    if (!pair || (pair->type() != "PcbDifferentialPair" && pair->type() != "PcbRemovedDifferentialPair")) return {};
    const auto board = owner_above(pair, 2, parent);
    return board && board->type() == "Board" ? pair : std::nullopt;
}

template<bool Positive>
void validate_paired_pad(const ValidationView& view, const Record& source, const Record& pad) {
    require_placed_pad(view, pad);
    const auto pair = attached_pair(view, source, 2);
    const auto net = pad_net_in(view, pad);
    if (!pair || !net || net != view.target(*pair, Positive ? "PosNet" : "NegNet"))
        throw ReferenceError("paired pad must belong to the corresponding pair net");
}

void declare_paired_pad(RecordDefinition& row) {
    for (const bool positive : {true, false}) {
        const std::string side = positive ? "Pos" : "Neg";
        const auto target = side + "Pad";
        row.references.push_back({target, {"PcbPad"}, "Board", false, {},
            positive ? validate_paired_pad<true> : validate_paired_pad<false>});
        row.computed.push_back({side + "PadIndex", Calculation::reference_ordinal, target, "Index", 0, std::int64_t{-1}});
        row.computed.push_back({side + "ComponentIndex", Calculation::function, target, "Index", 0,
            std::int64_t{-1}, pad_component});
    }
}

void validate_trace_peer(const ValidationView& view, const Record& separate, const Record& ordinary) {
    const auto net = trace_net_in(view, separate);
    if (!net || net != trace_net_in(view, ordinary))
        throw ReferenceError("trace peer must belong to the corresponding pair net");
    for (const auto& use : view.incoming(ordinary))
        if (use.name == "NetTrace" && use.source.type() == "PcbSeparateTrace" && use.source != separate)
            throw ReferenceError("ordinary trace already has a separate-trace peer");
}

Value trace_peer(const Record& trace, const ComputedField& field) {
    for (const auto& use : trace.incoming())
        if (use.name == "NetTrace" && use.source.type() == "PcbSeparateTrace") {
            if (field.name == "PairSeparateTrace") return static_cast<std::int64_t>(use.source.ordinal());
            return use.source;
        }
    return field.fallback;
}

void validate_pair_point(const ValidationView& view, const Record& source, const Record& target) {
    const auto parent = [&](const Record& row) { return view.parent(row); };
    const auto trace = owner_above(source, 2, parent);
    const bool shared = target.type() == "PcbPairCenter";
    const auto center = shared ? std::optional{target} : owner_above(target, 2, parent);
    const auto pair = center ? attached_pair(view, *center, 4) : std::nullopt;
    const auto segment = owner_above(center, 2, parent);
    if (!trace || trace->type() != "PcbTrace" || !pair || pair->type() != "PcbDifferentialPair" || !segment)
        throw ReferenceError("membership requires an ordinary trace point and a current differential point");
    if (shared) {
        if (trace == view.target(*segment, "PosTrace") || trace == view.target(*segment, "NegTrace")) return;
    } else if ((!view.has(*center, "Type") || view.integer(*center, "Type") != 2) &&
               trace == view.target(*segment, view.kind(target) == "PosPoint" ? "PosTrace" : "NegTrace")) return;
    throw ReferenceError("point membership must use its segment trace and pair side");
}

Value pair_point_ordinal(const Record& point, const ComputedField& field) {
    const auto target = point.target("PairTarget");
    if (!target) return std::int64_t{-1};
    const bool shared = target->type() == "PcbPairCenter";
    if (field.name == "PairSubPoint")
        return shared ? std::int64_t{-1} : static_cast<std::int64_t>(target->ordinal());
    const auto center = shared ? target : owner_above(target, 2, [](const Record& row) { return row.parent(); });
    return center ? static_cast<std::int64_t>(center->ordinal()) : std::int64_t{-1};
}

void declare_ordinary_trace_point(RecordDefinition& row) {
    declare_trace_point(row);
    row.references.push_back({"PairTarget", {"PcbPairCenter", "PcbPairSidePoint"}, "Board", false, {}, validate_pair_point});
    for (const auto* name : {"PairPoint", "PairSubPoint"})
        row.computed.push_back({name, Calculation::function, "PairTarget", {}, 0, std::int64_t{-1}, pair_point_ordinal});
}

void validate_segment_end(const ValidationView& view, const Record& segment, const Record& target) {
    const auto pair = attached_pair(view, segment, 2);
    if (!pair || pair != attached_pair(view, target, target.type() == "PcbPairedPad" ? 2 : 4))
        throw ReferenceError("segment end requires a point in the same pair");
}

Value segment_end_ordinal(const Record& segment, const ComputedField& field) {
    const auto point = segment.target(field.source);
    const auto owner = point && point->type() == "PcbPairCenter"
        ? owner_above(point, 2, [](const Record& row) { return row.parent(); }) : std::nullopt;
    return owner ? static_cast<std::int64_t>(owner->ordinal()) : std::int64_t{-1};
}

void validate_pair_point_users(const ValidationView& view, const Record& target) {
    for (const auto& use : view.incoming(target))
        if (use.name == "PairTarget" && use.source.type() == "PcbTracePoint") validate_pair_point(view, use.source, target);
}

void validate_segment_edit(const ValidationView& view, const Record& segment) {
    if (view.target(segment, "PosTrace") == segment.target("PosTrace") &&
        view.target(segment, "NegTrace") == segment.target("NegTrace")) return;
    for (const auto& collection : view.children(segment, "CenterPoints"))
        for (const auto& center : view.children(collection, "CenterPoint")) {
            validate_pair_point_users(view, center);
            for (const auto& points : view.children(center))
                for (const auto& point : view.children(points)) validate_pair_point_users(view, point);
        }
}

void declare_pair_segment(RecordDefinition& row) {
    for (const std::string side : {"Pos", "Neg"}) {
        const auto target = side + "Trace";
        row.references.push_back({target, {"PcbTrace"}, "Board", false,
            SelectionScope{false, {}, side + "Net", {"Traces"}, "Trace", false, 2}});
        row.computed.push_back({target + "Index", Calculation::reference_ordinal, target, "Index", 0, std::int64_t{-1}});
    }
    for (const std::string end : {"Start", "End"}) {
        row.references.push_back({end, {"PcbPairedPad", "PcbPairCenter"}, "Board", false, {}, validate_segment_end});
        row.computed.push_back({end + "Point", Calculation::reference_ordinal, end, "Index", 0, std::int64_t{-1}});
        row.computed.push_back({end + "Segment", Calculation::function, end, {}, 0, std::int64_t{-1}, segment_end_ordinal});
    }
    row.validate = validate_segment_edit;
}

void declare_pair_center(RecordDefinition& row) {
    declare_trace_point(row);
    row.reference_inputs.push_back("Type");
    for (const std::string side : {"Pos", "Neg"}) for (const std::string end : {"Start", "End"}) {
        const auto target = side + end + "Point";
        row.references.push_back({target, {"PcbTracePoint"}, "Board", false,
            SelectionScope{false, "PcbPairSegment", side + "Trace", {"Points"}, "Point"}});
        row.computed.push_back({side + "Trace_" + end + "Point", Calculation::reference_ordinal, target,
            "Index", 0, std::int64_t{-1}});
        row.computed.push_back({"Unresolved" + target + "Index", Calculation::reference_selector, target,
            "Index", 0, Null{}});
    }
}

void validate_trace_endpoint(const ValidationView& view, const Record& trace, const Record& target) {
    const auto parent = [&](const Record& row) { return view.parent(row); };
    const auto net = trace_net_in(view, trace);
    const auto board = owner_above(net, 2, parent);
    if (!net || !board || board->type() != "Board" || !view.boolean(*net, "Enabled"))
        throw ReferenceError("trace requires an enabled PCB net");
    std::optional<Record> target_net;
    if (target.type() == "PcbPad") {
        require_placed_pad(view, target);
        target_net = pad_net_in(view, target);
    } else if (target.type() == "PcbTracePoint") {
        if (const auto owner = owner_above(target, 2, parent)) target_net = trace_net_in(view, *owner);
    } else {
        const bool center = target.type() == "PcbPairCenter";
        const auto pair = owner_above(target, center ? 4 : 6, parent);
        if (pair && pair->type() == "PcbDifferentialPair") {
            if (center) {
                if (net == view.target(*pair, "PosNet") || net == view.target(*pair, "NegNet")) return;
            } else target_net = view.target(*pair, view.kind(target) == "PosPoint" ? "PosNet" : "NegNet");
        }
    }
    if (net != target_net) throw ReferenceError("trace endpoint and target must belong to the same net");
}

Value trace_endpoint_value(const Record& trace, const ComputedField& field) {
    const auto target = trace.target(field.source);
    const auto parent = [](const Record& row) { return row.parent(); };
    const auto ordinal = [](const std::optional<Record>& row) { return row ? std::int64_t(row->ordinal()) : -1; };
    std::u16string_view mode = u"Free";
    std::int64_t object = -1, member = -1, point = -1;
    if (target) {
        if (target->type() == "PcbPad") {
            mode = u"Pad";
            object = ordinal(owner_above(target, 3, parent));
            member = ordinal(target) + 1;
        } else if (target->type() == "PcbTracePoint") {
            const auto owner = owner_above(target, 2, parent);
            const bool ordinary = owner && owner->type() == "PcbTrace";
            mode = ordinary ? u"Trace" : u"Separate Trace";
            if (ordinary) object = ordinal(owner_above(owner, 2, parent));
            member = ordinal(owner);
            point = ordinal(target);
        } else {
            mode = u"Segment";
            const bool center = target->type() == "PcbPairCenter";
            const auto middle = center ? target : owner_above(target, 2, parent);
            object = ordinal(owner_above(middle, 2, parent));
            member = ordinal(middle);
            if (!center) point = ordinal(target);
        }
    }
    if (field.property == "Connected") return std::u16string(mode);
    if (field.property == "Object") return object;
    return field.property == "SubObject" ? member : point;
}

void declare_trace(RecordDefinition& row) {
    declare_board_group(row);
    if (row.name == "PcbSeparateTrace") {
        row.references.push_back({"NetTrace", {"PcbTrace"}, "Board", false, {}, validate_trace_peer});
        ordinal_view(row, "TraceId", "NetTrace");
    } else {
        row.computed.push_back({"SeparateTrace", Calculation::function, {}, {}, 0, Null{}, trace_peer});
        row.computed.push_back({"PairSeparateTrace", Calculation::function, {}, {}, 0, std::int64_t{-1}, trace_peer});
    }
    for (const std::string suffix : {"1", "2"}) {
        const auto target = "Target" + suffix;
        row.references.push_back({target, {"PcbPad", "PcbTracePoint", "PcbPairCenter", "PcbPairSidePoint"},
                                  "Board", false, {}, validate_trace_endpoint});
        for (const auto* property : {"Connected", "Object", "SubObject", "Point"})
            row.computed.push_back({property + suffix, Calculation::function, target, property, 0,
                property == std::string_view{"Connected"} ? Value{std::u16string{u"Free"}} : Value{std::int64_t{-1}},
                trace_endpoint_value});
    }
}

void validate_pair_net_change(const ValidationView& view, const Record& pair) {
    if (view.target(pair, "PosNet") == pair.target("PosNet") && view.target(pair, "NegNet") == pair.target("NegNet"))
        return;
    auto pending = view.children(pair);
    while (!pending.empty()) {
        const auto row = std::move(pending.back());
        pending.pop_back();
        if (row.type() == "PcbSeparateTrace")
            for (const auto* field : {"Target1", "Target2", "NetTrace"})
                if (const auto target = view.target(row, field)) {
                    if (target->type() == "PcbTrace") validate_trace_peer(view, row, *target);
                    else validate_trace_endpoint(view, row, *target);
                }
        if (row.type() == "PcbPairedPad") {
            if (const auto pad = view.target(row, "PosPad")) validate_paired_pad<true>(view, row, *pad);
            if (const auto pad = view.target(row, "NegPad")) validate_paired_pad<false>(view, row, *pad);
        }
        for (const auto& use : view.incoming(row))
            if (trace_endpoint_use(use)) validate_trace_endpoint(view, use.source, row);
        for (auto& child : view.children(row)) pending.push_back(std::move(child));
    }
}

void declare_pair(RecordDefinition& row) {
    row.reference_inputs.push_back("Enabled");
    board_reference(row, "Class", "PcbNetClass", "NetClasses", "NetClass");
    ordinal_view(row, "NetClass", "Class");
    board_reference(row, "PosNet", "PcbNet", "Nets", "Net", validate_enabled_net);
    board_reference(row, "NegNet", "PcbNet", "Nets", "Net", validate_enabled_net);
    ordinal_view(row, "PosNetIndex", "PosNet");
    ordinal_view(row, "NegNetIndex", "NegNet");
    row.validate = validate_pair_net_change;
}

void validate_drawing_layer(const ValidationView& view, const Record& drawing, const Record& layer) {
    const auto family = view.integer(drawing, "Layer");
    if ((family != 3 || layer.type() != "PcbCopperLayer") && (family != 15 || layer.type() != "PcbNonSignalLayer"))
        throw ReferenceError("drawing layer must match its PCB layer family");
}

Value drawing_layer_id(const Record& drawing, const ComputedField&) {
    if (const auto layer = drawing.target("LayerTarget")) return static_cast<std::int64_t>(layer->ordinal());
    const auto family = std::get<std::int64_t>(drawing.get("Layer", std::int64_t{0}));
    return std::int64_t{family == 3 || family == 15 ? -1 : 0};
}

void declare_board_graphic(RecordDefinition& row) {
    declare_board_group(row);
    board_reference(row, "Net", "PcbNet", "Nets", "Net", validate_enabled_net);
    ordinal_view(row, "NetNumber", "Net");
    ordinal_view(row, "NetId", "Net");
}

void declare_board_drawing(RecordDefinition& row) {
    declare_board_graphic(row);
    row.references.push_back({"LayerTarget", {"PcbCopperLayer", "PcbNonSignalLayer"}, "Board", false, {}, validate_drawing_layer});
    row.computed.push_back({"LayId", Calculation::function, "LayerTarget", {}, 0, std::int64_t{0}, drawing_layer_id});
    row.reference_inputs.push_back("Layer");
    row.reference_inputs.push_back("Type");
    row.reference_inputs.push_back("Enabled");
}

void declare_document_layer(RecordDefinition& row) {
    declare_board_group(row);
    board_reference(row, "NonSignalLayer", "PcbNonSignalLayer", "NonSignals", "NonSignal");
    ordinal_view(row, "NonSignal", "NonSignalLayer");
    if (row.name == "PcbTable") row.reference_inputs.push_back("Enabled");
}

void declare_board_dimension(RecordDefinition& row) {
    declare_document_layer(row);
    declare_board_dimension_attachments(row);
}

void declare_pcb_trace_points(RecordDefinition& row) {
    row.validate = [](const ValidationView& view, const Record& points) {
        validate_radius_trace_boundary(view, points);
        validate_unavailable_check_scope(view, points);
    };
}

void declare_guarded_check_scope(RecordDefinition& row) {
    row.validate = validate_unavailable_check_scope;
}

void declare_check_eligibility(RecordDefinition& row) {
    row.reference_inputs.push_back(row.name == "PcbNetClass" ? "CheckLength" : "Enabled");
}

void declare_pcb_points(RecordDefinition& row) {
    row.validate = validate_dimension_vertex_collection;
}

void declare_local_attachment_target(RecordDefinition& row) {
    row.reference_inputs.push_back(row.name == "Hole" ? "Enabled" : "Type");
}

void declare_assembly_exclusion(RecordDefinition& row) {
    board_reference(row, "Variant", "PcbAssemblyVariant", "AssemblyVariants", "AssemblyVariant");
    ordinal_view(row, "Index", "Variant");
    row.computed.push_back({"UnresolvedIndex", Calculation::reference_selector, "Variant", "Index", 0, Null{}});
}

void declare_table_update(RecordDefinition& row) {
    board_reference(row, "Variant", "PcbAssemblyVariant", "AssemblyVariants", "AssemblyVariant");
    row.computed.push_back({"AssemblyVariant", Calculation::function, {}, {}, 0, std::int64_t{0},
        [](const Record& update, const ComputedField&) -> Value {
            const auto selected = update.get("Variant");
            if (const auto target = std::get_if<Record>(&selected)) return std::int64_t(target->ordinal());
            if (const auto key = std::get_if<UnresolvedReference>(&selected); key && !key->selector.empty())
                return key->selector.front().value;
            const auto board = owner_above(update, 3, [](const Record& record) { return record.parent(); });
            const auto has_variants = board && board->child_count("AssemblyVariants")
                && board->child("AssemblyVariants").child_count("AssemblyVariant");
            return std::int64_t{has_variants ? -1 : 0};
        }});
    row.computed.push_back({"UnresolvedAssemblyVariant", Calculation::reference_selector, "Variant", "Index", 0, Null{}});
}

void declare_table_component(RecordDefinition& row) {
    board_reference(row, "Component", "PcbComponent", "Components", "Component",
        [](const ValidationView& view, const Record& member, const Record& component) {
            const auto table = owner_above(member, 3, [&](const Record& record) { return view.parent(record); });
            if (!table || table->type() != "PcbTable" || !view.boolean(*table, "Enabled") || !view.boolean(component, "Enabled"))
                throw ReferenceError("table row requires an enabled table and component in its own PCB");
        });
    ordinal_view(row, "ComponentIndex", "Component");
    row.computed.push_back({"UnresolvedComponentIndex", Calculation::reference_selector, "Component", "Index", 0, Null{}});
}

void declare_copper_pour(RecordDefinition& row) {
    row.reference_inputs.push_back("Enabled");
    declare_board_graphic(row);
    board_reference(row, "Layer", "PcbCopperLayer", "Layers", "Layer");
    ordinal_view(row, "Lay", "Layer");
}

void declare_fill_region(RecordDefinition& row) {
    row.references.push_back({"Region", {"PcbPourRegion"}, "PcbPourFill", false,
        SelectionScope{false, "PcbPourFill", {}, {"Regions"}, "Region", true}});
    row.computed.push_back({"RegionId", Calculation::reference_property, "Region", "Number", 0, std::int64_t{-1}});
}

void declare_region_number(RecordDefinition& row) {
    row.validate = [](const ValidationView& view, const Record& region) {
        const auto number = view.integer(region, "Number");
        if (number < 0) throw std::invalid_argument("PCB pour region number must be nonnegative");
        if (const auto collection = view.parent(region))
            for (const auto& other : view.children(*collection, "Region"))
                if (other != region && view.integer(other, "Number") == number)
                    throw std::invalid_argument("PCB pour region numbers must be unique within a fill");
    };
}

void declare_grid_position(RecordDefinition& row) {
    for (const auto name : {"Column", "Row"})
        row.computed.push_back({name, Calculation::function, {}, {}, 0, Null{}, grid_cell_position});
}

void declare_pcb_title_cell(RecordDefinition& row) {
    declare_grid_position(row);
    row.references.push_back({"Field", {"TitleField"}, "PcbTitleBlock", false,
        SelectionScope{false, "PcbTitleBlock", {}, {"Contents"}, "Content", true}});
    ordinal_view(row, "FieldId", "Field");
}

std::optional<Record> routing_default_row(const ValidationView& view, const Record& settings) {
    const auto board = owner_above(settings, 2, [&](const Record& row) { return view.parent(row); });
    if (!board || board->type() != "Board") return {};
    return class_top_rule(view, *board, view.target(*board, "DefaultClass"));
}

void declare_routing_settings(RecordDefinition& row) {
    row.computed.push_back({"TraceWidth", Calculation::related_property, "PcbClassLayerProperty",
        "Width", 0, Null{}, nullptr, routing_default_row});
    row.computed.push_back({"TraceClearance", Calculation::related_property, "PcbClassLayerProperty",
        "Clearance", 0, Null{}, nullptr, routing_default_row});
}

void declare_error_layer(RecordDefinition& row) {
    board_reference(row, "Layer", "PcbCopperLayer", "Layers", "Layer",
        [](const ValidationView& view, const Record& member, const Record& layer) {
            const auto collection = view.parent(member);
            if (!collection) throw ReferenceError("check layer must belong to its result");
            for (const auto& use : view.incoming(layer))
                if (use.source != member && use.source.type() == "PcbErrorLayer" && view.parent(use.source) == collection)
                    throw ReferenceError("check layer is already included");
        });
    ordinal_view(row, "Index", "Layer");
    row.computed.push_back({"UnresolvedIndex", Calculation::reference_selector, "Layer", "Index", 0, Null{}});
}

void declare_check_result(RecordDefinition& row) {
    board_reference(row, "RuleLayer", "PcbCopperLayer", "Layers", "Layer");
    ordinal_view(row, "RuleLay", "RuleLayer");
    board_reference(row, "NetClass1", "PcbNetClass", "NetClasses", "NetClass");
    board_reference(row, "NetClass2", "PcbNetClass", "NetClasses", "NetClass");
    ordinal_view(row, "ObjectNetClass1", "NetClass1");
    ordinal_view(row, "ObjectNetClass2", "NetClass2");
    row.computed.push_back({"UnresolvedRuleLay", Calculation::reference_selector, "RuleLayer", "Index", 0, Null{}});
    for (const std::string suffix : {"1", "2"})
        row.computed.push_back({"UnresolvedObjectNetClass" + suffix, Calculation::reference_selector, "NetClass" + suffix,
            "Index", 0, Null{}});
    declare_check_targets(row);
}

#include "generated/pcb_preamble.inc"

int begin_dip(std::span<const std::uint8_t> bytes, wire::Reader& input) {
    const auto header = require_binary_header(bytes, Format::dip);
    const auto version = *header.version;
    if (!std::ranges::binary_search(dip_input_versions, version))
        throw UnsupportedFileError("unsupported PCB binary revision", "pcb", "dip", version, "version");
    (void)input.take(header.body_offset);
    return version;
}

std::shared_ptr<const Schema> board_schema() {
    static const auto schema = std::make_shared<const Schema>(pcb_preamble_definitions());
    return schema;
}

} // namespace

void report_pcb_net_routing_copy(const Diagnostics& diagnostics, std::string_view format, const Record& net,
        const PcbNetRoutingCopy& saved) {
    if (!diagnostics.report) return;
    std::vector<std::string> paths;
    for (const auto& [field, value] : {std::pair{"Width", saved.width}, {"Clearance", saved.clearance}}) {
        if (value && *value != net.number(field)) paths.push_back(net.path() + "/" + field);
    }
    if (!paths.empty()) diagnostics.report->notices.push_back({"pcb-net-class-routing-copy", std::string(format),
        "Restored saved routing values on the net from class and board rules.", std::move(paths),
        "Edit the routing rules or class assignment to change these values.", Severity::info, Operation::import_,
        diagnostics.file, diagnostics.label});
}

RecordInit pcb_import_prototype(std::string_view type) {
    if (type == "LibraryPin") return {"LibraryPin", {{"NameFontMono", false}}, {}};
    if (type == "PcbTracePoint")
        return {std::string(type), {{"PairNecked", false}, {"Meander", std::int64_t{0}}, {"MeanderAngle", 0.}}, {}};
    if (type == "PcbPattern") {
        auto result = pattern_import_prototype("Pattern");
        std::erase_if(result.values, [](const auto& field) { return field.name == "Verification"; });
        return {std::string(type), std::move(result.values), {}};
    }
    if (type == "PcbPad") {
        auto result = pattern_import_prototype("LibraryPad");
        result.values.push_back({"Group", std::int64_t{-1}});
        return {std::string(type), std::move(result.values), {}};
    }
    if (type == "Pattern" || type == "LibraryPad") {
        auto result = pattern_import_prototype(type);
        std::erase_if(result.values, [](const auto& field) { return field.name == "Verification" || field.name == "Group"; });
        return result;
    }
    if (type == "Model3D" || type == "PadTerminal") return pattern_import_prototype(type);
    if (type == "PcbDrcClearanceDetails") {
        RecordInit result{std::string(type), {}, {}};
        for (const auto& group : drc_clearance_columns) for (const auto name : group) if (!name.empty())
            result.values.push_back({std::string(name), -1.});
        return result;
    }
    return {std::string(type), {}, {}};
}

DipInput::DipInput(std::span<const std::uint8_t> bytes)
    : input_(bytes), version_(begin_dip(bytes, input_)), rows_(board_schema(), pcb_import_prototype) {}

std::u16string DipInput::text() {
    return unicode_text() ? input_.text() : wire::decode_windows_1252(input_.ansi_bytes(3));
}

DipPreamble DipInput::preamble() {
    const auto scale = std::clamp(input_.number(), .01, 1000.) * 100.;
    const auto x = integer(), y = integer();
    const auto document = rows_.append("PcbDocument", {}, {}, {{"Units", u"mm"}, {"Scale", scale},
        {"Xpos", static_cast<double>(x)}, {"Ypos", static_cast<double>(y)}});
    const auto board = rows_.append("Board", document, "Board", {{"RelSchem", text()}});
    outline(board);
    rows_.update("Board", board, {{"Locked", input_.boolean()}, {"Toplock", input_.boolean()}, {"Bottomlock", input_.boolean()}});
    auto layers = copper_layers(board);
    const auto pictures = input_.count("legacy picture companions");
    const std::array markings{integer(), integer(), integer(), integer()};
    rows_.update("Board", board, {{"CompFontSize", static_cast<double>(integer())}, {"CompFontName", text()},
        {"OriginX", input_.number()}, {"OriginY", input_.number()}, {"PatternFontVector", input_.boolean()},
        {"PatternFontWidth", input_.number()}, {"PatternFontScale", input_.number()}, {"AssyObjSilk", input_.boolean()},
        {"AssyObjBorders", input_.boolean()}, {"AssyObjMarking", input_.boolean()}, {"AssyObjBoard", input_.boolean()},
        {"AssyObjPads", input_.boolean()}, {"UserField1", text()}, {"UserField2", text()}, {"LockNetStructure", input_.boolean()}});
    DipPreamble state{document, board, std::move(layers), {}, pictures, markings};
    hierarchy(state);
    routing_rules(state);
    state.component_count = input_.count("components");
    return state;
}

void DipInput::outline(LibraryImport::Node board) {
    const auto enabled = input_.boolean();
    for (int i = 0; i != 4; ++i) (void)input_.number(); // Recalculate extents from ordered outline points.
    const auto outline = rows_.append("PcbOutlinePoints", board, "Points");
    for (auto count = input_.count("board outline points"); count; --count)
        (void)rows_.append("PcbOutlinePoint", outline, "pt",
            {{"X", input_.number()}, {"Y", input_.number()}, {"Arc", input_.boolean()}});
    rows_.update("Board", board, {{"Enabled", enabled}, {"PanelExclude", input_.boolean()},
        {"PanelX", integer()}, {"PanelY", integer()}, {"PanelDX", input_.number()}, {"PanelDY", input_.number()}});
    const bool rails = version_ > 31;
    rows_.update("Board", board, {{"RailShow", rails && input_.boolean()},
        {"RailLeft", rails ? input_.number() : 0.}, {"RailRight", rails ? input_.number() : 0.},
        {"RailTop", rails ? input_.number() : 0.}, {"RailBottom", rails ? input_.number() : 0.}});
}

std::vector<DipLayerSelection> DipInput::copper_layers(LibraryImport::Node board) {
    const auto layers = rows_.append("PcbCopperLayers", board, "Layers");
    std::vector<DipLayerSelection> selections;
    for (auto count = input_.count("copper layers"); count; --count) {
        const auto enabled = input_.boolean();
        const auto key = integer(), shade = color();
        auto name = text();
        const auto type = integer(), hole_type = integer(), net = integer();
        auto layer = rows_.append("PcbCopperLayer", layers, "Layer", {{"Name", std::move(name)}, {"Enabled", enabled},
            {"Color", shade}, {"Type", type}, {"HoleType", hole_type}, {"HoleRing", input_.number()}, {"Locked", input_.boolean()}});
        selections.push_back({layer, key, net});
    }
    return selections;
}

void DipInput::hierarchy(DipPreamble& state) {
    const auto layers = rows_.append("PcbNonSignalLayers", state.board, "NonSignals");
    const auto sheets = rows_.append("SchematicHierarchySheets", state.board, "HierarchySheets");
    if (version_ <= 32) return;
    for (auto count = input_.count("non-signal layers"); count; --count) {
        auto name = text();
        const auto shade = color(), key = integer();
        const auto row = rows_.append("PcbNonSignalLayer", layers, "NonSignal",
            {{"Name", std::move(name)}, {"Color", shade}, {"Side", integer()}});
        state.non_signals.emplace_back(key, row);
    }
    for (auto count = input_.count("hierarchy sheets"); count; --count) {
        const auto sheet = rows_.append("SchematicHierarchySheet", sheets, "HSheet", {{"Name", text()}, {"Number", integer()}});
        const auto blocks = rows_.append("SchematicHierarchyBlocks", sheet, "UpdateIds");
        for (auto pending = input_.count("hierarchy blocks"); pending; --pending) {
            const auto id = integer();
            const auto block = rows_.append("SchematicHierarchyBlock", blocks, "UId", {{"Id", id}, {"Name", text()}});
            index_pcb_hierarchy_block(state.hierarchy_blocks, id, block);
        }
    }
}

void DipInput::routing_rules(DipPreamble& state) {
    const auto vias = rows_.append("PcbViaStyles", state.board, "ViaStyles");
    for (auto count = input_.count("via styles"); count; --count) {
        auto name = text();
        const auto through = input_.boolean();
        const auto via = rows_.append("PcbViaStyle", vias, "ViaStyle",
            {{"Name", std::move(name)}, {"Size", input_.number()}, {"HoleSize", input_.number()}});
        auto first = integer(), last = integer();
        if (!through) {
            last = std::min(last, static_cast<std::int64_t>(state.layers.size()) - 1);
            first = std::min(first, last - 1);
            if (first < 0) throw wire::ReadError(input_.position(), "via span does not identify two copper layers");
            rows_.resolve(via, "SpanFrom", state.layers[static_cast<std::size_t>(first)].layer);
            rows_.resolve(via, "SpanTo", state.layers[static_cast<std::size_t>(last)].layer);
        }
        state.vias.push_back(via);
    }
    const auto classes = rows_.append("PcbNetClasses", state.board, "NetClasses");
    for (auto count = input_.count("net classes"); count; --count) {
        const auto net_class = rows_.append("PcbNetClass", classes, "NetClass", {{"Name", text()}, {"Type", integer()},
            {"AllLayers", input_.boolean()}, {"CheckLength", input_.boolean()}, {"AllVias", input_.boolean()},
            {"PerformDRC", input_.boolean()}});
        const auto properties = rows_.append("PcbClassLayerProperties", net_class, "LayProperties");
        const auto saved_count = input_.count("class layer properties");
        layer_properties(properties, state, saved_count, rows_.boolean("PcbNetClass", net_class, "AllLayers"));

        const auto minimum = input_.number(), maximum = input_.number();
        if (version_ < 43) {
            const auto default_length = [&](std::string_view name) {
                return rows_.definition("PcbNetClass", name).default_value.value();
            };
            const bool fixed = maximum > .0001;
            rows_.update("PcbNetClass", net_class, {
                {"LengthDelta", fixed ? Value{std::abs(maximum - minimum)} : default_length("LengthDelta")},
                {"FixedLength", fixed ? Value{(minimum + maximum) / 2.} : default_length("FixedLength")}});
        }
        if (version_ < 40) rows_.update("PcbNetClass", net_class, {{"Phase", 6.}, {"Phase_ErrorLength", 15.}});

        const auto allowed = rows_.append("PcbAllowedVias", net_class, "AllowedVias");
        for (auto choices = input_.count("allowed via styles"); choices; --choices) {
            const auto index = integer();
            if (index < 0 || static_cast<std::uint64_t>(index) >= state.vias.size())
                throw wire::ReadError(input_.position(), "allowed via style is outside the saved style list");
            const auto choice = rows_.append("PcbAllowedVia", allowed, "ViaStyle");
            rows_.resolve(choice, "Via", state.vias[static_cast<std::size_t>(index)]);
        }
        rows_.update("PcbNetClass", net_class, {{"RoutePriority", input_.boolean()}, {"RouteMaxVias", input_.boolean()},
            {"RouteMaxIncorrectWay", input_.boolean()}, {"RouteAllLayers", input_.boolean()},
            {"PriorityValue", integer()}, {"MaxViasValue", integer()}, {"MaxIncorrectWayValue", input_.number()},
            {"MaxUncoupledLength", input_.number()}, {"Tolerance", input_.number()}});
        const auto route_layers = rows_.append("PcbRouteLayers", net_class, "RouteLayers");
        const auto flags = input_.count("routing layer flags");
        if (flags > state.layers.size())
            throw wire::ReadError(input_.position(), "routing layer flags exceed the saved copper stack");
        for (std::uint32_t i = 0; i < flags; ++i) {
            const auto flag = rows_.append("PcbRouteLayer", route_layers, "Item", {{"Enabled", input_.boolean()}});
            rows_.resolve(flag, "Layer", state.layers[i].layer);
        }
        rows_.update("PcbNetClass", net_class, {{"HiddenID", integer()}});
        state.classes.push_back({net_class, saved_count});
    }
    if (!state.classes.empty()) rows_.resolve(state.board, "DefaultClass", state.classes.front().net_class);
    class_clearances(state);
}

void DipInput::layer_properties(LibraryImport::Node properties, const DipPreamble& state, std::uint32_t count, bool uniform) {
    if (!uniform && count > state.layers.size())
        throw wire::ReadError(input_.position(), "class layer properties exceed the saved copper stack");
    for (std::uint32_t i = 0; i < count; ++i) {
        if (uniform && i != 0) {
            (void)input_.take(25 * wire::number_bytes);
            continue; // The other uniform rows are inactive compatibility copies.
        }
        const auto layer = rows_.append("PcbClassLayerProperty", properties, "LayProperty", {{"Width", input_.number()},
            {"MinWidth", input_.number()}, {"MaxWidth", input_.number()}, {"Clearance", input_.number()},
            {"DifClearance", input_.number()}});
        if (!uniform) rows_.resolve(layer, "Layer", state.layers[i].layer);
        if (version_ < 40) rows_.update("PcbClassLayerProperty", layer,
            {{"Neck_Width", -1.}, {"Neck_DifClearance", -1.}, {"Neck_MaxLength", 0.}});
        std::vector<NamedValue> details;
        details.reserve(14);
        for (const auto& line : class_clearance_columns) for (const auto name : line) {
            const auto value = input_.number();
            if (!name.empty()) details.push_back({std::string(name), value});
        }
        (void)rows_.append("PcbClassClearanceDetails", layer, "ClearanceDetails", details);
    }
}

void DipInput::class_clearances(const DipPreamble& state) {
    rows_.update("Board", state.board, {{"ClassToClass", input_.boolean()}});
    const auto matrix = rows_.append("PcbClassClearances", state.board, "ClassClearances");
    const auto row_count = input_.count("class clearance rows");
    for (std::uint32_t first = 0; first < row_count; ++first) {
        const auto column_count = input_.count("class clearance columns");
        for (std::uint32_t second = 0; second < column_count; ++second) {
            const auto uniform = input_.boolean();
            const auto count = input_.count("class clearances");
            if (first >= state.classes.size() || second > first) {
                (void)input_.take(static_cast<std::size_t>(count) * wire::number_bytes);
                continue;
            }
            if (!uniform && count > state.layers.size())
                throw wire::ReadError(input_.position(), "class clearance layer values exceed the saved copper stack");
            const auto cell = rows_.append("PcbClassClearance", matrix, "Cell", {{"AllLayers", uniform}});
            rows_.resolve(cell, "Class1", state.classes[first].net_class);
            rows_.resolve(cell, "Class2", state.classes[second].net_class);
            if (uniform) {
                const auto value = count ? input_.number() : -1.;
                rows_.update("PcbClassClearance", cell, {{"Clearance", value == -1. ? Value{Null{}} : Value{value}}});
                if (count > 1) (void)input_.take(static_cast<std::size_t>(count - 1) * wire::number_bytes);
            } else {
                const auto layers = rows_.append("PcbLayerClearances", cell, "LayerClearances");
                for (std::uint32_t i = 0; i < count; ++i) {
                    const auto value = input_.number();
                    const auto layer = rows_.append("PcbLayerClearance", layers, "LayerClearance",
                        {{"Clearance", value == -1. ? Value{Null{}} : Value{value}}});
                    rows_.resolve(layer, "Layer", state.layers[i].layer);
                }
            }
        }
    }
}

} // namespace diptrace::detail

namespace diptrace::pcb {
std::shared_ptr<const Schema> schema() { return detail::board_schema(); }
std::span<const int> dip_read_versions() noexcept { return detail::dip_input_versions; }
} // namespace diptrace::pcb
