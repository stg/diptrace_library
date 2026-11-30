#pragma once

#include <diptrace/detail/library_import.hpp>

namespace diptrace::detail {

using ComponentSlots = std::vector<std::optional<LibraryImport::Node>>;

RecordInit component_import_prototype(std::string_view type);

// Returns true for a selector retained as unavailable.
bool bind_component_slot(LibraryImport& build, LibraryImport::Node source,
    std::string_view type, std::string_view role, std::int64_t key, const ComponentSlots& slots,
    std::int64_t lowest = 0, bool preserve_inactive = true);

void center_library_symbol(LibraryImport& build, LibraryImport::Node part, std::optional<geometry::Bounds> bounds);

} // namespace diptrace::detail
