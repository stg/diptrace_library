#pragma once

#include <diptrace/detail/library_import.hpp>
#include <diptrace/conversion.hpp>

namespace diptrace::detail {

inline constexpr std::int64_t copper_drawing_layer = 3;
inline constexpr std::int64_t custom_drawing_layer = 15;

RecordInit pcb_import_prototype(std::string_view type);
void initialize_pcb_stack(LibraryImport&, LibraryImport::Node board, LibraryImport::Node stack);

struct PcbNetRoutingCopy {
    std::optional<double> width, clearance;
};
void report_pcb_net_routing_copy(const Diagnostics&, std::string_view format, const Record&, const PcbNetRoutingCopy&);

inline std::optional<LibraryImport::Node> pcb_owned_row(LibraryImport& rows, LibraryImport::Node owner,
        std::string_view collection, std::string_view kind, std::int64_t index, bool interior = false) {
    if (index < 0 || (interior && index == 0)) return {};
    if (const auto parent = rows.child(owner, collection)) {
        const auto children = rows.children(*parent, kind);
        if (static_cast<std::uint64_t>(index) + (interior ? 1 : 0) < children.size())
            return children[static_cast<std::size_t>(index)];
    }
    return {};
}

inline void bind_pcb_position(LibraryImport& rows, LibraryImport::Node owner, std::string_view type, const char* field,
        std::span<const LibraryImport::Node> choices, std::int64_t key, std::size_t& missing) {
    if (key < 0) return;
    if (static_cast<std::uint64_t>(key) < choices.size()) rows.resolve(owner, field, choices[static_cast<std::size_t>(key)]);
    else {
        rows.update(type, owner, {{field, UnresolvedReference{{{"Index", key}}}}});
        ++missing;
    }
}

} // namespace diptrace::detail
