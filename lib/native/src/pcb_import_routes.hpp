#pragma once

#include <diptrace/detail/library_import.hpp>
#include <diptrace/conversion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_set>

namespace diptrace::detail {

inline constexpr std::int64_t free_end = -1, pad_end = 0, trace_end = 1, segment_end = 5, separate_end = 6;
inline bool pcb_short_shared_trace(double dx, double dy) { return std::hypot(dx, dy) < .001; }

struct PcbImportRouteEnd {
    std::int64_t kind, object, member, point;
};
inline bool unconnected(const PcbImportRouteEnd& end) { return end.kind == free_end || end.kind == 7; }

struct PcbImportPairPoint {
    LibraryImport::Node point;
    std::uint32_t position;
    std::int64_t center, side = -1;
};

struct PcbImportTrace {
    std::optional<LibraryImport::Node> trace, points;
    std::array<PcbImportRouteEnd, 2> ends;
    std::int64_t key, group;
    std::uint32_t point_count;
    std::vector<PcbImportPairPoint> pair_points = {};
};
using PcbImportKey = std::pair<std::int64_t, std::int64_t>;

struct PcbImportNetRoutes {
    std::int64_t key;
    std::span<PcbImportTrace> traces;
    std::span<std::optional<LibraryImport::Node>> teardrops;
};

// Returns the sorted saved keys of removed routes for later pair bindings.
enum class TraceCoordinates { dip_wire_grid, asc_lengths, shared_lengths };
std::vector<PcbImportKey> normalize_pcb_routes(LibraryImport&, std::span<const PcbImportNetRoutes>,
    TraceCoordinates, std::string_view format, const Diagnostics&, std::span<const PcbImportKey> separate_targets = {});

// An absent placement on an ordinary pad endpoint is the repair condition.
// Keep explicit net members otherwise, including on already free endpoints.
template<class HasComponent, class PadLookup>
std::optional<std::vector<PcbImportKey>> recover_pcb_members(std::span<PcbImportTrace> traces, std::int64_t net,
        HasComponent has_component, PadLookup find_pad) {
    const auto missing = [&](const PcbImportRouteEnd& end) {
        return end.kind == pad_end && !has_component(end.object);
    };
    if (!std::ranges::any_of(traces, [&](const auto& trace) { return std::ranges::any_of(trace.ends, missing); })) return {};

    std::unordered_set<decltype(find_pad(PcbImportKey{}))> seen;
    std::vector<PcbImportKey> result;
    for (auto& trace : traces) for (auto& end : trace.ends) {
        if (end.kind != pad_end) continue;
        if (missing(end)) end = {free_end, -1, -1, -1};
        else if (trace.point_count) {
            const PcbImportKey key{end.object, end.member};
            if (auto* pad = find_pad(key)) {
                if (seen.insert(pad).second) {
                    pad->net = net;
                    result.push_back(key);
                }
            } else end = {free_end, -1, -1, -1};
        }
    }
    return result;
}

} // namespace diptrace::detail
