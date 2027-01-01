// Generated from the active schematic record catalogue and authoring defaults.
// Relationships are expressed through native identities and projections.
#include "../schematic_schema.hpp"
#include <diptrace/detail/dimension_model.hpp>
#include <limits>

namespace diptrace::detail {
void append_schematic_library(std::vector<RecordDefinition>& records, [[maybe_unused]] const SchematicSchemaHooks& hooks) {
    {
        RecordDefinition row{"CacheLibrary", {}, {}, {}, {}};
        row.children.push_back({"Categories",{"Categories"},0,1});
        row.children.push_back({"PatternCategories",{"Categories"},0,1});
        row.children.push_back({"Subfolders",{"Subfolders"},0,1});
        row.children.push_back({"Slots",{"Slots"},0,1});
        row.children.push_back({"Patterns",{"Patterns"},0,1});
        row.children.push_back({"PadStyles",{"PadStyles"},0,1});
        row.children.push_back({"ComponentStyles",{"Slots"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"CachedPart", {}, {}, {}, {}};
        row.fields.reserve(23);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowNumbers",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Number2",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Height",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LockProperties",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Origin_X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Origin_Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ModelType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ModelString",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SubfolderIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Component_CategoryName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Component_CategoryIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Verification",FieldKind::tuple,true,false,{},FieldKind::boolean,std::uint32_t{7},{},Value{Tuple{Value{false},Value{false},Value{false},Value{false},Value{false},Value{false},Value{false}}},"",{},UnitCondition::always,"Seven compatibility verification states in their established order."});
        row.children.push_back({"Component_CategoryTypes",{"Classifications"},0,1});
        row.children.push_back({"Pins",{"CachedPins"},0,1});
        row.children.push_back({"Shapes",{"SymbolDrawings"},0,1});
        row.children.push_back({"UserFields",{"ComponentUserFields"},0,1});
        row.children.push_back({"Groups",{"LocalGroups"},0,1});
        row.children.push_back({"ModelBody",{"ModelBody"},0,1});
        row.children.push_back({"Suppliers",{"Suppliers"},0,1});
        row.computed.push_back({"ModelNote", Calculation::related_property, "CachedPart", "Datasheet", 0, u"", nullptr,
            [](const ValidationView&, const Record& part) -> std::optional<Record> { return part; }});
        row.reference_inputs = {"Enabled", "PartType"};
        declare_hierarchy_page(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"CachedPin", {}, {}, {}, {}};
        row.fields.reserve(23);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ModelSig",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Orientation",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Length",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"StringNumber",FieldKind::text,false,true,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowName",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNumXShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNumYShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNameXShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNameYShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ElectricType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NameFontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NameFontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"NameFontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNameRotate",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"angle",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PinNumRotate",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"angle",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NameFontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SignalDelay",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"delay",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"GroupRef", {"LocalGroup"}, "CachedPart", false, SelectionScope{false, "CachedPart", {}, {"Groups"}, "pt", true}, nullptr, IndexedChoice{"Group", 0, -1}});
        row.references.push_back({"Pad", {"Pad"}, "LibraryDefinition", false, SelectionScope{false, "LibraryDefinition", {}, {"Pattern", "Pads"}, "Pad", true}, hooks.validate_pin_pad, IndexedChoice{"Number", 0, -1, false, {}, false}});
        row.reference_inputs = {"Enabled"};
        declare_hierarchy_pin(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"CachedPins", {}, {}, {}, {}};
        row.children.push_back({"Pin",{"CachedPin"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"CategoryType", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"Type",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Classification type name."});
        row.fields.push_back(FieldDefinition{"SubType",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Classification subtype name."});
        row.fields.push_back(FieldDefinition{"TypeIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared type key."});
        row.fields.push_back(FieldDefinition{"SubTypeIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared subtype key."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Classifications", {}, {}, {}, {}};
        row.children.push_back({"CategoryType",{"CategoryType"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ComponentUserField", {}, {}, {}, {}};
        row.fields.reserve(10);
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"User-visible field name."});
        row.fields.push_back(FieldDefinition{"Value",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Field text or link."});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Text, 1 Link."});
        row.fields.push_back(FieldDefinition{"Show",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Display choice: 0 Common, 1 Show, 2 Hide."});
        row.fields.push_back(FieldDefinition{"Align",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position."});
        row.fields.push_back(FieldDefinition{"Horz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Horizontal text alignment: 0 Center, 1 Right, -1 or 2 Left."});
        row.fields.push_back(FieldDefinition{"Vert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Vertical text alignment: 0 Center, 1 Bottom, -1 or 2 Top."});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local horizontal offset."});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Local vertical offset."});
        row.fields.push_back(FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,"Local text angle."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ComponentUserFields", {}, {}, {}, {}};
        row.children.push_back({"UserField",{"ComponentUserField"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Dimension", {}, {}, {}, {}};
        row.fields.reserve(23);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Layer",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"XD",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"YD",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ArrowSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Units",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VectorFont",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"ShowUnits",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"angle",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ExternalRadius",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"selection",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PointerMode",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PointerText",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"GroupRef", {"LocalGroup"}, "Pattern", false, SelectionScope{false, "Pattern", {}, {"Pattern_Groups"}, "pt", true}, nullptr, IndexedChoice{"Group", 0, -1, false, {}, false}});
        declare_dimension_endpoints(row, "Pad", "Hole", "PatternDrawing", 0);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Dimensions", {}, {}, {}, {}};
        row.children.push_back({"Dimension",{"Dimension"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Hole", {}, {}, {}, {}};
        row.fields.reserve(6);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Diam",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Outer diameter."});
        row.fields.push_back(FieldDefinition{"HoleDiam",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Drill diameter."});
        row.references.push_back({"GroupRef", {"LocalGroup"}, "Pattern", false, SelectionScope{false, "Pattern", {}, {"Pattern_Groups"}, "pt", true}, nullptr, IndexedChoice{"Group", 0, -1, false, {}, false}});
        row.reference_inputs = {"Enabled"};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Holes", {}, {}, {}, {}};
        row.children.push_back({"Hole",{"Hole"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"InternalConnection", {}, {}, {}, {}};
        row.references.push_back({"Pad1", {"Pad"}, "Pattern", false, SelectionScope{false, "Pattern", {}, {"Pads"}, "Pad", true}, nullptr, IndexedChoice{"X", 0, -1}});
        row.references.push_back({"Pad2", {"Pad"}, "Pattern", false, SelectionScope{false, "Pattern", {}, {"Pads"}, "Pad", true}, nullptr, IndexedChoice{"Y", 0, -1}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"InternalConnections", {}, {}, {}, {}};
        row.children.push_back({"IntCon",{"InternalConnection"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryDefinition", {}, {}, {}, {}};
        row.children.push_back({"Part",{"CachedPart"},0,1});
        row.children.push_back({"Pattern",{"Pattern"},0,1});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibrarySlot", {}, {}, {}, {}};
        row.fields.reserve(3);
        row.fields.push_back(FieldDefinition{"LibPath",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Library path associated with this slot."});
        row.fields.push_back(FieldDefinition{"VariablePath",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Model3DFile_Variable",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Model path retained on a slot without a definition."});
        row.children.push_back({"Definition",{"LibraryDefinition"},0,std::nullopt});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibrarySubfolder", {}, {}, {}, {}};
        row.fields.reserve(1);
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LocalGroup", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Id",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Stored local group code, independent of collection position."});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LocalGroups", {}, {}, {}, {}};
        row.children.push_back({"pt",{"LocalGroup"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Model3D", {}, {}, {}, {}};
        row.fields.reserve(11);
        row.fields.push_back(FieldDefinition{"Model3DFile",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Model3DFile_Variable",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Mirror",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NoSearch",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Units",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"IPC_XOff",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"IPC_YOff",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AutoHeight",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AutoColor",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{4934475}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"KeepPins",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.children.push_back({"Offset",{"ModelOffset"},0,1});
        row.children.push_back({"Rotate",{"ModelRotate"},0,1});
        row.children.push_back({"Zoom",{"ModelZoom"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelBody", {}, {}, {}, {}};
        row.children.push_back({"Line",{"ModelLine"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelLine", {}, {}, {}, {}};
        row.fields.reserve(1);
        row.fields.push_back(FieldDefinition{"Text",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelOffset", {}, {}, {}, {}};
        row.fields.reserve(3);
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Model offset on this axis."});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Model offset on this axis."});
        row.fields.push_back(FieldDefinition{"Z",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Model offset on this axis."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelRotate", {}, {}, {}, {}};
        row.fields.reserve(3);
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Model rotate on this axis."});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Model rotate on this axis."});
        row.fields.push_back(FieldDefinition{"Z",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Model rotate on this axis."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelZoom", {}, {}, {}, {}};
        row.fields.reserve(3);
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{1}},"ratio",{},UnitCondition::always,"Model zoom on this axis."});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{1}},"ratio",{},UnitCondition::always,"Model zoom on this axis."});
        row.fields.push_back(FieldDefinition{"Z",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{1}},"ratio",{},UnitCondition::always,"Model zoom on this axis."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Pad", {}, {}, {}, {}};
        row.fields.reserve(30);
        row.fields.push_back(FieldDefinition{"Number_New",FieldKind::integer,true,true,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.back().ordinal_on_null = true;
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Sided",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisableTopMask",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisableBottomMask",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisableTopPaste",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisableBottomPaste",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomSwell_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomShrink_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHole",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHoleH",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHoleType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SurfacePad",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_New",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Pad-shape code: 0 ellipse, 1 obround, 2 rectangle, 3 polygon, 4 D-shape, 5 unnamed, 20 fiducial; other numeric codes remain explicit."});
        row.fields.push_back(FieldDefinition{"PadAngle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadCorner",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadWidth_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHeight_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Standard",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_Percent",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_EdgeGap",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_SegmentGap",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_SegmentSide",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"StringNumber",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Id",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Optional persistent public pad key; positional writers generate their own indices."});
        row.children.push_back({"PadMask_TopSegments",{"PasteSegments"},0,1});
        row.children.push_back({"PadMask_BotSegments",{"PasteSegments"},0,1});
        row.children.push_back({"PadPoints_New",{"Points"},0,1});
        row.children.push_back({"PadTerminal",{"PadTerminal"},0,std::nullopt});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.computed.push_back({"PadTerminalCount", Calculation::child_count, "PadTerminal", {}, 0, Null{}});
        row.references.push_back({"GroupRef", {"LocalGroup"}, "Pattern", false, SelectionScope{false, "Pattern", {}, {"Pattern_Groups"}, "pt", true}, nullptr, IndexedChoice{"Group", 0, -1, false, {}, false}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PadStyle", {}, {}, {}, {}};
        row.fields.reserve(22);
        row.fields.push_back(FieldDefinition{"SurfacePad",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Sided",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHoleType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHole",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHoleH",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Pad-shape code: 0 ellipse, 1 obround, 2 rectangle, 3 polygon, 4 D-shape, 5 unnamed, 20 fiducial; other numeric codes remain explicit."});
        row.fields.push_back(FieldDefinition{"PadWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHeight",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadCorner",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopMask_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BotMask_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopPaste_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BotPaste_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomSwell_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomShrink_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_Percent",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_EdgeGap",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_SegmentGap",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_SegmentSide",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.children.push_back({"PadMask_TopSegments",{"PasteSegments"},0,1});
        row.children.push_back({"PadMask_BotSegments",{"PasteSegments"},0,1});
        row.children.push_back({"PadPoints",{"Points"},0,1});
        row.children.push_back({"PadTerminal",{"PadTerminal"},0,std::nullopt});
        row.computed.push_back({"PadTerminalCount", Calculation::child_count, "PadTerminal", {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PadStyles", {}, {}, {}, {}};
        row.children.push_back({"PadStyle",{"PadStyle"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PadTerminal", {}, {}, {}, {}};
        row.fields.reserve(7);
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer_or_text,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Terminal shape code or a public text selection, including empty text."});
        row.fields.push_back(FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Unquantized terminal angle in its public field representation."});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShapeWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShapeHeight",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShapeCorner",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"percent",{},UnitCondition::always,""});
        row.children.push_back({"ShapePoints",{"Points"},0,1});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.reference_inputs = {"Type"};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Pads", {}, {}, {}, {}};
        row.children.push_back({"Pad",{"Pad"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PasteSegment", {}, {}, {}, {}};
        row.fields.reserve(4);
        row.fields.push_back(FieldDefinition{"X1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PasteSegments", {}, {}, {}, {}};
        row.children.push_back({"pt",{"PasteSegment"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Pattern", {}, {}, {}, {}};
        row.fields.reserve(54);
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VariableParameter1",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VariableParameter2",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VariableParameter3",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VariableParameter4",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VariableParameter5",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Number1",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Number2",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Spacing1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Spacing2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Spacing3",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LockProperties",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PatternOrientation",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"orientation",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Height",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginCross",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginCircle",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginCommon",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginCourtyard",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_Description",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_Unique",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RecoveryCode",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RecoveryCode_Generator",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RecoveryCode_Model",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_Manufacturer",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadCorner",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHeight",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Pad-shape code: 0 ellipse, 1 obround, 2 rectangle, 3 polygon, 4 D-shape, 5 unnamed, 20 fiducial; other numeric codes remain explicit."});
        row.fields.push_back(FieldDefinition{"SurfacePad",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHole",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHoleH",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHoleType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopMask_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BotMask_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopPaste_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BotPaste_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomSwell_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomShrink_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_Percent",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_EdgeGap",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_SegmentGap",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadMask_SegmentSide",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginX",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginY",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Mounting",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_CategoryName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_CategoryIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Sided",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.children.push_back({"Pattern_CategoryTypes",{"Classifications"},0,1});
        row.children.push_back({"PossibleNames",{"PossibleNames"},0,1});
        row.children.push_back({"PadMask_TopSegments",{"PasteSegments"},0,1});
        row.children.push_back({"PadMask_BotSegments",{"PasteSegments"},0,1});
        row.children.push_back({"Pads",{"Pads"},0,1});
        row.children.push_back({"Shapes",{"PatternDrawings"},0,1});
        row.children.push_back({"Holes",{"Holes"},0,1});
        row.children.push_back({"Dimensions",{"Dimensions"},0,1});
        row.children.push_back({"UserFields",{"UserFields"},0,1});
        row.children.push_back({"Model3D",{"Model3D"},0,1});
        row.children.push_back({"Pattern_Groups",{"LocalGroups"},0,1});
        row.children.push_back({"InternalConnections",{"InternalConnections"},0,1});
        row.children.push_back({"PadPoints",{"Points"},0,1});
        row.children.push_back({"PadTerminal",{"PadTerminal"},0,std::nullopt});
        row.computed.push_back({"PadTerminalCount", Calculation::child_count, "PadTerminal", {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PatternDrawing", {}, {}, {}, {}};
        row.fields.reserve(17);
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Layer",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VectorFont",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextShow",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"TextAngle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextHorz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextVert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextAlign",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LineSpacing",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AllLayers",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.children.push_back({"Points_New",{"Points"},0,1});
        row.children.push_back({"TextLine",{"TextLines"},0,1});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"Pad", {"Pad"}, "Pattern", false, SelectionScope{false, "Pattern", {}, {"Pads"}, "Pad", true}});
        row.computed.push_back({"PadId", Calculation::reference_ordinal, "Pad", "Index", 0, std::int64_t{-1}});
        row.references.push_back({"GroupRef", {"LocalGroup"}, "Pattern", false, SelectionScope{false, "Pattern", {}, {"Pattern_Groups"}, "pt", true}, nullptr, IndexedChoice{"Group", 0, -1, false, {}, false}});
        row.reference_inputs = {"Type"};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PatternDrawings", {}, {}, {}, {}};
        row.children.push_back({"Shape",{"PatternDrawing"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Patterns", {}, {}, {}, {}};
        row.children.push_back({"Pattern",{"Pattern"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Point", {}, {}, {}, {}};
        row.fields.reserve(2);
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Points", {}, {}, {}, {}};
        row.children.push_back({"pt",{"Point"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PossibleName", {}, {}, {}, {}};
        row.fields.reserve(1);
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PossibleNames", {}, {}, {}, {}};
        row.children.push_back({"PossibleName",{"PossibleName"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Prices", {}, {}, {}, {}};
        row.children.push_back({"Quote",{"Quote"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Quote", {}, {}, {}, {}};
        row.fields.reserve(2);
        row.fields.push_back(FieldDefinition{"Quantity",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Price",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"currency",{},UnitCondition::always,"Unit price in the supplier currency."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Slots", {}, {}, {}, {}};
        row.children.push_back({"Slot",{"LibrarySlot"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Subfolders", {}, {}, {}, {}};
        row.children.push_back({"Folder",{"LibrarySubfolder"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Suppliers", {}, {}, {}, {}};
        row.fields.reserve(7);
        row.fields.push_back(FieldDefinition{"PartNumber",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Supplier",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SourceLocator",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Currency",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MainSupplier",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.children.push_back({"Prices",{"Prices"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SymbolDrawing", {}, {}, {}, {}};
        row.fields.reserve(18);
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontColor",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PenWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"TextAngle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextHorz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextVert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextAlign",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LineSpacing",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowPart",FieldKind::boolean,false,true,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MarkingGenerated",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VectorFont",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"FontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.children.push_back({"Points_New",{"Points"},0,1});
        row.children.push_back({"TextLine",{"TextLines"},0,1});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"GroupRef", {"LocalGroup"}, "CachedPart", false, SelectionScope{false, "CachedPart", {}, {"Groups"}, "pt", true}, nullptr, IndexedChoice{"Group", 0, -1}});
        declare_symbol_caption(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SymbolDrawings", {}, {}, {}, {}};
        row.children.push_back({"Shape",{"SymbolDrawing"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TextLine", {}, {}, {}, {}};
        row.fields.reserve(1);
        row.fields.push_back(FieldDefinition{"Text",FieldKind::text,false,true,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Literal text, or calculated content while bound to a component field."});
        declare_symbol_text_line(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TextLines", {}, {}, {}, {}};
        row.children.push_back({"pt",{"TextLine"},0,std::nullopt});
        declare_symbol_text_lines(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"UserField", {}, {}, {}, {}};
        row.fields.reserve(3);
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"User-visible field name."});
        row.fields.push_back(FieldDefinition{"Value",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Field text or link."});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Text, 1 Link."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"UserFields", {}, {}, {}, {}};
        row.children.push_back({"UserField",{"UserField"},0,std::nullopt});
        records.push_back(std::move(row));
    }
}
} // namespace diptrace::detail
