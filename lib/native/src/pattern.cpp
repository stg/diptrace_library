#include <diptrace/pattern.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/library_selections.hpp>
#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/dimension_model.hpp>

#include <algorithm>

namespace diptrace::detail {
#include "generated/pattern_schema.inc"
}
namespace diptrace::pattern {
namespace {
void set(RecordInit& record, std::string_view name, Value value) {
    for (auto& item : record.values) if (item.name == name) { item.value = std::move(value); return; }
    throw std::logic_error("constructor field is missing from its authoritative defaults");
}
}
std::shared_ptr<const Schema> schema() {
    static const auto value = [] {
        auto records = detail::pattern_definitions();
        const auto group = std::ranges::find(records, "PatternLocalGroup", &RecordDefinition::name);
        group->fields.push_back(detail::footprint_group_position_field());
        return std::make_shared<Schema>(std::move(records));
    }();
    return value;
}
Document new_library(std::u16string name, std::u16string hint) {
    auto root = detail::default_library();
    auto& library = root.children.at(0).record;
    set(library, "Name", std::move(name)); set(library, "Hint", std::move(hint));
    return Document(schema(), root);
}
RecordInit new_pattern(std::u16string name) {
    auto result = detail::default_pattern();
    set(result, "Name", std::move(name));
    return result;
}
RecordInit new_pad(std::u16string number, std::u16string name, double x, double y) {
    auto result = detail::default_pad();
    set(result, "StringNumber", std::move(number)); set(result, "Name", std::move(name));
    set(result, "X", x); set(result, "Y", y);
    return result;
}
RecordInit new_drawing(std::int64_t kind) {
    auto result = kind == 7 ? detail::default_text_drawing() : detail::default_drawing();
    set(result, "Type", kind);
    return result;
}
RecordInit new_group() { return detail::default_group(); }
RecordInit new_internal_connection() { return detail::default_internal_connection(); }
RecordInit new_dimension() { return detail::default_dimension(); }
} // namespace diptrace::pattern
