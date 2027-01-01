#pragma once

#include <diptrace/conversion.hpp>
#include <diptrace/detail/library_import.hpp>

namespace diptrace::detail {

using ComponentSlots = std::vector<std::optional<LibraryImport::Node>>;

struct ComponentGroupSelection {
    LibraryImport::Node source;
    std::string_view type;
    std::int64_t key;
};

RecordInit component_import_prototype(std::string_view type);
const Record& blank_component_footprint();
bool is_unallocated_component_footprint(LibraryImport&, LibraryImport::Node, geometry::Point saved_extent);
void read_component_symbol_header(LibraryImport&, LibraryImport::Node entry, LibraryImport::Node part, bool primary,
    std::optional<std::u16string> name, std::optional<std::u16string> refdes);
void read_component_symbol_description(LibraryImport&, LibraryImport::Node entry, LibraryImport::Node part,
    bool primary, std::string_view field, std::u16string value);

void report_component_references(const Document&, const Diagnostics&, std::string_view format);
void bind_component_symbol_groups(LibraryImport&, std::span<const ComponentGroupSelection>,
    const LibraryGroupKeys&, const Diagnostics&, std::string_view format);

// Returns true for a selector retained as unavailable.
bool bind_component_slot(LibraryImport& build, LibraryImport::Node source,
    std::string_view type, std::string_view role, std::int64_t key, const ComponentSlots& slots,
    std::int64_t lowest = 0);

void center_library_symbol(LibraryImport& build, LibraryImport::Node part, std::optional<geometry::Bounds> bounds);

} // namespace diptrace::detail
