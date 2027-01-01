#include "schematic_asc_encoder.hpp"
#include "schematic_schema.hpp"
#include "generated/schematic_revisions.inc"

#include <diptrace/detail/numeric.hpp>
#include <diptrace/schematic.hpp>

#include <algorithm>

namespace diptrace::detail {
namespace {

constexpr const char* global_markings[]{
    "ShowRefDes_Global", "ShowName_Global", "ShowValue_Global", "ShowManufacturer_Global", "ShowDatasheet_Global"
};

int output_revision(std::optional<int> requested) {
    const auto revision = requested.value_or(schematic::asc_default_write_version());
    if (!std::ranges::binary_search(schematic::asc_write_versions(), revision))
        throw UnsupportedFileError("unsupported schematic ASC output revision", "schematic", "asc", revision, "version");
    return revision;
}

LengthUnit display_units(const Record& settings) {
    const auto mm = optional_boolean(settings, "UnitsMM", false);
    const auto mil = optional_boolean(settings, "UnitsMIL", false);
    const auto inch = optional_boolean(settings, "UnitsINCH", false);
    if (mm + mil + inch != 1) return LengthUnit::mm;
    return mil ? LengthUnit::mil : inch ? LengthUnit::inch : LengthUnit::mm;
}

bool has_title_data(const Record& grid) {
    if (!grid.text("Name").empty() || grid.number("Width") != 0 || grid.number("Height") != 0) return true;
    for (const auto kind : {"ColWidths", "RowHeights", "Cells", "Contents"})
        if (grid.child_count(kind) && grid.child(kind).child_count()) return true;
    return false;
}

} // namespace

void SchematicAscEncoder::integer_field(const Record& row, std::string_view name) {
    out.begin(name);
    out.number(round_integral(row.number(name)));
    out.end();
}

std::u16string SchematicAscEncoder::encode(const Document& document) {
    if (document.schema() != schematic::schema())
        throw std::invalid_argument("schematic ASC output requires a schematic document");
    document.validate();
    const auto root = document.root();
    const auto design = root.child("Schematic");
    const auto settings = design.child("Settings");
    if (design.child_count("Pages")) page_count_ = design.child("Pages").child_count("Page");
    if (design.child_count("NetClasses")) class_count_ = design.child("NetClasses").child_count("NetClass");
    const auto units = options_.units.value_or(display_units(settings));
    const auto use_color = optional_boolean(settings, "UsePartFontColor", false);
    const auto marking = options_.marking_style.value_or(schematic::MarkingStyle{
        .font_size = optional_number(settings, "PartFontSize", 2),
        .font_width = design.number("PartFontWidth"),
        .font_scale = design.number("PartFontScale"),
        .vector = design.boolean("PartFontVector"),
        .font_color = use_color ? optional_integer(settings, "PartFontColor", 0) : 0,
        .monospaced = optional_boolean(settings, "PartFontMono", false),
    });
    records_ = SchematicOutputRecords(design, options_.compact_inactive, &notices);
    records_.project_inherited_cache_pad_numbers(design, notices);
    const SchematicKeyPlan keys(design, &records_, &notices);
    project_dir_ = options_.project_dir.value_or(design.text("ProjectDir"));
    user_fields_ = project_user_field_choices(design, options_.refresh_user_fields, options_.additional_user_fields, &notices);

    out.begin("Source"); out.text(u"DipTrace-Schematic"); out.integer(revision_); out.end();
    out.begin("Units");
    const auto name = units == LengthUnit::inch ? std::string_view{"in"} : unit_name(units);
    out.text(std::u16string(name.begin(), name.end()));
    out.end();
    out.begin("Scale"); out.number_four_decimals(root.number("Scale"), true); out.end();
    integer_field(root, "Xpos");
    integer_field(root, "Ypos");

    out.begin("Schematic");
    pages(design);
    value("PictureCount", std::int64_t{0}, design);
    const auto labels = global_label_slots(design, user_fields_, options_.legacy_labels);
    value("ShowText", labels[0].mode, design);
    value("TextAlign", labels[0].alignment, design);
    value("ShowText2", labels[1].mode, design);
    value("TextAlign2", labels[1].alignment, design);
    fields(design, {"HidePower", "OriginX", "OriginY"});
    value("FieldName1", labels[0].user_field, design);
    value("FieldName2", labels[1].user_field, design);
    value("PartFontVector", marking.vector, design);
    value("ProjectDir", project_dir_, design);
    value("PartFontWidth", marking.font_width, design);
    value("PartFontScale", marking.font_scale, design);
    net_classes(design);
    differential_pairs(design, keys);
    for (const auto name : global_markings) field(design, name);
    global_labels();
    placed_symbols(design, keys, marking);
    page_connectors(design, keys);
    sheet_drawings(design, keys);
    nets(design, keys);
    buses(design, keys);
    groups(design, keys);
    tables(design, keys);
    marking_settings(settings, marking.font_size, marking.font_color, options_.use_part_font_color.value_or(use_color));
    simulation(design, keys);
    fields(design, {"ProjectLibs_Name", "ProjectLibs_Type", "ProjectLibs_Content"});
    paths(design, "ProjectLibs_Folders", "Folder", "Folder_Variable");
    paths(design, "ProjectLibs_Libs", "Lib", "Lib_Variable");
    field(design, "ProjectLibs_Sorted");
    field(design, "DesignCache_Count");
    library_cache(design, keys);
    out.end();
    records_.report(options_.diagnostics);
    return finish_output();
}

void SchematicAscEncoder::pages(const Record& owner) {
    if (owner.integer("ActiveSheet") != 0)
        notices.add("active-sheet", "ASC omits the active sheet selection.", owner,
                    "Sheet content and per-sheet viewports are retained.", Severity::info);
    out.begin("Pages");
    for (const auto& page : schematic_children(owner, "Pages", "Page")) {
        out.begin("Page");
        text_value(page.text("Name"), page);
        fields(page, {"Zones", "PageWidth", "PageHeight", "HorzZones", "VertZones", "ZoneStandard", "ZoneFontName",
                      "ZoneFontSize", "ZoneBorder", "HorzZoneBorder", "VertZoneBorder"});
        integer_field(page, "PageXPos");
        integer_field(page, "PageyPos");
        fields(page, {"PageScale", "PageType", "PageHiddenId", "FLeft", "FTop", "FRight", "FBottom"});
        out.end();
        for (const auto& grid : schematic_children(page, "TitleBlocks", "TitleBlock"))
            if (has_title_data(grid))
                notices.add("page-title-blocks", "ASC omits the title-grid name, layout and fields.", grid,
                            "The original title definitions remain editable in the source model.");
    }
    out.end();
}

void SchematicAscEncoder::net_classes(const Record& owner) {
    out.begin("NetClasses");
    for (const auto& row : schematic_children(owner, "NetClasses", "NetClass")) {
        out.begin("NetClass");
        for (const auto name : {"Name", "Type", "Width", "Clearance", "UpdateId", "DifClearance",
                                "MaxUncoupledLength", "Tolerance", "Phase", "Phase_ErrorLength"})
            scalar(row.get(name), row);
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::global_labels() {
    out.begin("ShowUserfield_Global");
    for (const auto& [choice, source] : user_fields_) {
        out.begin("pt");
        text_value(choice.name, source);
        text_value(choice.key, source);
        out.integer(choice.show);
        out.integer(choice.align);
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::groups(const Record& owner, const SchematicKeyPlan& keys) {
    out.begin("Groups");
    for (const auto& row : records_.children(owner, "Groups", "Group")) {
        out.begin("Group");
        out.integer(keys.groups.at(row));
        real(row.number("X"));
        real(row.number("Y"));
        fields(row, {"Enabled", "Selected"});
        out.end();
    }
    out.end();
}

void SchematicAscEncoder::marking_settings(const Record& settings, double size, std::int64_t color, bool use_color) {
    if (optional_boolean(settings, "PartFontMono", false))
        notices.add("monospaced-font", "ASC omits monospaced marking settings.", settings, "The choice remains in the model.");
    if (optional_number(settings, "NetNameFontSize", 4) != 4)
        notices.add("net-name-font", "ASC supports the default net-name font size of 4.", settings,
                    "The authored font size remains in the model.");
    out.begin("Settings");
    fields(settings, {"GridSize", "OriginEnabled", "clAxis", "BusConnectionFont", "PinNumberFont"});
    value("PartFontSize", size, settings);
    value("PartFontColor", color, settings);
    value("UsePartFontColor", use_color, settings);
    field(settings, "GridEnabled");
    value("GridSnap", options_.grid_snap.value_or(optional_boolean(settings, "GridSnap", true)), settings);
    fields(settings, {"DisplayTitles", "DisplaySheet", "BusConNetName", "BusConNetNumber", "ShowPinNumbers", "HidePinNumbers",
                      "BusConAbove", "BusConBelow", "BusLineWidth", "WireLineWidth", "TableLineWidth", "TitlesLineWidth", "NodeSize"});
    if (const auto units = options_.units) {
        value("UnitsMM", *units == LengthUnit::mm, settings);
        value("UnitsMIL", *units == LengthUnit::mil, settings);
        value("UnitsINCH", *units == LengthUnit::inch, settings);
    } else fields(settings, {"UnitsMM", "UnitsMIL", "UnitsINCH"});
    fields(settings, {"ERC_PinType", "ERC_NotConnected", "ERC_SinglePin", "ERC_Short",
                      "ERC_VCCTemplate", "ERC_GNDTemplate", "ERC_PinSuperimpose"});
    out.end();
}

std::u16string SchematicAscEncoder::variable_path(std::u16string expression, std::u16string_view actual, bool eligible) const {
    if (eligible && options_.path_variables) return options_.path_variables->select(expression, actual, project_dir_);
    return expression;
}

void SchematicAscEncoder::paths(const Record& owner, std::string_view collection, std::string_view kind, std::string_view variable) {
    const auto paths = schematic_children(owner, collection, kind);
    const auto eligible = options_.path_variables && owner.integer("ProjectLibs_Type") == 2;
    out.begin(collection);
    count(paths.size());
    for (const auto& row : paths) {
        const auto actual = row.text("Path");
        auto expression = variable_path(std::get<std::u16string>(row.get("VariablePath", u"")), actual, eligible);
        if (expression.find_first_not_of(u' ') == std::u16string::npos) expression = actual;
        value(kind, actual, row);
        value(variable, expression, row);
    }
    out.end_section();
}

void SchematicAscEncoder::table_axis(const Record& owner, std::string_view kind, std::string_view name) {
    out.begin(kind);
    for (const auto& row : schematic_children(owner, kind, "pt")) {
        out.begin("pt"); scalar(row.get(name), row); out.end();
    }
    out.end();
}

void SchematicAscEncoder::cell(const Record& cell, std::size_t rows, std::size_t index) {
    out.begin("Cell");
    count(rows); count(index / rows); count(index % rows);
    for (const auto name : {"X1", "Y1", "X2", "Y2"}) real(cell.number(name));
    fields(cell, {"FOrientation", "FontSize", "FontType", "Align", "FontColor"});
    grid_cell_text(cell, "TextLine", "pt");
    fields(cell, {"FontName", "VectorFont", "FontWidth", "FontScale", "LineSpacing"});
    out.end();
    if (optional_boolean(cell, "FontMono", false))
        notices.add("monospaced-font", "ASC omits the cell's monospaced font choice.", cell,
                    "The choice remains in the model.");
}

void SchematicAscEncoder::tables(const Record& owner, const SchematicKeyPlan& keys) {
    out.begin("Tables");
    for (const auto& table : records_.children(owner, "Tables", "Table")) {
        const auto columns = table.child_count("ColWidths") ? table.child("ColWidths").child_count("pt") : 0;
        const auto rows = table.child_count("RowHeights") ? table.child("RowHeights").child_count("pt") : 0;
        const auto cells = schematic_children(table, "Cells", "Cell");
        if (rows ? cells.size() % rows || cells.size() / rows != columns : !cells.empty())
            throw std::invalid_argument("ASC grid cells must fill a rectangle");
        out.begin("Table");
        fields(table, {"Enabled", "Selected", "Locked", "DefVectorFont", "DefFontWidth", "DefFontScale",
                       "HideBorder", "Layer", "DefAlign", "DefFontSize", "Orientation"});
        value("Group", output_key(keys.groups, table.get("GroupRef")), table);
        fields(table, {"DefFontColor", "DefCellWidth", "DefCellHeight", "X1", "Y1", "X2", "Y2", "DefFontName", "Name"});
        value("Page", output_ordinal(table, "Sheet", "Page", page_count_, "ASC"), table);
        field(table, "DefLineSpacing");
        table_axis(table, "ColWidths", "Width");
        table_axis(table, "RowHeights", "Height");
        out.begin("Cells");
        count(columns);
        for (std::size_t index = 0; index != cells.size(); ++index) cell(cells[index], rows, index);
        out.end();
        out.end();
        if (optional_boolean(table, "DefFontMono", false))
            notices.add("monospaced-font", "ASC omits the table's default monospaced font choice.", table,
                        "The choice remains in the model.");
    }
    out.end();
}

} // namespace diptrace::detail

namespace diptrace::schematic {

std::span<const int> asc_write_versions() noexcept { return detail::schematic_asc_output_versions; }
int asc_default_write_version() noexcept { return detail::schematic_asc_default_output_version; }

static std::u16string render_asc(const Document& document, const AscOutputContext& options, std::ostream* stream) {
    try {
        return detail::SchematicAscEncoder(options, detail::output_revision(options.version), stream).encode(document);
    } catch (const std::exception& error) {
        const auto& diagnostics = options.diagnostics;
        if (diagnostics.report) diagnostics.report->notices.push_back({"export-failed", "asc", error.what(), {},
            "The source document remains unchanged.", Severity::error, Operation::export_, diagnostics.file, diagnostics.label});
        throw;
    }
}
std::u16string write_asc(const Document& document, const AscOutputContext& options) {
    return render_asc(document, options, nullptr);
}
void write_asc_to(std::ostream& stream, const Document& document, const AscOutputContext& options) {
    (void)render_asc(document, options, &stream);
}

} // namespace diptrace::schematic
