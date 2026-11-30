#pragma once

#include <diptrace/detail/library_import.hpp>

#include <functional>

namespace diptrace::detail {

using PlacedPartLookup = std::function<std::optional<LibraryImport::Node>(std::int64_t)>;
inline constexpr std::int64_t first_symbol_user_field = 20;

void bind_imported_hierarchy_block(LibraryImport&, LibraryImport::Node part, bool cached,
                                  std::span<const LibraryImport::Node> pages, const PlacedPartLookup&);
void normalize_schematic_marking_defaults(LibraryImport&, LibraryImport::Node schematic);
void normalize_placed_user_field_names(LibraryImport&, LibraryImport::Node part);
void normalize_placed_caption_text(LibraryImport&, LibraryImport::Node part);
void bind_schematic_pin_pads(LibraryImport&, LibraryImport::Node part, LibraryImport::Node pattern, bool placed);
void bind_schematic_internal_pads(LibraryImport&, LibraryImport::Node pattern);

} // namespace diptrace::detail
