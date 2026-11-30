#pragma once

#include "pcb_asc_values.hpp"

namespace diptrace::detail::pcb_asc {

void read_cache_directory(LibraryImport&, Node board, Fields&, const Diagnostics&);

// These addresses describe the saved stream until all local links are bound.
using CachedGroups = std::vector<std::optional<Node>>;
CachedGroups read_cached_groups(LibraryImport&, Node, std::string_view, std::optional<Reader>);
void bind_cached_group(LibraryImport&, Node, std::string_view, const CachedGroups&, std::int64_t);
void read_cached_users(LibraryImport&, Node, std::optional<Reader>, bool symbol);
void read_cached_classifications(LibraryImport&, Node, std::string_view, std::optional<Reader>);
void read_cached_text(LibraryImport&, Node, std::optional<Reader>, std::u16string_view fallback);

struct CachedFootprint {
    std::vector<std::optional<Node>> pads;
    std::optional<std::u16string> datasheet;
};
CachedFootprint read_cached_footprint(LibraryImport&, Node definition, Reader, const Diagnostics&);

} // namespace diptrace::detail::pcb_asc
