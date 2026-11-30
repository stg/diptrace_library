#include <diptrace/geometry.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace diptrace::geometry {
namespace {
void finite(double value) {
    if (!std::isfinite(value)) throw std::invalid_argument("geometry requires finite coordinates and dimensions");
}
void finite(Point point) { finite(point.x); finite(point.y); }
Bounds box(double left, double top, double right, double bottom) {
    if (!std::isfinite(left) || !std::isfinite(top) || !std::isfinite(right) || !std::isfinite(bottom))
        throw std::overflow_error("geometry envelope exceeds the floating-point domain");
    return {left, top, right, bottom};
}
double ulp(double value) {
    value = std::abs(value);
    if (value <= std::numeric_limits<double>::min()) return std::numeric_limits<double>::denorm_min();
    return std::ldexp(1., std::ilogb(value) - std::numeric_limits<double>::digits + 1);
}
double cross(Point first, Point second) {
    const auto positive = first.x * second.y, negative = first.y * second.x;
    return (positive - negative) + (std::fma(first.x, second.y, -positive) - std::fma(first.y, second.x, -negative));
}
double support(const Pad& pad, Point direction) {
    if (pad.shape == 3) {
        double result = -std::numeric_limits<double>::infinity();
        for (const auto point : pad.polygon) result = std::max(result, std::fma(point.x, direction.x, point.y * direction.y));
        return result;
    }
    const auto rx = pad.width / 2, ry = pad.height / 2;
    const auto x = direction.x, y = direction.y;
    const auto magnitude = std::hypot(x, y);
    if (pad.shape == 0) return std::hypot(rx * x, ry * y);
    if (pad.shape == 1) {
        const auto radius = std::min(rx, ry);
        return radius * magnitude + (rx - radius) * std::abs(x) + (ry - radius) * std::abs(y);
    }
    if (pad.shape == 2) {
        const auto radius = std::min(pad.width, pad.height) * (std::clamp(pad.corner, 0., 50.) / 100);
        return (rx - radius) * std::abs(x) + (ry - radius) * std::abs(y) + radius * magnitude;
    }
    if (pad.shape == 4) {
        const auto cap = (-ry + rx) * y + (y < 0 ? rx * magnitude : rx * std::abs(x));
        return std::max(rx * std::abs(x) + ry * y, cap);
    }
    return rx * std::abs(x) + ry * std::abs(y);
}
}

double stable_midpoint(double first, double last) {
    finite(first); finite(last);
    const auto result = std::midpoint(first, last);
    // The endpoint ulps bound the residual after envelope construction,
    // centering and projection. Only a box straddling zero can cancel it;
    // a displaced body still retains even a subnormal translation.
    const auto resolution = (ulp(first) + ulp(last)) * .75;
    return first <= 0 && last >= 0 && std::abs(result) <= resolution ? 0. : result;
}
Point Bounds::center() const { return {stable_midpoint(left, right), stable_midpoint(top, bottom)}; }
Bounds Bounds::united(const Bounds& other) const {
    finite({left, top}); finite({right, bottom});
    finite({other.left, other.top}); finite({other.right, other.bottom});
    return box(std::min(left, other.left), std::min(top, other.top), std::max(right, other.right), std::max(bottom, other.bottom));
}
Bounds Bounds::translated(Point offset) const {
    finite(offset);
    return box(left + offset.x, top + offset.y, right + offset.x, bottom + offset.y);
}

std::pair<double, double> rotation(double radians) {
    finite(radians);
    constexpr auto pi = std::numbers::pi_v<double>, half = pi / 2;
    const auto angle = std::remainder(radians, 2 * pi);
    if (angle == 0) return {1, 0};
    if (angle == half) return {0, 1};
    if (angle == -half) return {0, -1};
    if (std::abs(angle) == pi) return {-1, 0};
    // Evaluate reflected signs from the same magnitude to avoid unnecessary
    // asymmetry between a rotation and its direct negative.
    const auto magnitude = std::abs(angle);
    return {std::cos(magnitude), std::copysign(std::sin(magnitude), angle)};
}
Point transform(Point point, Point origin, double radians) {
    finite(point); finite(origin);
    const auto [cosine, sine] = rotation(radians);
    const Point result{origin.x + std::fma(point.x, cosine, point.y * sine),
                       origin.y + std::fma(point.y, cosine, -point.x * sine)};
    if (!std::isfinite(result.x) || !std::isfinite(result.y)) throw std::overflow_error("point transform exceeds the floating-point domain");
    return result;
}
std::optional<Bounds> point_bounds(std::span<const Point> points) {
    if (points.empty()) return {};
    finite(points.front());
    Bounds result{points.front().x, points.front().y, points.front().x, points.front().y};
    for (const auto point : points.subspan(1)) {
        finite(point);
        result.left = std::min(result.left, point.x); result.right = std::max(result.right, point.x);
        result.top = std::min(result.top, point.y); result.bottom = std::max(result.bottom, point.y);
    }
    return result;
}
Bounds circular_arc_bounds(Point start, Point middle, Point end) {
    const Point points[]{start, middle, end};
    const auto endpoints = *point_bounds(points);
    if (start == end) {
        const auto x = std::midpoint(start.x, middle.x), y = std::midpoint(start.y, middle.y);
        const auto radius = std::hypot(start.x / 2 - middle.x / 2, start.y / 2 - middle.y / 2);
        return box(x - radius, y - radius, x + radius, y + radius);
    }
    Point u{middle.x - start.x, middle.y - start.y}, v{end.x - start.x, end.y - start.y};
    finite(u); finite(v);
    const auto magnitude = std::max({std::abs(u.x), std::abs(u.y), std::abs(v.x), std::abs(v.y)});
    if (!magnitude) return endpoints;
    // A power-of-two scale keeps normalizing exact in the binary domain.
    // Dividing by an arbitrary chord length perturbs the triangle before its
    // circumcenter is calculated, amplifying small translation differences.
    const auto scale = std::ldexp(1., std::ilogb(magnitude));
    u = {u.x / scale, u.y / scale}; v = {v.x / scale, v.y / scale};
    const auto determinant = cross(u, v);
    if (!determinant) return endpoints;
    const auto u2 = std::fma(u.x, u.x, u.y * u.y), v2 = std::fma(v.x, v.x, v.y * v.y);
    const Point offset{cross({u2, u.y}, {v2, v.y}) / (2 * determinant) * scale,
                       cross({u.x, u2}, {v.x, v2}) / (2 * determinant) * scale};
    finite(offset);
    const auto x = start.x + offset.x, y = start.y + offset.y, radius = std::hypot(offset.x, offset.y);
    const Point candidates[]{{x + radius, y}, {x, y + radius}, {x - radius, y}, {x, y - radius}};
    Bounds result = endpoints;
    // The chord divides the circle into its two arcs. The wanted arc lies on
    // the same side as the middle point: no angle/sweep tolerances are needed.
    const auto side = cross(v, u);
    for (const auto candidate : candidates) {
        finite(candidate);
        const Point relative{(candidate.x - start.x) / scale, (candidate.y - start.y) / scale};
        const auto candidate_side = cross(v, relative);
        if (candidate_side == 0 || std::signbit(candidate_side) == std::signbit(side)) {
            result.left = std::min(result.left, candidate.x); result.right = std::max(result.right, candidate.x);
            result.top = std::min(result.top, candidate.y); result.bottom = std::max(result.bottom, candidate.y);
        }
    }
    return result;
}
Bounds hole_bounds(Point center, double diameter) {
    finite(center); finite(diameter);
    if (diameter < 0) throw std::invalid_argument("hole diameter must be nonnegative");
    const auto radius = diameter / 2;
    return box(center.x - radius, center.y - radius, center.x + radius, center.y + radius);
}
std::optional<Bounds> pad_bounds(const Pad& pad) {
    if (pad.shape != 0 && pad.shape != 1 && pad.shape != 2 && pad.shape != 3 && pad.shape != 4 && pad.shape != 20) return {};
    if (pad.shape == 3 && pad.polygon.empty()) return {};
    finite(pad.position); finite(pad.width); finite(pad.height); finite(pad.angle); finite(pad.corner); finite(pad.copper_offset);
    for (const auto point : pad.polygon) finite(point);
    if (pad.width < 0 || pad.height < 0) throw std::invalid_argument("pad dimensions must be nonnegative");
    const auto [cosine, sine] = rotation(pad.shape == 20 ? 0 : pad.angle);
    const bool circle = pad.width == pad.height && (pad.shape == 0 || pad.shape == 1 || (pad.shape == 2 && pad.corner >= 50));
    const bool cardinal = (std::abs(cosine) == 1 && sine == 0) || (cosine == 0 && std::abs(sine) == 1);
    Bounds result;
    if (pad.shape == 20 || circle || (pad.shape <= 2 && cardinal)) {
        auto width = pad.width, height = pad.height;
        if (pad.shape != 20 && !circle && cosine == 0) std::swap(width, height);
        result = {-width / 2, -height / 2, width / 2, height / 2};
    } else result = box(-support(pad, {-cosine, -sine}), -support(pad, {sine, -cosine}),
                        support(pad, {cosine, sine}), support(pad, {-sine, cosine}));
    auto position = pad.position;
    if (pad.shape != 20 && !pad.surface) position = transform(pad.copper_offset, position, pad.angle);
    return result.translated(position);
}
std::optional<Bounds> drawing_bounds(std::int64_t type, std::span<const Point> points) {
    if (type <= 0 || type == 7) return {};
    if (type != 6) return point_bounds(points);
    if (points.size() != 3) throw std::invalid_argument("a physical arc needs three defining points");
    return circular_arc_bounds(points[0], points[1], points[2]);
}
} // namespace diptrace::geometry
