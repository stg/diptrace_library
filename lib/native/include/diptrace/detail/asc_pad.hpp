#pragma once

#include <diptrace/geometry.hpp>
#include <vector>

namespace diptrace::detail {
// A generated legacy ASC view, not authored geometry or physical design bounds.
struct PadContour {
    std::int64_t shape;
    double width, height;
    std::vector<geometry::Point> points;
};
// Recover a right angle only when it has the same four-place ASC spelling.
double asc_pad_compatibility_angle(double angle);
PadContour asc_pad_contour(std::int64_t shape, double width, double height, double corner,
                          std::span<const geometry::Point> points = {}, double angle = 0);
} // namespace diptrace::detail
