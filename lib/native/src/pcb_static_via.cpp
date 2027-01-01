#include "pcb_static_via.hpp"

#include <diptrace/validation.hpp>

#include <algorithm>

namespace diptrace::detail {
namespace {
constexpr std::string_view pattern_sizes[]{"Width", "Height", "PadWidth", "PadHeight"};
constexpr std::string_view pad_sizes[]{"PadWidth_New", "PadHeight_New"};
constexpr std::string_view pad_drills[]{"PadHole", "PadHoleH"};
constexpr auto pattern_type = "PcbPattern";
constexpr auto pad_type = "PcbPad";

std::optional<Record> ancestor(const ValidationView& view, Record node, unsigned levels) {
    while (levels--) {
        const auto parent = view.parent(node);
        if (!parent) return {};
        node = *parent;
    }
    return node;
}

std::optional<Record> style_for(const ValidationView& view, const Record& pattern) {
    if (view.integer(pattern, "Type") != static_via_type) return {};
    const auto component = view.parent(pattern);
    if (!component || component->type() != "PcbComponent" || !view.boolean(*component, "Enabled")) return {};
    return view.target(*component, "Via");
}

std::optional<Value> pattern_size(const ValidationView& view, const Record& pattern) {
    if (const auto style = style_for(view, pattern)) return view.get(*style, "Size");
    return {};
}

template<bool drill>
std::optional<Value> pad_size(const ValidationView& view, const Record& pad) {
    const auto pattern = ancestor(view, pad, 2);
    if (pattern && pattern->type() == pattern_type)
        if (const auto style = style_for(view, *pattern)) return view.get(*style, drill ? "HoleSize" : "Size");
    return {};
}

void validate_round_pad(const ValidationView& view, const Record& pad) {
    if (view.integer(pad, "PadShape_New") != 0 || view.boolean(pad, "SurfacePad") || view.integer(pad, "PadHoleType") != 0
            || view.number(pad, "PadCorner") != 0. || view.number(pad, "PadShape_X") != 0. || view.number(pad, "PadShape_Y") != 0.)
        throw ReferenceError("a selected static via requires circular copper and drill geometry");
}

void validate_pattern(const ValidationView& view, const Record& pattern) {
    if (!style_for(view, pattern)) {
        for (const auto field : pattern_sizes)
            if (std::holds_alternative<Null>(view.get(pattern, field))) throw ReferenceError("an independent footprint size requires a value");
        return;
    }
    const auto pads = view.children(pattern, "Pads");
    if (pads.size() != 1) throw ReferenceError("a selected static via requires one physical pad");
    const auto members = view.children(pads.front(), "Pad");
    if (members.size() != 1) throw ReferenceError("a selected static via requires one physical pad");
    validate_round_pad(view, members.front());
}

void pattern_dependents(const ValidationView& view, const Record& pattern, std::vector<Record>& result) {
    result.push_back(pattern);
    for (const auto& pads : view.children(pattern, "Pads"))
        for (const auto& pad : view.children(pads, "Pad")) result.push_back(pad);
}

bool changed(std::span<const NamedValue> edits, std::string_view field) {
    return std::ranges::find(edits, field, &NamedValue::name) != edits.end();
}

bool number_matches(const Value& value, double expected) {
    if (const auto real = std::get_if<double>(&value)) return *real == expected;
    if (const auto integer = std::get_if<std::int64_t>(&value)) return static_cast<double>(*integer) == expected;
    return false;
}
} // namespace

void validate_static_via_component(const ValidationView& view, const Record& component) {
    for (const auto& pattern : view.children(component, "Pattern")) validate_pattern(view, pattern);
}

void declare_static_via_component(RecordDefinition& row) {
    row.projection_dependents = [](const ValidationView& view, const Record& component, std::span<const NamedValue> edits,
                                   std::vector<Record>& result) {
        if (!changed(edits, "Via") && !changed(edits, "Enabled")) return;
        for (const auto& pattern : view.children(component, "Pattern"))
            if (view.integer(pattern, "Type") == static_via_type) pattern_dependents(view, pattern, result);
    };
}

void declare_static_via_pattern(RecordDefinition& row) {
    row.validate = validate_pattern;
    for (const auto field : pattern_sizes) row.projections.push_back({std::string(field), pattern_size});
    row.projection_dependents = [](const ValidationView& view, const Record& pattern, std::span<const NamedValue> edits,
                                   std::vector<Record>& result) {
        if (changed(edits, "Type")) pattern_dependents(view, pattern, result);
    };
}

void declare_static_via_pads(RecordDefinition& row) {
    row.validate = [](const ValidationView& view, const Record& pads) {
        const auto pattern = view.parent(pads);
        if (pattern && style_for(view, *pattern) && view.children(pads, "Pad").size() != 1)
            throw ReferenceError("a selected static via requires one physical pad");
    };
}

void declare_static_via_pad(RecordDefinition& row) {
    for (const auto field : pad_sizes) row.projections.push_back({std::string(field), pad_size<false>});
    for (const auto field : pad_drills) row.projections.push_back({std::string(field), pad_size<true>});
    row.computed.push_back({"EffectiveBlindLayers", Calculation::function, {}, {}, 0, Null{},
        [](const Record& pad, const ComputedField&) -> Value {
            const auto pads = pad.parent();
            const auto pattern = pads ? pads->parent() : std::nullopt;
            const auto component = pattern ? pattern->parent() : std::nullopt;
            Tuple result;
            if (component && component->type() == "PcbComponent")
                if (auto layers = static_via_exclusions(*component)) {
                    result.reserve(layers->size());
                    for (auto& layer : *layers) result.emplace_back(std::move(layer));
                    return result;
                }
            if (pad.child_count("BlindLayer")) for (const auto& row : pad.child("BlindLayer").children("Item"))
                if (auto layer = row.target("Layer")) result.emplace_back(std::move(*layer));
            return result;
        }});
}

void validate_static_via_pad(const ValidationView& view, const Record& pad) {
    if (pad_size<false>(view, pad)) validate_round_pad(view, pad);
    else for (const auto field : pad_drills)
        if (std::holds_alternative<Null>(view.get(pad, field))) throw ReferenceError("an independent pad drill requires a value");
}

bool static_via_model_has_settings(LibraryImport& rows, LibraryImport::Node model) {
    static const auto defaults = pattern_import_prototype("Model3D");
    const auto differs = [&](LibraryImport::Node node, const RecordInit& prototype) {
        return std::ranges::any_of(prototype.values, [&](const NamedValue& setting) {
            const auto field = rows.field(prototype.type, setting.name);
            return rows.assembler().has(node, field) && rows.assembler().get(node, field) != setting.value;
        });
    };
    return differs(model, defaults) || std::ranges::any_of(defaults.children, [&](const auto& axis) {
        const auto value = rows.child(model, axis.name);
        return value && differs(*value, axis.record);
    });
}

bool static_via_uses_generated_pad_number(const Record& pad) {
    if (!pad.text("StringNumber").empty()) return false;
    const auto name = pad.text("Name");
    return name.empty() || name == u"1";
}

bool normalize_static_via(LibraryImport& rows, LibraryImport::Node pattern, LibraryImport::Node pad,
        LibraryImport::Node style, std::span<const LibraryImport::Node> layers) {
    const auto size = rows.number("PcbViaStyle", style, "Size"), drill = rows.number("PcbViaStyle", style, "HoleSize");
    const auto first = rows.assembler().target_ordinal(style, rows.field("PcbViaStyle", "SpanFrom"));
    const auto last = rows.assembler().target_ordinal(style, rows.field("PcbViaStyle", "SpanTo"));
    std::vector<std::size_t> excluded;
    if (first && last) for (std::size_t i = 0; i < layers.size(); ++i)
        if (i < *first || i > *last) excluded.push_back(i);

    bool changed_geometry = false;
    std::vector<NamedValue> settings;
    const auto clear = [&](LibraryImport::Node node, std::string_view type, auto fields, double expected) {
        settings.clear();
        for (const auto field : fields) {
            if (!number_matches(rows.get(type, node, field), expected)) changed_geometry = true;
            settings.push_back({std::string(field), Null{}});
        }
        rows.update(type, node, settings);
    };
    clear(pattern, pattern_type, std::span{pattern_sizes}, size);
    clear(pad, pad_type, std::span{pad_sizes}, size);
    clear(pad, pad_type, std::span{pad_drills}, drill);
    if (rows.integer(pad_type, pad, "PadShape_New") != 0 || rows.boolean(pad_type, pad, "SurfacePad")
            || rows.integer(pad_type, pad, "PadHoleType") != 0 || rows.number(pad_type, pad, "PadCorner") != 0.
            || rows.number(pad_type, pad, "PadShape_X") != 0. || rows.number(pad_type, pad, "PadShape_Y") != 0.) changed_geometry = true;
    rows.update(pad_type, pad, {{"PadShape_New", std::int64_t{0}}, {"SurfacePad", false}, {"PadHoleType", std::int64_t{0}},
        {"PadCorner", 0.}, {"PadShape_X", 0.}, {"PadShape_Y", 0.}});

    const auto blind = rows.child(pad, "BlindLayer");
    const auto existing = blind ? rows.children(*blind, "Item") : std::vector<LibraryImport::Node>{};
    const auto layer_field = rows.field("PcbPadLayer", "Layer");
    bool same = existing.size() == excluded.size();
    for (std::size_t i = 0; same && i < existing.size(); ++i)
        same = rows.assembler().target_ordinal(existing[i], layer_field) == excluded[i];
    if (!same) {
        const auto list = blind ? *blind : rows.append("BlindPadLayers", pad, "BlindLayer");
        rows.assembler().erase_closed_subtrees(existing);
        for (const auto index : excluded)
            rows.resolve(rows.append("PcbPadLayer", list, "Item"), "Layer", layers[index]);
    }
    return changed_geometry || !same;
}

std::optional<std::vector<Record>> static_via_exclusions(const Record& component) {
    if (!component.boolean("Enabled") || component.child("Pattern").integer("Type") != static_via_type) return {};
    const auto style = component.target("Via");
    if (!style) return {};
    std::vector<Record> result;
    const auto first = style->target("SpanFrom"), last = style->target("SpanTo");
    if (!first || !last) return result;
    const auto owner = first->parent();
    for (const auto& layer : owner->children("Layer"))
        if (layer.ordinal() < first->ordinal() || layer.ordinal() > last->ordinal()) result.push_back(layer);
    return result;
}

} // namespace diptrace::detail
