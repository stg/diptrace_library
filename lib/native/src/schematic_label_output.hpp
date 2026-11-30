#pragma once

#include <diptrace/schematic.hpp>

namespace diptrace::detail {

class ExportNotices;

struct SchematicUserFieldRow {
    schematic::UserFieldChoice choice;
    Record source;
};

std::u16string placed_user_field_name(const Record& field);
std::vector<SchematicUserFieldRow> project_user_field_choices(const Record& schematic, bool refresh = false,
    std::span<const schematic::UserFieldChoice> additional = {}, const ExportNotices* notices = nullptr);

// The current label choices supply both older compatibility slots.
schematic::LegacyLabelSlots global_label_slots(const Record& schematic, std::span<const SchematicUserFieldRow> user_fields,
                                               schematic::LegacyLabelSlots initial = {});

} // namespace diptrace::detail
