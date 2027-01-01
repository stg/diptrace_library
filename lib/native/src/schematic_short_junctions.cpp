#include "schematic_route_import.hpp"

#include <diptrace/detail/record_hash.hpp>
#include <diptrace/model.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <unordered_map>

namespace diptrace::detail {
namespace {
using Position = std::array<double, 2>;
constexpr std::array endpoint_fields{"Endpoint1", "Endpoint2"};
constexpr std::array start_fields{"SegmentStart1", "SegmentStart2"};
constexpr std::array mode_fields{"ConnectMode1", "ConnectMode2"};

struct Segment {
    Record start, end;
    friend bool operator==(const Segment&, const Segment&) = default;
};

Position position(const Record& point) { return {point.number("X"), point.number("Y")}; }

std::optional<Segment> net_segment(const Record& wire, std::size_t side) {
    const auto value = wire.get(endpoint_fields[side]);
    const auto* end = std::get_if<Record>(&value);
    if (!end || end->type() != "WirePoint" || end->parent()->parent()->type() != "Wire") return {};
    return Segment{wire.target(start_fields[side]).value(), *end};
}

void set_segment(Record& wire, std::size_t side, const Segment& segment) {
    wire.update({{endpoint_fields[side], segment.end}, {start_fields[side], segment.start}});
}

bool free_or_pin(std::int64_t mode) { return mode == -1 || mode == 0 || mode == 4; }

double compensated_total(std::array<double, 3> terms) {
    double sum = 0, error = 0;
    for (const auto term : terms) {
        const auto next = sum + term;
        error += std::abs(sum) >= std::abs(term) ? (sum - next) + term : (term - next) + sum;
        sum = next;
    }
    return sum + error;
}

bool coherent_pin(const Record& wire, std::size_t side, Position endpoint) {
    const auto pin = wire.target(endpoint_fields[side]);
    if (!pin || !pin->boolean("Enabled")) return false;
    const auto part = pin->parent()->parent().value();
    const auto orientation = pin->integer("Orientation");
    if (!part.boolean("Enabled") || orientation < 0 || orientation > 3) return false;

    constexpr std::array<Position, 4> orientations{{{-1, 0}, {0, -1}, {1, 0}, {0, 1}}};
    const auto direction = orientations[static_cast<std::size_t>(orientation)];
    const auto length = pin->number("Length");
    const auto origin = position(part);
    const auto offset = position(*pin);
    // The parsed coordinate and scale, and their multiplication, contribute
    // three rounding steps. Propagate this bound through the pin-tip sum.
    constexpr auto unit_roundoff = std::numeric_limits<double>::epsilon() / 2;
    constexpr auto coordinate_error = 3 * unit_roundoff / (1 - 6 * unit_roundoff);
    for (std::size_t axis = 0; axis != 2; ++axis) {
        const auto tip_offset = length * direction[axis];
        const auto actual = endpoint[axis];
        const auto tip = compensated_total({origin[axis], offset[axis], tip_offset});
        if (!std::isfinite(tip)) return false;
        const auto magnitude = std::abs(tip);
        const auto ulp = std::nextafter(magnitude, std::numeric_limits<double>::infinity()) - magnitude;
        const auto allowance = coordinate_error * (std::abs(origin[axis]) + std::abs(offset[axis])
            + std::abs(tip_offset) + std::abs(actual)) + ulp;
        if (std::abs(tip - actual) > allowance) return false;
    }
    return true;
}

std::vector<Position> branch_path(Position joined, Position other, Position first, Position last,
                                  std::size_t axis, std::int64_t hint, bool pinned) {
    const auto transverse = 1 - axis;
    auto bend = joined;
    bend[transverse] = other[transverse];
    if (hint == static_cast<std::int64_t>(axis)) return {joined, bend, other};
    if (!pinned) return {joined, bend};
    const auto [low, high] = std::minmax(first[axis], last[axis]);
    joined[axis] = std::clamp(other[axis], low, high);
    if (joined[axis] == other[axis]) return {joined, other};
    const auto middle = std::midpoint(joined[transverse], other[transverse]);
    auto entry = joined;
    auto exit = other;
    entry[transverse] = exit[transverse] = middle;
    return {joined, entry, exit, other};
}

Segment trim_overlapping_lead(std::vector<Position>& points, std::span<const Record> host, std::size_t segment) {
    while (points.size() > 1) {
        if (points[0] == points[1]) {
            points.erase(points.begin());
            continue;
        }
        bool advanced = false;
        for (const auto candidate : {segment, segment - 1, segment + 1}) {
            if (candidate == 0 || candidate >= host.size()) continue;
            const auto a = position(host[candidate - 1]);
            const auto b = position(host[candidate]);
            if (a == b) continue;
            const auto axis = static_cast<std::size_t>(a[0] == b[0]);
            const auto transverse = 1 - axis;
            const auto [low, high] = std::minmax(a[axis], b[axis]);
            if (a[transverse] != b[transverse] || points[0][transverse] != a[transverse]
                    || points[1][transverse] != a[transverse] || points[0][axis] < low || points[0][axis] > high) continue;
            const auto next = std::clamp(points[1][axis], low, high);
            if (next == points[0][axis]) continue;
            points[0][axis] = next;
            segment = candidate;
            advanced = true;
            break;
        }
        if (!advanced) break;
    }
    points.erase(std::unique(points.begin(), points.end()), points.end());
    if (points.size() == 1) points.push_back(points.front());
    return {host[segment - 1], host[segment]};
}

struct Projection {
    Position point;
    std::size_t end;
};

Projection nearest_segment(Position source, std::span<const Position> route) {
    Projection best{source, 1};
    auto distance = std::numeric_limits<long double>::infinity();
    for (std::size_t i = 1; i < route.size(); ++i) {
        const auto& a = route[i - 1];
        const auto& b = route[i];
        // The proposed route is orthogonal. Its closed segment is the
        // product of one coordinate interval and one fixed coordinate.
        const Position point{std::clamp(source[0], std::min(a[0], b[0]), std::max(a[0], b[0])),
                             std::clamp(source[1], std::min(a[1], b[1]), std::max(a[1], b[1]))};
        const auto next = std::hypot(static_cast<long double>(source[0]) - point[0],
                                     static_cast<long double>(source[1]) - point[1]);
        if (i == 1 || next < distance) {
            distance = next;
            best = {point, i};
        }
    }
    return best;
}

struct Dependent {
    Record wire;
    Record vertex;
    std::size_t side;
    Projection attachment;
};

bool collect_dependents(std::span<const Record> endpoints, std::span<const Position> route,
                        std::vector<Dependent>& dependents) {
    for (const auto& point : endpoints) for (const auto& edge : point.incoming()) {
        if (edge.name == "ActiveRoute") continue;
        if (edge.source.type() != "Wire") return false;
        // Both points of the original two-point segment are visited. Only
        // the endpoint edge owns the dependent repair for that segment.
        if (edge.name == start_fields[0] || edge.name == start_fields[1]) continue;
        if (edge.name != endpoint_fields[0] && edge.name != endpoint_fields[1]) return false;
        const auto side = static_cast<std::size_t>(edge.name == endpoint_fields[1]);
        if (!edge.source.child_count("Points")) return false;
        const auto geometry = edge.source.child("Points");
        const auto mode = edge.source.integer(mode_fields[1 - side]);
        if (geometry.child_count("pt") != 2 || !free_or_pin(mode)) return false;
        const auto direction = geometry.child("pt", 1).integer("Dir");
        if (direction < 0 || direction > 1) return false;
        if (mode == 0 && !coherent_pin(edge.source, 1 - side, position(geometry.child("pt", 1 - side)))) return false;
        auto vertex = geometry.child("pt", side);
        const auto projection = nearest_segment(position(vertex), route);
        dependents.push_back({edge.source, std::move(vertex), side, projection});
    }
    return true;
}

void set_point(Record& point, const Position& xy, std::int64_t direction) {
    point.update({{"X", xy[0]}, {"Y", xy[1]}, {"Dir", direction}});
}

enum class Repair { unchanged, applied, host_pin, branch_pin, hint, dependent };

Repair repair_junction(Record& wire, std::size_t side) {
    const auto mode = wire.integer(mode_fields[1 - side]);
    if (!free_or_pin(mode) || !wire.child_count("Points")) return Repair::unchanged;
    auto points = wire.child("Points");
    if (points.child_count("pt") != 2) return Repair::unchanged;
    auto segment = net_segment(wire, side).value();
    const auto start_index = segment.start.ordinal();
    auto end_index = segment.end.ordinal();
    if (start_index > end_index) {
        std::swap(segment.start, segment.end);
        end_index = start_index;
    }
    const auto host_points = segment.start.parent()->children("pt");
    const auto host = segment.start.parent()->parent().value();
    std::array endpoints{points.child("pt"), points.child("pt", 1)};
    const auto a = position(segment.start);
    const auto b = position(segment.end);
    const auto joined = position(endpoints[side]);
    const auto other = position(endpoints[1 - side]);
    if (a == b || joined == other || (a[0] != b[0] && a[1] != b[1])) return Repair::unchanged;
    const auto axis = static_cast<std::size_t>(a[0] == b[0]);
    const auto [low, high] = std::minmax(a[axis], b[axis]);
    if (segment.end.integer("Dir") != static_cast<std::int64_t>(axis) || joined[1 - axis] != a[1 - axis]
            || joined[axis] < low || joined[axis] > high) return Repair::unchanged;
    const auto old_hint = endpoints[1].integer("Dir");
    if (old_hint < 0 || old_hint > 1)
        return joined[0] != other[0] && joined[1] != other[1] ? Repair::hint : Repair::unchanged;
    auto route = branch_path(joined, other, a, b, axis, old_hint, mode == 0);
    const auto target = trim_overlapping_lead(route, host_points, end_index);
    if (side == 1) std::ranges::reverse(route);
    const auto direction = [&](std::size_t i) -> std::int64_t { return route[i][0] == route[i - 1][0]; };
    if (route.size() == 2 && target == segment && route.front() == position(endpoints[0])
            && route.back() == position(endpoints[1]) && old_hint == direction(1)) return Repair::unchanged;

    // Pin geometry can stop a proposed edit. A route left as saved has no
    // junction repair to defer, even if a stored pin coordinate differs.
    for (std::size_t end = 0; end != 2; ++end)
        if (host.integer(mode_fields[end]) == 0
                && !coherent_pin(host, end, position(end == 0 ? host_points.front() : host_points.back())))
            return Repair::host_pin;
    if (mode == 0 && !coherent_pin(wire, 1 - side, other)) return Repair::branch_pin;

    std::vector<Dependent> dependents;
    if (!collect_dependents(endpoints, route, dependents)) return Repair::dependent;
    if (target != segment) set_segment(wire, side, target);
    if (route.size() > 2) {
        // This document is still private to the loader. Release pairs whose
        // vertices would cease to be adjacent, then bind their settled pair.
        // Any exception discards the import before the caller sees a design.
        for (auto& dependent : dependents)
            dependent.wire.update({{endpoint_fields[dependent.side], Null{}}, {start_fields[dependent.side], Null{}}});
    }
    set_point(endpoints[0], route.front(), endpoints[0].integer("Dir"));
    set_point(endpoints[1], route.back(), direction(route.size() - 1));
    std::vector<Record> settled{endpoints[0]};
    for (std::size_t i = 1; i + 1 < route.size(); ++i)
        settled.push_back(points.add("pt", {"WirePoint", {{"X", route[i][0]}, {"Y", route[i][1]},
                                                         {"Dir", direction(i)}}, {}}, i));
    settled.push_back(endpoints[1]);
    for (auto& dependent : dependents) {
        const auto index = dependent.attachment.end;
        set_segment(dependent.wire, dependent.side, {settled[index - 1], settled[index]});
        const auto& coordinate = dependent.attachment.point;
        dependent.vertex.update({{"X", coordinate[0]}, {"Y", coordinate[1]}});
    }
    return Repair::applied;
}

void defer(std::string_view reason, std::string_view format, const Diagnostics& diagnostics, std::size_t notice_offset) {
    if (!diagnostics.report) return;
    auto message = "Route normalization deferred: " + std::string(reason);
    const auto current_import = std::span{diagnostics.report->notices}.subspan(notice_offset);
    if (std::ranges::any_of(current_import, [&](const auto& notice) { return notice.message == message; })) return;
    diagnostics.report->notices.push_back({"route-normalization-deferred", std::string(format), std::move(message), {},
        "Source geometry and unresolved constraints were retained.", Severity::warning,
        Operation::import_, diagnostics.file, diagnostics.label});
}

struct RouteOrder {
    std::array<bool, 2> attachments{};
    std::size_t waiting = 0;
    std::vector<std::size_t> downstream;
};

std::size_t repair_net(std::vector<Record>& wires, std::string_view format, const Diagnostics& diagnostics,
                       std::size_t notice_offset, bool enabled) {
    std::unordered_map<Record, std::size_t, RecordHash> indices;
    indices.reserve(wires.size());
    for (std::size_t i = 0; i != wires.size(); ++i) indices.emplace(wires[i], i);
    std::vector<RouteOrder> order(wires.size());
    for (std::size_t i = 0; i != wires.size(); ++i) {
        std::optional<std::size_t> first_host;
        for (std::size_t side = 0; side != 2; ++side) if (const auto segment = net_segment(wires[i], side)) {
            order[i].attachments[side] = true;
            const auto host = indices.at(segment->start.parent()->parent().value());
            if (first_host != host) {
                order[host].downstream.push_back(i);
                ++order[i].waiting;
                first_host = host;
            }
        }
    }
    std::vector<std::size_t> ready;
    for (std::size_t i = 0; i != wires.size(); ++i) if (!order[i].waiting) ready.push_back(i);
    std::size_t changed = 0;
    for (std::size_t i = 0; i != ready.size(); ++i) {
        const auto index = ready[i];
        constexpr std::array reasons{"", "", "host pin endpoint needs resolution", "branch pin endpoint needs resolution",
            "branch has a compatibility direction without established orthogonal intent", "unsupported dependent geometry"};
        if (enabled) for (std::size_t side = 0; side != 2; ++side) if (order[index].attachments[side]) {
            const auto result = repair_junction(wires[index], side);
            if (result == Repair::applied) ++changed;
            else if (result != Repair::unchanged)
                defer(reasons[static_cast<std::size_t>(result)], format, diagnostics, notice_offset);
        }
        for (auto child : order[index].downstream) if (--order[child].waiting == 0) ready.push_back(child);
    }
    if (ready.size() != wires.size()) defer("cyclic wire attachments", format, diagnostics, notice_offset);
    return changed;
}
} // namespace

std::size_t repair_short_junctions(std::span<const Record> nets, std::string_view format, const Diagnostics& diagnostics) {
    std::size_t changed = 0;
    const auto notice_offset = diagnostics.report ? diagnostics.report->notices.size() : 0;
    for (const auto& net : nets) if (net.child_count("Lines")) {
        auto wires = net.child("Lines").children("Line");
        if (wires.size() > 1) changed += repair_net(wires, format, diagnostics, notice_offset, net.boolean("Enabled"));
    }
    return changed;
}

} // namespace diptrace::detail
