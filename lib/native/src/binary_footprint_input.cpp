#include <diptrace/detail/binary_footprint_input.hpp>
#include "pad_defaults.hpp"

#include <diptrace/detail/numeric.hpp>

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

void read_binary_paste_segments(wire::Reader& input, LibraryImport& rows,
        std::optional<LibraryImport::Node> owner, bool keep_empty) {
    for (const auto name : {"PadMask_TopSegments", "PadMask_BotSegments"}) {
        const auto count = input.count("pad mask segments");
        const auto collection = owner && (count || keep_empty)
            ? std::optional{rows.append("PasteSegments", *owner, name)} : std::nullopt;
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
            const auto corner = input.number(), angle = input.number();
            const auto copper_x = input.number(), copper_y = input.number();
            if (node) update("LibraryPad", *node, {{"PadCorner", corner}, {"PadAngle", restore_stored_degree_angle(angle)},
                {"PadShape_X", copper_x}, {"PadShape_Y", copper_y}});
            terminals(node);
            numbers("LibraryPad", node, {"PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"}); segments(node);
        } else if (node) for (const auto kind : {"PadMask_TopSegments", "PadMask_BotSegments"}) (void)append("PasteSegments", *node, kind);
        if (node) {
            pads[i] = node; pending.push_back({*node, group, -1, "LibraryPad"});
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

namespace {
std::int64_t legacy_grid_ticks(double value) { return std::llround(value * 10'000.); }
std::uint64_t magnitude(std::int64_t value) { return static_cast<std::uint64_t>(value < 0 ? -value : value); }

std::int64_t drawing_midpoint(std::int64_t normalized_ticks, std::int64_t extent, std::uint64_t denominator = 1) {
    const auto ticks = magnitude(normalized_ticks), size = magnitude(extent);
    const auto half_tick = 5'000 * denominator;
    // Divide before multiplying so an interpolated numerator can exceed the
    // range of a single wire scalar without overflowing an intermediate product.
    const auto remainder = ticks % half_tick * size;
    const auto position = ticks / half_tick * size + remainder / half_tick;
    if (remainder % half_tick != 0 || position % 2 == 0) return 0;
    const auto signed_position = static_cast<std::int64_t>(position);
    return (normalized_ticks < 0) != (extent < 0) ? -signed_position : signed_position;
}

constexpr int ellipse_segments = 30;

void record_ellipse_midpoints(std::vector<DrawingMidpoint>& points,
                              const std::array<geometry::Point, 2>& normalized,
                              std::int64_t width, std::int64_t height, bool closed) {
    // At multiples of 60 degrees, cosine is exactly +/-1 or +/-1/2.
    // The vertical center is exact at 0 and 180 degrees. Other coordinates
    // depend on trigonometric evaluations and get no exact midpoint proof.
    auto [left, right] = std::minmax({legacy_grid_ticks(normalized[0].x), legacy_grid_ticks(normalized[1].x)});
    if (width < 0) std::swap(left, right);
    const auto middle_y = drawing_midpoint(legacy_grid_ticks(normalized[0].y) + legacy_grid_ticks(normalized[1].y),
                                           height, 2);
    constexpr auto sixth = ellipse_segments / 6;
    points.assign(ellipse_segments + closed, {});
    points[0] = {drawing_midpoint(right, width), middle_y};
    points[sixth][0] = points[5 * sixth][0] = drawing_midpoint(left + 3 * right, width, 4);
    points[2 * sixth][0] = points[4 * sixth][0] = drawing_midpoint(3 * left + right, width, 4);
    points[3 * sixth] = {drawing_midpoint(left, width), middle_y};
    if (closed) points.back() = points.front();
}
}

void record_legacy_footprint_grid(std::string_view footprint, geometry::Point origin, geometry::Point size,
        std::span<const LegacyDrawingMidpoint> points, LegacyFootprintGrid& result) {
    result.saved_extents.emplace(footprint, std::array{legacy_grid_ticks(size.x), legacy_grid_ticks(size.y)});
    if (points.empty()) return;
    const auto owner = std::string(footprint) + "/Shapes[1]/Shape[";
    const std::array offsets{2 * legacy_grid_ticks(origin.x), 2 * legacy_grid_ticks(origin.y)};
    for (const auto& point : points) {
        const auto path = owner + std::to_string(point.drawing) + "]/Points_New[1]/pt[" + std::to_string(point.point) + "]/";
        for (std::size_t axis = 0; axis < offsets.size(); ++axis)
            if (point.position[axis]) result.drawing_midpoints.emplace(path + "XY"[axis], point.position[axis] - offsets[axis]);
    }
}

std::pair<std::int64_t, std::vector<geometry::Point>> expand_normalized_footprint_drawing(std::int64_t kind,
        const std::array<geometry::Point, 3>& controls, std::vector<geometry::Point> outline,
        geometry::Point size, std::int64_t orientation, std::vector<DrawingMidpoint>* midpoints) {
    const auto [width, height] = size;
    std::vector<geometry::Point> current;
    if (kind == 7) {
        const auto a = controls[0], b = controls[1];
        const std::array corners{a, geometry::Point{a.x, b.y}, b, geometry::Point{b.x, a.y}};
        if (orientation >= 0 && orientation < 4) current.push_back(corners[static_cast<std::size_t>(orientation)]);
    } else if (kind != 0 && kind < 8) {
        current.assign(controls.begin(), controls.begin() + (kind == 6 ? 3 : 2));
    } else if (kind >= 8) current = std::move(outline);
    if (midpoints) {
        const auto width_ticks = legacy_grid_ticks(width), height_ticks = legacy_grid_ticks(height);
        midpoints->clear(); midpoints->reserve(current.size());
        for (const auto point : current)
            midpoints->push_back({drawing_midpoint(legacy_grid_ticks(point.x), width_ticks),
                                  drawing_midpoint(legacy_grid_ticks(point.y), height_ticks)});
    }
    const std::array normalized = current.size() == 2 ? std::array{current[0], current[1]} : std::array<geometry::Point, 2>{};
    for (auto& point : current) { point.x *= width; point.y *= height; }
    if ((kind == 3 || kind == 5) && current.size() == 2) {
        // These values came directly from four-place wire scalars. Recover
        // their ticks for an exact compatibility decision; store only the
        // resulting floating geometry in the current model.
        const auto dx = magnitude(legacy_grid_ticks(normalized[1].x) - legacy_grid_ticks(normalized[0].x))
                        * magnitude(legacy_grid_ticks(width));
        const auto dy = magnitude(legacy_grid_ticks(normalized[1].y) - legacy_grid_ticks(normalized[0].y))
                        * magnitude(legacy_grid_ticks(height));
        if ((dx > dy ? dx - dy : dy - dx) > 30'000'000) {
            const auto first = current[0], last = current[1];
            const auto cx = geometry::stable_midpoint(first.x, last.x), cy = geometry::stable_midpoint(first.y, last.y);
            const auto rx = std::abs(last.x - first.x) / 2, ry = std::abs(last.y - first.y) / 2;
            const bool closed = kind == 3;
            current.clear(); current.reserve(ellipse_segments + closed);
            for (int i = 0; i < ellipse_segments; ++i) {
                const auto [cosine, sine] = geometry::rotation(2 * std::numbers::pi * i / ellipse_segments);
                current.push_back({cx + rx * cosine, cy + ry * sine});
            }
            if (closed) current.push_back(current.front());
            kind = closed ? 8 : 9;
            if (midpoints) record_ellipse_midpoints(*midpoints, normalized, legacy_grid_ticks(width),
                                                    legacy_grid_ticks(height), closed);
        }
    }
    return {kind, std::move(current)};
}

bool BinaryFootprintInput::read_footprint_graphics(std::optional<Node> p, std::vector<LegacyDrawingMidpoint>* midpoints,
        std::vector<std::size_t>* resampled_drawings) {
    const auto collection = p ? std::optional<Node>{append("LibraryPatternDrawings", p, "Shapes")} : std::nullopt;
    const auto count = input.count("pattern drawings");
    if (p) shapes.assign(count, std::nullopt);
    bool occupied = false;
    std::size_t drawing = 0;
    std::vector<DrawingMidpoint> saved_midpoints;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto kind = input.integer(); const bool is_text = kind == 7;
        std::array<geometry::Point, 3> controls{};
        if (!features.physical_geometry) for (auto& point : controls) point = {input.number(), input.number()};
        std::optional<Node> node;
        occupied |= kind > 0;
        if (kind > 0 && collection) node = append(is_text ? "TextDrawing" : "LibraryPatternDrawing", collection, "Shape", {{"Type", std::int64_t{kind}}});
        const auto locked = input.boolean();
        const auto layer = std::int64_t{input.integer()};
        auto old_line = features.physical_geometry ? std::u16string{} : text();
        const auto family = text(); const auto vector = input.boolean(); const auto size = input.integer();
        const auto scale = input.number(), pen = input.number();
        const auto orientation = features.physical_geometry ? 0 : input.integer();
        const auto show = input.integer(); const auto width = input.number();
        std::int64_t current_kind = kind;
        std::vector<geometry::Point> outline;
        if (features.physical_geometry && kind == 0) {
            outline = points({}, {}, true);
            const auto populated = std::ranges::any_of(outline, [](auto point) { return point != geometry::Point{}; });
            occupied |= populated;
            if (populated && collection) {
                node = append("LibraryPatternDrawing", collection, "Shape", {{"Type", std::int64_t{0}}});
                const auto vertices = append("Points", *node, "Points_New");
                for (const auto point : outline) (void)append("Point", vertices, "pt", {{"X", point.x}, {"Y", point.y}});
            }
        } else if (features.physical_geometry) outline = points(node, "Points_New", node.has_value() && !is_text);
        else if (node) {
            auto expanded = expand_normalized_footprint_drawing(kind, controls, points({}, {}, true),
                source_size, orientation, midpoints ? &saved_midpoints : nullptr);
            current_kind = expanded.first; outline = std::move(expanded.second);
            if (current_kind >= 2 && current_kind <= 5 && outline.size() == 2) {
                const auto a = outline[0], b = outline[1];
                outline[0] = {std::min(a.x, b.x), std::min(a.y, b.y)};
                outline[1] = {std::max(a.x, b.x), std::max(a.y, b.y)};
                if (!saved_midpoints.empty()) {
                    if (a.x > b.x) std::swap(saved_midpoints[0][0], saved_midpoints[1][0]);
                    if (a.y > b.y) std::swap(saved_midpoints[0][1], saved_midpoints[1][1]);
                }
            }
            if (midpoints || resampled_drawings) ++drawing;
            if (resampled_drawings && current_kind != kind) resampled_drawings->push_back(drawing);
            if (midpoints) {
                for (std::size_t point = 0; point < saved_midpoints.size(); ++point)
                    if (saved_midpoints[point] != DrawingMidpoint{})
                        midpoints->push_back({drawing, point + 1, saved_midpoints[point]});
            }
            if (node) {
                update("LibraryPatternDrawing", *node, {{"Type", current_kind}});
                const auto current_points = append("Points", *node, "Points_New");
                for (const auto point : outline) (void)append("Point", current_points, "pt", {{"X", point.x}, {"Y", point.y}});
            }
        } else (void)points({}, {});
        if (node) {
            update("LibraryPatternDrawing", *node, {{"Locked", locked}, {"Layer", layer}});
            if (is_text) update("LibraryPatternDrawing", *node, {{"FontName", family}, {"VectorFont", vector}, {"FontSize", std::int64_t{size}},
                {"FontScale", scale}, {"FontWidth", pen}, {"TextShow", std::int64_t{show}}});
            else update("LibraryPatternDrawing", *node, {{"Width", width}});
            if (kind > 0 && !is_text) include(geometry::drawing_bounds(current_kind, outline));
        }
        const auto angle = features.physical_geometry ? input.number() : orientation * std::numbers::pi / 2;
        const auto h = features.physical_geometry ? input.integer() : -1;
        const auto v = features.physical_geometry ? input.integer() : -1;
        const auto align = features.physical_geometry ? input.integer() : -1;
        const auto spacing = features.physical_geometry ? input.number() : 1.2;
        if (node && is_text) {
            const auto rotation = features.physical_geometry ? restore_stored_degree_angle(angle) : angle;
            update("LibraryPatternDrawing", *node, {{"TextAngle", rotation}, {"TextHorz", std::int64_t{h}},
                {"TextVert", std::int64_t{v}}, {"TextAlign", std::int64_t{align}}, {"LineSpacing", spacing}});
        }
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
        if (node) {
            if (kind > 0) shapes[i] = node;
            pending.push_back({*node, group, pad > 0 ? pad : -1, "LibraryPatternDrawing"});
        }
    }
    const auto hole_collection = p ? std::optional<Node>{append("LibraryHoles", p, "Holes")} : std::nullopt;
    const auto hole_count = input.count("holes");
    if (p) holes.assign(hole_count, std::nullopt);
    for (std::uint32_t i = 0; i < hole_count; ++i) {
        const auto enabled = input.boolean(); const auto x = input.number(), y = input.number(), d = input.number(), drill = input.number();
        const auto locked = input.boolean(); const auto group = features.physical_geometry ? input.integer() : -1;
        const auto stored = has_library_hole_data(enabled, locked, {x, y}, d, drill);
        occupied |= stored;
        if (stored && hole_collection) {
            const auto node = append("LibraryHole", hole_collection, "Hole", {{"Enabled", enabled}, {"Locked", locked}, {"X", x}, {"Y", y}, {"Diam", d}, {"HoleDiam", drill}});
            pending.push_back({node, group, -1, "LibraryHole"});
            if (enabled) {
                holes[i] = node;
                include(geometry::hole_bounds({x, y}, d));
            }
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
        if (collection) node = append("LibraryDimension", collection, "Dimension", {{"Enabled", enabled}, {"Locked", locked}});
        integers("LibraryDimension", node, {"Type"});
        LibraryEndpoint first{input.integer(), input.integer(), input.integer(), input.integer()};
        LibraryEndpoint second{input.integer(), input.integer(), input.integer(), input.integer()};
        if (!features.physical_geometry) {
            modernize_legacy_pad_anchor(first);
            modernize_legacy_pad_anchor(second);
        }
        integers("LibraryDimension", node, {"Layer"}); numbers("LibraryDimension", node, {"X1", "Y1", "X2", "Y2", "XD", "YD", "ArrowSize"});
        integers("LibraryDimension", node, {"Units"}); flags("LibraryDimension", node, {"VectorFont"}); texts("LibraryDimension", node, {"FontName"});
        integers("LibraryDimension", node, {"FontSize"}); numbers("LibraryDimension", node, {"FontScale", "FontWidth"});
        flags("LibraryDimension", node, {"ShowUnits"}); numbers("LibraryDimension", node, {"Angle"});
        integers("LibraryDimension", node, {"ExternalRadius", "PointerMode"}); texts("LibraryDimension", node, {"PointerText"});
        const auto group = features.physical_geometry ? input.integer() : -1;
        if (features.extended_fonts) { flags("LibraryDimension", node, {"FontMono"}); numbers("LibraryDimension", node, {"FontSize"}); }
        if (node) {
            dimensions.push_back(*node);
            pending.push_back({*node, group, -1, "LibraryDimension"});
            bind_library_endpoint(*this, *node, first, "1", *this, "LibraryDimension", "LibraryPatternDrawing");
            bind_library_endpoint(*this, *node, second, "2", *this, "LibraryDimension", "LibraryPatternDrawing");
        }
    }
    return count != 0;
}

bool BinaryFootprintInput::read_physical_groups(std::optional<Node> pattern, unsigned legacy_tables,
        const Diagnostics& diagnostics, std::string_view format) {
    const auto collection = pattern ? std::optional{append("PatternLocalGroups", pattern, "Pattern_Groups")} : std::nullopt;
    LibraryGroupKeys groups;
    bool occupied = false;
    for (auto count = input.count("groups"); count; --count) {
        const auto enabled = input.boolean();
        const auto key = input.integer();
        if (features.physical_geometry) {
            occupied |= enabled;
            const geometry::Point position{input.number(), input.number()};
            if (collection) {
                const auto group = append("PatternLocalGroup", collection, "pt", {{"Enabled", enabled}});
                index_library_group(groups, key, group);
                group_positions.push_back({group, position.x, position.y});
            }
        } else {
            for (unsigned table = 0; table < legacy_tables; ++table) {
                const auto members = input.count("obsolete group members");
                (void)input.take(static_cast<std::size_t>(members) * 3);
            }
        }
    }
    if (pattern) bind_local_footprint(*this, *this, groups, diagnostics, format);
    return occupied;
}

bool BinaryFootprintInput::read_library_model(std::optional<Node> p) {
    FootprintModel3DFields model;
    const auto vector = [&] { return FootprintModel3DFields::Vector{input.number(), input.number(), input.number()}; };
    model.file = text(3);
    model.offset = vector();
    model.rotation = vector();
    model.scale = vector();
    model.mirror = input.boolean();
    model.variable_file = features.variable_filename ? text() : model.file;
    model.no_search = input.boolean();
    model.units = input.integer();
    if (features.physical_geometry) {
        model.ipc_offset = {input.number(), input.number()};
        model.height = input.number();
        model.color = input.color();
        model.type = input.integer();
    }
    if (features.keep_pins) model.keep_pins = input.boolean();
    if (p) append_footprint_model(*this, *p, model);
    return model.configured();
}

void BinaryFootprintInput::refresh_pad_membership(Node p, std::vector<std::size_t>* changed_ordinals) {
    std::size_t ordinal = 0;
    for (const auto pad : pads) if (pad) {
        ++ordinal;
        if (integer("LibraryPad", *pad, "PadShape_New") == 20) continue;
        const auto value = matches_pad_defaults(*this, p, *pad, "Pattern", "LibraryPad", boolean("LibraryPad", *pad, "Sided"));
        if (value != boolean("LibraryPad", *pad, "Standard")) {
            update("LibraryPad", *pad, {{"Standard", value}});
            if (changed_ordinals) changed_ordinals->push_back(ordinal);
        }
    }
}
} // namespace diptrace::detail
