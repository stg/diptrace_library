#include <diptrace/detail/symbol_model.hpp>
#include <diptrace/detail/library_output.hpp>
#include <diptrace/detail/numeric.hpp>
#include <diptrace/detail/text_model.hpp>

#include <array>
#include <cmath>
#include <numbers>

namespace diptrace::detail {
namespace {
void include(std::optional<geometry::Bounds>& current, const std::optional<geometry::Bounds>& next) {
    if (next) current = current ? current->united(*next) : next;
}
geometry::Point position(const Record& record, const PhysicalProjection& projection) {
    return projection.point(record.number("X"), record.number("Y"));
}
std::vector<geometry::Point> points(const Record& shape, const PhysicalProjection& projection) {
    std::vector<geometry::Point> result;
    if (shape.child_count("Points_New")) {
        const auto vertices = shape.child("Points_New").children("pt");
        result.reserve(vertices.size());
        for (const auto& vertex : vertices) result.push_back(position(vertex, projection));
    }
    return result;
}
double pin_reach(std::int64_t type) {
    switch (type) {
    case 5: case 6: case 7: case 8: case 13: return 4.52;
    case 9: case 12: return 6.;
    case 10: return 4.;
    case 11: return 5.;
    case 14: return 6.51;
    default: return 0.;
    }
}
geometry::Bounds pin_bounds(const Record& pin, const text::Layout& layout, const SymbolLayoutProjection& projection) {
    constexpr std::array<geometry::Point, 4> inward{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
    const auto orientation = pin.integer("Orientation");
    if (orientation < 0 || orientation >= static_cast<std::int64_t>(inward.size()))
        throw std::invalid_argument("pin envelope requires a cardinal orientation");
    const auto direction = inward[static_cast<std::size_t>(orientation)];
    const auto [x, y] = position(pin, projection.geometry);
    const auto type = pin.integer("Type");
    const auto length = projection.geometry.scalar(pin.number("Length")), reach = pin_reach(type);
    const std::array line{geometry::Point{x - length * direction.x, y - length * direction.y},
                          geometry::Point{x, y}, geometry::Point{x + reach * direction.x, y + reach * direction.y}};
    auto bounds = *geometry::point_bounds(line);
    if (!pin.boolean("ShowName")) return bounds;

    const auto project = [&](std::string_view field) { return projection.geometry.scalar(pin.number(field)); };
    const auto size = projection.fractional_fonts ? project("NameFontSize") : round_integral(pin.number("NameFontSize"));
    const auto name = projection.pin_name ? projection.pin_name(pin, projection.context) : pin.text("Name");
    const auto metrics = layout.pin_name(name, {size, project("NameFontWidth"), project("NameFontScale"),
        projection.monospaced && optional_boolean(pin, "NameFontMono", false)});
    const auto gap = type == 9 || type == 12 || type == 14 ? 8.5 : type > 4 ? 6.5 : 3.;
    const auto along = gap + project("PinNameXShift");
    const auto across = project("PinNameYShift");
    const bool vertical_pin = orientation % 2 != 0;
    geometry::Point anchor{x + direction.x * along - direction.y * across,
                           y + direction.y * along + direction.x * across};
    if (orientation == 1) anchor.y += metrics.width;
    if (orientation == 2) anchor.x -= metrics.width;
    if (vertical_pin) anchor.x -= metrics.height / 2.;
    else anchor.y -= metrics.height / 2.;
    const bool vertical_text = vertical_pin != (pin.integer("PinNameRotate") == 1);
    const auto advance = vertical_text ? geometry::Point{0., -metrics.width} : geometry::Point{metrics.width, 0.};
    const auto down = vertical_text ? geometry::Point{metrics.height, 0.} : geometry::Point{0., metrics.height};
    const std::array corners{anchor, geometry::Point{anchor.x + advance.x, anchor.y + advance.y},
        geometry::Point{anchor.x + down.x, anchor.y + down.y},
        geometry::Point{anchor.x + advance.x + down.x, anchor.y + advance.y + down.y}};
    return bounds.united(*geometry::point_bounds(corners));
}
}

void expand_legacy_symbol_drawing(std::int64_t& type, std::vector<geometry::Point>& points,
                                  std::int64_t orientation) {
    if (points.size() < 2) return;
    const auto a = points[0], b = points[1];
    if (type == 10) {
        const std::array anchors{a, geometry::Point{a.x, b.y}, b, geometry::Point{b.x, a.y}};
        points = {orientation >= 0 && orientation < 4 ? anchors[static_cast<std::size_t>(orientation)] : a};
    } else if (type == 6 || type == 7) {
        const auto ticks = [](double value) { return std::llround(value * 10'000.); };
        const auto dx = std::abs(ticks(a.x) - ticks(b.x)), dy = std::abs(ticks(a.y) - ticks(b.y));
        if (std::abs(dx - dy) <= 3'000) return;
        const auto box = *geometry::point_bounds(std::array{a, b});
        const auto center = box.center();
        points.clear();
        points.reserve(type == 6 ? 31 : 30);
        for (int i = 0; i < 30; ++i) {
            const auto [cosine, sine] = geometry::rotation(2. * std::numbers::pi * i / 30.);
            points.push_back({center.x + box.width() * .5 * cosine, center.y + box.height() * .5 * sine});
        }
        if (type == 6) points.push_back(points.front());
        type = type == 6 ? 8 : 9;
    }
}

std::optional<geometry::Bounds> symbol_drawing_bounds(std::int64_t type, std::span<const geometry::Point> vertices) {
    if (type == 10) return {};
    if (type != 2) return geometry::point_bounds(vertices);
    if (vertices.size() != 3) throw std::invalid_argument("a symbol arc needs three defining points");
    return geometry::circular_arc_bounds(vertices[0], vertices[1], vertices[2]);
}
geometry::Point library_pin_in_symbol_frame(geometry::Point position, bool enabled, geometry::Point center) {
    // A disabled pin with zero coordinates carries no position to re-center.
    if (!enabled && position == geometry::Point{0., 0.}) return position;
    return {position.x - center.x, position.y - center.y};
}

std::optional<geometry::Bounds> symbol_body_bounds(const Record& part, const PhysicalProjection& projection) {
    std::optional<geometry::Bounds> bounds;
    if (part.child_count("Pins")) for (const auto& pin : part.child("Pins").children("Pin")) {
        if (!pin.boolean("Enabled")) continue;
        const auto [x, y] = position(pin, projection);
        include(bounds, geometry::Bounds{x, y, x, y});
    }
    if (part.child_count("Shapes")) for (const auto& shape : part.child("Shapes").children("Shape"))
        if (shape.boolean("Enabled") && shape.integer("Type") != 10)
            include(bounds, symbol_drawing_bounds(shape.integer("Type"), points(shape, projection)));
    return bounds;
}
std::optional<geometry::Bounds> symbol_body_bounds(LibraryImport& rows, LibraryImport::Node part, std::string_view pin_type) {
    std::optional<geometry::Bounds> bounds;
    const auto at = [&](LibraryImport::Node node, std::string_view type) -> geometry::Point {
        return {rows.number(type, node, "X"), rows.number(type, node, "Y")};
    };
    if (const auto pins = rows.child(part, "Pins")) {
        for (const auto pin : rows.children(*pins, "Pin")) {
            if (!rows.boolean(pin_type, pin, "Enabled")) continue;
            const auto [x, y] = at(pin, pin_type);
            include(bounds, geometry::Bounds{x, y, x, y});
        }
    }
    if (const auto shapes = rows.child(part, "Shapes")) {
        constexpr auto type = "SymbolDrawing";
        std::vector<geometry::Point> vertices;
        for (const auto shape : rows.children(*shapes, "Shape")) {
            if (!rows.boolean(type, shape, "Enabled") || rows.boolean(type, shape, "MarkingGenerated")) continue;
            const auto kind = rows.integer(type, shape, "Type");
            if (kind == 10) continue;
            const auto collection = rows.child(shape, "Points_New");
            if (!collection) continue;
            vertices.clear();
            for (const auto point : rows.children(*collection, "pt")) vertices.push_back(at(point, "Point"));
            include(bounds, symbol_drawing_bounds(kind, vertices));
        }
    }
    return bounds;
}
Value symbol_body_size(const Record& part, const ComputedField& property) {
    const auto bounds = symbol_body_bounds(part);
    if (!bounds) return 0.;
    return property.name == "Width" ? bounds->width() : bounds->height();
}
std::optional<geometry::Bounds> symbol_group_bounds(const Record& group, const text::Layout& layout,
                                                   const SymbolLayoutProjection& projection) {
    std::optional<geometry::Bounds> bounds;
    for (const auto& use : group.incoming()) {
        if (use.name != "Group" || !use.source.boolean("Enabled")) continue;
        const auto& member = use.source;
        if (member.kind() == "Pin") include(bounds, pin_bounds(member, layout, projection));
        else if (member.kind() == "Shape") {
            const auto type = member.integer("Type");
            if (type == 10 && projection.drawing_text) {
                include(bounds, projection.drawing_text(member, projection.context));
            } else if (type == 10) {
                const auto family = member.has("FontName") ? member.text("FontName") : std::u16string{};
                const auto style = library_text_style(member, family, projection.fractional_fonts, projection.monospaced);
                include(bounds, drawing_text_bounds(member, layout, text::DrawingKind::symbol, false, &style));
            }
            else if (type > 0) include(bounds, symbol_drawing_bounds(type, points(member, projection.geometry)));
        }
    }
    return bounds;
}
Value component_group_coordinate(const Record& group, const ComputedField& field) {
    const auto owner = group.parent();
    if (!owner || owner->kind() != "Groups") return footprint_group_coordinate(group, field);
    static const text::Layout layout({}, text::builtin_vector_font(text::VectorProfile::current));
    const auto bounds = symbol_group_bounds(group, layout);
    const auto center = bounds ? bounds->center() : geometry::Point{0, 0};
    return field.name == "X" ? center.x : center.y;
}
void validate_component_group_position(const ValidationView& view, const Record& group) {
    if (const auto owner = view.parent(group);
            owner && view.kind(*owner) != "Pattern_Groups" && view.has(group, "Position"))
        throw std::invalid_argument("explicit group position requires an attached footprint");
}
void validate_symbol_group(const ValidationView& view, const Record&, const Record& target) {
    if (!view.boolean(target, "Enabled")) throw ReferenceError("symbol group must be enabled");
}

} // namespace diptrace::detail
