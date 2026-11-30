#include "schematic_dch_input.hpp"
#include "schematic_schema.hpp"
#include "schematic_symbol_import.hpp"

#include <diptrace/validation.hpp>

#include <algorithm>
#include <array>

namespace diptrace::detail {
namespace {
constexpr std::int64_t name_label = 1, reference_label = 2;
constexpr std::array<std::string_view, 6> component_fields{
    "Name", "RefDes", "Value", "PartName", "Manufacturer", "Datasheet"};

std::string_view component_field(std::int64_t kind) {
    return kind >= 1 && kind <= static_cast<std::int64_t>(component_fields.size()) ? component_fields[kind - 1] : std::string_view{};
}

struct Caption {
    Record part;
    Record owner;
    std::int64_t kind;
};

std::optional<Caption> caption(const ValidationView& view, const Record& drawing) {
    if (drawing.type() != "SymbolDrawing" || !view.boolean(drawing, "Enabled") || view.integer(drawing, "Type") != 10)
        return {};
    const auto drawings = view.parent(drawing);
    const auto part = drawings ? view.parent(*drawings) : std::nullopt;
    if (!part || part->type() != "Part" || !view.boolean(*part, "Enabled")) return {};
    const auto components = view.parent(*part);
    const auto owner = components ? view.parent(*components) : std::nullopt;
    if (!owner || owner->type() != "Schematic" || view.kind(*components) != "Components") return {};
    return Caption{*part, *owner, view.integer(drawing, "FontType")};
}

std::u16string text(const ValidationView& view, const Record& row, std::string_view field) {
    return view.has(row, field) ? std::get<std::u16string>(view.get(row, field)) : std::u16string{};
}

struct Suffix {
    bool requested = false;
    std::u16string text;
};

Suffix suffix(const ValidationView& view, const Caption& binding) {
    const bool named = binding.kind == name_label;
    const auto suffix_choice = [&](const Record& source, std::string_view name) {
        return std::get<std::int64_t>(std::get<Tuple>(view.get(source, name))[1]);
    };
    auto choice = suffix_choice(binding.part, named ? "ShowName" : "ShowRefDes");
    if (!choice) choice = suffix_choice(binding.owner, named ? "ShowName_Global" : "ShowRefDes_Global");
    if (!choice) choice = named ? 2 : 1;
    if (choice != 1) return {};
    if (!view.boolean(binding.part, "AllowParts")) return {true, {}};
    auto value = text(view, binding.part, named ? "PartName" : "PartDescriptor");
    if (value.find_first_not_of(u' ') == std::u16string::npos) value.clear();
    return {true, std::move(value)};
}

std::optional<Value> show_part(const ValidationView& view, const Record& drawing) {
    const auto binding = caption(view, drawing);
    if (!binding || (binding->kind != name_label && binding->kind != reference_label)) return {};
    const auto current = suffix(view, *binding);
    return Value{view.boolean(drawing, "MarkingGenerated") ? !current.text.empty() : current.requested};
}

std::optional<Value> caption_line(const ValidationView& view, const Record& line) {
    const auto lines = view.parent(line);
    const auto drawing = lines ? view.parent(*lines) : std::nullopt;
    if (!drawing) return {};
    const auto binding = caption(view, *drawing);
    if (!binding) return {};
    const auto field = component_field(binding->kind);
    if (!field.empty()) {
        auto output = text(view, binding->part, field);
        if (binding->kind == name_label || binding->kind == reference_label) {
            const auto ending = suffix(view, *binding);
            if (!ending.text.empty()) {
                if (binding->kind == name_label) output.append(u" (").append(ending.text).append(u")");
                else output.append(u".").append(ending.text);
            }
        }
        return Value{std::move(output)};
    }
    if (binding->kind >= first_symbol_user_field) {
        auto reference = view.get(*drawing, "UserField");
        if (const auto* user = std::get_if<Record>(&reference)) return Value{text(view, *user, "Value")};
    }
    return {};
}

void validate_caption_lines(const ValidationView& view, const Record& lines) {
    const auto drawing = view.parent(lines);
    if (!drawing) return;
    const auto binding = caption(view, *drawing);
    if (binding && (!component_field(binding->kind).empty() || std::holds_alternative<Record>(view.get(*drawing, "UserField")))
            && view.children(lines, "pt").size() > 1)
        throw ReferenceError("a bound caption uses one line; remove extra literal lines before binding");
}

void collect_caption(const ValidationView& view, const Record& drawing, std::vector<Record>& fields) {
    fields.push_back(drawing);
    for (const auto& lines : view.children(drawing, "TextLine")) {
        validate_caption_lines(view, lines);
        for (auto& line : view.children(lines, "pt")) fields.push_back(std::move(line));
    }
}

void drawing_text_dependents(const ValidationView& view, const Record& drawing, std::span<const NamedValue> edits,
                             std::vector<Record>& fields) {
    if (std::ranges::any_of(edits, [](const auto& item) {
            return item.name == "Enabled" || item.name == "Type" || item.name == "UserField";
        })) collect_caption(view, drawing, fields);
}

void placed_text_dependents(const ValidationView& view, const Record& part, std::span<const NamedValue> edits,
                            std::vector<Record>& fields) {
    if (std::ranges::any_of(edits, [](const auto& item) { return item.name == "HierarchyPage"; })) fields.push_back(part);
    if (std::ranges::none_of(edits, [](const auto& item) { return item.name == "Enabled"; })) return;
    for (const auto& drawings : view.children(part, "Shapes"))
        for (const auto& drawing : view.children(drawings, "Shape")) collect_caption(view, drawing, fields);
}
}

void declare_symbol_caption(RecordDefinition& row) {
    row.references.push_back({"UserField", {"ComponentUserField"}, {}, false,
        SelectionScope{false, {}, {}, {"UserFields"}, "UserField", true, 2}, nullptr,
        IndexedChoice{"FontType", first_symbol_user_field, 0}});
    row.projections.push_back({"ShowPart", show_part});
    row.projection_dependents = drawing_text_dependents;
}

void declare_symbol_text_line(RecordDefinition& row) {
    row.projections.push_back({"Text", caption_line});
}
void declare_symbol_text_lines(RecordDefinition& row) {
    row.validate = validate_caption_lines;
}
void declare_placed_symbol_text(RecordDefinition& row) {
    row.projection_dependents = placed_text_dependents;
}

void normalize_schematic_marking_defaults(LibraryImport& rows, LibraryImport::Node schematic) {
    for (const auto& [field, fallback] : {std::pair{"ShowName_Global", std::int64_t{2}}, {"ShowRefDes_Global", std::int64_t{1}}}) {
        auto choice = std::get<Tuple>(rows.get("Schematic", schematic, field));
        if (std::get<std::int64_t>(choice[1]) != 0) continue;
        choice[1] = fallback;
        rows.update("Schematic", schematic, {{field, std::move(choice)}});
    }
}

void normalize_placed_caption_text(LibraryImport& rows, LibraryImport::Node part) {
    if (!rows.boolean("Part", part, "Enabled")) return;
    auto& output = rows.assembler();
    const auto text_field = rows.field("TextLine", "Text");
    const auto suffix_field = rows.field("SymbolDrawing", "ShowPart");
    const auto users = rows.children(*rows.child(part, "UserFields"), "UserField").size();
    for (const auto drawing : rows.children(*rows.child(part, "Shapes"), "Shape")) {
        if (!rows.boolean("SymbolDrawing", drawing, "Enabled") || rows.integer("SymbolDrawing", drawing, "Type") != 10) continue;
        const auto kind = rows.integer("SymbolDrawing", drawing, "UserField");
        if (component_field(kind).empty() && (kind < first_symbol_user_field
                || static_cast<std::uint64_t>(kind - first_symbol_user_field) >= users)) continue;
        const auto lines = *rows.child(drawing, "TextLine");
        const auto items = rows.children(lines, "pt");
        if (items.empty()) (void)rows.append("TextLine", lines, "pt");
        else {
            output.remove_optional(items.front(), text_field);
            for (std::size_t i = 1; i != items.size(); ++i) output.erase_leaf(items[i]);
        }
        if (kind == name_label || kind == reference_label) output.remove_optional(drawing, suffix_field);
    }
}

void DchInput::modernize_symbol_text(const DchPreamble& head, std::span<const DchPlacedSymbol> symbols) {
    normalize_schematic_marking_defaults(rows_, head.schematic);
    for (const auto& symbol : symbols) normalize_placed_caption_text(rows_, symbol.part);
}

} // namespace diptrace::detail
