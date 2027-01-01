#include "pcb_import_frame.hpp"
#include "pcb_markings.hpp"

#include <diptrace/detail/footprint_model.hpp>

#include <cmath>
#include <numbers>

namespace diptrace::detail::pcb_placement_frame {
using geometry::Point;
using geometry::Bounds;

std::vector<Node> children(LibraryImport& rows, Node node, std::string_view collection, std::string_view kind) {
    const auto list = rows.child(node, collection);
    return list ? rows.children(*list, kind) : std::vector<Node>{};
}

Point xy(LibraryImport& rows, Node node, std::string_view type) {
    return {rows.number(type, node, "X"), rows.number(type, node, "Y")};
}

std::vector<Point> points(LibraryImport& rows, Node node, std::string_view kind) {
    std::vector<Point> result;
    for (const auto item : children(rows, node, kind, "pt")) result.push_back(xy(rows, item, "Point"));
    return result;
}

PhysicalRows::PhysicalRows(LibraryImport& rows, Node pattern)
    : pads(children(rows, pattern, "Pads", "Pad")), drawings(children(rows, pattern, "Shapes", "Shape")),
      holes(children(rows, pattern, "Holes", "Hole")), dimensions(children(rows, pattern, "Dimensions", "Dimension")) {}

std::optional<Bounds> footprint_bounds(LibraryImport& rows, const PhysicalRows& body, std::int64_t type, bool fiducials,
        std::optional<double> marking_axes_angle) {
    const auto angle = marking_axes_angle.value_or(0.);
    std::optional<Bounds> result;
    const auto include = [&](const std::optional<Bounds>& bounds) {
        if (bounds) result = result ? result->united(*bounds) : *bounds;
    };
    for (const auto pad : body.pads) {
        const auto shape = rows.integer(pad_type, pad, "PadShape_New");
        if (shape == 20 && type != 20 && !fiducials) continue;
        if (std::holds_alternative<Null>(rows.get(pad_type, pad, "PadWidth_New"))
                || std::holds_alternative<Null>(rows.get(pad_type, pad, "PadHeight_New"))) continue;
        const auto contour = shape == 3 ? points(rows, pad, "PadPoints_New") : std::vector<Point>{};
        geometry::Pad physical;
        physical.shape = shape;
        physical.position = xy(rows, pad, pad_type);
        if (angle != 0.) physical.position = geometry::transform(physical.position, {}, angle);
        physical.width = rows.number(pad_type, pad, "PadWidth_New");
        physical.height = rows.number(pad_type, pad, "PadHeight_New");
        physical.angle = rows.number(pad_type, pad, "PadAngle") + angle;
        physical.corner = rows.number(pad_type, pad, "PadCorner");
        physical.surface = rows.boolean(pad_type, pad, "SurfacePad");
        physical.copper_offset = {rows.number(pad_type, pad, "PadShape_X"), rows.number(pad_type, pad, "PadShape_Y")};
        physical.polygon = contour;
        include(geometry::pad_bounds(physical));
    }
    for (const auto item : body.drawings) {
        const auto shape = rows.integer(drawing_type, item, "Type");
        if (shape > 0 && shape != 7) include(rotated_footprint_drawing_bounds(shape, points(rows, item, "Points_New"), angle));
    }
    for (const auto hole : body.holes) if (rows.boolean("Hole", hole, "Enabled")) {
        const auto center = xy(rows, hole, "Hole");
        if (marking_axes_angle) include(geometry::hole_bounds(geometry::transform(center, {}, angle), 0.));
        else include(geometry::hole_bounds(center, rows.number("Hole", hole, "Diam")));
    }
    return result;
}

void transform_footprint(LibraryImport& rows, Node pattern, const PhysicalRows& body, Point center, bool reflect,
                         bool shift_origin, FootprintDomain domain) {
    if (center.x == 0. && center.y == 0. && !reflect) return;
    struct RecordTypes { const char* pattern; const char* pad; const char* drawing; const char* hole; const char* dimension; };
    constexpr RecordTypes placed{pattern_type, pad_type, drawing_type, "Hole", dimension_type};
    constexpr RecordTypes cached{"Pattern", "LibraryPad", "LibraryPatternDrawing", "LibraryHole", "LibraryDimension"};
    const auto& types = domain == FootprintDomain::placed ? placed : cached;
    const auto sign = reflect ? -1. : 1.;
    const auto move = [&](Node node, std::string_view type, std::string_view x = "X", std::string_view y = "Y") {
        rows.update(type, node, {{std::string(x), sign * (rows.number(type, node, x) - center.x)},
            {std::string(y), rows.number(type, node, y) - center.y}});
    };
    const auto reflect_x = [&](Node node, std::string_view type, std::string_view x) {
        rows.update(type, node, {{std::string(x), -rows.number(type, node, x)}});
    };
    const auto reflect_angle = [&](Node node, std::string_view type, std::string_view name) {
        constexpr double turn = 2. * std::numbers::pi;
        const auto angle = std::fmod(-rows.number(type, node, name), turn);
        rows.update(type, node, {{std::string(name), angle < 0. ? angle + turn : angle}});
    };
    if (shift_origin) move(pattern, types.pattern, "OriginX", "OriginY");
    else if (reflect) reflect_x(pattern, types.pattern, "OriginX");
    for (const auto pad : body.pads) {
        move(pad, types.pad);
        if (!reflect) continue;
        reflect_angle(pad, types.pad, "PadAngle");
        reflect_x(pad, types.pad, "PadShape_X");
        for (const auto point : children(rows, pad, "PadPoints_New", "pt")) reflect_x(point, "Point", "X");
        for (const auto terminal : rows.children(pad, "PadTerminal")) {
            reflect_x(terminal, "PadTerminal", "X");
            reflect_angle(terminal, "PadTerminal", "Angle");
            for (const auto point : children(rows, terminal, "ShapePoints", "pt")) reflect_x(point, "Point", "X");
        }
        for (const auto collection : {"PadMask_TopSegments", "PadMask_BotSegments"})
            for (const auto item : children(rows, pad, collection, "pt")) {
                const auto x1 = rows.number("PasteSegment", item, "X1"), x2 = rows.number("PasteSegment", item, "X2");
                rows.update("PasteSegment", item, {{"X1", -x2}, {"X2", -x1}});
            }
    }
    for (const auto drawing : body.drawings) {
        for (const auto point : children(rows, drawing, "Points_New", "pt")) move(point, "Point");
        if (reflect && rows.integer(types.drawing, drawing, "Type") == 7) {
            rows.update(types.drawing, drawing, {{"TextHorz", -rows.integer(types.drawing, drawing, "TextHorz")}});
            reflect_angle(drawing, types.drawing, "TextAngle");
        }
    }
    for (const auto hole : body.holes) if (rows.boolean(types.hole, hole, "Enabled")) move(hole, types.hole);
    for (const auto dimension : body.dimensions) if (rows.boolean(types.dimension, dimension, "Enabled")) {
        move(dimension, types.dimension, "X1", "Y1");
        move(dimension, types.dimension, "X2", "Y2");
        move(dimension, types.dimension, "XD", "YD");
    }
}

bool present(LibraryImport& rows, Node node, std::string_view type, std::string_view name) {
    return rows.assembler().has(node, rows.field(type, name));
}

void size_pattern(LibraryImport& rows, Node pattern, const std::optional<Bounds>& bounds) {
    const auto width = bounds ? bounds->width() : 0., height = bounds ? bounds->height() : 0.;
    rows.update(pattern_type, pattern, {{"Width", width > 0. ? width : .001}, {"Height", height > 0. ? height : .001}});
}

void shift_fixed_marking(LibraryImport& rows, Node node, std::string_view type, const std::string& prefix, Point delta) {
    if (!present(rows, node, type, prefix + "Align") || rows.integer(type, node, prefix + "Align") != 8) return;
    const auto position = [&](std::string_view name) {
        return present(rows, node, type, name) ? rows.number(type, node, name) : 0.;
    };
    auto x = prefix + "X", y = prefix + "Y";
    const auto local_x = position(x) - delta.x, local_y = position(y) - delta.y;
    rows.update(type, node, {{std::move(x), local_x}, {std::move(y), local_y}});
}

void rebase_placement(LibraryImport& rows, Node node, Node pattern, const PhysicalRows& body, Point delta,
        bool shift_origin, bool rotate_markings) {
    if (delta.x == 0. && delta.y == 0.) return;
    transform_footprint(rows, pattern, body, delta, false, shift_origin);
    const auto angle = rows.number(component_type, node, "Angle");
    const auto position = geometry::transform(delta, xy(rows, node, component_type), angle);
    rows.update(component_type, node, {{"X", position.x}, {"Y", position.y}});
    const auto marking_delta = rotate_markings ? delta : geometry::transform(delta, {}, angle);
    for (const auto label : pcb_marking_labels) for (const auto side : pcb_marking_sides)
        shift_fixed_marking(rows, node, component_type, pcb_marking_prefix(label, "_", side), marking_delta);
    for (const auto user : children(rows, node, "UserFields", "UserField")) for (const auto side : pcb_marking_sides)
        shift_fixed_marking(rows, user, "PcbUserField", side, marking_delta);
}

} // namespace diptrace::detail::pcb_placement_frame
