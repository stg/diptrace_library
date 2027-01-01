#pragma once

#include <diptrace/detail/library_output.hpp>
#include <diptrace/value.hpp>

#include <algorithm>

namespace diptrace::detail {

inline std::u16string component_symbol_description(const Record& symbol, const Record& entry, std::string_view field,
        bool primary, bool shares_entry_header) {
    const auto local = field == "Datasheet" ? "SymbolDatasheet" : "SymbolManufacturer";
    if (!primary && symbol.has(local)) return symbol.text(local);
    return shares_entry_header ? entry.text(field) : std::u16string{};
}

inline void report_primary_symbol_description(const ExportNotices& notices, const Record& symbol, bool primary) {
    if (primary && (symbol.has("SymbolDatasheet") || symbol.has("SymbolManufacturer")))
        notices.add("primary-symbol-description", "The primary symbol shares the component's manufacturer and datasheet.",
            symbol, "The separate symbol descriptions remain editable in the source model.");
}

inline std::int64_t component_symbol_folder(ExportNotices& notices, const Record& entry, const Record& symbol,
        bool primary, std::size_t folder_count) {
    if (!primary) return local_position(notices, symbol, "SymbolFolder", 0, folder_count);
    const auto selection = symbol.get("SymbolFolder");
    if (!std::holds_alternative<Null>(selection) && selection != entry.get("Folder"))
        notices.add("primary-symbol-folder", "The primary symbol shares the component's folder selection.", symbol,
            "The separate symbol selection remains editable in the source model.");
    return local_position(notices, entry, "Folder", 0, folder_count);
}

inline std::vector<Record> component_symbol_members(const Record& symbol, std::string_view collection,
        std::string_view kind, bool include_inactive, const ExportNotices& notices) {
    auto members = symbol.child_count(collection) ? symbol.child(collection).children(kind) : std::vector<Record>{};
    if (!include_inactive) std::erase_if(members, [&](const Record& member) {
        if (member.boolean("Enabled")) return false;
        notices.add("inactive-symbol-record", "This output omits a disabled symbol pin or drawing.", member,
            "The source record remains editable.");
        return true;
    });
    return members;
}

// The Component Editor removes groups with fewer than two members from the
// first text-imported symbol. Leave the groups in the output for other readers.
inline void report_first_symbol_groups(const ExportNotices& notices, const Record& part,
        bool include_inactive_members) {
    if (!part.child_count("Groups")) return;
    for (const auto& group : part.child("Groups").children("pt")) {
        if (!group.boolean("Enabled")) continue;
        const auto members = std::ranges::count_if(group.incoming(), [&](const auto& use) {
            return use.name == "Group" && (include_inactive_members || use.source.boolean("Enabled"));
        });
        if (members == 0)
            notices.add("receiver-first-symbol-group", "Component Editor removes an empty group in the first imported symbol.",
                group, "The group remains in the output.", Severity::info);
        else if (members == 1)
            notices.add("receiver-first-symbol-group", "Component Editor removes a one-member group in the first imported symbol.",
                group, "The group and membership remain in the output.");
    }
}

} // namespace diptrace::detail
