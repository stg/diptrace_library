#include "schematic_route_import.hpp"
#include "schematic_visibility.hpp"

#include <diptrace/model.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace diptrace::detail {
namespace {
constexpr std::string_view endpoints[]{"Endpoint1", "Endpoint2"};
constexpr std::string_view segment_starts[]{"SegmentStart1", "SegmentStart2"};
constexpr std::string_view modes[]{"ConnectMode1", "ConnectMode2"};

std::vector<Record> children(const Record& owner, std::string_view collection, std::string_view kind) {
    return owner.child_count(collection) ? owner.child(collection).children(kind) : std::vector<Record>{};
}

bool missing(const Record& source, std::string_view field) {
    return std::holds_alternative<UnresolvedReference>(source.get(field));
}

bool missing_sheet(const Record& source) { return missing(source, "Sheet") && source.integer("Page") >= 0; }

bool missing_hierarchy(const Record& part) {
    if (!part.boolean("Enabled") || part.integer("PartType") != 4) return false;
    return missing(part, "HierarchyPage") || std::ranges::any_of(children(part, "Pins", "Pin"), [](const auto& pin) {
        return missing(pin, "Connector");
    });
}

bool belongs_to_net(const Record& pin, const Record& net) {
    try { return pin.target("Net") == net; }
    catch (const ReferenceError&) { return false; }
}

bool belongs_to_bus(const Record& net, const Record& bus) {
    return std::ranges::any_of(net.incoming(), [&](const ReferenceUse& edge) {
        return edge.name == "Net" && edge.source.type() == "BusNet" && edge.source.parent()->parent() == bus;
    });
}

struct RouteReadiness {
    bool geometry = true;
    bool visibility = true;
};

RouteReadiness route_readiness(const Record& schematic, std::span<const Record> nets, bool inspect_visibility) {
    RouteReadiness result;
    for (const auto& net : nets) {
        if (inspect_visibility && missing(net, "Class") && net.integer("NetClass") >= 0) result.visibility = false;
        for (const auto& member : children(net, "Parts", "pt")) {
            const auto pin = member.get("Pin");
            if (const auto* target = std::get_if<Record>(&pin)) {
                if (!belongs_to_net(*target, net)) result.geometry = false;
            } else result.visibility = false;
        }
        for (const auto& wire : children(net, "Lines", "Line")) {
            if (inspect_visibility && missing_sheet(wire)) result.visibility = false;
            for (std::size_t side = 0; side != 2; ++side) {
                const auto endpoint = wire.get(endpoints[side]);
                if (std::holds_alternative<UnresolvedReference>(endpoint)) {
                    // An unavailable bus segment has a bus-side domain. Other
                    // unresolved net endpoints can affect the net route pass.
                    if (wire.integer(modes[side]) != 3) result.geometry = false;
                    result.visibility = false;
                } else if (const auto* target = std::get_if<Record>(&endpoint)) {
                    if (target->type() == "Pin") {
                        if (!belongs_to_net(*target, net)) result.geometry = false;
                    } else {
                        const auto host = target->parent()->parent();
                        if (host->type() == "BusWire" && !belongs_to_bus(net, *host->parent()->parent())) result.geometry = false;
                    }
                }
            }
        }
    }
    for (const auto& bus : children(schematic, "Buses", "Bus")) {
        if (inspect_visibility)
            for (const auto& member : children(bus, "Nets", "pt"))
                if (missing(member, "Net")) result.visibility = false;
        for (const auto& wire : children(bus, "Lines", "Line")) {
            if (inspect_visibility && missing_sheet(wire)) result.visibility = false;
            for (std::size_t side = 0; side != 2; ++side) if (missing(wire, endpoints[side])) {
                if (wire.integer(modes[side]) != 2) result.geometry = false;
                result.visibility = false;
            }
        }
    }
    for (const auto& connector : children(schematic, "PageConnectors", "PageConnector")) {
        if (missing(connector, "Bus")) result = {false, false};
        if (inspect_visibility && missing_sheet(connector)) result.visibility = false;
    }
    if (!inspect_visibility || !result.visibility) return result;

    if (missing(schematic, "ActivePage")) result.visibility = false;
    for (const auto& part : children(schematic, "Components", "Part")) {
        if (missing_sheet(part) || missing_hierarchy(part)) result.visibility = false;
        for (const auto& pin : children(part, "Pins", "Pin"))
            if (missing(pin, "UnconfirmedNet")) result.visibility = false;
    }
    if (schematic.child_count("CacheLib"))
        for (const auto collection : {"Slots", "ComponentStyles"})
            for (const auto& slot : children(schematic.child("CacheLib"), collection, "Slot"))
                for (const auto& definition : slot.children("Definition"))
                    if (definition.child_count("Part") && missing_hierarchy(definition.child("Part"))) result.visibility = false;
    for (const auto& drawing : children(schematic, "Shapes", "Shape"))
        if (missing_sheet(drawing) || missing(drawing, "NetLabelTarget") || missing(drawing, "BusLabelTarget"))
            result.visibility = false;
    for (const auto& table : children(schematic, "Tables", "Table"))
        if (missing_sheet(table)) result.visibility = false;
    return result;
}

std::array<double, 2> point_position(const Record& point) { return {point.number("X"), point.number("Y")}; }

bool protected_overlap_point(const Record& point, bool retained) {
    return std::ranges::any_of(point.incoming(), [retained](const ReferenceUse& edge) {
        return !retained || edge.name != "ActiveRoute";
    });
}

bool shorten_overlapping_junction(Record& wire) {
    if (!wire.child_count("Points")) return false;
    const auto points = wire.child("Points");
    if (points.child_count("pt") != 3) return false;

    const auto pin = wire.get("Endpoint2");
    const auto* target_pin = std::get_if<Record>(&pin);
    if (!target_pin || target_pin->type() != "Pin") return false;
    const auto selected = wire.get("Endpoint1");
    const auto* segment_end = std::get_if<Record>(&selected);
    if (!segment_end || segment_end->type() != "WirePoint" || segment_end->parent()->parent()->type() != "Wire")
        return false;
    const auto corner = wire.target("SegmentStart1").value();
    const auto corner_index = corner.ordinal();
    if (corner_index == 0) return false;

    auto first = points.child("pt");
    auto duplicate = points.child("pt", 1);
    const auto last = points.child("pt", 2);
    const auto start = point_position(first);
    if (first.integer("Dir") != 0 || duplicate.integer("Dir") != 0
            || point_position(duplicate) != start || point_position(*segment_end) != start) return false;
    const auto end = point_position(last);
    if (start == end || (start[0] != end[0] && start[1] != end[1])) return false;
    const auto axis = static_cast<std::size_t>(start[0] == end[0]);
    if (last.integer("Dir") != static_cast<std::int64_t>(axis)) return false;

    // For a straight lead the collinearity and forward projection tests are
    // simply a shared transverse coordinate and strict coordinate bounds.
    // This avoids products, tolerances and overflow at a large origin.
    const auto junction = point_position(corner);
    const auto [low, high] = std::minmax(start[axis], end[axis]);
    if (junction[1 - axis] != start[1 - axis] || !(low < junction[axis] && junction[axis] < high)) return false;
    if (protected_overlap_point(first, true) || protected_overlap_point(duplicate, axis == 1)) return false;

    const auto preceding = corner.parent()->child("pt", corner_index - 1);
    wire.update({{"Endpoint1", corner}, {"SegmentStart1", preceding}});
    first.update({{"X", junction[0]}, {"Y", junction[1]}});
    if (axis == 1) duplicate.update({{"X", junction[0]}, {"Y", junction[1]}, {"Dir", std::int64_t{1}}});
    else duplicate.erase();
    return true;
}

bool shorten_overlap_on_selected_segment(Record& wire, std::size_t joined, std::size_t& removed_count) {
    if (!wire.child_count("Points")) return false;
    const auto points = wire.child("Points");
    const auto count = points.child_count("pt");
    if (count < 3) return false;
    const auto end = wire.target(endpoints[joined]);
    const auto start = wire.target(segment_starts[joined]);
    const auto pin = wire.target(endpoints[1 - joined]);
    const auto sheet = wire.target("Sheet");
    if (!end || end->type() != "WirePoint" || !start || !pin || pin->type() != "Pin" || !sheet) return false;
    const auto host = end->parent()->parent();
    if (host == wire || host->type() != "Wire" || host->target("Sheet") != sheet ||
            pin->parent()->parent()->target("Sheet") != sheet) return false;

    const auto point = [&](std::size_t offset) { return points.child("pt", joined == 0 ? offset : count - 1 - offset); };
    auto first = point(0);
    auto handle = point(1);
    const auto origin = point_position(*start);
    const auto junction = point_position(*end);
    const auto outgoing = point_position(point(2));
    const auto direction = first.integer("Dir");
    if (point_position(first) != origin || point_position(handle) != origin ||
            (direction != 0 && direction != 1) || handle.integer("Dir") != 1 - direction) return false;
    const auto axis = static_cast<std::size_t>(origin[0] == junction[0]);
    const auto transverse = 1 - axis;
    const auto [low, high] = std::minmax(origin[axis], outgoing[axis]);
    if (junction[transverse] != origin[transverse] || outgoing[transverse] != origin[transverse] ||
            !(low < junction[axis] && junction[axis] < high)) return false;

    const auto can_move_attachment = [&](const ReferenceUse& edge) {
        if (edge.name == "ActiveRoute") return true;
        const auto dependent = edge.source;
        if (dependent.type() != "Wire" || dependent.target("Sheet") != sheet || !dependent.child_count("Points"))
            return false;
        const std::size_t join = edge.name == endpoints[0] || edge.name == segment_starts[0] ? 0 : 1;
        if (edge.name != endpoints[join] && edge.name != segment_starts[join]) return false;
        const auto from = dependent.target(segment_starts[join]);
        const auto to = dependent.target(endpoints[join]);
        if (!((from == first && to == handle) || (from == handle && to == first))) return false;
        const auto terminal = dependent.target(endpoints[1 - join]);
        if (!terminal || terminal->type() != "Pin" || terminal->parent()->parent()->target("Sheet") != sheet)
            return false;
        const auto vertices = dependent.child("Points");
        if (vertices.child_count("pt") != 2 || point_position(vertices.child("pt", join)) != origin) return false;
        const auto far = point_position(vertices.child("pt", 1 - join));
        const auto [near_limit, far_limit] = std::minmax(origin[axis], far[axis]);
        return far[transverse] == origin[transverse] &&
            near_limit < junction[axis] && junction[axis] < far_limit;
    };
    if (!std::ranges::all_of(first.incoming(), can_move_attachment) ||
            !std::ranges::all_of(handle.incoming(), can_move_attachment)) return false;

    // The branch traverses the entire selected host segment before leaving
    // it. Any dependent attachment already passes through the new junction.
    auto endpoint_direction = direction;
    bool redundant_handle = false;
    const auto host_points = *end->parent();
    const auto next_index = end->ordinal() + 1;
    if (joined == 1 && direction == static_cast<std::int64_t>(transverse) &&
            end->integer("Dir") == static_cast<std::int64_t>(axis) && next_index < host_points.child_count("pt") &&
            !protected_overlap_point(first, true) && !protected_overlap_point(handle, true)) {
        const auto next = host_points.child("pt", next_index);
        const auto beyond = point_position(next);
        if (next.integer("Dir") == static_cast<std::int64_t>(transverse) &&
                beyond[axis] == junction[axis] && beyond[transverse] != junction[transverse]) {
            // Both host segments contain the corner. The importer selects
            // the following leg and aligns the terminal hint with the lead.
            wire.update({{"Endpoint2", next}, {"SegmentStart2", *end}});
            endpoint_direction = static_cast<std::int64_t>(axis);
            redundant_handle = !protected_overlap_point(handle, false);
        }
    }
    first.update({{"X", junction[0]}, {"Y", junction[1]}, {"Dir", endpoint_direction}});
    if (redundant_handle) {
        handle.erase();
        ++removed_count;
    } else {
        handle.update({{"X", junction[0]}, {"Y", junction[1]}});
    }
    return true;
}

std::size_t repair_overlapping_junctions(std::span<const Record> nets) {
    std::size_t changed = 0;
    for (const auto& net : nets)
        for (auto wire : children(net, "Lines", "Line"))
            if (shorten_overlapping_junction(wire)) ++changed;
    return changed;
}

std::size_t repair_overlaps_on_selected_segments(std::span<const Record> nets, std::size_t& removed_count) {
    std::size_t changed = 0;
    for (const auto& net : nets)
        for (auto wire : children(net, "Lines", "Line"))
            if (shorten_overlap_on_selected_segment(wire, 0, removed_count)
                    || shorten_overlap_on_selected_segment(wire, 1, removed_count)) ++changed;
    return changed;
}

enum class VertexUse { none, segment, direct };

struct RouteVertex {
    Record point;
    std::array<double, 2> position;
    std::int64_t direction;
    VertexUse use = VertexUse::none;
    bool changed_direction = false;
};

VertexUse vertex_use(const Record& point) {
    auto result = VertexUse::none;
    for (const auto& edge : point.incoming()) {
        if (edge.source.type() != "Wire" && edge.source.type() != "BusWire") return VertexUse::direct;
        if (edge.name != "Endpoint1" && edge.name != "Endpoint2"
                && edge.name != "SegmentStart1" && edge.name != "SegmentStart2") return VertexUse::direct;
        result = VertexUse::segment;
    }
    return result;
}

// Every attached or marked point survives coalescing. If there are fewer than
// two such points, retain the earliest unmarked vertices to complete the pair.
void coalesce_duplicate_vertices(std::vector<RouteVertex>& vertices, std::vector<Record>& removed) {
    const auto marked = [&](std::size_t i) {
        return i == 0 || i + 1 == vertices.size() || vertices[i].direction != 0 || vertices[i].use != VertexUse::none;
    };
    std::size_t output = 0;
    for (std::size_t begin = 0; begin < vertices.size();) {
        auto end = begin + 1;
        while (end < vertices.size() && vertices[end].position == vertices[begin].position) ++end;
        const auto count = end - begin;
        unsigned needed = 0;
        if (count > 2) {
            needed = 2;
            for (auto i = begin; i < end && needed != 0; ++i)
                if (marked(i)) --needed;
        }
        for (auto i = begin; i < end; ++i) {
            const bool required = marked(i);
            if (count <= 2 || required || needed) {
                if (!required && needed) --needed;
                if (output != i) vertices[output] = std::move(vertices[i]);
                ++output;
            } else removed.push_back(std::move(vertices[i].point));
        }
        begin = end;
    }
    vertices.resize(output);
}

bool on_single_axis(const RouteVertex& before, const RouteVertex& current, const RouteVertex& after) {
    if (current.direction < 0 || current.direction > 1 || current.direction != after.direction) return false;
    const auto axis = static_cast<std::size_t>(current.direction);
    return before.position[1 - axis] == after.position[1 - axis] && before.position[axis] != after.position[axis];
}

void remove_redundant_handles(std::vector<RouteVertex>& vertices, std::vector<Record>& removed) {
    // The retained prefix is also the lookup for the previous point. Backing
    // up one position after a transfer never has to shift the remaining rows.
    std::size_t output = 1;
    const auto last = vertices.size() - 1;
    for (std::size_t i = 1; i < last;) {
        auto& previous = vertices[output - 1];
        auto& current = vertices[i];
        const auto& next = vertices[i + 1];
        const bool same_entry = previous.position == current.position;
        const bool same_exit = current.position == next.position;
        if ((same_entry || same_exit) && on_single_axis(previous, current, next)) {
            const bool entry_hint = output == 1 && same_entry && previous.direction != current.direction;
            if (!entry_hint && current.use == VertexUse::none) {
                removed.push_back(std::move(current.point));
                ++i;
                continue;
            }
            if (output > 1 && same_entry && current.use == VertexUse::segment && previous.use == VertexUse::none
                    && previous.direction == 1 - current.direction) {
                current.direction = previous.direction;
                current.changed_direction = true;
                removed.push_back(std::move(previous.point));
                --output;
                continue;
            }
        }
        if (output != i) vertices[output] = std::move(current);
        ++output;
        ++i;
    }
    if (output != last) vertices[output] = std::move(vertices[last]);
    vertices.resize(output + 1);
}

std::size_t reattach_branches_at_coincident_host_end(const std::vector<RouteVertex>& vertices) {
    if (vertices.size() < 4) return 0;
    const auto& before = vertices[vertices.size() - 4];
    const auto& corner = vertices[vertices.size() - 3];
    const auto& duplicate = vertices[vertices.size() - 2];
    const auto& hint = vertices.back();
    const auto axis = static_cast<std::size_t>(before.position[0] == corner.position[0]);
    const auto cross = 1 - axis;
    if (duplicate.position != corner.position || hint.position != corner.position
            || before.position[axis] == corner.position[axis] || before.position[cross] != corner.position[cross]
            || corner.direction != static_cast<std::int64_t>(axis) || duplicate.direction != 0
            || hint.direction != static_cast<std::int64_t>(cross)) return 0;

    const auto host = *duplicate.point.parent()->parent();
    const auto sheet = host.get("Sheet");
    if (!std::holds_alternative<Record>(sheet)) return 0;
    const auto uses = duplicate.point.incoming();
    for (const auto& use : uses) {
        const auto side = use.name == endpoints[0] ? 0u : 1u;
        const auto& branch = use.source;
        if (use.name != endpoints[side] || branch.type() != "Wire" || branch == host
                || branch.parent() != host.parent() || branch.get("Sheet") != sheet
                || branch.get(segment_starts[side]) != Value{corner.point} || !branch.child_count("Points")) return 0;
        const auto pin = branch.get(endpoints[1 - side]);
        const auto* terminal = std::get_if<Record>(&pin);
        if (!terminal || terminal->type() != "Pin" || terminal->parent()->parent()->get("Sheet") != sheet) return 0;
        const auto points = branch.child("Points");
        const auto count = points.child_count("pt");
        if (count < 2) return 0;
        const auto joined = points.child("pt", side == 0 ? 0 : count - 1);
        const auto adjacent = points.child("pt", side == 0 ? 1 : count - 2);
        const auto lead = point_position(adjacent);
        if (point_position(joined) != corner.position || lead[axis] != corner.position[axis]
                || lead[cross] == corner.position[cross]
                || (side == 0 ? adjacent : joined).integer("Dir") != static_cast<std::int64_t>(cross)) return 0;
    }

    // The branch meets the same corner on the preceding nonzero leg. Once
    // those links move, ordinary coalescing can remove the unused copy.
    for (const auto& use : uses) {
        const auto side = use.name == endpoints[0] ? 0u : 1u;
        auto branch = use.source;
        branch.update({{std::string(segment_starts[side]), before.point}, {std::string(endpoints[side]), corner.point}});
    }
    return uses.size();
}

std::size_t simplify_wire_vertices(const Record& geometry, std::vector<RouteVertex>& vertices,
                                  std::vector<Record>& removed) {
    vertices.clear();
    bool coincident = false;
    for (auto point : geometry.children("pt")) {
        const auto position = point_position(point);
        coincident |= !vertices.empty() && vertices.back().position == position;
        const auto direction = point.integer("Dir");
        vertices.push_back({std::move(point), position, direction});
    }
    if (!coincident) return 0;
    const auto junctions = reattach_branches_at_coincident_host_end(vertices);
    for (auto& vertex : vertices) vertex.use = vertex_use(vertex.point);
    coalesce_duplicate_vertices(vertices, removed);
    if (vertices.size() > 2) remove_redundant_handles(vertices, removed);
    for (auto& point : removed) point.erase();
    for (auto& vertex : vertices)
        if (vertex.changed_direction) vertex.point.set("Dir", vertex.direction);
    return junctions;
}

bool normalize_corner_handle(Record& wire, const Record& points, std::size_t side) {
    if (wire.integer(modes[side]) != 1 || missing(wire, endpoints[1 - side])) return false;
    const auto start = wire.target(segment_starts[side]);
    const auto end = wire.target(endpoints[side]);
    if (!start || !end || start->parent() != end->parent()) return false;
    const auto index = start->ordinal();
    if (index == 0 || end->ordinal() != index + 1) return false;
    const auto before = start->parent()->child("pt", index - 1);
    const auto corner = point_position(*start);
    const auto beyond = point_position(*end);
    const auto earlier = point_position(before);
    const auto axis = static_cast<std::size_t>(corner[0] == beyond[0]);
    const auto cross = 1 - axis;
    if (corner == beyond || corner[cross] != beyond[cross] || corner[axis] != earlier[axis]
            || corner[cross] == earlier[cross]) return false;
    if (end->integer("Dir") != static_cast<std::int64_t>(axis)
            || start->integer("Dir") != static_cast<std::int64_t>(cross)) return false;

    const auto count = points.child_count("pt");
    auto endpoint = points.child("pt", side == 0 ? 0 : count - 1);
    auto adjacent = points.child("pt", side == 0 ? 1 : count - 2);
    const auto lead = points.child("pt", side == 0 ? 2 : count - 3);
    const auto approach = point_position(lead);
    const auto junction = point_position(endpoint);
    if ((junction != corner && junction != beyond) || point_position(adjacent) != junction
            || approach[cross] != corner[cross]) return false;
    if (beyond[axis] > corner[axis] ? approach[axis] >= corner[axis] : approach[axis] <= corner[axis]) return false;

    auto handle = side == 0 ? adjacent : endpoint;
    const auto& straight = side == 0 ? lead : adjacent;
    if (handle.integer("Dir") != static_cast<std::int64_t>(cross)
            || straight.integer("Dir") != static_cast<std::int64_t>(axis)) return false;

    // At the far end, the terminal leg retraces the entire host segment.
    // Move only a pin lead on the same sheet with no dependent wire at its end.
    const bool overlaps = junction == beyond;
    if (overlaps) {
        const auto pin = wire.target(endpoints[1 - side]);
        const auto sheet = wire.get("Sheet");
        if (!pin || pin->type() != "Pin" || !std::holds_alternative<Record>(sheet)
                || pin->parent()->parent()->get("Sheet") != sheet || end->parent()->parent()->get("Sheet") != sheet
                || protected_overlap_point(endpoint, true) || protected_overlap_point(adjacent, true)) return false;
    }
    wire.update({{std::string(endpoints[side]), *start}, {std::string(segment_starts[side]), before}});
    if (overlaps) {
        endpoint.update({{"X", corner[0]}, {"Y", corner[1]}});
        adjacent.update({{"X", corner[0]}, {"Y", corner[1]}});
    }
    handle.set("Dir", static_cast<std::int64_t>(axis));
    return true;
}

struct VertexCleanup {
    std::size_t removed = 0;
    std::size_t junctions = 0;
};

VertexCleanup simplify_route_vertices(std::span<const Record> nets) {
    VertexCleanup result;
    std::vector<RouteVertex> vertices;
    std::vector<Record> removed;
    std::vector<Record> corner_candidates;
    for (const auto& net : nets) {
        if (!net.boolean("Enabled")) continue;
        for (const auto& wire : children(net, "Lines", "Line")) {
            if (!wire.child_count("Points")) continue;
            const auto geometry = wire.child("Points");
            if (geometry.child_count("pt") < 3) continue;
            result.junctions += simplify_wire_vertices(geometry, vertices, removed);
            if (vertices.size() > 2 && (vertices[0].position == vertices[1].position
                    || vertices.back().position == vertices[vertices.size() - 2].position))
                corner_candidates.push_back(wire);
            result.removed += removed.size();
            removed.clear();
        }
    }
    // The host can have a coincident handle of its own. Wait until all
    // host point lists have settled before resolving their corner segments.
    for (auto& wire : corner_candidates) {
        const auto points = wire.child("Points");
        bool changed = false;
        for (std::size_t side = 0; side != 2; ++side) {
            if (!normalize_corner_handle(wire, points, side)) continue;
            changed = true;
            ++result.junctions;
        }
        if (changed) {
            result.junctions += simplify_wire_vertices(points, vertices, removed);
            result.removed += removed.size();
            removed.clear();
        }
    }
    return result;
}

std::size_t normalize_two_point_axes(std::span<const Record> nets) {
    std::size_t changed = 0;
    constexpr std::int64_t free_or_pin[]{-1, 0, 4};
    for (const auto& net : nets) {
        if (!net.boolean("Enabled")) continue;
        for (const auto& wire : children(net, "Lines", "Line")) {
            if (!wire.child_count("Points")) continue;
            const auto points = wire.child("Points");
            if (points.child_count("pt") != 2 || !std::ranges::all_of(modes, [&](std::string_view field) {
                    return std::ranges::find(free_or_pin, wire.integer(field)) != std::end(free_or_pin);
                })) continue;
            const auto first = points.child("pt");
            auto last = points.child("pt", 1);
            const auto dx = last.number("X") - first.number("X");
            const auto dy = last.number("Y") - first.number("Y");
            const std::int64_t direction = std::abs(dy) > std::abs(dx);
            if (last.integer("Dir") != direction) {
                last.set("Dir", direction);
                ++changed;
            }
        }
    }
    return changed;
}

void apply_power_visibility(std::span<const Record> nets, bool hide) {
    for (const auto& net : nets) {
        auto wires = children(net, "Lines", "Line");
        const auto hidden = project_wire_visibility(wires, hide);
        if (hidden) for (std::size_t index = 0; index != wires.size(); ++index)
            if (wires[index].boolean("Hidden") != (*hidden)[index])
                wires[index].set("Hidden", (*hidden)[index]);
    }
}

} // namespace

void modernize_imported_net_routes(const Record& schematic, std::string_view format, const Diagnostics& diagnostics,
                                  RouteVisibility visibility) {
    const auto nets = children(schematic, "Nets", "Net");
    if (std::ranges::none_of(nets, [](const auto& net) {
            return net.child_count("Lines") && net.child("Lines").child_count("Line");
        })) return;
    const auto hide = schematic.boolean("HidePower");
    const auto readiness = route_readiness(schematic, nets, hide && visibility == RouteVisibility::from_settings);
    if (readiness.geometry) {
        auto overlaps = repair_overlapping_junctions(nets);
        const auto junctions = repair_short_junctions(nets, format, diagnostics);
        auto cleanup = simplify_route_vertices(nets);
        // Remove extra handles before deciding whether the branch traverses
        // its selected segment and then continues beyond it.
        overlaps += repair_overlaps_on_selected_segments(nets, cleanup.removed);
        const auto directions = normalize_two_point_axes(nets);
        if ((overlaps || junctions || cleanup.junctions || cleanup.removed || directions) && diagnostics.report)
            diagnostics.report->notices.push_back({"route-modernization", std::string(format),
                "Shortened " + std::to_string(overlaps) + " overlapping junctions, repaired "
                    + std::to_string(junctions) + " short junctions and " + std::to_string(cleanup.junctions)
                    + " corner attachments, removed " + std::to_string(cleanup.removed) + " redundant route points and normalized "
                    + std::to_string(directions) + " two-point axis hints.", {},
                "Retained geometry and attachment identities describe the current routes.", Severity::info,
                Operation::import_, diagnostics.file, diagnostics.label});
    } else if (diagnostics.report) {
        diagnostics.report->notices.push_back({"route-normalization-deferred", std::string(format),
            "Unresolved attachments or inconsistent memberships prevent route normalization.", {},
            "Wire geometry and attachment constraints were retained.", Severity::warning,
            Operation::import_, diagnostics.file, diagnostics.label});
    }
    if (visibility == RouteVisibility::saved) return;
    if (!hide || readiness.visibility) apply_power_visibility(nets, hide);
    else if (diagnostics.report)
        diagnostics.report->notices.push_back({"wire-visibility-deferred", std::string(format),
            "Unresolved connections prevent power-wire visibility normalization.", {},
            "Wire visibility flags were retained.", Severity::warning,
            Operation::import_, diagnostics.file, diagnostics.label});
}

} // namespace diptrace::detail
