#pragma once

#include <diptrace/geometry.hpp>

#include <vector>

namespace diptrace {

class Record;
class UnitRecord;

namespace geometry {

// Samples from opposite corners of an axis-aligned ellipse. A closed result
// repeats its first vertex. Coordinates use the units of the input points.
[[nodiscard]] std::vector<Point> ellipse_points(Point first, Point opposite, std::int64_t segments = 30, bool closed = false);

// Local body bounds over current records. Labels, drawing strokes and global
// placement are excluded. UnitRecord overloads return the view's length units.
[[nodiscard]] std::optional<Bounds> symbol_bounds(const Record& symbol);
[[nodiscard]] std::optional<Bounds> symbol_bounds(const UnitRecord& symbol);
[[nodiscard]] std::optional<Bounds> pattern_bounds(const Record& pattern);
[[nodiscard]] std::optional<Bounds> pattern_bounds(const UnitRecord& pattern);

} // namespace geometry
} // namespace diptrace
