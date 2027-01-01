#include <diptrace/detail/asc_pad.hpp>
#include <diptrace/detail/numeric.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace diptrace::detail {
namespace {
void arc(std::vector<geometry::Point>& output, geometry::Point center, double radius,
         double first, double last, int steps, bool interior = false) {
    for (int i = interior ? 1 : 0; i < (interior ? steps : steps + 1); ++i) {
        const auto [cosine, sine] = geometry::rotation(first + (last - first) * i / steps);
        output.push_back({center.x + radius * cosine, center.y + radius * sine});
    }
}
}
double asc_pad_compatibility_angle(double angle) {
    constexpr auto quarter_turn = std::numbers::pi / 2;
    const auto orthogonal = round_integral(angle / quarter_turn) * quarter_turn;
    return std::isfinite(orthogonal) && round_four_decimals(orthogonal) == angle ? orthogonal : angle;
}

PadContour asc_pad_contour(std::int64_t shape, double width, double height, double corner,
                           std::span<const geometry::Point> points, double angle) {
    for (const auto value : {width, height, corner, angle})
        if (!std::isfinite(value)) throw std::invalid_argument("pad contour requires finite dimensions and angle");
    PadContour result{shape, width, height, {points.begin(), points.end()}};
    auto& outline = result.points;
    const auto a = width / 2, b = height / 2;
    constexpr auto pi = std::numbers::pi;
    if (shape == 0 && std::abs(width - height) > .02) {
        outline.clear(); outline.reserve(20);
        for (int i = 0; i < 20; ++i) {
            const auto [cosine, sine] = geometry::rotation(i * pi / 10);
            outline.push_back({a * cosine, b * sine});
        }
        result.shape = 3;
    } else if (shape == 1 && std::abs(width - height) > .02) {
        outline.clear(); outline.reserve(16);
        if (width > height) {
            arc(outline, {a - b, 0}, b, pi / 2, -pi / 2, 7);
            arc(outline, {-a + b, 0}, b, 3 * pi / 2, pi / 2, 7);
        } else {
            arc(outline, {0, b - a}, a, pi, 0, 7);
            arc(outline, {0, -b + a}, a, 0, -pi, 7);
        }
        result.shape = 3;
    } else if (shape == 2) {
        outline.clear();
        if (corner < .001) outline = {{-a, -b}, {a, -b}, {a, b}, {-a, b}};
        else {
            const auto radius = std::min(width, height) * corner / 100;
            const geometry::Point centers[]{{a - radius, -b + radius}, {a - radius, b - radius},
                {-a + radius, b - radius}, {-a + radius, -b + radius}};
            const geometry::Point edges[][2]{{{-a + radius, -b}, {a - radius, -b}}, {{a, -b + radius}, {a, b - radius}},
                {{a - radius, b}, {-a + radius, b}}, {{-a, b - radius}, {-a, -b + radius}}};
            outline.reserve(28);
            for (int i = 0; i < 4; ++i) {
                outline.insert(outline.end(), std::begin(edges[i]), std::end(edges[i]));
                arc(outline, centers[i], radius, (i - 1) * pi / 2, i * pi / 2, 6, true);
            }
        }
        result.shape = 3;
    } else if (shape == 4) {
        const geometry::Point center{0, -b + a};
        outline = {{a, b}, {-a, b}};
        arc(outline, center, a, pi, 2 * pi, 12);
        if (center.y > b + .0001) {
            const auto ratio = height / a;
            for (std::size_t i = 2; i < outline.size(); ++i) outline[i].y = -b + (outline[i].y + b) * ratio;
        }
        result.shape = 3;
    }
    if (result.shape == 3 && !outline.empty()) {
        result.width = result.height = 0;
        for (auto& point : outline) {
            point = geometry::transform(point, {0, 0}, angle);
            // These legacy dimensions use positive half extents around the pad
            // origin. They intentionally differ from a physical bounding box.
            result.width = std::max(result.width, 2 * point.x);
            result.height = std::max(result.height, 2 * point.y);
        }
    }
    return result;
}
} // namespace diptrace::detail
