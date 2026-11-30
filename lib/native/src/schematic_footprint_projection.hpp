#pragma once

#include <diptrace/detail/library_output.hpp>

namespace diptrace::detail {

class SchematicOutputRecords;

// Geometry used by the receiving schematic's footprint view. Local pad
// contours move with their pad anchors when a surface polygon is recentered.
struct SchematicPadProjection {
    geometry::Point anchor;
    double width, height, corner;
    bool standard;
    std::vector<geometry::Point> points;
};

std::vector<geometry::Point> schematic_points(const Record& owner, std::string_view kind);
SchematicPadProjection schematic_pad(const Record& pad, bool refresh_polygon);
geometry::Bounds schematic_pad_selection(const Record& pad, const SchematicPadProjection&);

struct SchematicFootprintProjection {
    SchematicFootprintProjection(const Record& pattern, bool refresh, const SchematicOutputRecords& records);

    const bool refresh;
    std::vector<Record> pads, drawings, holes;
    LibraryFrame frame;

    // Bounds and emission use the same pad preparation. Most pads need no
    // overlay. Polygons keep the small prepared local view for this footprint.
    [[nodiscard]] SchematicPadProjection pad(std::size_t index) const;

private:
    struct Polygon { std::size_t index; SchematicPadProjection projection; };
    std::vector<Polygon> polygons_;
};

} // namespace diptrace::detail
