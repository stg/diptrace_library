#include "schematic_label_output.hpp"
#include "schematic_output_keys.hpp"

#include <diptrace/detail/library_output.hpp>
#include <diptrace/detail/text_model.hpp>

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace diptrace::detail {
namespace {
std::int64_t compatibility_alignment(std::int64_t alignment) {
    switch (alignment) {
    case 1: return 0;
    case 2: return 1;
    case 3: return 5;
    case 5: return 2;
    case 7: return 3;
    default: return alignment;
    }
}
} // namespace

std::u16string placed_user_field_name(const Record& field) {
    auto name = field.text("Name");
    return name.find_first_not_of(u' ') == name.npos ? u"Untitled" : std::move(name);
}

std::vector<SchematicUserFieldRow> project_user_field_choices(const Record& schematic, bool refresh,
        std::span<const schematic::UserFieldChoice> additional, const ExportNotices* notices) {
    std::vector<SchematicUserFieldRow> previous;
    for (const auto& row : schematic_children(schematic, "ShowUserfield_Global", "pt"))
        previous.push_back({{row.text("Name"), row.text("Value"), row.integer("Show"), row.integer("Align")}, row});
    if (!refresh && additional.empty()) return previous;

    std::vector<SchematicUserFieldRow> projected;
    std::unordered_set<std::u16string> seen;
    if (refresh) {
        std::unordered_map<std::u16string_view, std::size_t> by_key;
        for (std::size_t i = 0; i != previous.size(); ++i) by_key.try_emplace(previous[i].choice.key, i);
        for (const auto& part : schematic_children(schematic, "Components", "Part")) {
            if (!part.boolean("Enabled")) continue;
            for (const auto& field : schematic_children(part, "UserFields", "UserField")) {
                auto name = placed_user_field_name(field);
                auto key = user_field_label_key(name);
                if (!seen.insert(key).second) continue;
                const auto exact = projected.size();
                const auto found = by_key.find(key);
                schematic::UserFieldChoice choice{std::move(name), std::move(key)};
                const auto same_position = exact < previous.size() && previous[exact].choice.key == choice.key;
                if (same_position || found != by_key.end()) {
                    const auto& stored = previous[same_position ? exact : found->second].choice;
                    choice.show = stored.show;
                    choice.align = stored.align;
                }
                projected.push_back({std::move(choice), field});
            }
        }
        if (notices) for (const auto& row : previous)
            if (std::ranges::find(projected, row.choice, &SchematicUserFieldRow::choice) == projected.end())
                notices->add("global-user-field-choices", "Registry refresh replaces unused or differently spelled choices.",
                    row.source, "Stored choices remain in the model.", Severity::info);
    } else {
        projected = std::move(previous);
        for (const auto& row : projected) seen.insert(row.choice.key);
    }

    for (const auto& choice : additional)
        if (seen.insert(choice.key).second) projected.push_back({choice, schematic});
    return projected;
}

schematic::LegacyLabelSlots global_label_slots(const Record& schematic, std::span<const SchematicUserFieldRow> user_fields,
                                               schematic::LegacyLabelSlots result) {
    const std::array<std::pair<std::string_view, std::int64_t>, 5> choices{{
        {"ShowRefDes_Global", 2}, {"ShowName_Global", 1}, {"ShowValue_Global", 3},
        {"ShowManufacturer_Global", 6}, {"ShowDatasheet_Global", 7},
    }};
    std::size_t used = 0;
    for (const auto& [field, mode] : choices) {
        const auto tuple = std::get<Tuple>(schematic.get(field));
        if (std::get<std::int64_t>(tuple[0]) != 1) continue;
        const auto alternate_name = mode == 1 && std::get<std::int64_t>(tuple[1]) != 1;
        result[used].mode = alternate_name ? 4 : mode;
        result[used].alignment = std::get<std::int64_t>(tuple.back());
        if (++used == result.size()) break;
    }
    for (const auto& row : user_fields) {
        if (used == result.size()) break;
        if (row.choice.show == 1) result[used++] = {5, row.choice.align, row.choice.name};
    }
    for (auto& slot : result) slot.alignment = compatibility_alignment(slot.alignment);
    return result;
}

} // namespace diptrace::detail
