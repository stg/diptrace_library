// Generated from the active schematic record catalogue and authoring defaults.
// Relationships are expressed through native identities and projections.
#include "../schematic_schema.hpp"
#include <diptrace/detail/dimension_model.hpp>
#include <limits>

namespace diptrace::detail {
void append_schematic_layout(std::vector<RecordDefinition>& records, [[maybe_unused]] const SchematicSchemaHooks& hooks) {
    {
        RecordDefinition row{"Cell", {}, {}, {}, {}};
        row.fields.reserve(16);
        row.fields.push_back(FieldDefinition{"FOrientation",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontColor",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Text",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VectorFont",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"FontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LineSpacing",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.computed.push_back({"Column", Calculation::function, {}, {}, 0, Null{}, hooks.grid_cell_position});
        row.computed.push_back({"Row", Calculation::function, {}, {}, 0, Null{}, hooks.grid_cell_position});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ColumnWidth", {}, {}, {}, {}};
        row.fields.reserve(1);
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ColumnWidths", {}, {}, {}, {}};
        row.children.push_back({"pt",{"ColumnWidth"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"RowHeight", {}, {}, {}, {}};
        row.fields.reserve(1);
        row.fields.push_back(FieldDefinition{"Height",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"RowHeights", {}, {}, {}, {}};
        row.children.push_back({"pt",{"RowHeight"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SheetDrawing", {}, {}, {}, {}};
        row.fields.reserve(28);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontColor",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Color",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BrushColor",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PenWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"FontName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BitmapIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VectorFont",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"FontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Picture_Width",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Picture_Height",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Picture_Transparent",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"opacity",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Picture_File",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Picture_File_Variable",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Picture_Proportions",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextHorz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextVert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextAlign",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextAngle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LineSpacing",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PictureFlipped",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.children.push_back({"Points_New",{"Points"},0,1});
        row.children.push_back({"TextLine",{"TextLines"},0,1});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"Sheet", {"Page"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Pages"}, "Page", true}});
        row.computed.push_back({"Page", Calculation::reference_ordinal, "Sheet", "Index", 0, std::int64_t{-1}});
        row.references.push_back({"GroupRef", {"SchematicGroup"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Groups"}, "Group", true}});
        row.computed.push_back({"Group", Calculation::reference_ordinal, "GroupRef", "Index", 0, std::int64_t{-1}});
        row.references.push_back({"NetLabelTarget", {"Net"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Nets"}, "Net", true}, nullptr, IndexedChoice{"RelatedNet", 0, -1, false, NamedValue{"Type", std::int64_t{10}}}});
        row.references.push_back({"BusLabelTarget", {"Bus"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Buses"}, "Bus", true}, nullptr, IndexedChoice{"RelatedBus", 0, -1, false, NamedValue{"Type", std::int64_t{10}}}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SheetDrawings", {}, {}, {}, {}};
        row.children.push_back({"Shape",{"SheetDrawing"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Table", {}, {}, {}, {}};
        row.fields.reserve(22);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefVectorFont",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefFontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"DefFontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HideBorder",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Layer",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefAlign",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefFontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Orientation",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefFontColor",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefCellWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefCellHeight",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefFontName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefLineSpacing",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefFontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.children.push_back({"Cells",{"TableCells"},0,1});
        row.children.push_back({"ColWidths",{"ColumnWidths"},0,1});
        row.children.push_back({"RowHeights",{"RowHeights"},0,1});
        row.references.push_back({"Sheet", {"Page"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Pages"}, "Page", true}});
        row.computed.push_back({"Page", Calculation::reference_ordinal, "Sheet", "Index", 0, std::int64_t{-1}});
        row.references.push_back({"GroupRef", {"SchematicGroup"}, "Schematic", false, SelectionScope{false, "Schematic", {}, {"Groups"}, "Group", true}});
        row.computed.push_back({"Group", Calculation::reference_ordinal, "GroupRef", "Index", 0, std::int64_t{-1}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TableCells", {}, {}, {}, {}};
        row.children.push_back({"Cell",{"Cell"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TitleBlock", {}, {}, {}, {}};
        row.fields.reserve(3);
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Height",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.children.push_back({"Cells",{"TitleCells"},0,1});
        row.children.push_back({"Contents",{"TitleFields"},0,1});
        row.children.push_back({"ColWidths",{"ColumnWidths"},0,1});
        row.children.push_back({"RowHeights",{"RowHeights"},0,1});
        row.computed.push_back({"Position", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TitleBlocks", {}, {}, {}, {}};
        row.children.push_back({"TitleBlock",{"TitleBlock"},0,6});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TitleCell", {}, {}, {}, {}};
        row.fields.reserve(1);
        row.fields.push_back(FieldDefinition{"Edges",FieldKind::tuple,true,false,{FieldDefinition{"TopLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},FieldDefinition{"BottomLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},FieldDefinition{"LeftLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},FieldDefinition{"RightLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.computed.push_back({"Column", Calculation::function, {}, {}, 0, Null{}, hooks.grid_cell_position});
        row.computed.push_back({"Row", Calculation::function, {}, {}, 0, Null{}, hooks.grid_cell_position});
        row.references.push_back({"TitleFieldRef", {"TitleField"}, "TitleBlock", false, SelectionScope{false, "TitleBlock", {}, {"Contents"}, "Content", true}});
        row.computed.push_back({"FieldId", Calculation::reference_ordinal, "TitleFieldRef", "Index", 0, std::int64_t{-1}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TitleCells", {}, {}, {}, {}};
        row.children.push_back({"Cell",{"TitleCell"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TitleField", {}, {}, {}, {}};
        row.fields.reserve(13);
        row.fields.push_back(FieldDefinition{"FOrientation",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontColor",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Text",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VectorFont",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"FontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LineSpacing",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Placement",FieldKind::tuple,true,false,{FieldDefinition{"X1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},FieldDefinition{"Y1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},FieldDefinition{"X2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},FieldDefinition{"Y2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TitleFields", {}, {}, {}, {}};
        row.children.push_back({"Content",{"TitleField"},0,std::nullopt});
        records.push_back(std::move(row));
    }
}
} // namespace diptrace::detail
