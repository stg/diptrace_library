#pragma once

#include <diptrace/detail/library_import.hpp>

namespace diptrace::detail {

using PcbPourRegionSelections = std::vector<std::pair<LibraryImport::Node, std::int64_t>>;

inline void bind_pcb_pour_regions(LibraryImport& rows, LibraryImport::Node fill, const PcbPourRegionSelections& selections) {
    const auto collection = rows.append("PcbPourRegions", fill, "Regions");
    std::map<std::int64_t, std::optional<LibraryImport::Node>> groups;
    for (const auto& selection : selections) groups.try_emplace(selection.second);
    for (auto& [label, group] : groups)
        group = rows.append("PcbPourRegion", collection, "Region", {{"Number", label}});
    for (const auto& [member, label] : selections) rows.resolve(member, "Region", *groups.at(label));
}

} // namespace diptrace::detail
