#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace diptrace::geometry {

struct Point {
    double x, y;
    friend bool operator==(Point, Point) = default;
};

struct Bounds {
    double left, top, right, bottom;
    [[nodiscard]] Point center() const;
    [[nodiscard]] double width() const noexcept { return right - left; }
    [[nodiscard]] double height() const noexcept { return bottom - top; }
    [[nodiscard]] Bounds united(const Bounds& other) const;
    [[nodiscard]] Bounds translated(Point offset) const;
    friend bool operator==(Bounds, Bounds) = default;
};

// All angles here are radians. Positive rotation is clockwise in stored design
// coordinates: (x*cos+y*sin, y*cos-x*sin). Quarter turns use exact matrices.
[[nodiscard]] std::pair<double, double> rotation(double radians);
[[nodiscard]] Point transform(Point point, Point origin = {0, 0}, double radians = 0);
[[nodiscard]] double stable_midpoint(double first, double last);
[[nodiscard]] std::optional<Bounds> point_bounds(std::span<const Point> points);
[[nodiscard]] Bounds circular_arc_bounds(Point start, Point middle, Point end);
[[nodiscard]] Bounds hole_bounds(Point center, double diameter);

// A temporary view of current physical geometry, not a file/runtime layout.
// Main-copper bounds exclude drilling, terminals, text and drawing stroke width.
struct Pad {
    std::int64_t shape = 0;
    Point position = {0, 0};
    double width = 0, height = 0, angle = 0, corner = 0;
    bool surface = false;
    Point copper_offset = {0, 0};
    std::span<const Point> polygon = {};
};
[[nodiscard]] std::optional<Bounds> pad_bounds(const Pad& pad);
[[nodiscard]] std::optional<Bounds> drawing_bounds(std::int64_t type, std::span<const Point> points);

} // namespace diptrace::geometry
