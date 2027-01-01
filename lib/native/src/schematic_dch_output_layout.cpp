#include "schematic_dch_encoder.hpp"
#include "binary_grid_output.hpp"

#include <diptrace/detail/numeric.hpp>

#include <algorithm>

namespace diptrace::detail {

void DchEncoder::title_block(const Record& grid) {
    out_.text(grid.text("Name"));
    numbers(grid, {"Width", "Height"});
    const BinaryGridRecords rows{records_.children(grid, "ColWidths", "pt"),
        records_.children(grid, "RowHeights", "pt"), records_.children(grid, "Cells", "Cell")};
    write_binary_grid_axes(out_, rows, true);
    const auto contents = records_.children(grid, "Contents", "Content");
    for (const auto& cell : rows.cells)
        write_binary_title_selection(out_, cell, ordinal_key(cell, "TitleFieldRef", "FieldId", contents.size()));
    count(contents.size());
    for (const auto& content : contents) write_binary_grid_text(out_, content, true);
}

void DchEncoder::page_layouts(const Record& schematic) {
    const auto pages = records_.children(schematic, "Pages", "Page");
    count(pages.size());
    for (const auto& page : pages) {
        numbers(page, {"PageWidth", "PageHeight", "FLeft", "FTop", "FRight", "FBottom"});
        const auto titles = records_.children(page, "TitleBlocks", "TitleBlock");
        if (titles.size() != 6) throw std::invalid_argument("DCH requires six title blocks per sheet");
        for (const auto& grid : titles) title_block(grid);
        out_.boolean(page.boolean("Zones"));
        integers(page, {"HorzZones", "VertZones", "ZoneStandard"});
        out_.text(page.text("ZoneFontName"));
        rounded_integer(page.number("ZoneFontSize"));
        out_.boolean(page.boolean("ZoneBorder"));
        numbers(page, {"HorzZoneBorder", "VertZoneBorder"});
        rounded_integer(page.number("PageXPos"));
        rounded_integer(page.number("PageyPos"));
        numbers(page, {"PageScale", "FontLineWidth"});
        integer(page.integer("PageType"));
    }
}

void DchEncoder::tables(const Record& schematic, const SchematicKeyPlan& keys) {
    const auto table_rows = records_.children(schematic, "Tables", "Table");
    count(table_rows.size());
    for (const auto& table : table_rows) {
        flags(table, {"Enabled", "Selected"});
        integers(table, {"Layer", "DefAlign"});
        rounded_integer(table.number("DefFontSize"));
        integer(table.integer("Orientation"));
        integer(output_key(keys.groups, table.get("GroupRef")));
        integer(ordinal_key(table, "Sheet", "Page", page_count_));
        colors(table, {"DefFontColor"});
        numbers(table, {"DefCellWidth", "DefCellHeight", "X1", "Y1", "X2", "Y2"});
        texts(table, {"DefFontName", "Name"});
        const BinaryGridRecords rows{records_.children(table, "ColWidths", "pt"),
            records_.children(table, "RowHeights", "pt"), records_.children(table, "Cells", "Cell")};
        write_binary_grid_axes(out_, rows, false);
        for (const auto& cell : rows.cells) write_binary_grid_text(out_, cell, false);
        flags(table, {"Locked", "DefVectorFont"});
        numbers(table, {"DefFontWidth", "DefFontScale"});
        out_.boolean(table.boolean("HideBorder"));
    }
}

void DchEncoder::settings(const Record& record) {
    const auto divisor_for = [](double size) -> std::int64_t {
        return size >= .000001 ? static_cast<std::int64_t>(std::clamp(round_integral(1000. / size), 1., 100'000.))
                               : 100'000;
    };
    const auto from_ticks = [](std::int32_t ticks) { return static_cast<double>(ticks) / 10'000.; };
    const auto step = record.number("GridSize");
    grid_divisor_ = divisor_for(step);
    auto numerator = wire::number_ticks(step * grid_divisor_);
    const auto reopened_divisor = divisor_for(from_ticks(numerator) / grid_divisor_);
    // At a divisor boundary, keep the closest wire numerator in the chosen
    // divisor's interval. Crossing that boundary can alternate on each save.
    if (reopened_divisor != grid_divisor_) numerator += reopened_divisor > grid_divisor_ ? 1 : -1;
    grid_numerator_ = from_ticks(numerator);
    // The legacy grid field follows the fractional value the reader will reopen.
    out_.number(grid_numerator_ / grid_divisor_);
    out_.boolean(record.boolean("OriginEnabled"));
    colors(record, {"clAxis"});
    rounded_integer(record.number("BusConnectionFont"));
    rounded_integer(record.number("PinNumberFont"));
    flags(record, {"GridEnabled", "DisplayTitles", "DisplaySheet", "BusConNetName", "BusConNetNumber",
                   "ShowPinNumbers", "HidePinNumbers", "BusConAbove", "BusConBelow"});
    numbers(record, {"BusLineWidth", "WireLineWidth", "TableLineWidth", "TitlesLineWidth", "NodeSize"});
    if (options_.units)
        for (const auto unit : {LengthUnit::mm, LengthUnit::mil, LengthUnit::inch}) out_.boolean(*options_.units == unit);
    else flags(record, {"UnitsMM", "UnitsMIL", "UnitsINCH"});
    flags(record, {"ERC_PinType", "ERC_NotConnected", "ERC_SinglePin", "ERC_Short"});
    texts(record, {"ERC_VCCTemplate", "ERC_GNDTemplate"});
    out_.boolean(record.boolean("ERC_PinSuperimpose"));
}

} // namespace diptrace::detail
