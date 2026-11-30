#include <diptrace/design_geometry.hpp>

#include <diptrace/detail/footprint_model.hpp>
#include <diptrace/detail/symbol_model.hpp>
#include <diptrace/unit_view.hpp>

#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace diptrace::geometry {
namespace {

std::optional<Bounds> in_units(std::optional<Bounds> bounds, LengthUnit unit) {
    if (!bounds) return {};
    const LengthScale scale(unit);
    return Bounds{scale.from_shared(bounds->left), scale.from_shared(bounds->top),
                  scale.from_shared(bounds->right), scale.from_shared(bounds->bottom)};
}

} // namespace

std::vector<Point> ellipse_points(Point first, Point opposite, std::int64_t segments, bool closed) {
    if (segments < 3) throw std::invalid_argument("an ellipse needs at least three segments");
    std::vector<Point> result;
    const auto count = static_cast<std::uint64_t>(segments) + closed;
    if (count > result.max_size()) throw std::length_error("ellipse point count exceeds the container limit");
    const auto bounds = *point_bounds(std::array{first, opposite});
    const auto center = bounds.center();
    const auto rx = bounds.right / 2 - bounds.left / 2, ry = bounds.bottom / 2 - bounds.top / 2;
    result.reserve(static_cast<std::size_t>(count));
    for (std::int64_t index = 0; index < segments; ++index) {
        const auto angle = 2 * std::numbers::pi * (static_cast<double>(index) / static_cast<double>(segments));
        const auto [cosine, sine] = rotation(angle);
        result.push_back({center.x + rx * cosine, center.y + ry * sine});
    }
    if (closed) result.push_back(result.front());
    return result;
}

std::optional<Bounds> symbol_bounds(const Record& symbol) {
    const auto type = symbol.type();
    if (type != "Part" && type != "CachedPart" && type != "LibraryPart")
        throw std::invalid_argument("symbol bounds require a placed or library symbol");
    return detail::symbol_body_bounds(symbol);
}

std::optional<Bounds> symbol_bounds(const UnitRecord& symbol) {
    return in_units(symbol_bounds(symbol.model()), symbol.unit());
}

std::optional<Bounds> pattern_bounds(const Record& pattern) {
    const auto type = pattern.type();
    if (type != "Pattern" && type != "PcbPattern") throw std::invalid_argument("pattern bounds require a footprint");
    std::optional<Bounds> bounds;
    const auto include = [&](const Record& object) {
        if (const auto current = detail::footprint_object_bounds(object))
            bounds = bounds ? bounds->united(*current) : current;
        else if (object.kind() == "Pad")
            throw std::invalid_argument("unsupported pad contour at " + object.path());
    };
    if (pattern.child_count("Pads")) {
        const auto pads = pattern.child("Pads").children("Pad");
        for (std::size_t index = 0; index < pads.size(); ++index) {
            const auto& pad = pads[index];
            // Schematic footprints have boundary slots. Placed PCB and
            // standalone physical pads use ordinary children throughout.
            if (pad.type() == "Pad" && (index == 0 || index + 1 == pads.size())) continue;
            if (pad.integer("PadShape_New") != 3 && pad.number("PadWidth_New") == 0 && pad.number("PadHeight_New") == 0) continue;
            include(pad);
        }
    }
    if (pattern.child_count("Shapes"))
        for (const auto& shape : pattern.child("Shapes").children("Shape")) include(shape);
    if (pattern.child_count("Holes"))
        for (const auto& hole : pattern.child("Holes").children("Hole"))
            if (hole.boolean("Enabled")) include(hole);
    return bounds;
}

std::optional<Bounds> pattern_bounds(const UnitRecord& pattern) {
    return in_units(pattern_bounds(pattern.model()), pattern.unit());
}

} // namespace diptrace::geometry
