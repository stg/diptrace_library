#include "schematic_dch_input.hpp"

#include <diptrace/detail/symbol_model.hpp>

#include <numbers>

namespace diptrace::detail {
std::vector<DchConnector> DchInput::page_connectors(const DchPreamble& head) {
    const auto connectors = rows_.append("PageConnectors", head.schematic, "PageConnectors");
    std::vector<DchConnector> keys;
    for (auto count = input_.count("page connectors"); count; --count) {
        const auto enabled = input_.boolean(), selected = input_.boolean(), connected = input_.boolean();
        const auto x = input_.number(), y = input_.number();
        const auto page = input_.integer();
        const auto bus = input_.integer();
        const auto key = input_.integer();
        const auto region = integer();
        const auto group = input_.integer();
        Value assignment{std::int64_t{bus}};
        if (connected && bus >= 0) {
            UnresolvedReference missing;
            missing.selector.push_back({"Index", std::int64_t{bus}});
            assignment = std::move(missing);
        }
        const auto connector = rows_.append("PageConnector", connectors, "PageConnector", {{"Enabled", enabled},
            {"Selected", selected}, {"Connected", connected}, {"X", x}, {"Y", y}, {"UnattachedBus", assignment},
            {"Region", region}, {"Name", text()}, {"Locked", input_.boolean()}});
        bind_sheet(connector, "PageConnector", head, page);
        keys.push_back({connector, key, group, bus});
    }
    return keys;
}

std::vector<DchSheetDrawing> DchInput::sheet_drawings(const DchPreamble& head, const Diagnostics& diagnostics) {
    const bool legacy = version_ < drawing_extensions_since;
    const auto drawings = rows_.append("SheetDrawings", head.schematic, "Shapes");
    std::vector<geometry::Point> legacy_points;
    std::vector<DchSheetDrawing> sources;
    std::size_t normalized = 0;
    for (auto count = input_.count("sheet drawings"); count; --count) {
        const auto enabled = input_.boolean(), selected = input_.boolean();
        const auto orientation = integer();
        const auto type = integer(), size = integer();
        const auto font_color = input_.color(), color = input_.color(), brush_color = input_.color();
        const auto font_type = integer();
        const auto page = input_.integer();
        const auto group = input_.integer();
        const auto pen_width = input_.number();
        auto font_name = text(), line = text();
        const auto bitmap = integer();
        const auto drawing = rows_.append("SheetDrawing", drawings, "Shape", {{"Enabled", enabled},
            {"Selected", selected}, {"Type", type}, {"FontSize", size}, {"FontColor", std::int64_t{font_color}},
            {"Color", std::int64_t{color}}, {"BrushColor", std::int64_t{brush_color}}, {"FontType", font_type},
            {"PenWidth", pen_width}, {"FontName", std::move(font_name)},
            {"BitmapIndex", type == 11 && version_ < file_backed_pictures_since ? bitmap : -1}});
        bind_sheet(drawing, "SheetDrawing", head, page);
        const auto lines = rows_.append("TextLines", drawing, "TextLine");
        if (legacy) (void)rows_.append("TextLine", lines, "pt", {{"Text", std::move(line)}});
        const auto points = rows_.append("Points", drawing, "Points_New");
        const auto vertex_count = input_.count("sheet drawing points");
        legacy_points.clear();
        if (!legacy && type == 10 && vertex_count > 1) ++normalized;
        for (std::uint32_t i = 0; i < vertex_count; ++i) {
            const geometry::Point point{input_.number(), input_.number()};
            if (legacy) legacy_points.push_back(point);
            else if (type != 10 || i == 0) (void)rows_.append("Point", points, "pt", {{"X", point.x}, {"Y", point.y}});
        }
        if (legacy) {
            auto current_type = type;
            expand_legacy_symbol_drawing(current_type, legacy_points, orientation);
            for (const auto point : legacy_points)
                (void)rows_.append("Point", points, "pt", {{"X", point.x}, {"Y", point.y}});
            rows_.update("SheetDrawing", drawing, {{"Type", current_type},
                {"TextAngle", static_cast<double>(orientation) * std::numbers::pi / 2.},
                {"TextHorz", std::int64_t{-1}}, {"TextVert", std::int64_t{-1}}, {"TextAlign", std::int64_t{-1}}});
        }
        rows_.update("SheetDrawing", drawing, {{"NetLabelTarget", integer()}, {"BusLabelTarget", integer()},
            {"Locked", input_.boolean()}, {"VectorFont", input_.boolean()}, {"FontWidth", input_.number()},
            {"FontScale", input_.number()}});
        sources.push_back({drawing, group});
    }
    if (normalized && diagnostics.report)
        diagnostics.report->notices.push_back({"sheet-text-anchor", "dch",
            "Removed redundant bounding points from " + std::to_string(normalized) + " sheet text drawings.", {},
            "Text bounds are calculated from the retained anchor, angle and font settings.", Severity::info,
            Operation::import_, diagnostics.file, diagnostics.label});
    return sources;
}

} // namespace diptrace::detail
