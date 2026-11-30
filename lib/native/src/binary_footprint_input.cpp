#include <diptrace/detail/binary_footprint_input.hpp>
#include "pad_defaults.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace diptrace::detail {
std::vector<geometry::Point> read_binary_pad_geometry(wire::Reader& input, LibraryImport& rows,
    std::optional<LibraryImport::Node> pad, std::string_view type, bool keep_empty_points, bool capture) {
    const auto width = input.number(), height = input.number(), drill = input.number(), drill_height = input.number();
    const auto drill_type = input.integer();
    const auto surface = input.boolean();
    const auto shape = input.integer();
    const auto standard = input.boolean();
    if (pad) rows.update(type, *pad, {{"PadWidth_New", width}, {"PadHeight_New", height}, {"PadHole", drill},
        {"PadHoleH", drill_height}, {"PadHoleType", std::int64_t{drill_type}}, {"SurfacePad", surface},
        {"PadShape_New", std::int64_t{shape}}, {"Standard", standard}});
    const auto count = input.count("pad contour points");
    const auto points = pad && (count != 0 || keep_empty_points)
        ? std::optional{rows.append("Points", *pad, "PadPoints_New")} : std::nullopt;
    std::vector<geometry::Point> polygon;
    for (auto remaining = count; remaining; --remaining) {
        const geometry::Point point{input.number(), input.number()};
        if (points) (void)rows.append("Point", *points, "pt", {{"X", point.x}, {"Y", point.y}});
        if (capture) polygon.push_back(point);
    }
    return polygon;
}

BinaryFootprintInput::BinaryFootprintInput(std::shared_ptr<const Schema> schema, Prototype prototype,
        std::span<const std::uint8_t> bytes, BinaryFootprintFeatures policy, const AnsiDecoder& decoder)
    : LibraryImport(std::move(schema), prototype), input(bytes), features(policy), ansi_decoder_(decoder) {}

std::u16string BinaryFootprintInput::text(unsigned ansi_length_bytes) {
    if (features.unicode_text) return input.text();
    const auto bytes = input.ansi_bytes(ansi_length_bytes);
    return ansi_decoder_ ? ansi_decoder_(bytes) : wire::decode_windows_1252(bytes);
}


void BinaryFootprintInput::numbers(std::string_view type, std::optional<Node> node, std::initializer_list<std::string_view> names) {
    values.clear();
    for (const auto name : names) {
        const auto value = input.number(); if (node) values.emplace_back(field(type, name), value);
    }
    if (node) output.update(*node, values);
}

void BinaryFootprintInput::integers(std::string_view type, std::optional<Node> node, std::initializer_list<std::string_view> names) {
    values.clear();
    for (const auto name : names) {
        const auto value = std::int64_t{input.integer()}; if (node) values.emplace_back(field(type, name), value);
    }
    if (node) output.update(*node, values);
}

void BinaryFootprintInput::flags(std::string_view type, std::optional<Node> node, std::initializer_list<std::string_view> names) {
    values.clear(); for (const auto name : names) {
        const auto value = input.boolean(); if (node) values.emplace_back(field(type, name), value);
    }
    if (node) output.update(*node, values);
}

void BinaryFootprintInput::texts(std::string_view type, std::optional<Node> node, std::initializer_list<std::string_view> names) {
    values.clear(); for (const auto name : names) {
        auto value = text(); if (node) values.emplace_back(field(type, name), std::move(value));
    }
    if (node) output.update(*node, values);
}

std::vector<geometry::Point> BinaryFootprintInput::points(std::optional<Node> owner, std::string_view kind, bool capture) {
    const auto collection = owner ? std::optional<Node>{append("Points", *owner, kind)} : std::nullopt;
    std::vector<geometry::Point> result;
    const auto count = input.count("polygon points");
    if (capture) result.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const geometry::Point point{input.number(), input.number()};
        if (collection) (void)append("Point", *collection, "pt", {{"X", point.x}, {"Y", point.y}});
        if (capture) result.push_back(point);
    }
    return result;
}

void read_binary_pad_terminals(wire::Reader& input, LibraryImport& rows, std::optional<LibraryImport::Node> owner,
        double (*angle)(double)) {
    for (auto count = input.count("pad terminals"); count; --count) {
        const auto type = std::int64_t{input.integer()};
        const auto x = input.number(), y = input.number(), radians = input.number();
        const auto width = input.number(), height = input.number(), corner = input.number();
        std::optional<LibraryImport::Node> polygon;
        if (owner) {
            const auto terminal = rows.append("PadTerminal", *owner, "PadTerminal", {{"Type", type}, {"X", x}, {"Y", y},
                {"Angle", angle ? angle(radians) : radians}, {"ShapeWidth", width}, {"ShapeHeight", height}, {"ShapeCorner", corner}});
            polygon = rows.append("Points", terminal, "ShapePoints");
        }
        for (auto points = input.count("terminal polygon points"); points; --points) {
            const auto px = input.number(), py = input.number();
            if (polygon) (void)rows.append("Point", *polygon, "pt", {{"X", px}, {"Y", py}});
        }
    }
}

void read_binary_paste_segments(wire::Reader& input, LibraryImport& rows, std::optional<LibraryImport::Node> owner) {
    for (const auto name : {"PadMask_TopSegments", "PadMask_BotSegments"}) {
        const auto count = input.count("pad mask segments");
        const auto collection = owner ? std::optional{rows.append("PasteSegments", *owner, name)} : std::nullopt;
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto x1 = input.number(), y1 = input.number(), x2 = input.number(), y2 = input.number();
            if (collection) (void)rows.append("PasteSegment", *collection, "pt", {{"X1", x1}, {"Y1", y1}, {"X2", x2}, {"Y2", y2}});
        }
    }
}

void BinaryFootprintInput::terminals(std::optional<Node> owner) {
    read_binary_pad_terminals(input, *this, owner);
}

void BinaryFootprintInput::segments(std::optional<Node> owner) {
    read_binary_paste_segments(input, *this, owner);
}

bool BinaryFootprintInput::read_pads(std::optional<Node> p) {
    const auto collection = p ? std::optional<Node>{append("LibraryPads", p, "Pads")} : std::nullopt;
    const auto count = input.count("pattern pads");
    if (p) pads.assign(count, std::nullopt);
    bool occupied = false;
    const bool leading_angle = !features.physical_geometry && features.legacy_angle_before_slot;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto old_angle = leading_angle && input.boolean();
        const auto live = input.integer();
        const auto active = i > 0 && i + 1 < count && live == static_cast<std::int32_t>(i);
        occupied |= active;
        const auto node = active && collection ? std::optional<Node>{append("LibraryPad", collection, "Pad")} : std::nullopt;
        numbers("LibraryPad", node, {"X", "Y"});
        if (!features.physical_geometry) {
            const auto quarter_turn = leading_angle ? old_angle : input.boolean();
            if (node) update("LibraryPad", *node, {{"PadAngle", quarter_turn ? std::numbers::pi / 2 : 0.}});
        }
        texts("LibraryPad", node, {"StringNumber", "Name"});
        auto polygon = read_binary_pad_geometry(input, *this, node, "LibraryPad", true, node.has_value());
        flags("LibraryPad", node, {"Locked", "Sided"});
        if (features.pad_mask_states) integers("LibraryPad", node, {"DisableTopMask", "DisableBottomMask", "DisableTopPaste", "DisableBottomPaste"});
        else for (const auto name : {"DisableTopMask", "DisableBottomMask", "DisableTopPaste", "DisableBottomPaste"}) {
            const auto disabled = input.boolean();
            if (node) update("LibraryPad", *node, {{name, std::int64_t{disabled ? 2 : 0}}});
        }
        numbers("LibraryPad", node, {"CustomSwell_New", "CustomShrink_New"});
        const auto group = features.physical_geometry ? input.integer() : -1;
        if (features.physical_geometry) {
            numbers("LibraryPad", node, {"PadCorner", "PadAngle", "PadShape_X", "PadShape_Y"}); terminals(node);
            numbers("LibraryPad", node, {"PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"}); segments(node);
        } else if (node) for (const auto kind : {"PadMask_TopSegments", "PadMask_BotSegments"}) (void)append("PasteSegments", *node, kind);
        if (node) {
            pads[i] = node; pending.push_back({*node, group, -1});
            geometry::Pad pad; pad.shape = integer("LibraryPad", *node, "PadShape_New");
            pad.position = {number("LibraryPad", *node, "X"), number("LibraryPad", *node, "Y")};
            pad.width = number("LibraryPad", *node, "PadWidth_New"); pad.height = number("LibraryPad", *node, "PadHeight_New");
            pad.angle = number("LibraryPad", *node, "PadAngle"); pad.corner = number("LibraryPad", *node, "PadCorner");
            pad.surface = boolean("LibraryPad", *node, "SurfacePad");
            pad.copper_offset = {number("LibraryPad", *node, "PadShape_X"), number("LibraryPad", *node, "PadShape_Y")}; pad.polygon = polygon;
            include(geometry::pad_bounds(pad));
        }
    }
    return occupied;
}

std::pair<std::int64_t, std::vector<geometry::Point>> expand_normalized_footprint_drawing(std::int64_t kind,
        const std::array<geometry::Point, 3>& controls, std::vector<geometry::Point> outline,
        geometry::Point size, std::int64_t orientation) {
    const auto [width, height] = size;
    std::vector<geometry::Point> current;
    if (kind == 7) {
        const auto a = controls[0], b = controls[1];
        const std::array corners{a, geometry::Point{a.x, b.y}, b, geometry::Point{b.x, a.y}};
        if (orientation >= 0 && orientation < 4) current.push_back(corners[static_cast<std::size_t>(orientation)]);
    } else if (kind != 0 && kind < 8) {
        current.assign(controls.begin(), controls.begin() + (kind == 6 ? 3 : 2));
    } else if (kind >= 8) current = std::move(outline);
    const std::array normalized = current.size() == 2 ? std::array{current[0], current[1]} : std::array<geometry::Point, 2>{};
    for (auto& point : current) { point.x *= width; point.y *= height; }
    if ((kind == 3 || kind == 5) && current.size() == 2) {
        // These values came directly from four-place wire scalars. Recover
        // their ticks for an exact compatibility decision; store only the
        // resulting floating geometry in the current model.
        const auto ticks = [](double value) { return std::llround(value * 10'000.); };
        const auto magnitude = [](std::int64_t value) { return static_cast<std::uint64_t>(value < 0 ? -value : value); };
        const auto dx = magnitude(ticks(normalized[1].x) - ticks(normalized[0].x)) * magnitude(ticks(width));
        const auto dy = magnitude(ticks(normalized[1].y) - ticks(normalized[0].y)) * magnitude(ticks(height));
        if ((dx > dy ? dx - dy : dy - dx) > 30'000'000) {
            const auto first = current[0], last = current[1];
            const auto cx = geometry::stable_midpoint(first.x, last.x), cy = geometry::stable_midpoint(first.y, last.y);
            const auto rx = std::abs(last.x - first.x) / 2, ry = std::abs(last.y - first.y) / 2;
            current.clear(); current.reserve(kind == 3 ? 31 : 30);
            for (int i = 0; i < 30; ++i) {
                const auto [cosine, sine] = geometry::rotation(2 * std::numbers::pi * i / 30);
                current.push_back({cx + rx * cosine, cy + ry * sine});
            }
            if (kind == 3) current.push_back(current.front());
            kind = kind == 3 ? 8 : 9;
        }
    }
    return {kind, std::move(current)};
}

bool BinaryFootprintInput::read_footprint_graphics(std::optional<Node> p) {
    const auto collection = p ? std::optional<Node>{append("LibraryPatternDrawings", p, "Shapes")} : std::nullopt;
    const auto count = input.count("pattern drawings");
    if (p) shapes.assign(count, std::nullopt);
    bool occupied = false;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto kind = input.integer(); const bool is_text = kind == 7;
        std::array<geometry::Point, 3> controls{};
        if (!features.physical_geometry) for (auto& point : controls) point = {input.number(), input.number()};
        std::optional<Node> node;
        occupied |= kind > 0;
        if (kind > 0 && collection) node = append(is_text ? "TextDrawing" : "LibraryPatternDrawing", collection, "Shape", {{"Type", std::int64_t{kind}}});
        flags("LibraryPatternDrawing", node, {"Locked"}); integers("LibraryPatternDrawing", node, {"Layer"});
        auto old_line = features.physical_geometry ? std::u16string{} : text();
        const auto family = text(); const auto vector = input.boolean(); const auto size = input.integer();
        const auto scale = input.number(), pen = input.number();
        const auto orientation = features.physical_geometry ? 0 : input.integer();
        const auto show = input.integer(); const auto width = input.number();
        if (node) {
            if (is_text) update("LibraryPatternDrawing", *node, {{"FontName", family}, {"VectorFont", vector}, {"FontSize", std::int64_t{size}},
                {"FontScale", scale}, {"FontWidth", pen}, {"TextShow", std::int64_t{show}}});
            else update("LibraryPatternDrawing", *node, {{"Width", width}});
        }
        std::int64_t current_kind = kind;
        std::vector<geometry::Point> outline;
        if (features.physical_geometry) outline = points(node, "Points_New", node.has_value() && !is_text);
        else if (node) {
            auto expanded = expand_normalized_footprint_drawing(kind, controls, points({}, {}, true),
                                                               source_size, orientation);
            current_kind = expanded.first; outline = std::move(expanded.second);
            if (current_kind >= 2 && current_kind <= 5 && outline.size() == 2) {
                const auto a = outline[0], b = outline[1];
                outline[0] = {std::min(a.x, b.x), std::min(a.y, b.y)};
                outline[1] = {std::max(a.x, b.x), std::max(a.y, b.y)};
            }
            if (node) {
                update("LibraryPatternDrawing", *node, {{"Type", current_kind}});
                const auto current_points = append("Points", *node, "Points_New");
                for (const auto point : outline) (void)append("Point", current_points, "pt", {{"X", point.x}, {"Y", point.y}});
            }
        } else (void)points({}, {});
        if (node && !is_text) include(geometry::drawing_bounds(current_kind, outline));
        const auto angle = features.physical_geometry ? input.number() : orientation * std::numbers::pi / 2;
        const auto h = features.physical_geometry ? input.integer() : -1;
        const auto v = features.physical_geometry ? input.integer() : -1;
        const auto align = features.physical_geometry ? input.integer() : -1;
        const auto spacing = features.physical_geometry ? input.number() : 1.2;
        if (node && is_text) update("LibraryPatternDrawing", *node, {{"TextAngle", angle}, {"TextHorz", std::int64_t{h}},
            {"TextVert", std::int64_t{v}}, {"TextAlign", std::int64_t{align}}, {"LineSpacing", spacing}});
        const auto lines = node ? std::optional<Node>{append("TextLines", *node, "TextLine")} : std::nullopt;
        const auto n = features.physical_geometry ? input.count("text lines") : 1;
        for (std::uint32_t j = 0; j < n; ++j) {
            auto value = features.physical_geometry ? text() : std::move(old_line);
            if (lines && (is_text || n != 1 || !value.empty())) (void)append("TextLine", *lines, "pt", {{"Text", std::move(value)}});
        }
        if (features.physical_geometry) flags("LibraryPatternDrawing", node, {"AllLayers"});
        const auto group = features.physical_geometry ? input.integer() : -1;
        const auto pad = features.drawing_pad_links ? input.integer() : 0;
        if (features.extended_fonts) {
            const auto mono = input.boolean(); const auto actual_size = input.number();
            if (node && is_text) update("LibraryPatternDrawing", *node, {{"FontMono", mono}, {"FontSize", actual_size}});
        }
        if (node) { shapes[i] = node; pending.push_back({*node, group, pad > 0 ? pad : -1}); }
    }
    const auto hole_collection = p ? std::optional<Node>{append("LibraryHoles", p, "Holes")} : std::nullopt;
    const auto hole_count = input.count("holes");
    if (p) holes.assign(hole_count, std::nullopt);
    for (std::uint32_t i = 0; i < hole_count; ++i) {
        const auto enabled = input.boolean(); const auto x = input.number(), y = input.number(), d = input.number(), drill = input.number();
        const auto locked = input.boolean(); const auto group = features.physical_geometry ? input.integer() : -1;
        occupied |= enabled;
        if (enabled && hole_collection) {
            const auto node = append("LibraryHole", hole_collection, "Hole", {{"Enabled", true}, {"Locked", locked}, {"X", x}, {"Y", y}, {"Diam", d}, {"HoleDiam", drill}});
            holes[i] = node; pending.push_back({node, group, -1}); include(geometry::hole_bounds({x, y}, d));
        }
    }
    const auto dimension_rows = read_dimensions(p);
    return occupied || dimension_rows;
}

bool BinaryFootprintInput::read_dimensions(std::optional<Node> p) {
    const auto collection = p ? std::optional<Node>{append("LibraryDimensions", p, "Dimensions")} : std::nullopt;
    const auto count = input.count("dimensions");
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto enabled = input.boolean(); const auto locked = input.boolean();
        std::optional<Node> node;
        if (enabled && collection) node = append("LibraryDimension", collection, "Dimension", {{"Enabled", enabled}, {"Locked", locked}});
        integers("LibraryDimension", node, {"Type"});
        const LibraryEndpoint first{input.integer(), input.integer(), input.integer(), input.integer()};
        const LibraryEndpoint second{input.integer(), input.integer(), input.integer(), input.integer()};
        integers("LibraryDimension", node, {"Layer"}); numbers("LibraryDimension", node, {"X1", "Y1", "X2", "Y2", "XD", "YD", "ArrowSize"});
        integers("LibraryDimension", node, {"Units"}); flags("LibraryDimension", node, {"VectorFont"}); texts("LibraryDimension", node, {"FontName"});
        integers("LibraryDimension", node, {"FontSize"}); numbers("LibraryDimension", node, {"FontScale", "FontWidth"});
        flags("LibraryDimension", node, {"ShowUnits"}); numbers("LibraryDimension", node, {"Angle"});
        integers("LibraryDimension", node, {"ExternalRadius", "PointerMode"}); texts("LibraryDimension", node, {"PointerText"});
        const auto group = features.physical_geometry ? input.integer() : -1;
        if (features.extended_fonts) { flags("LibraryDimension", node, {"FontMono"}); numbers("LibraryDimension", node, {"FontSize"}); }
        if (node) { dimensions.push_back(*node); pending.push_back({*node, group, -1}); bind_library_endpoint(*this, *node, first, "1", *this); bind_library_endpoint(*this, *node, second, "2", *this); }
    }
    return count != 0;
}

bool BinaryFootprintInput::read_library_model(std::optional<Node> p) {
    const auto m = p ? std::optional<Node>{append("Model3D", p, "Model3D")} : std::nullopt;
    auto filename = text(3);
    const auto populated = !filename.empty();
    if (m) update("Model3D", *m, {{"Model3DFile", std::move(filename)}});
    for (const auto [name, type] : {std::pair{"Offset", "ModelOffset"}, {"Rotate", "ModelRotate"}, {"Zoom", "ModelZoom"}}) {
        const auto vector = m ? std::optional<Node>{append(type, m, name)} : std::nullopt;
        numbers(type, vector, {"X", "Y", "Z"});
    }
    flags("Model3D", m, {"Mirror"});
    if (features.variable_filename) texts("Model3D", m, {"Model3DFile_Variable"});
    else if (m) update("Model3D", *m, {{"Model3DFile_Variable", get("Model3D", *m, "Model3DFile")}});
    flags("Model3D", m, {"NoSearch"}); integers("Model3D", m, {"Units"});
    if (features.physical_geometry) {
        numbers("Model3D", m, {"IPC_XOff", "IPC_YOff", "AutoHeight"});
        const auto color = input.color();
        if (m) update("Model3D", *m, {{"AutoColor", std::int64_t{color}}});
        integers("Model3D", m, {"Type"});
    }
    if (features.keep_pins) flags("Model3D", m, {"KeepPins"});
    return populated;
}

bool BinaryFootprintInput::refresh_pad_membership(Node p) {
    bool changed_standard = false;
    for (const auto pad : pads) if (pad && integer("LibraryPad", *pad, "PadShape_New") != 20) {
        const auto value = matches_pad_defaults(*this, p, *pad, "Pattern", "LibraryPad", boolean("LibraryPad", *pad, "Sided"));
        if (value != boolean("LibraryPad", *pad, "Standard")) { update("LibraryPad", *pad, {{"Standard", value}}); changed_standard = true; }
    }
    return changed_standard;
}
} // namespace diptrace::detail
