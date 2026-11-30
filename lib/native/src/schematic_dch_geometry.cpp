#include "schematic_dch_input.hpp"

#include <diptrace/detail/symbol_model.hpp>

#include <algorithm>
#include <cmath>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;
using geometry::Bounds;
using geometry::Point;

void include(std::optional<Bounds>& bounds, const std::optional<Bounds>& next) {
    if (next) bounds = bounds ? bounds->united(*next) : next;
}

Point coordinates(LibraryImport& rows, std::string_view type, Node node) {
    return {rows.number(type, node, "X"), rows.number(type, node, "Y")};
}

std::vector<Point> vertices(LibraryImport& rows, Node drawing) {
    const auto points = rows.children(*rows.child(drawing, "Points_New"), "pt");
    std::vector<Point> result;
    result.reserve(points.size());
    for (const auto point : points) result.push_back(coordinates(rows, "Point", point));
    return result;
}

std::optional<Bounds> symbol_bounds(LibraryImport& rows, Node symbol, std::string_view pin_type) {
    std::optional<Bounds> body;
    for (const auto pin : rows.children(*rows.child(symbol, "Pins"), "Pin")) {
        if (!rows.boolean(pin_type, pin, "Enabled")) continue;
        const auto [x, y] = coordinates(rows, pin_type, pin);
        include(body, Bounds{x, y, x, y});
    }
    for (const auto shape : rows.children(*rows.child(symbol, "Shapes"), "Shape")) {
        constexpr std::string_view type = "SymbolDrawing";
        if (!rows.boolean(type, shape, "Enabled") || rows.boolean(type, shape, "MarkingGenerated")) continue;
        const auto kind = rows.integer(type, shape, "Type");
        if (kind != 10) include(body, symbol_drawing_bounds(kind, vertices(rows, shape)));
    }
    return body;
}

std::optional<Bounds> footprint_bounds(LibraryImport& rows, Node pattern) {
    std::optional<Bounds> body;
    const auto pads = rows.children(*rows.child(pattern, "Pads"), "Pad");
    // Restore the historical selection envelope from the nominal rectangular
    // pad extents. A pre-extension pad can only have a saved quarter turn.
    for (std::size_t i = 1; i + 1 < pads.size(); ++i) {
        const auto pad = pads[i];
        auto width = std::abs(rows.number("Pad", pad, "PadWidth_New"));
        auto height = std::abs(rows.number("Pad", pad, "PadHeight_New"));
        if (!width && !height) continue;
        if (geometry::rotation(rows.number("Pad", pad, "PadAngle")).first == 0) std::swap(width, height);
        const auto [x, y] = coordinates(rows, "Pad", pad);
        include(body, Bounds{x - width / 2., y - height / 2., x + width / 2., y + height / 2.});
    }
    for (const auto drawing : rows.children(*rows.child(pattern, "Shapes"), "Shape")) {
        const auto kind = rows.integer("PatternDrawing", drawing, "Type");
        if (kind > 0 && kind != 7) include(body, geometry::drawing_bounds(kind, vertices(rows, drawing)));
    }
    for (const auto hole : rows.children(*rows.child(pattern, "Holes"), "Hole"))
        if (rows.boolean("Hole", hole, "Enabled"))
            include(body, geometry::hole_bounds(coordinates(rows, "Hole", hole), rows.number("Hole", hole, "Diam")));
    return body;
}

void restore_size(LibraryImport& rows, std::string_view type, Node node, const std::optional<Bounds>& bounds, double minimum) {
    rows.update(type, node, {{"Width", std::max(minimum, bounds ? bounds->width() : 0.)},
        {"Height", std::max(minimum, bounds ? bounds->height() : 0.)}});
}

void restore_legacy_footprint(LibraryImport& rows, Node pattern) {
    restore_size(rows, "Pattern", pattern, footprint_bounds(rows, pattern), .0001);
    (void)rows.append("LocalGroups", pattern, "Pattern_Groups");
    const auto pads = rows.children(*rows.child(pattern, "Pads"), "Pad");
    for (const auto side : {"PadMask_TopSegments", "PadMask_BotSegments"}) {
        (void)rows.append("PasteSegments", pattern, side);
        for (const auto pad : pads) (void)rows.append("PasteSegments", pad, side);
    }
    const auto model = *rows.child(pattern, "Model3D");
    std::vector<NamedValue> defaults;
    for (const auto name : {"IPC_XOff", "IPC_YOff", "AutoHeight", "AutoColor", "Type"})
        defaults.push_back({name, rows.definition("Model3D", name).default_value.value()});
    rows.update("Model3D", model, defaults);
}

void translate(LibraryImport& rows, std::string_view type, Node node, Point delta) {
    const auto [x, y] = coordinates(rows, type, node);
    rows.update(type, node, {{"X", x + delta.x}, {"Y", y + delta.y}});
}
} // namespace

void DchInput::modernize_geometry(std::span<const DchPlacedSymbol> symbols, std::span<const DchCachedDefinition> definitions) {
    if (version_ >= drawing_extensions_since) return;
    for (const auto& symbol : symbols) {
        const auto part = symbol.part;
        const auto bounds = symbol_bounds(rows_, part, "Pin");
        restore_size(rows_, "Part", part, bounds, .36);
        restore_legacy_footprint(rows_, *rows_.child(part, "Pattern"));
        if (!bounds) continue;
        const auto center = bounds->center();
        if (!center.x && !center.y) continue;

        // The placed geometry is already in the sheet axes. Compensate its
        // origin without applying the saved component angle a second time.
        translate(rows_, "Part", part, center);
        const Point delta{-center.x, -center.y};
        for (const auto pin : rows_.children(*rows_.child(part, "Pins"), "Pin"))
            if (rows_.boolean("Pin", pin, "Enabled")) translate(rows_, "Pin", pin, delta);
        for (const auto shape : rows_.children(*rows_.child(part, "Shapes"), "Shape")) {
            if (!rows_.boolean("SymbolDrawing", shape, "Enabled")) continue;
            for (const auto point : rows_.children(*rows_.child(shape, "Points_New"), "pt"))
                translate(rows_, "Point", point, delta);
        }
        shift_label_anchors(part, center);
    }
    for (const auto& definition : definitions) {
        restore_cached_symbol_size(definition.symbol);
        if (!rows_.child(definition.symbol, "Groups")) (void)rows_.append("LocalGroups", definition.symbol, "Groups");
        restore_legacy_footprint(rows_, definition.footprint.pattern);
    }
}

void DchInput::restore_cached_symbol_size(Node symbol) {
    restore_size(rows_, "CachedPart", symbol, symbol_bounds(rows_, symbol, "CachedPin"), 0.);
}

} // namespace diptrace::detail
