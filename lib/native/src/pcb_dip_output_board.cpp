#include "pcb_dip_encoder.hpp"
#include "binary_grid_input.hpp"
#include "binary_grid_output.hpp"
#include "pcb_graphic_geometry.hpp"

#include <algorithm>
#include <cmath>

namespace diptrace::detail {
namespace {
Record child(const Record& owner, std::string_view kind) {
    return owner.valid() && owner.child_count(kind) ? owner.child(kind) : Record{};
}

BinaryGridRecords grid_records(const Record& owner) {
    return {pcb_children(owner, "ColWidths", "pt"), pcb_children(owner, "RowHeights", "pt"),
            pcb_children(owner, "Cells", "Cell")};
}
} // namespace

void DipEncoder::base_board() {
    board_drawings();
    board_groups();
    sheet_layout();
    board_tables();
    copper_pours();
    board_dimensions();
}

void DipEncoder::board_drawings() {
    const auto drawings = pcb_children(board_, "Shapes", "Shape");
    count(drawings.size());
    for (const auto& drawing : drawings) {
        const auto layer = optional_integer(drawing, "Layer", 0);
        if ((layer == 3 || layer == 15) && !drawing.target("LayerTarget"))
            throw ReferenceError("DIP requires a board drawing's copper or custom layer");
        flags(drawing, {"Enabled", "Selected"});
        integer(dip_output_quarters(optional_number(drawing, "TextAngle", 0.)));
        flags(drawing, {"AllLayers"});
        integers(drawing, {"Layer", "LayId", "Type"});
        rounded_integer(optional_number(drawing, "FontSize", 0.));
        integer(-1); // Current picture sources are written in the project section.
        integer(drawing.integer("GroupId"));
        for (const auto field : {"Color", "BrushColor", "FontColor"}) color(drawing, field);
        const auto kind = drawing.integer("Type");
        const auto filled = pcb_board_filled_drawing(kind);
        const auto width = optional_number(drawing, "PenWidth", filled ? -1. : 0.);
        out_.number(filled ? -1. : width);
        if (filled && width != -1.)
            notices_.add("pcb-filled-drawing-stroke", "Cleared a filled board drawing's unused stroke width.",
                drawing, "Drawing geometry remains.", Severity::info);
        const auto points = pcb_children(drawing, "Points", "pt");
        count(points.size());
        if (pcb_board_box(kind) && points.size() == 2) {
            // These points describe bounds. Dimension anchors refer to the shape's fixed anchor numbers.
            const auto corner = [](const Record& point) {
                return geometry::Point{point.number("X"), point.number("Y")};
            };
            for (const auto bound : ordered_box(corner(points.front()), corner(points.back()))) {
                out_.number(bound.x);
                out_.number(bound.y);
            }
        } else {
            for (const auto& point : points) numbers(point, {"X", "Y"});
        }
        const auto lines = child(drawing, "TextLine");
        out_.text(lines.valid() && lines.child_count("pt") ? lines.child("pt").text("Text") : std::u16string{});
        texts(drawing, {"FontName"});
        flags(drawing, {"Locked"});
        integer(drawing.integer("NetNumber"));
        flags(drawing, {"VectorFont"}, true);
        numbers(drawing, {"FontWidth"}, -1.);
        numbers(drawing, {"FontScale"}, 1.);
        count(drawing.ordinal());
        flags(drawing, {"PanelExclude"});
    }
}

void DipEncoder::board_groups() {
    const auto groups = pcb_children(board_, "Groups", "Group");
    count(groups.size());
    for (const auto& group : groups) {
        flags(group, {"Enabled"}, true);
        flags(group, {"Selected"});
        out_.boolean(false); // Compatibility slot has no current group property.
        count(group.ordinal());
        numbers(group, {"X", "Y"});
    }
}

void DipEncoder::sheet_layout() {
    const auto sheet = child(board_, "SheetSettings");
    numbers(sheet, {"SheetWidth"}, options_.sheet_size.x);
    numbers(sheet, {"SheetHeight"}, options_.sheet_size.y);
    numbers(sheet, {"LeftMargin", "TopMargin", "RightMargin", "BottomMargin"});
    const auto titles = pcb_children(sheet, "TitleBlocks", "TitleBlock");
    if (sheet.valid() && sheet.child_count("TitleBlocks") && titles.size() != title_block_count)
        throw std::invalid_argument("DIP sheet requires six title blocks");
    if (titles.empty()) {
        for (std::size_t i = 0; i < title_block_count; ++i) {
            out_.text(u"");
            out_.number(0.);
            out_.number(0.);
            write_binary_grid_axes(out_, {}, true);
            count(0);
        }
    }
    for (const auto& title : titles) {
        texts(title, {"Name"});
        numbers(title, {"Width", "Height"});
        const auto grid = grid_records(title);
        write_binary_grid_axes(out_, grid, true);
        const auto contents = pcb_children(title, "Contents", "Content");
        for (const auto& cell : grid.cells) {
            const auto selected = cell.integer("FieldId");
            if (std::holds_alternative<UnresolvedReference>(cell.get("Field"))) {
                if (selected >= 0 && static_cast<std::uint64_t>(selected) < contents.size())
                    throw ReferenceError("DIP title selection would resolve to a different field");
                notices_.add("unresolved-title-cell-content", "Retained the unavailable title content index.", cell,
                    "Assign a title content row to repair the selection.");
            }
            write_binary_title_selection(out_, cell, selected);
        }
        count(contents.size());
        for (const auto& text : contents) write_binary_grid_text(out_, text, true);
    }
    const auto zones = child(sheet, "BorderZones");
    flags(zones, {"Visible"});
    integers(zones, {"HorzZones", "VertZones", "Standard"});
    texts(zones, {"FontName"});
    rounded_integer(zones.valid() ? optional_number(zones, "FontSize", options_.font_size) : options_.font_size);
    flags(zones, {"Border"});
    numbers(zones, {"HorzBorderSize", "VertBorderSize"});
    numbers(zones, {"FontLineWidth"}, options_.line_width);
}

std::int64_t DipEncoder::non_signal_number(const Record& object) const {
    const auto selected = object.get("NonSignalLayer");
    if (std::holds_alternative<UnresolvedReference>(selected))
        notices_.add("unresolved-non-signal-layer", "Retained the unavailable custom layer index.", object,
            "Assign a custom layer to repair the selection.");
    const auto key = object.integer("NonSignal");
    if (std::holds_alternative<UnresolvedReference>(selected) && key >= 0 && board_.child_count("NonSignals")
        && static_cast<std::uint64_t>(key) < board_.child("NonSignals").child_count("NonSignal"))
        throw ReferenceError("DIP custom layer selection would resolve to a different layer");
    return key;
}

void DipEncoder::board_tables() {
    const auto tables = pcb_children(board_, "Tables", "Table");
    count(tables.size());
    for (const auto& table : tables) {
        flags(table, {"Enabled", "Selected"});
        integers(table, {"Layer", "DefAlign"});
        rounded_integer(optional_number(table, "DefFontSize", 0.));
        integers(table, {"Orientation", "GroupId"});
        color(table, "DefFontColor");
        numbers(table, {"DefCellWidth", "DefCellHeight", "X1", "Y1", "X2", "Y2"});
        texts(table, {"DefFontName", "Name"});
        const auto grid = grid_records(table);
        write_binary_grid_axes(out_, grid, false);
        for (const auto& cell : grid.cells) write_binary_grid_text(out_, cell, false);
        flags(table, {"Locked"});
        flags(table, {"DefVectorFont"}, true);
        numbers(table, {"DefFontWidth"}, -1.);
        numbers(table, {"DefFontScale"}, 1.);
        flags(table, {"HideBorder", "PanelExclude"});
        integer(non_signal_number(table));
    }
}

void DipEncoder::copper_pours() {
    const auto pours = pcb_children(board_, "CopperPours", "CopperPour");
    count(pours.size());
    const auto vertices = [&](const Record& polygon) {
        const auto points = pcb_children(polygon, "Points", "pt");
        count(points.size());
        for (const auto& point : points) numbers(point, {"X", "Y"});
    };
    const auto segments = [&](const std::vector<Record>& rows, bool spoke) {
        count(rows.size());
        for (const auto& row : rows) {
            numbers(row, {"X1", "Y1", "X2", "Y2"});
            if (spoke) numbers(row, {"Width"});
            integer(row.integer("RegionId"));
        }
    };
    for (const auto& pour : pours) {
        if (!pour.target("Layer")) throw ReferenceError("DIP requires a copper layer for each pour");
        const auto fill = child(pour, "Fill");
        const bool classified = fill.valid() && fill.child_count("Regions");
        const auto lines = pcb_children(fill, "Lines", "Line"), spokes = pcb_children(fill, "SpokeLine", "Line");
        const auto polygons = pcb_children(fill, "Polygons", "Poly");
        if (!fill.valid())
            notices_.add("pour-fill-unavailable", "Wrote the boundary as unfilled.", pour,
                "A geometric editor can reconstruct the fill from the boundary and settings.", Severity::info);
        else if (!classified && (!lines.empty() || !spokes.empty() || !polygons.empty()))
            notices_.add("pour-regions-unavailable", "Calculated pour classification remains unavailable.", fill,
                "The supplied fill geometry remains.", Severity::info);
        if (classified && options_.diagnostics.report) for (const auto& region : fill.child("Regions").children("Region")) {
            if (region.incoming().empty())
                notices_.add("unused-pour-regions", "DIP omits classification labels without member geometry.", region,
                    "Classification availability and assigned labels are retained.");
        }
        flags(pour, {"Enabled", "Selected"});
        out_.boolean(fill.valid() && optional_boolean(pour, "Poured", false));
        numbers(pour, {"LineWidth", "Clearance"});
        const auto area = optional_number(pour, "MinimumArea", 0.);
        if (area < 0.) throw std::invalid_argument("DIP minimum pour area must be nonnegative");
        out_.number(std::sqrt(area));
        integers(pour, {"GroupId", "Lay", "NetId"}, -1);
        vertices(pour);
        segments(lines, false);
        count(polygons.size());
        for (const auto& polygon : polygons) {
            vertices(polygon);
            integer(polygon.integer("RegionId"));
        }
        integers(pour, {"Type", "Spoke"});
        numbers(pour, {"LineSpacing", "SpokeWidth"});
        segments(spokes, true);
        flags(pour, {"UseNetClearance"});
        out_.boolean(false); // Obsolete compatibility option.
        flags(pour, {"Locked", "SnapToBoard"});
        numbers(pour, {"BoardClearance"});
        flags(pour, {"IslandRegion", "IslandInternal", "IslandConnection"});
        count(pour.ordinal());
        flags(pour, {"ViaDirect", "SMD_Separate"});
        integers(pour, {"SMD_Spoke"});
        numbers(pour, {"SMD_SpokeWidth"});
        flags(pour, {"PanelExclude"});
        out_.boolean(classified);
        integers(pour, {"Priority"});
    }
}

void DipEncoder::board_dimensions() {
    const auto dimensions = pcb_children(board_, "Dimensions", "Dimension");
    count(dimensions.size());
    for (const auto& dimension : dimensions) {
        flags(dimension, {"Enabled", "Selected", "Locked"});
        dimension_properties(dimension, {}, true);
        integer(dimension.integer("GroupId"));
        flags(dimension, {"PanelExclude"});
        integer(non_signal_number(dimension));
    }
}

void DipEncoder::drawing_text_extensions(const Record& drawing) {
    numbers(drawing, {"TextAngle"});
    integers(drawing, {"TextHorz", "TextVert", "TextAlign"});
    numbers(drawing, {"LineSpacing"}, 1.2);
    const auto lines = pcb_children(drawing, "TextLine", "pt");
    if (lines.size() == 1 && drawing.type() == "PcbBoardDrawing"
            && pcb_board_geometric_drawing(drawing.integer("Type")) && lines.front().text("Text").empty()) {
        count(0);
        notices_.add("pcb-geometric-empty-line", "DIP omits an empty drawing compatibility line.", drawing,
            "The geometric drawing remains available.", Severity::info);
    } else {
        count(lines.size());
        for (const auto& line : lines) texts(line, {"Text"});
    }
}

void DipEncoder::board_drawing_extensions() {
    for (const auto& drawing : pcb_children(board_, "Shapes", "Shape")) {
        drawing_text_extensions(drawing);
        flags(drawing, {"Inverted"});
        numbers(drawing, {"PictureWidth", "PictureHeight"});
        flags(drawing, {"PictureProportions"}, true);
        const auto picture = child(drawing, "PictureVector");
        numbers(picture, {"Width", "Height"});
        const auto polygons = pcb_children(picture, "Polygons", "Polygon");
        count(polygons.size());
        for (const auto& polygon : polygons) {
            const auto points = pcb_children(polygon, "Points", "Item");
            count(points.size());
            for (const auto& point : points) numbers(point, {"X", "Y"});
        }
    }
    for (const auto& table : pcb_children(board_, "Tables", "Table")) {
        numbers(table, {"DefLineSpacing"}, 1.2);
        for (const auto& cell : pcb_children(table, "Cells", "Cell")) numbers(cell, {"LineSpacing"}, 1.2);
    }
    for (const auto& title : pcb_children(child(board_, "SheetSettings"), "TitleBlocks", "TitleBlock"))
        for (const auto& content : pcb_children(title, "Contents", "Content")) numbers(content, {"LineSpacing"}, 1.2);
}

} // namespace diptrace::detail
