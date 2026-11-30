#pragma once

#include "pcb_import_pairs.hpp"

#include <diptrace/geometry.hpp>

#include <cmath>
#include <limits>
#include <unordered_set>

namespace diptrace::detail {

template<class Pad> using PcbMatchedPads = std::array<const Pad*, 2>;

template<class Pad> struct PcbPairPadLocation {
    const Pad* pad;
    geometry::Point position;
    bool surface, bottom, static_via;
};

template<class Pad>
double pair_distance(const PcbPairPadLocation<Pad>& first, const PcbPairPadLocation<Pad>& second) {
    if (first.pad == second.pad || (first.surface && second.surface && first.bottom != second.bottom))
        return std::numeric_limits<double>::infinity();
    const auto distance = std::hypot(first.position.x - second.position.x, first.position.y - second.position.y);
    return first.static_via == second.static_via ? distance : 2*distance;
}

template<class Pad>
std::vector<PcbMatchedPads<Pad>> infer_pcb_pair_members(std::span<const PcbPairPadLocation<Pad>> positive,
        std::span<const PcbPairPadLocation<Pad>> negative,
        std::span<const PcbMatchedPads<Pad>> previous, const std::unordered_set<const Pad*>& attached, double limit) {
    constexpr double maximum_span = 100'000.;
    constexpr auto unknown = std::numeric_limits<std::size_t>::max();
    std::unordered_map<const Pad*, std::size_t> available;
    for (std::size_t i = 0; i < negative.size(); ++i) available.emplace(negative[i].pad, i);
    std::unordered_set<const Pad*> routed;
    for (const auto& row : previous) for (const auto* pad : row)
        if (attached.contains(pad)) routed.insert(pad);
    std::vector<std::size_t> preferred(negative.size(), unknown);
    std::vector<PcbMatchedPads<Pad>> result;
    for (std::size_t pos = 0; pos < positive.size(); ++pos) {
        const auto& first = positive[pos];
        std::size_t best = unknown;
        double span = maximum_span;
        if (routed.contains(first.pad)) for (const auto& old : previous) {
            if (old[0] != first.pad || !routed.contains(old[1])) continue;
            if (const auto found = available.find(old[1]); found != available.end()) {
                best = found->second;
                span = 0.;
                break;
            }
        }
        if (best == unknown) {
            for (std::size_t neg = 0; neg < negative.size(); ++neg) {
                const auto& second = negative[neg];
                if (routed.contains(second.pad) || !available.contains(second.pad)) continue;
                if (const auto distance = pair_distance(first, second); distance < span) {
                    best = neg;
                    span = distance;
                }
            }
            if (best == unknown || !(span < limit)) continue;
            // A negative pad keeps its preference over the original positive
            // ordering even after another negative pad has been consumed.
            if (preferred[best] == unknown) {
                auto distance = maximum_span;
                preferred[best] = positive.size();
                for (std::size_t candidate = 0; candidate < positive.size(); ++candidate)
                    if (const auto measured = pair_distance(positive[candidate], negative[best]); measured < distance) {
                        preferred[best] = candidate;
                        distance = measured;
                    }
            }
            if (preferred[best] != pos) continue;
        }
        if (!(span < limit)) continue;
        const auto* second = negative[best].pad;
        result.push_back({first.pad, second});
        available.erase(second);
    }
    return result;
}

template<class Pad>
PcbPairPadLocation<Pad> pcb_pair_pad_location(LibraryImport& rows, const Pad& slot,
        LibraryImport::Node component, LibraryImport::Node pattern) {
    const auto number = [&](const char* name) { return rows.number("PcbComponent", component, name); };
    const auto pad = slot.pad;
    const auto at = geometry::transform({rows.number("PcbPad", pad, "X"), rows.number("PcbPad", pad, "Y")},
        {number("X"), number("Y")}, number("Angle"));
    const auto bottom = rows.assembler().has(component, rows.field("PcbComponent", "BottomSide")) &&
        rows.boolean("PcbComponent", component, "BottomSide");
    return {&slot, at, rows.boolean("PcbPad", pad, "SurfacePad"),
        bottom != rows.boolean("PcbPad", pad, "Sided"), rows.integer("PcbPattern", pattern, "Type") == 16};
}

template<class Pad>
std::vector<std::int64_t> remap_pcb_pair_pads(std::span<const PcbMatchedPads<Pad>> before,
        std::span<const PcbMatchedPads<Pad>> after) {
    std::vector<std::int64_t> positions;
    positions.reserve(before.size());
    for (const auto& old : before) {
        const auto found = std::ranges::find_if(after, [&](const auto& row) {
            return old == row || (old[0] == row[1] && old[1] == row[0]);
        });
        positions.push_back(found == after.end() ? -1 : static_cast<std::int64_t>(found - after.begin()));
    }
    return positions;
}

double pcb_pair_span_limit(LibraryImport&, LibraryImport::Node default_class, LibraryImport::Node selected_class);

} // namespace diptrace::detail
