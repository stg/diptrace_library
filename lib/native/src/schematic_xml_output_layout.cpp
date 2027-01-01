#include "schematic_xml_encoder.hpp"
#include "schematic_schema.hpp"
#include "xml_footprint_output.hpp"
#include "xml_grid_output.hpp"

#include <diptrace/detail/xml_input.hpp>

#include <algorithm>
#include <array>

namespace diptrace::detail {
namespace {

constexpr std::string_view sheet_types[]{"Normal", "Hierarchy Block"};
constexpr std::string_view text_alignments[]{"Left", "Center", "Right"};

} // namespace

void SchematicXmlEncoder::sheet_settings() {
    const auto pages = schematic_children(design_, "Pages", "Page");
    const auto displayed = static_cast<std::size_t>(design_.integer("ActiveSheet"));
    const auto active = options_.active_sheet.value_or(displayed);
    if (active >= pages.size()) throw ReferenceError("DCHXML active sheet must identify an existing page");
    const auto document = design_.parent().value();
    const auto display_scale = document.number("Scale");
    const geometry::Point display_position{document.number("Xpos"), document.number("Ypos")};
    const auto settings = design_.child("Settings");
    out_.begin("SheetSettings");
    field("DisplayTitles", settings.boolean("DisplayTitles"));
    field("DisplaySheet", settings.boolean("DisplaySheet"));
    field("ActiveSheet", static_cast<std::int64_t>(active));
    out_.begin("Sheets");
    for (const auto& page : pages) {
        out_.begin("Sheet");
        field("Id", keys_.ordinal(page));
        field("Name", page.text("Name"));
        const auto type = page.integer("PageType");
        const auto block_id = page.integer("PageHiddenId");
        label("Type", xml_label(type, sheet_types));
        if (type != 0 || (version_ >= 52 && block_id != 0)) field("BlockId", block_id);
        else if (block_id != 0)
            notices_.add("normal-sheet-id", "DCHXML omits the saved identifier of a normal sheet.", page,
                "The source identifier and all sheet references remain editable.");
        geometry::Point position{page.number("PageXPos"), page.number("PageyPos")};
        auto scale = page.number("PageScale");
        // XML stores a viewport per sheet. Save the current document view
        // on the source's displayed sheet, even when opening another sheet
        // is requested for the destination.
        if (page.ordinal() == displayed && (position != display_position || scale * 100. != display_scale)) {
            notices_.add("schematic-xml-active-viewport", "DCHXML saves the current viewport on its sheet.", page,
                "The viewport last saved for this sheet is replaced in the XML output.", Severity::info);
            position = display_position;
            if (scale * 100. != display_scale) scale = display_scale / 100.;
        }
        const auto printed_position = units_.xml_point(position);
        field("XPos", printed_position.x);
        field("YPos", printed_position.y);
        field("Scale", scale);
        for (const auto& [name, own] : {std::pair{"SheetWidth", "PageWidth"}, {"SheetHeight", "PageHeight"},
                {"LeftMargin", "FLeft"}, {"TopMargin", "FTop"}, {"RightMargin", "FRight"}, {"BottomMargin", "FBottom"}})
            field(name, units_.from_shared(page.number(own)));
        out_.begin("BorderZones");
        field("Visible", page.boolean("Zones"));
        field("Border", page.boolean("ZoneBorder"));
        field("HorzZones", page.integer("HorzZones"));
        field("VertZones", page.integer("VertZones"));
        field("Standard", page.integer("ZoneStandard"));
        field("FontName", page.text("ZoneFontName"));
        font_size(page, page.number("ZoneFontSize"), false, "FontSize", false);
        const auto stroke = page.number("FontLineWidth");
        field("FontLineWidth", stroke < 0. ? stroke : units_.from_shared(stroke));
        field("HorzBorderSize", units_.from_shared(page.number("HorzZoneBorder")));
        field("VertBorderSize", units_.from_shared(page.number("VertZoneBorder")));
        out_.end();
        write_xml_title_blocks(out_, units_, page, false, version_ >= 52, notices_);
        out_.end();
    }
    out_.end();
    out_.end();
}

void SchematicXmlEncoder::grid_font(const Record& row, std::string_view prefix) {
    const auto own = [prefix](std::string_view name) { return std::string(prefix) + std::string(name); };
    out_.attribute("FontVector", row.boolean(own("VectorFont")));
    const auto width = row.number(own("FontWidth"));
    out_.attribute("FontWidth", width);
    out_.attribute("FontScale", row.number(own("FontScale")));
    out_.attribute("FontColor", row.integer(own("FontColor")));
    out_.attribute("LineSpacing", row.number(own("LineSpacing")));
    font_size(row, row.number(own("FontSize")), optional_boolean(row, own("FontMono"), false), "FontSize", true);
}

void SchematicXmlEncoder::table_grid(const Record& table) {
    const XmlGridOutput grid(table);
    grid.axes(out_, units_, false);
    grid.cells(out_, "Cell", [&](const Record& cell) {
        const std::array limits{cell.number("X1"), cell.number("Y1"), cell.number("X2"), cell.number("Y2")};
        bounds(limits);
        out_.attribute("TextAlign", xml_label(cell.integer("Align"), text_alignments));
        grid_font(cell);
        field("FontName", cell.text("FontName"));
        write_xml_cell_text(out_, cell);
    });
}

void SchematicXmlEncoder::tables() {
    const auto tables = records_.children(design_, "Tables", "Table");
    if (tables.empty()) return;
    out_.begin("Tables");
    for (const auto& table : tables) {
        out_.begin("Table");
        out_.attribute("Id", keys_.ordinal(table));
        location(table, true);
        const std::array limits{table.number("X1"), table.number("Y1"), table.number("X2"), table.number("Y2")};
        bounds(limits);
        const auto orientation = table.integer("Orientation");
        if (orientation < 0 || orientation > 3) throw std::invalid_argument("DCHXML table requires a quarter orientation");
        out_.attribute("Orientation", orientation * 90);
        out_.attribute("CellWidth", units_.from_shared(table.number("DefCellWidth")));
        out_.attribute("CellHeight", units_.from_shared(table.number("DefCellHeight")));
        out_.attribute("TextAlign", xml_label(table.integer("DefAlign"), text_alignments));
        flag(table, "HideBorder");
        flag(table, "Selected");
        flag(table, "Locked");
        grid_font(table, "Def");
        field("FontName", table.text("DefFontName"));
        field("Name", table.text("Name"));
        table_grid(table);
        out_.end();
    }
    out_.end();
}

} // namespace diptrace::detail
