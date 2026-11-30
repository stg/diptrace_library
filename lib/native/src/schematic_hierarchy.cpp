#include "schematic_schema.hpp"
#include "schematic_dch_input.hpp"
#include "schematic_symbol_import.hpp"

#include <diptrace/validation.hpp>

#include <algorithm>
#include <unordered_map>

namespace diptrace::detail {
namespace {
bool enabled(const ValidationView& view, const Record& part) { return view.boolean(part, "Enabled"); }

std::optional<Value> linked_page_id(const ValidationView& view, const Record& part) {
    if (view.has(part, "PageHiddenId") && !std::holds_alternative<Null>(view.get(part, "PageHiddenId"))) return {};
    const auto value = view.get(part, "HierarchyPage");
    if (const auto* page = std::get_if<Record>(&value)) return view.get(*page, "PageHiddenId");
    return {};
}

Value connector_selector(const UnresolvedReference& unresolved, std::string_view key) {
    const auto selector = std::ranges::find(unresolved.selector, key, &NamedValue::name);
    if (selector == unresolved.selector.end()) throw ReferenceError("incomplete hierarchy connector selector");
    return selector->value;
}

std::optional<Value> connector_number(const ValidationView& view, const Record& pin) {
    const auto value = view.get(pin, "Connector");
    if (const auto* port = std::get_if<Record>(&value)) return static_cast<std::int64_t>(port->ordinal());
    if (const auto* unresolved = std::get_if<UnresolvedReference>(&value)) return connector_selector(*unresolved, "Index");
    return {};
}

std::optional<Value> connector_signature(const ValidationView& view, const Record& pin) {
    const auto value = view.get(pin, "Connector");
    if (const auto* port = std::get_if<Record>(&value)) return view.get(*port, "RefDes");
    if (const auto* unresolved = std::get_if<UnresolvedReference>(&value)) return connector_selector(*unresolved, "RefDes");
    return {};
}

void require_hierarchy_pin(const ValidationView& view, const Record& pin) {
    const auto pins = view.parent(pin);
    const auto part = pins ? view.parent(*pins) : std::nullopt;
    if (!part || !view.boolean(pin, "Enabled") || !view.boolean(*part, "Enabled") || view.integer(*part, "PartType") != 4)
        throw ReferenceError("a hierarchy connector requires an enabled block pin");
    if (view.integer(pin, "Number") != -1 || !std::holds_alternative<Null>(view.get(pin, "Pad")))
        throw ReferenceError("clear the pin's independent number before binding a hierarchy connector");
}

void validate_connector(const ValidationView& view, const Record& pin, const Record& port) {
    require_hierarchy_pin(view, pin);
    const auto parent = view.parent(port);
    if (!parent || view.kind(*parent) != "Components" || view.integer(port, "PartType") != 3)
        throw ReferenceError("a hierarchy pin requires a placed connector component");
}

void validate_unresolved_connector(const ValidationView& view, const Record& pin) {
    const auto value = view.get(pin, "Connector");
    if (const auto* missing = std::get_if<UnresolvedReference>(&value)) {
        require_hierarchy_pin(view, pin);
        const auto number = connector_selector(*missing, "Index");
        const auto* index = std::get_if<std::int64_t>(&number);
        if (missing->selector.size() != 2 || !index || *index < 0
                || !std::holds_alternative<std::u16string>(connector_selector(*missing, "RefDes")))
            throw ReferenceError("unavailable hierarchy connectors require an index and RefDes");
    }
}

void signature_dependents(const ValidationView&, const Record& pin, std::span<const NamedValue> edits,
                           std::vector<Record>& sources) {
    if (std::ranges::any_of(edits, [](const auto& edit) { return edit.name == "Connector"; })) sources.push_back(pin);
}
} // namespace

void declare_hierarchy_page(RecordDefinition& row) {
    IndexedChoice index{"Number1", 0, -1, false, NamedValue{"PartType", std::int64_t{4}}};
    index.condition = enabled;
    row.references.push_back({"HierarchyPage", {"Page"}, "Schematic", false,
        SelectionScope{false, "Schematic", {}, {"Pages"}, "Page", true}, nullptr, std::move(index)});
    if (row.name == "Part") row.projections.push_back({"PageHiddenId", linked_page_id});
}

void declare_hierarchy_pin(RecordDefinition& row) {
    auto pad = std::ranges::find(row.references, "Pad", &ReferenceDefinition::name);
    pad->indexed->number_projection = connector_number;
    row.references.push_back({"Connector", {"Part"}, "Schematic", false,
        SelectionScope{false, "Schematic", {}, {"Components"}, "Part", true}, validate_connector});
    row.validate = validate_unresolved_connector;
    row.projections.push_back({"StringNumber", connector_signature});
    row.projection_dependents = signature_dependents;
}

void bind_imported_hierarchy_block(LibraryImport& rows, LibraryImport::Node part, bool cached,
        std::span<const LibraryImport::Node> pages, const PlacedPartLookup& lookup) {
    const auto type = cached ? "CachedPart" : "Part";
    if (rows.integer(type, part, "PartType") != 4 || !rows.boolean(type, part, "Enabled")) return;
    const auto page = rows.integer(type, part, "HierarchyPage");
    if (page >= 0 && static_cast<std::uint64_t>(page) < pages.size()) {
        const auto target = pages[static_cast<std::size_t>(page)];
        rows.resolve(part, "HierarchyPage", target);
        if (!cached && rows.integer(type, part, "PageHiddenId") == rows.integer("Page", target, "PageHiddenId"))
            rows.assembler().remove_optional(part, rows.field(type, "PageHiddenId"));
    } else if (page >= 0) {
        rows.update(type, part, {{"HierarchyPage", UnresolvedReference{{{"Index", page}}}}});
    }

    const auto pin_type = cached ? "CachedPin" : "Pin";
    const auto pins = rows.child(part, "Pins");
    if (!pins) return;
    for (const auto pin : rows.children(*pins, "Pin")) {
        const auto key = rows.integer(pin_type, pin, "Pad");
        if (key < 0 || !rows.boolean(pin_type, pin, "Enabled")) continue;
        auto signature = std::get<std::u16string>(rows.get(pin_type, pin, "StringNumber"));
        rows.update(pin_type, pin, {{"Pad", std::int64_t{-1}}});
        const auto port = lookup(key);
        if (port && rows.integer("Part", *port, "PartType") == 3
                && std::get<std::u16string>(rows.get("Part", *port, "RefDes")) == signature)
            rows.resolve(pin, "Connector", *port);
        else
            rows.update(pin_type, pin, {{"Connector", UnresolvedReference{{{"Index", key}, {"RefDes", std::move(signature)}}}}});
        rows.assembler().remove_optional(pin, rows.field(pin_type, "StringNumber"));
    }
}

void DchInput::bind_hierarchy(const DchPreamble& head, std::span<const DchPlacedSymbol> symbols) {
    using Node = LibraryImport::Node;
    std::optional<std::unordered_map<std::int64_t, std::optional<Node>>> by_key;
    const PlacedPartLookup connector = [&](std::int64_t key) -> std::optional<Node> {
        if (!by_key) {
            auto& lookup = by_key.emplace();
            for (const auto& symbol : symbols) {
                if (symbol.component_key < 0) continue;
                auto [entry, added] = lookup.emplace(symbol.component_key, symbol.part);
                if (!added) entry->second.reset();
            }
        }
        const auto found = by_key->find(key);
        return found == by_key->end() ? std::nullopt : found->second;
    };
    for (const auto& symbol : symbols) bind_imported_hierarchy_block(rows_, symbol.part, false, head.pages, connector);
    const auto cache = rows_.child(head.schematic, "CacheLib");
    if (!cache) return;
    for (const auto slot : rows_.children(*rows_.child(*cache, "Slots"), "Slot"))
        for (const auto definition : rows_.children(slot, "Definition"))
            bind_imported_hierarchy_block(rows_, *rows_.child(definition, "Part"), true, head.pages, connector);
}

} // namespace diptrace::detail
