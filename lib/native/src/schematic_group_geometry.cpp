#include "schematic_group_geometry.hpp"

#include <cmath>
#include <stdexcept>

namespace diptrace::detail {
namespace {

using geometry::Bounds;
using geometry::Point;

Point coordinates(const Record& point) { return {point.number("X"), point.number("Y")}; }

std::optional<Bounds> path_bounds(const Record& member, std::string_view list, bool circular_arc = false) {
    if (!member.child_count(list)) return {};
    const auto points = member.child(list).children("pt");
    if (circular_arc) {
        if (points.size() != 3) return {};
        const auto first = coordinates(points[0]), middle = coordinates(points[1]), last = coordinates(points[2]);
        try {
            return geometry::circular_arc_bounds(first, middle, last);
        } catch (const std::invalid_argument&) {
            return {};
        } catch (const std::overflow_error&) {
            return {};
        }
    }

    std::optional<Bounds> bounds;
    for (const auto& point : points) {
        const auto [x, y] = coordinates(point);
        const Bounds vertex{x, y, x, y};
        bounds = bounds ? bounds->united(vertex) : vertex;
    }
    return bounds;
}

std::optional<Bounds> member_bounds(const Record& member) {
    const auto type = member.type();
    if (type == "Part") {
        // The placed dimensions already lie in sheet axes, including quarter-turn placements.
        const auto half_width = member.number("Width") / 2.;
        const auto half_height = member.number("Height") / 2.;
        if (half_width < 0. || half_height < 0.) return {};
        const auto [x, y] = coordinates(member);
        const Bounds bounds{x - half_width, y - half_height, x + half_width, y + half_height};
        if (std::isfinite(bounds.left) && std::isfinite(bounds.right) &&
            std::isfinite(bounds.top) && std::isfinite(bounds.bottom)) return bounds;
        return {};
    }
    if (type == "Wire" || type == "BusWire") return path_bounds(member, "Points");
    if (type == "Table") return Bounds{member.number("X1"), member.number("Y1"),
        member.number("X2"), member.number("Y2")};
    if (type == "SheetDrawing") {
        const auto shape = member.integer("Type");
        if (shape >= 1 && shape <= 9) return path_bounds(member, "Points_New", shape == 2);
    }
    return {};
}

} // namespace

std::optional<Point> schematic_group_origin(std::span<const ReferenceUse> members) {
    if (members.size() < 2) return {};
    std::optional<Bounds> bounds;
    for (const auto& use : members) {
        const auto member = member_bounds(use.source);
        if (!member) return {};
        bounds = bounds ? bounds->united(*member) : *member;
    }
    return bounds->center();
}

} // namespace diptrace::detail
