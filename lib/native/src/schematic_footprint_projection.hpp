#pragma once

#include <diptrace/detail/dch_compatibility.hpp>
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

bool prepare_schematic_pad(SchematicPadProjection& pad, std::int64_t shape, bool surface, double angle);
geometry::Bounds schematic_pad_selection(const geometry::Pad& pad, double hole_diameter);
std::optional<geometry::Bounds> schematic_drawing_selection(std::int64_t type, std::span<const geometry::Point> points);
std::vector<geometry::Point> schematic_points(const Record& owner, std::string_view kind);
struct SchematicFootprintProjection {
    enum class Frame { geometric, asc };
    SchematicFootprintProjection(const Record& pattern, bool refresh, const SchematicOutputRecords& records,
                                 Frame selection_frame = Frame::geometric);

    const bool refresh;
    std::vector<Record> pads, drawings, holes;
    LibraryFrame frame;

    // Bounds and emission use the same pad preparation. Most pads need no
    // overlay. Polygons keep the small prepared local view for this footprint.
    [[nodiscard]] SchematicPadProjection pad(std::size_t index) const;
    void measure_asc_extent();

private:
    friend std::optional<std::pair<double, double>> schematic_footprint_wire_extent(const Record&, bool);
    [[nodiscard]] std::optional<geometry::Bounds> selection_bounds(std::optional<geometry::Point> saved_center,
                                                                  Frame selection_frame = Frame::geometric);
    struct Polygon { std::size_t index; SchematicPadProjection projection; };
    std::vector<Polygon> polygons_;
};

} // namespace diptrace::detail
