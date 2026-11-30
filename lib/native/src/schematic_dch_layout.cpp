#include "schematic_dch_input.hpp"
#include "schematic_schema.hpp"

#include <algorithm>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

constexpr int erc_pin_superimpose_since = 30;
constexpr int pin_delay_since = 37;
constexpr int mask_states_since = 38;
constexpr int fractional_grid_since = 39;
} // namespace

void DchInput::page_layouts(const DchPreamble& head) {
    BinaryGridInput grids(input_, rows_, unicode_text());
    (void)input_.integer(); // The earlier page array defines this loop.
    for (const auto page : head.pages) {
        rows_.update("Page", page, {{"PageWidth", input_.number()}, {"PageHeight", input_.number()},
            {"FLeft", input_.number()}, {"FTop", input_.number()}, {"FRight", input_.number()}, {"FBottom", input_.number()}});
        const auto titles = rows_.append("TitleBlocks", page, "TitleBlocks");
        for (std::size_t i = 0; i != title_block_count; ++i) grids.title_block(titles, false);
        rows_.update("Page", page, {{"Zones", input_.boolean()}, {"HorzZones", integer()}, {"VertZones", integer()},
            {"ZoneStandard", integer()}, {"ZoneFontName", text()}, {"ZoneFontSize", integer()},
            {"ZoneBorder", input_.boolean()}, {"HorzZoneBorder", input_.number()}, {"VertZoneBorder", input_.number()}});
        const auto x = integer(), y = integer();
        if (version_ < fractional_viewport_since)
            rows_.update("Page", page, {{"PageXPos", static_cast<double>(x)}, {"PageyPos", static_cast<double>(y)}});
        rows_.update("Page", page, {{"PageScale", std::clamp(input_.number(), .01, 1000.)},
            {"FontLineWidth", input_.number()}, {"PageType", integer()}});
    }
}

void DchInput::tables(const DchPreamble& head, const DchTopology& topology) {
    BinaryGridInput grids(input_, rows_, unicode_text());
    const auto collection = rows_.append("Tables", head.schematic, "Tables");
    for (auto count = input_.count("tables"); count; --count) {
        const auto enabled = input_.boolean(), selected = input_.boolean();
        const auto layer = integer(), alignment = integer(), size = integer(), orientation = integer();
        const auto group = input_.integer(), page = input_.integer();
        const auto table = rows_.append("Table", collection, "Table", {{"Enabled", enabled}, {"Selected", selected},
            {"Layer", layer}, {"DefAlign", alignment}, {"DefFontSize", size}, {"Orientation", orientation},
            {"DefFontColor", std::int64_t{input_.color()}}, {"DefCellWidth", input_.number()},
            {"DefCellHeight", input_.number()}, {"X1", input_.number()}, {"Y1", input_.number()},
            {"X2", input_.number()}, {"Y2", input_.number()}, {"DefFontName", text()}, {"Name", text()},
            // The trailing style fields are filled after the grid's cells.
            {"Locked", false}, {"DefVectorFont", true}, {"DefFontWidth", -1.}, {"DefFontScale", 1.},
            {"HideBorder", false}, {"DefLineSpacing", 1.2}});
        bind_group(table, "Table", topology, group);
        bind_sheet(table, "Table", head, page);
        const auto columns = input_.count("table columns");
        grids.axis(table, columns, true);
        const auto rows = input_.count("table rows");
        grids.axis(table, rows, false);
        grids.table_cells(table, columns, rows);
        rows_.update("Table", table, {{"Locked", input_.boolean()}, {"DefVectorFont", input_.boolean()},
            {"DefFontWidth", input_.number()}, {"DefFontScale", input_.number()}, {"HideBorder", input_.boolean()}});
    }
}

Node DchInput::settings(const DchPreamble& head) {
    const auto grid = input_.number();
    const auto value = rows_.append("Settings", head.schematic, "Settings", {
        {"OriginEnabled", input_.boolean()}, {"clAxis", std::int64_t{input_.color()}},
        {"BusConnectionFont", integer()}, {"PinNumberFont", integer()}, {"GridEnabled", input_.boolean()},
        {"DisplayTitles", input_.boolean()}, {"DisplaySheet", input_.boolean()}, {"BusConNetName", input_.boolean()},
        {"BusConNetNumber", input_.boolean()}, {"ShowPinNumbers", input_.boolean()}, {"HidePinNumbers", input_.boolean()},
        {"BusConAbove", input_.boolean()}, {"BusConBelow", input_.boolean()},
        {"BusLineWidth", input_.number()}, {"WireLineWidth", input_.number()}, {"TableLineWidth", input_.number()},
        {"TitlesLineWidth", input_.number()}, {"NodeSize", input_.number()}, {"UnitsMM", input_.boolean()},
        {"UnitsMIL", input_.boolean()}, {"UnitsINCH", input_.boolean()}, {"ERC_PinType", input_.boolean()},
        {"ERC_NotConnected", input_.boolean()}, {"ERC_SinglePin", input_.boolean()}, {"ERC_Short", input_.boolean()},
        {"ERC_VCCTemplate", text()}, {"ERC_GNDTemplate", text()},
        {"ERC_PinSuperimpose", version_ < erc_pin_superimpose_since || input_.boolean()}});
    if (version_ < fractional_grid_since) rows_.update("Settings", value, {{"GridSize", grid}});
    return value;
}

void DchInput::common_extensions(const DchPreamble& head, Node settings_record, const DchTopology& topology,
        std::span<const DchPlacedSymbol> symbols, std::span<const DchCachedDefinition> definitions) {
    differential_pairs(head, topology);
    if (version_ >= fractional_viewport_since) {
        rows_.update("SchematicDocument", head.document, {{"Xpos", input_.number()}, {"Ypos", input_.number()}});
        for (const auto page : head.pages)
            rows_.update("Page", page, {{"PageXPos", input_.number()}, {"PageyPos", input_.number()}});
    }
    if (version_ >= pin_delay_since)
        for (const auto& symbol : symbols)
            for (const auto pin : rows_.children(*rows_.child(symbol.part, "Pins"), "Pin"))
                rows_.update("Pin", pin, {{"SignalDelay", input_.number()}});
    if (version_ >= mask_states_since) {
        const auto masks = [&](Node pattern) {
            for (const auto pad : rows_.children(*rows_.child(pattern, "Pads"), "Pad"))
                rows_.update("Pad", pad, {{"DisableTopMask", integer()}, {"DisableBottomMask", integer()},
                    {"DisableTopPaste", integer()}, {"DisableBottomPaste", integer()}});
        };
        for (const auto& symbol : symbols) masks(*rows_.child(symbol.part, "Pattern"));
        for (const auto& definition : definitions) masks(definition.footprint.pattern);
    }
    if (version_ >= fractional_grid_since) {
        const auto numerator = input_.number();
        const auto divisor = std::max<std::int32_t>(1, input_.integer());
        rows_.update("Settings", settings_record, {{"GridSize", numerator / divisor}});
    }
}

} // namespace diptrace::detail
