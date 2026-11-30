#pragma once

#include <diptrace/detail/library_import.hpp>

#include <unordered_set>

namespace diptrace::detail {

// Saved pad records live for the duration of the import. The adapter supplies
// the error location; the shared policy publishes exactly one membership edge.
template<class SavedPad>
const char* bind_pcb_net_member(LibraryImport& rows, LibraryImport::Node collection, const SavedPad* pad,
        std::int64_t net, std::unordered_set<const SavedPad*>& listed) {
    if (!pad) return "unresolved saved net pad";
    if (listed.contains(pad)) return "pad occurs more than once in saved net member lists";
    if (pad->net < 0 || pad->net != net) return "pad net assignment contradicts its saved member";
    listed.insert(pad);
    rows.resolve(rows.append("PcbNetMember", collection, "Item"), "Pad", pad->pad);
    return nullptr;
}

} // namespace diptrace::detail
