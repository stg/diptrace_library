#pragma once

#include "pcb_dip_input.hpp"

#include <unordered_map>
#include <unordered_set>

namespace diptrace::detail {

// Duplicate placement keys are legal unless a selector needs an ambiguous pad.
class DipSavedPads {
public:
    DipSavedPads(std::span<DipPlacement> placements, std::size_t offset);
    [[nodiscard]] bool has_component(std::int64_t key) const { return components_.contains(key); }
    [[nodiscard]] DipPadSlot* find(DipPadKey key) const;

private:
    struct Entry { DipPadKey key; DipPadSlot* pad; };
    std::size_t offset_;
    std::unordered_set<std::int64_t> components_;
    std::vector<Entry> pads_;
};

using DipNetIndex = std::unordered_map<std::int64_t, LibraryImport::Node>;
DipNetIndex index_dip_nets(std::span<const DipNetSlot> nets, std::size_t offset);

class DipSavedTraces {
public:
    explicit DipSavedTraces(std::span<const DipNetSlot> nets);
    [[nodiscard]] const DipTraceSlot* find(std::int64_t net, std::int64_t trace) const;

private:
    using Entry = std::pair<std::pair<std::int64_t, std::int64_t>, const DipTraceSlot*>;
    std::vector<Entry> slots_;
};

template<class Rows>
const typename Rows::value_type* dip_saved_at(const Rows& rows, std::int64_t index) {
    return pcb_saved_at(rows, index);
}

} // namespace diptrace::detail
