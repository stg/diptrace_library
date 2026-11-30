#include "binary_dimension_input.hpp"
#include "schematic_dch_input.hpp"
#include "schematic_symbol_import.hpp"

#include <diptrace/detail/binary_footprint_input.hpp>

#include <numbers>

namespace diptrace::detail {
namespace {
constexpr std::size_t point_bytes = 8; // Two four-byte coordinates.
}

DchFootprint DchInput::placed_footprint(LibraryImport::Node part) {
    auto footprint = footprint_parameters(part);
    rows_.update("Part", part, {{"Origin_X", input_.number()}, {"Origin_Y", input_.number()},
        {"ShowOrigin", input_.boolean()}});
    footprint_user_fields(footprint.pattern);
    default_pad_points(footprint.pattern);
    footprint_pads(footprint.pattern);
    bind_schematic_pin_pads(rows_, part, footprint.pattern, true);
    footprint_graphics(footprint);
    footprint_model(footprint.pattern);
    return footprint;
}

DchFootprint DchInput::footprint_parameters(LibraryImport::Node owner) {
    const auto pattern = rows_.append("Pattern", owner, "Pattern");
    const auto connections = rows_.append("InternalConnections", pattern, "InternalConnections");
    for (auto count = input_.count("internal pad connections"); count; --count)
        (void)rows_.append("InternalConnection", connections, "IntCon", {{"Pad1", integer()}, {"Pad2", integer()}});

    rows_.update("Pattern", pattern, {{"Type", integer()},
        {"VariableParameter1", input_.boolean()}, {"VariableParameter2", input_.boolean()},
        {"VariableParameter3", input_.boolean()}, {"VariableParameter4", input_.boolean()},
        {"Number1", integer()}, {"Number2", integer()}, {"Spacing1", input_.number()}, {"Spacing2", input_.number()},
        {"VariableParameter5", input_.boolean()}, {"Spacing3", input_.number()},
        {"LockProperties", input_.boolean()}, {"PatternOrientation", integer()}});
    rows_.update("Pattern", pattern, {{"Width", input_.number()}, {"Height", input_.number()},
        {"PadWidth", input_.number()}, {"PadHeight", input_.number()}, {"PadShape", integer()},
        {"SurfacePad", input_.boolean()}, {"PadHole", input_.number()}, {"PadHoleH", input_.number()},
        {"PadHoleType", integer()}, {"Name", text()}, {"OriginX", input_.number()}, {"OriginY", input_.number()}});
    return {pattern, {}, {}};
}

void DchInput::footprint_user_fields(LibraryImport::Node pattern) {
    const auto fields = rows_.append("UserFields", pattern, "UserFields");
    for (auto count = input_.count("footprint user fields"); count; --count)
        (void)rows_.append("UserField", fields, "UserField", {{"Name", text()}, {"Value", text()}, {"Type", integer()}});
}

void DchInput::default_pad_points(LibraryImport::Node pattern) {
    const auto points = rows_.append("Points", pattern, "PadPoints");
    for (auto count = input_.count("default pad points"); count; --count)
        (void)rows_.append("Point", points, "pt", {{"X", input_.number()}, {"Y", input_.number()}});
}

void DchInput::footprint_graphics(DchFootprint& footprint) {
    const auto pattern = footprint.pattern;
    geometry::Point size{};
    if (version_ < drawing_extensions_since)
        size = {rows_.number("Pattern", pattern, "Width"), rows_.number("Pattern", pattern, "Height")};
    footprint_drawings(footprint, size);
    const auto holes = rows_.append("Holes", pattern, "Holes");
    for (auto count = input_.count("holes"); count; --count)
        (void)rows_.append("Hole", holes, "Hole",
            {{"Enabled", input_.boolean()}, {"X", input_.number()}, {"Y", input_.number()},
             {"Diam", input_.number()}, {"HoleDiam", input_.number()}, {"Locked", input_.boolean()}});
    footprint_dimensions(footprint);
    if (version_ < drawing_extensions_since) bind_footprint_dimensions(footprint);
}

void bind_schematic_pin_pads(LibraryImport& rows, LibraryImport::Node part, LibraryImport::Node pattern, bool placed) {
    const auto symbol_type = placed ? "Part" : "CachedPart";
    if (!rows.boolean(symbol_type, part, "Enabled") || rows.integer(symbol_type, part, "PartType") != 0) return;
    const auto pads = rows.children(*rows.child(pattern, "Pads"), "Pad");
    // With no interior pad slots there is no assignment domain. A pin can
    // still have a literal number, including one on a padless symbol.
    if (pads.size() <= 2) return;
    const auto pin_type = placed ? "Pin" : "CachedPin";
    for (const auto pin : rows.children(*rows.child(part, "Pins"), "Pin")) {
        if (!rows.boolean(pin_type, pin, "Enabled")) continue;
        const auto position = rows.integer(pin_type, pin, "Pad");
        if (position < 0) continue;
        if (position != 0 && static_cast<std::uint64_t>(position) < pads.size() - 1)
            rows.resolve(pin, "Pad", pads[static_cast<std::size_t>(position)]);
        else
            rows.update(pin_type, pin, {{"Pad", UnresolvedReference{{{"Index", position}}}}});
    }
}

void DchInput::footprint_pads(LibraryImport::Node pattern) {
    const auto pads = rows_.append("Pads", pattern, "Pads");
    const auto mask_state = [&]() -> std::int64_t { return input_.boolean() ? 2 : 0; };
    for (auto count = input_.count("footprint pads"); count; --count) {
        const bool rotated = input_.boolean();
        const auto pad = rows_.append("Pad", pads, "Pad", {{"Number_New", integer()},
            {"X", input_.number()}, {"Y", input_.number()}, {"StringNumber", text()}, {"Name", text()},
            {"PadAngle", rotated ? std::numbers::pi / 2. : 0.}});
        (void)read_binary_pad_geometry(input_, rows_, pad, "Pad", false, false);
        rows_.update("Pad", pad, {{"Locked", input_.boolean()}, {"Sided", input_.boolean()},
            {"DisableTopMask", mask_state()}, {"DisableBottomMask", mask_state()},
            {"DisableTopPaste", mask_state()}, {"DisableBottomPaste", mask_state()},
            {"CustomSwell_New", input_.number()}, {"CustomShrink_New", input_.number()}});
    }

    bind_schematic_internal_pads(rows_, pattern);
}

void bind_schematic_internal_pads(LibraryImport& rows, LibraryImport::Node pattern) {
    const auto connections = rows.children(*rows.child(pattern, "InternalConnections"), "IntCon");
    if (connections.empty()) return;
    const auto positions = rows.children(*rows.child(pattern, "Pads"), "Pad");
    for (const auto connection : connections) {
        for (const auto field : {"Pad1", "Pad2"}) {
            const auto position = rows.integer("InternalConnection", connection, field);
            if (position < 0) continue;
            if (static_cast<std::uint64_t>(position) < positions.size())
                rows.resolve(connection, field, positions[static_cast<std::size_t>(position)]);
            else
                rows.update("InternalConnection", connection, {{field, UnresolvedReference{{{"Index", position}}}}});
        }
    }
}

void DchInput::footprint_drawings(DchFootprint& footprint, geometry::Point size) {
    const bool legacy = version_ < drawing_extensions_since;
    const auto drawings = rows_.append("PatternDrawings", footprint.pattern, "Shapes");
    std::vector<geometry::Point> outline;
    for (auto count = input_.count("footprint drawings"); count; --count) {
        auto type = integer();
        std::array<geometry::Point, 3> corners{};
        if (legacy) for (auto& point : corners) point = {input_.number(), input_.number()};
        else (void)input_.take(corners.size() * point_bytes);
        const auto locked = input_.boolean();
        const auto layer = integer();
        auto line = text();
        auto font = text();
        const auto vector = input_.boolean();
        const auto size_setting = integer();
        const auto scale = input_.number(), font_width = input_.number();
        const auto orientation = integer();
        const auto shown = integer();
        const auto line_width = input_.number();
        const auto vertex_count = input_.count("footprint drawing points");
        if (legacy) {
            outline.clear();
            for (auto vertices = vertex_count; vertices; --vertices) {
                const geometry::Point point{input_.number(), input_.number()};
                if (type >= 8) outline.push_back(point);
            }
            auto expanded = expand_normalized_footprint_drawing(type, corners, std::move(outline), size, orientation);
            type = expanded.first;
            outline = std::move(expanded.second);
        } else {
            (void)input_.take(static_cast<std::size_t>(vertex_count) * point_bytes);
            footprint.drawing_vertices.push_back(vertex_count);
        }
        const auto drawing = rows_.append("PatternDrawing", drawings, "Shape", {{"Type", type},
            {"Locked", locked}, {"Layer", layer}, {"FontName", std::move(font)}, {"VectorFont", vector},
            {"FontSize", size_setting}, {"FontScale", scale}, {"FontWidth", font_width}, {"TextShow", shown},
            {"Width", line_width}});
        const auto lines = rows_.append("TextLines", drawing, "TextLine");
        if (legacy && (type == 7 || !line.empty()))
            (void)rows_.append("TextLine", lines, "pt", {{"Text", std::move(line)}});
        const auto points = rows_.append("Points", drawing, "Points_New");
        if (legacy) {
            const std::int64_t justify = type == 7 ? -1 : 0;
            rows_.update("PatternDrawing", drawing, {{"TextAngle", type == 7 ? static_cast<double>(orientation) * std::numbers::pi / 2. : 0.},
                {"TextHorz", justify}, {"TextVert", justify}, {"TextAlign", std::int64_t{-1}}});
            for (const auto point : outline)
                (void)rows_.append("Point", points, "pt", {{"X", point.x}, {"Y", point.y}});
        }
    }
}

void DchInput::footprint_dimensions(DchFootprint& footprint) {
    const auto dimensions = rows_.append("Dimensions", footprint.pattern, "Dimensions");
    for (auto count = input_.count("footprint dimensions"); count; --count) {
        const auto enabled = input_.boolean(), locked = input_.boolean();
        auto record = read_binary_dimension(input_, rows_, dimensions, "Dimension", unicode_text(),
            {{"Enabled", enabled}, {"Locked", locked}, {"Anchor1", Null{}}, {"Anchor2", Null{}}});
        if (version_ < drawing_extensions_since)
            for (auto& end : record.ends) if (end.mode == 0 && end.point > 9) end.point += 10;
        if (record.ends[0].mode >= 0 || record.ends[1].mode >= 0)
            footprint.dimension_links.push_back({*record.dimension, record.ends, enabled});
    }
}

void DchInput::bind_footprint_dimensions(const DchFootprint& footprint) {
    if (footprint.dimension_links.empty()) return;
    const auto pattern = footprint.pattern;
    LocalFootprint objects;
    const auto positions = [&](std::string_view collection, std::string_view kind, auto eligible) {
        const auto nodes = rows_.children(*rows_.child(pattern, collection), kind);
        std::vector<std::optional<LibraryImport::Node>> slots(nodes.size());
        // DCH dimensions address the interior of each footprint slot array.
        for (std::size_t i = 1; i + 1 < nodes.size(); ++i)
            if (eligible(nodes[i])) slots[i] = nodes[i];
        return slots;
    };
    objects.pads = positions("Pads", "Pad", [](auto) { return true; });
    objects.shapes = positions("Shapes", "Shape", [&](auto shape) {
        return rows_.integer("PatternDrawing", shape, "Type") > 0;
    });
    objects.holes = positions("Holes", "Hole", [&](auto hole) { return rows_.boolean("Hole", hole, "Enabled"); });
    for (const auto& dimension : footprint.dimension_links) {
        for (std::size_t i = 0; i != dimension.endpoints.size(); ++i)
            bind_library_endpoint(rows_, dimension.dimension, dimension.endpoints[i], i == 0 ? "1" : "2",
                objects, "Dimension", "PatternDrawing", dimension.enabled);
    }
}

void DchInput::footprint_model(LibraryImport::Node pattern) {
    const auto model = rows_.append("Model3D", pattern, "Model3D", {{"Model3DFile", text()}});
    for (const auto& [kind, type] : {std::pair{"Offset", "ModelOffset"}, {"Rotate", "ModelRotate"}, {"Zoom", "ModelZoom"}})
        (void)rows_.append(type, model, kind, {{"X", input_.number()}, {"Y", input_.number()}, {"Z", input_.number()}});
    rows_.update("Model3D", model, {{"Mirror", input_.boolean()}, {"NoSearch", input_.boolean()}});
}

} // namespace diptrace::detail
