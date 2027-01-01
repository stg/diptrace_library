#include "pcb_dip_encoder.hpp"
#include "pcb_dip_wire.hpp"
#include "pcb_import_placement.hpp"
#include "pcb_markings.hpp"

#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/numeric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace diptrace::detail {
namespace {
using geometry::Bounds;
using geometry::Point;
constexpr double number_limit = 100'000.;

bool in_range(Point point) {
    return std::abs(point.x) <= number_limit && std::abs(point.y) <= number_limit;
}

Point at(const Record& record, std::string_view x = "X", std::string_view y = "Y") {
    return {optional_number(record, x, 0.), optional_number(record, y, 0.)};
}

Point minus(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }

bool same_or_adjacent(double value, double expected) {
    return value == expected || std::nextafter(value, expected) == expected;
}

bool midpoint_recovers_binary_position(double value, double displacement, double saved) {
    const auto midpoint = (std::floor(value * 10'000.) + .5) / 10'000.;
    // Measure after the same translation. Unit scaling and subtraction can
    // put the recentered value farther from the midpoint than its own ulp.
    return same_or_adjacent(midpoint + displacement, saved);
}

bool on_shifted_grid(Point point, Point shift, double (*coordinate)(double)) {
    const auto relative = minus(point, shift);
    const auto matches = [coordinate](double value, double offset, double local) {
        const auto saved = coordinate(local);
        // Check the inverse sums as well. Cancellation can make the residual
        // differ by several of its own floating-point steps near zero.
        return same_or_adjacent(local, saved) || same_or_adjacent(value, saved + offset)
            || same_or_adjacent(offset, value - saved);
    };
    return matches(point.x, shift.x, relative.x) && matches(point.y, shift.y, relative.y);
}

bool same_saved_displacement(Point first, Point last, Point displacement) {
    if (!in_range(first) || !in_range(last) || !in_range(displacement)) return false;
    const auto same_axis = [](double a, double b, double step) {
        return static_cast<std::int64_t>(wire::number_ticks(b)) - wire::number_ticks(a) == wire::number_ticks(step);
    };
    return same_axis(first.x, last.x, displacement.x) && same_axis(first.y, last.y, displacement.y);
}

template<class Visit>
void fixed_markings(const Record& record, std::string_view prefix, Visit visit) {
    const std::string stem{prefix};
    if (optional_integer(record, stem + "Align", 0) == 8)
        visit(at(record, stem + "X", stem + "Y"));
}

template<class Visit>
void fixed_placement_markings(const Record& component, Visit visit) {
    for (const auto label : pcb_marking_labels) for (const auto side : pcb_marking_sides)
        fixed_markings(component, pcb_marking_prefix(label, "_", side), visit);
    for (const auto& field : pcb_children(component, "UserFields", "UserField"))
        for (const auto side : pcb_marking_sides) fixed_markings(field, side, visit);
}

void project_refdes_positions(PcbPlacementOutput& placed, const Record& board,
        std::span<const Record> drawings, const ExportNotices& notices) {
    const auto captions = pcb_unique_refdes_drawings(drawings, [](const Record& row, std::string_view field) {
        return row.integer(field);
    });
    const auto& component = placed.component;
    for (std::size_t side = 0; side < captions.size(); ++side) {
        if (!captions[side]) continue;
        const auto& drawing = drawings[*captions[side]];
        if (!optional_boolean(drawing, "MarkingGenerated", false)) continue;
        const auto prefix = pcb_marking_prefix("RefDes", "_", pcb_marking_sides[side]);
        if (optional_integer(component, prefix + "Align", 0) != 8 ||
                !component.has(prefix + "X") || !component.has(prefix + "Y")) continue;
        auto show = optional_integer(component, prefix + "Show", 0);
        if (!show) show = optional_integer(board, pcb_marking_prefix("RefDes", "_Global_", pcb_marking_sides[side]) + "Show",
                                           side == 0 ? 1 : 2);
        if (show != 1) continue;
        const auto points = pcb_children(drawing, "Points_New", "pt");
        const auto lines = pcb_children(drawing, "TextLine", "pt");
        if (points.size() != 1 || lines.size() != 1 || lines.front().text("Text") != component.text("RefDes")) continue;
        const auto anchor = at(component, prefix + "X", prefix + "Y");
        const auto position = placed.marking_axes_angle ? geometry::transform(anchor, {}, -*placed.marking_axes_angle) : anchor;
        if (position == at(points.front())) continue;
        placed.marking_positions.emplace_back(drawing.ordinal(), position);
        notices.add("pcb-generated-refdes-position", "Rebuilt a generated reference designation position from its explicit marking settings.",
            drawing, "The authored marking position is retained.", Severity::info);
    }
}
} // namespace

std::optional<geometry::Point> PcbPlacementOutput::marking_position(const Record& drawing) const {
    if (marking_positions.empty() || !drawing.valid()) return {};
    const auto ordinal = drawing.ordinal();
    const auto found = std::ranges::find_if(marking_positions, [ordinal](const auto& entry) { return entry.first == ordinal; });
    return found == marking_positions.end() ? std::nullopt : std::optional{found->second};
}

geometry::Point PcbPlacementOutput::marking_shift() const {
    return marking_axes_angle ? geometry::transform(shift, {}, *marking_axes_angle) : shift;
}

PcbPlacementOutput pcb_placement_output(const Record& component, const Record& board, bool show_fiducials, const ExportNotices& notices,
                                        Format format) {
    const bool ascii = format == Format::asc;
    const auto coordinate = ascii ? round_four_decimals : +[](double value) { return wire::number_ticks(value) / 10'000.; };
    const auto pattern = component.child("Pattern");
    const auto kind = project_pcb_placement_kind(component, notices);
    const bool enabled = optional_boolean(component, "Enabled", true);
    PcbPlacementOutput output{component, pattern, at(component), {.001, .001}, {}, component.number("Angle"),
        kind, enabled && pcb_standalone_hidden_markings(kind)};
    if (!optional_boolean(board, "CompRotate", pcb_default_rotate_markings)) output.marking_axes_angle = output.angle;
    const auto pad_rows = pcb_children(pattern, "Pads", "Pad");
    const auto drawing_rows = pcb_children(pattern, "Shapes", "Shape");
    const auto hole_rows = pcb_children(pattern, "Holes", "Hole");
    if (enabled && !output.hide_markings && (format == Format::asc || format == Format::dip))
        project_refdes_positions(output, board, drawing_rows, notices);
    const bool independent_origin = kind != 15 && kind != 16;
    const auto visibility = optional_integer(component, "ShowFiducial", 0);
    const bool include_fiducials = kind == 20 || visibility == 1 || (visibility == 0 && show_fiducials);
    output.marking_include_fiducials = include_fiducials;
    const auto origin = at(pattern, "OriginX", "OriginY");

    std::optional<Bounds> body, extent;
    std::vector<Point> binary_points;
    const auto include = [](std::optional<Bounds>& box, const Bounds& additional) {
        box = box ? box->united(additional) : additional;
    };
    const auto limit = [&](Point point) {
        include(extent, {point.x, point.y, point.x, point.y});
        if (!ascii) binary_points.push_back(point);
    };
    const auto on_grid = [&](double value) {
        if (!ascii && std::abs(value) > number_limit) return false;
        return same_or_adjacent(value, coordinate(value));
    };
    bool anchors_on_grid = on_grid(output.position.x) && on_grid(output.position.y);
    bool body_settings_on_grid = true;
    const auto test_body_grid = [&](double value) {
        body_settings_on_grid = body_settings_on_grid && on_grid(value);
    };
    const auto anchor = [&](Point point) {
        if (!ascii) limit(point);
        anchors_on_grid = anchors_on_grid && on_grid(point.x) && on_grid(point.y);
    };
    const auto physical = [&](const Record& record) {
        // Text and binary place generated captions relative to the body.
        if (const auto bounds = footprint_object_bounds(record)) include(body, *bounds);
    };
    const auto visible_pad = [&](const Record& pad) {
        return !std::holds_alternative<Null>(pad.get("PadWidth_New"))
            && !std::holds_alternative<Null>(pad.get("PadHeight_New"))
            && (include_fiducials || pad.integer("PadShape_New") != 20);
    };
    for (const auto& pad : pad_rows) {
        anchor(at(pad));
        if (visible_pad(pad)) physical(pad);
        for (const auto name : {"PadAngle", "PadWidth_New", "PadHeight_New", "PadShape_X", "PadShape_Y", "PadCorner"})
            if (pad.has(name) && !std::holds_alternative<Null>(pad.get(name))) test_body_grid(pad.number(name));
        for (const auto& point : pcb_children(pad, "PadPoints_New", "pt")) {
            test_body_grid(point.number("X"));
            test_body_grid(point.number("Y"));
        }
    }
    for (const auto& drawing : drawing_rows) {
        const auto type = drawing.integer("Type");
        if (type <= 0) {
            if (!ascii) for (const auto& point : pcb_children(drawing, "Points_New", "pt"))
                binary_points.push_back(at(point));
            continue;
        }
        if (ascii && type == 7) continue;
        if (type != 7) physical(drawing);
        if (const auto position = output.marking_position(drawing)) {
            limit(*position);
            continue;
        }
        for (const auto& point : pcb_children(drawing, "Points_New", "pt")) {
            if (type != 7) anchor(at(point));
            else limit(at(point));
        }
    }
    for (const auto& hole : hole_rows) if (hole.boolean("Enabled")) {
        physical(hole);
        anchor(at(hole));
        test_body_grid(hole.number("Diam"));
    }

    if (!body) return output;
    const auto finish = [&] {
        if (!ascii && output.shift != Point{})
            notices.add("binary-footprint-frame", "Selected a stable DIP footprint frame.", component,
                "Placement is compensated so board geometry remains in place.", Severity::info);
        if (!ascii && (!anchors_on_grid || !body_settings_on_grid || output.shift != Point{})) {
            const PhysicalProjection projection{output.shift, coordinate};
            body.reset();
            const auto project = [&](const Record& row) {
                if (const auto bounds = footprint_object_bounds(row, projection)) include(body, *bounds);
            };
            for (const auto& pad : pad_rows) if (visible_pad(pad)) project(pad);
            for (const auto& drawing : drawing_rows) project(drawing);
            for (const auto& hole : hole_rows) if (hole.boolean("Enabled")) project(hole);
        }
        if (body) {
            // The compatibility dimensions describe the same geometry received
            // from the binary stream. Caption positions are in the source frame.
            const auto center = body->center();
            output.body_center = ascii ? center : Point{center.x + output.shift.x, center.y + output.shift.y};
            if (body->width() > 0.) output.dimensions.x = body->width();
            if (body->height() > 0.) output.dimensions.y = body->height();
        }
        return output;
    };
    // Translation can improve the stored anchors. A pad angle, a size or
    // a contour relative to a pad still rounds in whichever frame we use.
    if ((!independent_origin && !ascii) || !enabled) return finish();

    bool fixed_board_marking = false;
    if (independent_origin && output.marking_axes_angle && !output.hide_markings
            && geometry::rotation(*output.marking_axes_angle) != std::pair{1., 0.}) {
        fixed_placement_markings(component, [&](Point) { fixed_board_marking = true; });
    }
    if (anchors_on_grid && !fixed_board_marking) return finish();

    const auto extra_anchors = [&](const auto& visit) {
        const auto marking = [&](Point point) {
            visit(output.marking_axes_angle ? geometry::transform(point, {}, -*output.marking_axes_angle) : point);
        };
        visit(origin);
        for (const auto& dimension : pcb_children(pattern, "Dimensions", "Dimension")) if (dimension.boolean("Enabled")) {
            visit(at(dimension, "X1", "Y1"));
            visit(at(dimension, "X2", "Y2"));
            visit(at(dimension, "XD", "YD"));
        }
        fixed_placement_markings(component, marking);
    };
    if (!ascii) extra_anchors(limit);

    if (fixed_board_marking) {
        // The editor centers the footprint before rebuilding fixed markings.
        // A centered frame keeps their board-axis offsets tied to the pivot.
        constexpr double half_coordinate_step = .00005;
        const auto center = body->center();
        const auto fits = [&](Point pivot, Point shift) {
            if (ascii) return std::abs(pivot.x) < unique_four_decimal_limit && std::abs(pivot.y) < unique_four_decimal_limit;
            return in_range(pivot) && in_range(minus({extent->left, extent->top}, shift))
                && in_range(minus({extent->right, extent->bottom}, shift));
        };
        if (std::abs(center.x) <= half_coordinate_step && std::abs(center.y) <= half_coordinate_step
                && fits(output.position, {})) return finish();
        const auto pivot = geometry::transform(center, output.position, ascii ? coordinate(output.angle) : output.angle);
        if (fits(pivot, center)) {
            output.shift = center;
            output.position = pivot;
            return finish();
        }
    }
    if (anchors_on_grid) return finish();

    const bool source_in_range = !ascii && in_range(output.position) &&
        in_range({extent->left, extent->top}) && in_range({extent->right, extent->bottom});
    const auto recover_grid = [&] {
        if (!independent_origin || !body_settings_on_grid || (!ascii && !source_in_range)) return false;
        const auto saved_angle = coordinate(output.angle);
        if ((ascii ? saved_angle : restore_stored_degree_angle(saved_angle)) != output.angle) return false;
        // Centering a previously printed body can leave a common fractional
        // offset in its coordinates. Recover that grid if the pivot and every
        // saved anchor still fit exactly in it, without rounding board geometry.
        const Point shift{origin.x - coordinate(origin.x), origin.y - coordinate(origin.y)};
        if (shift == Point{}) return false;
        const auto pivot = geometry::transform(shift, output.position, output.angle);
        const auto addressable = [ascii](Point point) {
            if (!ascii) return in_range(point);
            return std::abs(point.x) < unique_four_decimal_limit && std::abs(point.y) < unique_four_decimal_limit;
        };
        if (!addressable(pivot) || !on_grid(pivot.x) || !on_grid(pivot.y)) return false;
        const auto fits = [&](Point point) {
            return addressable(point) && addressable(minus(point, shift)) && on_shifted_grid(point, shift, coordinate);
        };
        if (ascii) {
            for (const auto& pad : pad_rows) if (!fits(at(pad))) return false;
            for (const auto& drawing : drawing_rows) if (drawing.integer("Type") > 0) {
                if (const auto position = output.marking_position(drawing)) {
                    if (!fits(*position)) return false;
                } else for (const auto& point : pcb_children(drawing, "Points_New", "pt"))
                    if (!fits(at(point))) return false;
            }
            for (const auto& hole : hole_rows) if (hole.boolean("Enabled") && !fits(at(hole))) return false;
            bool fits_extra = true;
            extra_anchors([&](Point point) { fits_extra = fits_extra && fits(point); });
            if (!fits_extra) return false;
        } else {
            if (!std::ranges::all_of(binary_points, fits)) return false;
            // Keep the established origin-based frame when it also preserves
            // every anchor, including when a text pivot falls at a half tick.
            const auto origin_pivot = geometry::transform(origin, output.position, output.angle);
            if (on_grid(origin_pivot.x) && on_grid(origin_pivot.y) && std::ranges::all_of(binary_points, [&](Point point) {
                    return in_range(minus(point, origin)) && on_shifted_grid(point, origin, coordinate);
                })) return false;
        }
        output.shift = shift;
        output.position = pivot;
        return true;
    };
    const auto use = [&](Point shift) {
        if (!ascii && (!in_range(minus({extent->left, extent->top}, shift)) ||
            !in_range(minus({extent->right, extent->bottom}, shift)))) return false;
        // ASC recenters using the angle it reads from the same placement.
        // Compensate in that frame to avoid adding a second, angle-dependent
        // translation to the four-place coordinate rounding.
        const auto frame_angle = ascii ? coordinate(output.angle) : output.angle;
        const auto compensated = geometry::transform(shift, output.position, frame_angle);
        if (!ascii && !in_range(compensated)) return false;
        if (source_in_range && in_range(shift)) {
            // Equivalent grids normally keep the existing frame. At a
            // rounding boundary, text recentering can make that decision
            // alternate. Prefer an exact shifted frame only at that boundary.
            const Point local_step{coordinate(shift.x), coordinate(shift.y)};
            const auto board_step = geometry::transform(local_step, {}, output.angle);
            if (on_grid(board_step.x) && on_grid(board_step.y)
                    && same_saved_displacement(output.position, compensated, board_step)
                    && std::ranges::all_of(binary_points, [&](Point point) {
                        return same_saved_displacement(minus(point, shift), point, local_step);
                    })) {
                const auto exact_step = geometry::transform(shift, {}, output.angle);
                if (!midpoint_recovers_binary_position(output.position.x, exact_step.x, coordinate(compensated.x)) &&
                    !midpoint_recovers_binary_position(output.position.y, exact_step.y, coordinate(compensated.y)))
                    return true;
                const bool shifted_on_grid = on_grid(compensated.x) && on_grid(compensated.y)
                    && std::ranges::all_of(binary_points, [shift, coordinate](Point point) {
                        return in_range(minus(point, shift)) && on_shifted_grid(point, shift, coordinate);
                    });
                if (!shifted_on_grid) return true;
                const auto reopened_step = geometry::transform(local_step, {}, restore_stored_degree_angle(coordinate(output.angle)));
                if (!same_or_adjacent(reopened_step.x, board_step.x) || !same_or_adjacent(reopened_step.y, board_step.y))
                    return true;
            }
        }
        output.shift = shift;
        output.position = compensated;
        return true;
    };
    const auto apply = [&] {
        if (independent_origin && use(origin)) return true;
        for (const auto& pad : pad_rows) if (use(at(pad))) return true;
        for (const auto& drawing : drawing_rows) {
            const auto type = drawing.integer("Type");
            if (type > 0 && type != 7)
                for (const auto& point : pcb_children(drawing, "Points_New", "pt")) if (use(at(point))) return true;
        }
        for (const auto& hole : hole_rows) if (hole.boolean("Enabled") && use(at(hole))) return true;
        return false;
    };
    if (!recover_grid()) (void)apply();
    return finish();
}

} // namespace diptrace::detail
