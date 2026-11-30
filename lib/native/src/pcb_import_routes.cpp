#include "pcb_import_routes.hpp"

#include <cmath>
#include <limits>

namespace diptrace::detail {
namespace {
bool short_trace(LibraryImport& rows, const PcbImportTrace& trace, TraceCoordinates coordinates) {
    if (trace.point_count != 2) return false;
    const auto points = rows.children(*trace.points, "Point");
    const auto a = geometry::Point{rows.number("PcbTracePoint", points[0], "X"), rows.number("PcbTracePoint", points[0], "Y")};
    const auto b = geometry::Point{rows.number("PcbTracePoint", points[1], "X"), rows.number("PcbTracePoint", points[1], "Y")};
    if (coordinates != TraceCoordinates::shared_lengths) {
        const auto ticks = [&](double length) -> std::optional<std::int64_t> {
            const auto scaled = std::round(length * 10'000.);
            // Keep subtraction between any two converted positions in range.
            if (std::abs(scaled) >= 0x1p62) return {};
            // Canonical ASC sits on the binary wire grid. ASC may also carry
            // finer coordinates, which must use their supplied precision.
            if (coordinates == TraceCoordinates::asc_lengths && scaled / 10'000. != length) return {};
            return static_cast<std::int64_t>(scaled);
        };
        const auto ax = ticks(a.x), ay = ticks(a.y), bx = ticks(b.x), by = ticks(b.y);
        if (ax && ay && bx && by) {
            const auto x = *bx - *ax, y = *by - *ay;
            // Ten grid ticks equal the strict shared-length cutoff.
            return std::abs(x) < 10 && std::abs(y) < 10 && x*x + y*y < 100;
        }
    }
    return pcb_short_shared_trace(b.x - a.x, b.y - a.y);
}

} // namespace

std::vector<PcbImportKey> normalize_pcb_routes(LibraryImport& rows, std::span<const PcbImportNetRoutes> nets,
        TraceCoordinates coordinates, std::string_view format, const Diagnostics& diagnostics,
        std::span<const PcbImportKey> separate_targets) {
    using Node = LibraryImport::Node;
    constexpr auto none = std::numeric_limits<std::size_t>::max();
    using SavedKey = PcbImportKey;
    struct Route {
        PcbImportTrace* slot;
        std::size_t first_incoming = none, dependents = 0;
        bool short_path = false, removed = false;
    };
    struct EndLink { std::size_t target = none, next = none; };
    std::vector<Route> routes;
    std::vector<std::pair<SavedKey, std::size_t>> keys;
    for (auto& net : nets) for (auto& slot : net.traces) if (slot.trace) {
        keys.emplace_back(SavedKey{net.key, slot.key}, routes.size());
        routes.push_back({&slot, none, 0, short_trace(rows, slot, coordinates)});
    }
    std::ranges::sort(keys);
    const auto lookup = [&](const SavedKey& key) {
        const auto found = std::ranges::lower_bound(keys, key, {}, &decltype(keys)::value_type::first);
        return found != keys.end() && found->first == key ? found->second : none;
    };
    for (const auto& key : separate_targets)
        if (const auto target = lookup(key); target != none) ++routes[target].dependents;
    std::vector<EndLink> ends(2 * routes.size());
    for (std::size_t i = 0; i < routes.size(); ++i) for (std::size_t side = 0; side < 2; ++side) {
        const auto& end = routes[i].slot->ends[side];
        if (end.kind != trace_end) continue;
        const auto target = lookup({end.object, end.member});
        if (target == none) continue;
        const auto index = 2*i + side;
        ends[index] = {target, routes[target].first_incoming};
        routes[target].first_incoming = index;
        if (target != i) ++routes[target].dependents;
    }
    const auto removable = [&](std::size_t i) {
        const auto& route = routes[i];
        return !route.removed && (route.slot->point_count < 2 ||
            (route.short_path && route.dependents == 0 && std::ranges::any_of(route.slot->ends, unconnected)));
    };
    std::vector<std::size_t> pending;
    for (std::size_t i = 0; i < routes.size(); ++i) if (removable(i)) pending.push_back(i);
    std::size_t removed_count = 0;
    while (!pending.empty()) {
        const auto i = pending.back();
        pending.pop_back();
        if (!removable(i)) continue;
        auto& route = routes[i];
        route.removed = true;
        ++removed_count;
        for (auto edge = route.first_incoming; edge != none; edge = ends[edge].next) {
            const auto from = edge / 2;
            if (routes[from].removed) continue;
            routes[from].slot->ends[edge % 2] = {free_end, -1, -1, -1};
            ends[edge].target = none;
            if (removable(from)) pending.push_back(from);
        }
        for (std::size_t side = 0; side < 2; ++side) {
            const auto target = ends[2*i + side].target;
            if (target != none && target != i && !routes[target].removed) {
                --routes[target].dependents;
                if (removable(target)) pending.push_back(target);
            }
        }
    }
    if (!removed_count) return {};
    std::vector<PcbImportKey> removed;
    removed.reserve(removed_count);
    for (const auto& [key, index] : keys) if (routes[index].removed) removed.push_back(key);

    std::vector<Node> discarded;
    std::size_t stale_members = 0;
    auto& assembly = rows.assembler();
    const auto member_field = rows.field("PcbTraceTeardrop", "Teardrop");
    const auto for_members = [&](Node trace, auto consume) {
        if (const auto members = rows.child(trace, "ConnectedTeardrops"))
            for (const auto member : rows.children(*members, "Item"))
                if (const auto position = assembly.target_ordinal(member, member_field)) consume(member, *position);
    };
    std::size_t i = 0;
    for (auto& net : nets) {
        bool discarded_polygon = false;
        for (auto& slot : net.traces) if (slot.trace && routes[i++].removed) {
            discarded.push_back(*slot.trace);
            for_members(*slot.trace, [&](Node, std::size_t position) {
                if (auto& polygon = net.teardrops[position]) {
                    discarded.push_back(*polygon);
                    polygon.reset();
                    discarded_polygon = true;
                }
            });
            slot.trace.reset();
            slot.points.reset();
            slot.pair_points.clear();
        }
        if (discarded_polygon)
            for (const auto& slot : net.traces) if (slot.trace)
                for_members(*slot.trace, [&](Node member, std::size_t position) {
                    if (!net.teardrops[position]) { discarded.push_back(member); ++stale_members; }
                });
    }
    assembly.erase_closed_subtrees(discarded);
    if (diagnostics.report) {
        diagnostics.report->notices.push_back({"unusable-trace-normalization", std::string(format),
            "Removed unusable paths and unused short free-ended traces (" + std::to_string(removed_count) + ").", {},
            "Surviving geometry is retained and references to removed paths become unassigned.", Severity::info,
            Operation::import_, diagnostics.file, diagnostics.label});
        if (stale_members) diagnostics.report->notices.push_back({"stale-trace-teardrops", std::string(format),
            "Removed trace selections to teardrops discarded with unusable paths.", {},
            "Surviving traces retain their other polygon selections.", Severity::info, Operation::import_,
            diagnostics.file, diagnostics.label});
    }
    return removed;
}

} // namespace diptrace::detail
