#pragma once

#include <diptrace/model.hpp>

namespace diptrace::detail {

// Shared library choices. The family supplies the type owning Category, since
// physical patterns and logical parts have different surrounding structures.
std::vector<RecordDefinition> classification_definitions(std::string owner_type);

// Replace an owner's serialized key/name fields with one Category relationship
// and coordinated projections. Operates on schema declarations, not design data.
void bind_category_selection(RecordDefinition& owner, std::string key_name, std::string label_name);

} // namespace diptrace::detail
