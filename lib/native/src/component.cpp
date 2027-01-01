#include <diptrace/component.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/library_selections.hpp>
#include <diptrace/detail/symbol_model.hpp>

#include <algorithm>

namespace diptrace::component {
namespace {
using namespace diptrace::detail;
#include "generated/component_schema.inc"

void set(RecordInit& record, std::string_view name, Value value) {
    for (auto& item : record.values) if (item.name == name) {
        item.value = std::move(value);
        return;
    }
    throw std::logic_error("constructor field is missing from its authoritative defaults");
}
}

std::shared_ptr<const Schema> schema() {
    static const auto value = [] {
        auto records = component_definitions();
        const auto part = std::ranges::find(records, "LibraryPart", &RecordDefinition::name);
        part->fields.push_back(FieldDefinition{.name = "SymbolName", .kind = FieldKind::text,
            .description = "Separate secondary symbol name; absent uses the component name"});
        part->fields.push_back(FieldDefinition{.name = "SymbolRefDes", .kind = FieldKind::text,
            .description = "Separate secondary symbol reference prefix; absent uses the component prefix"});
        part->fields.push_back(FieldDefinition{.name = "SymbolDatasheet", .kind = FieldKind::text,
            .description = "Separate secondary symbol datasheet, including an explicit empty value"});
        part->fields.push_back(FieldDefinition{.name = "SymbolManufacturer", .kind = FieldKind::text,
            .description = "Separate secondary symbol manufacturer, including an explicit empty value"});
        part->references.push_back({"SymbolFolder", {"LibrarySubfolder"}, "", false,
            SelectionScope{true, {}, {}, {"Library", "Subfolders"}, "Folder", true}, nullptr});
        part->computed.push_back({"SymbolSubfolderIndex", Calculation::reference_ordinal,
            "SymbolFolder", "Index", 0, std::int64_t{-1}});
        part->children.push_back(ChildDefinition{.name = "UserFields", .types = {"UserFields"}});
        const auto group = std::ranges::find(records, "PatternLocalGroup", &RecordDefinition::name);
        group->fields.push_back(footprint_group_position_field());
        group->validate = validate_component_group_position;
        return std::make_shared<Schema>(std::move(records));
    }();
    return value;
}
Document new_library(std::u16string name, std::u16string hint) {
    auto root = default_library();
    auto& library = root.children.at(0).record;
    set(library, "Name", std::move(name));
    set(library, "Hint", std::move(hint));
    return Document(schema(), root);
}
RecordInit new_component(std::u16string name, std::u16string reference, std::u16string part_name) {
    auto result = default_component();
    set(result, "Name", std::move(name));
    set(result, "RefDes", std::move(reference));
    for (auto& child : result.children) if (child.name == "Parts") {
        set(child.record.children.at(0).record, "PartName", std::move(part_name));
        return result;
    }
    throw std::logic_error("component constructor requires its first part");
}
RecordInit new_part(std::u16string name) {
    auto result = default_part();
    set(result, "PartName", std::move(name));
    return result;
}
RecordInit new_pin() { return default_pin(); }
RecordInit new_drawing(std::int64_t kind) {
    auto result = kind == 10 ? default_text_drawing() : default_drawing();
    set(result, "Type", kind);
    return result;
}
RecordInit new_pattern(std::u16string name) {
    auto result = default_pattern();
    set(result, "Name", std::move(name));
    return result;
}

} // namespace diptrace::component
