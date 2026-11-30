#include <diptrace/detail/library_selections.hpp>

#include <algorithm>
#include <stdexcept>

namespace diptrace::detail {
#include "generated/classification_schema.inc"

void bind_category_selection(RecordDefinition& owner, std::string key_name, std::string label_name) {
    const auto field = [&](std::string_view name, FieldKind kind) {
        const auto found = std::find_if(owner.fields.begin(), owner.fields.end(), [&](const auto& item) { return item.name == name; });
        if (found == owner.fields.end() || found->kind != kind) throw std::invalid_argument("category needs declared key and label fields");
    };
    field(key_name, FieldKind::integer); field(label_name, FieldKind::text);
    if (std::any_of(owner.references.begin(), owner.references.end(), [](const auto& item) { return item.name == "Category"; }))
        throw std::invalid_argument("category relationship is already bound");
    auto result = owner;
    result.fields.erase(std::remove_if(result.fields.begin(), result.fields.end(), [&](const auto& item) {
        return item.name == key_name || item.name == label_name;
    }), result.fields.end());
    result.references.push_back({"Category", {"CatalogCategory"}, {}, false,
        SelectionScope{true, {}, {}, {"Library", "Categories"}, "Category"}});
    result.computed.push_back({std::move(label_name), Calculation::selection_property, "Category", "Name", 0, u""});
    result.computed.push_back({std::move(key_name), Calculation::selection_property, "Category", "Index", 0, std::int64_t{-1}});
    owner = std::move(result);
}
} // namespace diptrace::detail
