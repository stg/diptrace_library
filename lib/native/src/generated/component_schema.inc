// Generated from the owned component catalogue and constructor defaults.
// Do not edit by hand.
std::vector<RecordDefinition> component_definitions() {
    auto records = catalogue_definitions();
    for (auto& row : classification_definitions("LibraryComponent")) records.push_back(std::move(row));
    for (auto& row : footprint_library_definitions(component_group_coordinate)) records.push_back(std::move(row));
    {
        RecordDefinition row{"CategoryType", {
            FieldDefinition{"Type",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Classification type name."},
            FieldDefinition{"SubType",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Classification subtype name."},
            FieldDefinition{"TypeIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared type key."},
            FieldDefinition{"SubTypeIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared subtype key."},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Classifications", {
        }, {
            {"CategoryType",{"CategoryType"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ComponentDocument", {
        }, {
            {"Library",{"ComponentLibrary"},1,1},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ComponentLibrary", {
            FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(76),char16_t(105),char16_t(98),char16_t(114),char16_t(97),char16_t(114),char16_t(121)}},"",{},UnitCondition::always,""},
            FieldDefinition{"Hint",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(85),char16_t(110),char16_t(116),char16_t(105),char16_t(116),char16_t(108),char16_t(101),char16_t(100),char16_t(32),char16_t(76),char16_t(105),char16_t(98),char16_t(114),char16_t(97),char16_t(114),char16_t(121)}},"",{},UnitCondition::always,""},
        }, {
            {"Categories",{"Categories"},0,1},
            {"Subfolders",{"Subfolders"},0,1},
            {"Components",{"LibraryComponents"},0,1},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryComponent", {
            FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"RefDes",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"Manufacturer",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"Datasheet",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"Component_CategoryName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"Component_CategoryIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""},
        }, {
            {"Parts",{"LibraryParts"},1,1},
            {"Pattern",{"Pattern"},0,1},
            {"Component_CategoryTypes",{"LibraryClassifications"},0,1},
            {"UserFields",{"UserFields"},0,1},
            {"Suppliers",{"Suppliers"},0,1},
        }, {}, {}};
        row.references.push_back({"Folder", {"LibrarySubfolder"}, "", false, SelectionScope{true, {}, {}, {"Library", "Subfolders"}, "Folder", true}, nullptr});
        row.computed.push_back({"SubfolderIndex", Calculation::reference_ordinal, "Folder", "Index", 0, std::int64_t{-1}});
        row.computed.push_back({"UnresolvedSubfolderIndex", Calculation::reference_selector, "Folder", "Index", 0, Null{}});
        bind_category_selection(row, "Component_CategoryIndex", "Component_CategoryName");
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryComponents", {
        }, {
            {"Component",{"LibraryComponent"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPart", {
            FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"PartType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"PartName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"ShowNumbers",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Number1",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Number2",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Value",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"LockProperties",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Origin_X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Origin_Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"ModelType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"ModelString",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Verification",FieldKind::tuple,true,false,{},FieldKind::boolean,std::uint32_t{7},{},Value{Tuple{Value{false},Value{false},Value{false},Value{false},Value{false},Value{false},Value{false}}},"",{},UnitCondition::always,"Seven compatibility verification states in their established order."},
        }, {
            {"Pins",{"LibraryPins"},0,1},
            {"Shapes",{"LibrarySymbolDrawings"},0,1},
            {"Groups",{"PatternLocalGroups"},0,1},
            {"ModelBody",{"ModelBody"},0,1},
        }, {}, {}};
        row.computed.push_back({"Name", Calculation::ancestor_property, "LibraryComponent", "Name", 0, Value{std::u16string{}}});
        row.computed.push_back({"RefDes", Calculation::ancestor_property, "LibraryComponent", "RefDes", 0, Value{std::u16string{}}});
        row.computed.push_back({"Manufacturer", Calculation::ancestor_property, "LibraryComponent", "Manufacturer", 0, Value{std::u16string{}}});
        row.computed.push_back({"Datasheet", Calculation::ancestor_property, "LibraryComponent", "Datasheet", 0, Value{std::u16string{}}});
        row.computed.push_back({"Component_CategoryName", Calculation::ancestor_property, "LibraryComponent", "Component_CategoryName", 0, Value{std::u16string{}}});
        row.computed.push_back({"Component_CategoryIndex", Calculation::ancestor_property, "LibraryComponent", "Component_CategoryIndex", 0, Value{std::int64_t{-1}}});
        row.computed.push_back({"SubfolderIndex", Calculation::ancestor_property, "LibraryComponent", "SubfolderIndex", 0, Value{std::int64_t{-1}}});
        row.computed.push_back({"Width", Calculation::function, {}, {}, 0, Null{}, symbol_body_size});
        row.computed.push_back({"Height", Calculation::function, {}, {}, 0, Null{}, symbol_body_size});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryParts", {
        }, {
            {"Part",{"LibraryPart"},1,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPin", {
            FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"ModelSig",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Orientation",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Length",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"StringNumber",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Authored symbol pin label; independent of the selected physical pad label."},
            FieldDefinition{"ShowName",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"PinNumXShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PinNumYShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PinNameXShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PinNameYShift",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"ElectricType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"NameFontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""},
            FieldDefinition{"NameFontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""},
            FieldDefinition{"NameFontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""},
            FieldDefinition{"PinNameRotate",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Pin-name orientation choice in the standalone symbol."},
            FieldDefinition{"PinNumRotate",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Pin-number orientation choice in the standalone symbol."},
            FieldDefinition{"NameFontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},
            FieldDefinition{"SignalDelay",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"delay",{},UnitCondition::always,""},
            FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
        }, {
        }, {}, {}};
        row.references.push_back({"Group", {"PatternLocalGroup"}, "LibraryPart", false, SelectionScope{false, "LibraryPart", {}, {"Groups"}, "pt", true}, validate_symbol_group});
        row.computed.push_back({"GroupId", Calculation::reference_ordinal, "Group", "Index", 0, std::int64_t{-1}});
        row.computed.push_back({"UnresolvedGroupId", Calculation::reference_selector, "Group", "Index", 0, Null{}});
        row.references.push_back({"Pad", {"LibraryPad"}, "LibraryComponent", false, SelectionScope{false, "LibraryComponent", {}, {"Pattern", "Pads"}, "Pad", true}, nullptr});
        row.computed.push_back({"PadId", Calculation::reference_ordinal, "Pad", "Index", 1, std::int64_t{-1}});
        row.computed.push_back({"UnresolvedPadId", Calculation::reference_selector, "Pad", "Index", 0, Null{}});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.computed.push_back({"Number", Calculation::reference_ordinal, "Pad", "Index", 1, std::int64_t{-1}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPins", {
        }, {
            {"Pin",{"LibraryPin"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibrarySubfolder", {
            FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibrarySymbolDrawing", {
            FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"FontSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""},
            FieldDefinition{"FontColor",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"FontName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"PenWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,"Geometric drawing stroke; text uses FontWidth and has no PenWidth."},
            FieldDefinition{"TextAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"radians",{},UnitCondition::always,""},
            FieldDefinition{"TextHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"TextVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"TextAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"LineSpacing",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""},
            FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"VectorFont",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"FontWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""},
            FieldDefinition{"FontScale",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""},
            FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
        }, {
            {"Points_New",{"Points"},0,1},
            {"TextLine",{"TextLines"},0,1},
        }, {}, {}};
        row.references.push_back({"Group", {"PatternLocalGroup"}, "LibraryPart", false, SelectionScope{false, "LibraryPart", {}, {"Groups"}, "pt", true}, validate_symbol_group});
        row.computed.push_back({"GroupId", Calculation::reference_ordinal, "Group", "Index", 0, std::int64_t{-1}});
        row.computed.push_back({"UnresolvedGroupId", Calculation::reference_selector, "Group", "Index", 0, Null{}});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"UserField", {"UserField"}, "LibraryComponent", false,
            SelectionScope{false, "LibraryComponent", {}, {"UserFields"}, "UserField", true}, nullptr,
            IndexedChoice{"FontType", 20, 0, true, NamedValue{"Type", std::int64_t{10}}}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibrarySymbolDrawings", {
        }, {
            {"Shape",{"LibrarySymbolDrawing"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelBody", {
        }, {
            {"Line",{"ModelLine"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelLine", {
            FieldDefinition{"Text",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Pattern", {
            FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"VariableParameter1",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"VariableParameter2",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"VariableParameter3",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"VariableParameter4",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"VariableParameter5",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Number1",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Number2",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Spacing1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Spacing2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Spacing3",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"LockProperties",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"PatternOrientation",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"orientation",{},UnitCondition::always,""},
            FieldDefinition{"OriginCross",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"OriginCircle",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"OriginCommon",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"OriginCourtyard",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Name_Description",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Name_Unique",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"RecoveryCode",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"RecoveryCode_Generator",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"RecoveryCode_Model",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Pattern_Manufacturer",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"PadCorner",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""},
            FieldDefinition{"PadShape_X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadShape_Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadHeight",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadShape",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Pad-shape code: 0 ellipse, 1 obround, 2 rectangle, 3 polygon, 4 D-shape, 5 unnamed, 20 fiducial; other numeric codes remain explicit."},
            FieldDefinition{"SurfacePad",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"PadHole",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadHoleH",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadHoleType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"TopMask_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"BotMask_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"TopPaste_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"BotPaste_State",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"CustomSwell_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""},
            FieldDefinition{"CustomShrink_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""},
            FieldDefinition{"PadMask_Percent",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""},
            FieldDefinition{"PadMask_EdgeGap",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadMask_SegmentGap",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadMask_SegmentSide",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"OriginX",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"OriginY",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Mounting",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Pattern_CategoryName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Pattern_CategoryIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Datasheet",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Sided",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},
            FieldDefinition{"RefDes",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
        }, {
            {"Pattern_CategoryTypes",{"Classifications"},0,1},
            {"PossibleNames",{"PossibleNames"},0,1},
            {"PadMask_TopSegments",{"PasteSegments"},0,1},
            {"PadMask_BotSegments",{"PasteSegments"},0,1},
            {"Pads",{"LibraryPads"},0,1},
            {"Shapes",{"LibraryPatternDrawings"},0,1},
            {"Holes",{"LibraryHoles"},0,1},
            {"Dimensions",{"LibraryDimensions"},0,1},
            {"UserFields",{"UserFields"},0,1},
            {"Model3D",{"Model3D"},0,1},
            {"Pattern_Groups",{"PatternLocalGroups"},0,1},
            {"InternalConnections",{"InternalConnections"},0,1},
            {"PadPoints",{"Points"},0,1},
            {"PadTerminal",{"PadTerminal"},0,std::nullopt},
        }, {}, {}};
        row.computed.push_back({"PadTerminalCount", Calculation::child_count, "PadTerminal", {}, 0, Null{}});
        row.computed.push_back({"Width", Calculation::function, {}, {}, 0, Null{}, footprint_body_size});
        row.computed.push_back({"Height", Calculation::function, {}, {}, 0, Null{}, footprint_body_size});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Subfolders", {
        }, {
            {"Folder",{"LibrarySubfolder"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    return records;
}
RecordInit default_library() {
    return RecordInit{"ComponentDocument", {}, {{"Library", RecordInit{"ComponentLibrary", {{"Name", Value{std::u16string{char16_t(76),char16_t(105),char16_t(98),char16_t(114),char16_t(97),char16_t(114),char16_t(121)}}},{"Hint", Value{std::u16string{char16_t(85),char16_t(110),char16_t(116),char16_t(105),char16_t(116),char16_t(108),char16_t(101),char16_t(100),char16_t(32),char16_t(76),char16_t(105),char16_t(98),char16_t(114),char16_t(97),char16_t(114),char16_t(121)}}}}, {{"Categories", RecordInit{"Categories", {}, {}}},{"Subfolders", RecordInit{"Subfolders", {}, {}}},{"Components", RecordInit{"LibraryComponents", {}, {}}}}}}}};
}
RecordInit default_component() {
    return RecordInit{"LibraryComponent", {{"Name", Value{std::u16string{}}},{"RefDes", Value{std::u16string{}}},{"Manufacturer", Value{std::u16string{}}},{"Datasheet", Value{std::u16string{}}}}, {{"Parts", RecordInit{"LibraryParts", {}, {{"Part", RecordInit{"LibraryPart", {{"Enabled", Value{true}},{"PartType", Value{std::int64_t{0}}},{"PartName", Value{std::u16string{char16_t(80),char16_t(97),char16_t(114),char16_t(116),char16_t(32),char16_t(49)}}},{"ShowNumbers", Value{std::int64_t{0}}},{"Type", Value{std::int64_t{0}}},{"Number1", Value{std::int64_t{0}}},{"Number2", Value{std::int64_t{0}}},{"Value", Value{std::u16string{}}},{"LockProperties", Value{false}},{"Origin_X", Value{std::int64_t{0}}},{"Origin_Y", Value{std::int64_t{0}}},{"ModelType", Value{std::int64_t{0}}},{"ModelString", Value{std::u16string{}}},{"Verification", Value{Tuple{Value{false},Value{false},Value{false},Value{false},Value{false},Value{false},Value{false}}}}}, {{"Pins", RecordInit{"LibraryPins", {}, {}}},{"Shapes", RecordInit{"LibrarySymbolDrawings", {}, {}}},{"ModelBody", RecordInit{"ModelBody", {}, {}}},{"Groups", RecordInit{"PatternLocalGroups", {}, {}}}}}}}}},{"Component_CategoryTypes", RecordInit{"LibraryClassifications", {}, {}}},{"UserFields", RecordInit{"UserFields", {}, {}}},{"Suppliers", RecordInit{"Suppliers", {{"PartNumber", Value{std::u16string{}}},{"Manufacturer", Value{std::u16string{}}},{"Pattern", Value{std::u16string{}}},{"Supplier", Value{std::u16string{}}},{"SourceLocator", Value{std::u16string{}}},{"Currency", Value{std::u16string{}}}}, {}}}}};
}
RecordInit default_part() {
    return RecordInit{"LibraryPart", {{"Enabled", Value{true}},{"PartType", Value{std::int64_t{0}}},{"PartName", Value{std::u16string{char16_t(80),char16_t(97),char16_t(114),char16_t(116),char16_t(32),char16_t(49)}}},{"ShowNumbers", Value{std::int64_t{0}}},{"Type", Value{std::int64_t{0}}},{"Number1", Value{std::int64_t{0}}},{"Number2", Value{std::int64_t{0}}},{"Value", Value{std::u16string{}}},{"LockProperties", Value{false}},{"Origin_X", Value{std::int64_t{0}}},{"Origin_Y", Value{std::int64_t{0}}},{"ModelType", Value{std::int64_t{0}}},{"ModelString", Value{std::u16string{}}},{"Verification", Value{Tuple{Value{false},Value{false},Value{false},Value{false},Value{false},Value{false},Value{false}}}}}, {{"Pins", RecordInit{"LibraryPins", {}, {}}},{"Shapes", RecordInit{"LibrarySymbolDrawings", {}, {}}},{"ModelBody", RecordInit{"ModelBody", {}, {}}},{"Groups", RecordInit{"PatternLocalGroups", {}, {}}}}};
}
RecordInit default_pin() {
    return RecordInit{"LibraryPin", {{"Enabled", Value{true}},{"Locked", Value{false}},{"ModelSig", Value{std::u16string{}}},{"Type", Value{std::int64_t{0}}},{"Orientation", Value{std::int64_t{0}}},{"Length", Value{std::int64_t{3}}},{"Name", Value{std::u16string{}}},{"StringNumber", Value{std::u16string{}}},{"ShowName", Value{true}},{"PinNumXShift", Value{std::int64_t{0}}},{"PinNumYShift", Value{std::int64_t{0}}},{"PinNameXShift", Value{std::int64_t{0}}},{"PinNameYShift", Value{std::int64_t{0}}},{"ElectricType", Value{std::int64_t{0}}},{"NameFontSize", Value{std::int64_t{6}}},{"NameFontWidth", Value{std::int64_t{-1}}},{"NameFontScale", Value{std::int64_t{1}}},{"PinNameRotate", Value{std::int64_t{0}}},{"PinNumRotate", Value{std::int64_t{0}}},{"NameFontMono", Value{false}},{"X", Value{std::int64_t{0}}},{"Y", Value{std::int64_t{0}}}}, {}};
}
RecordInit default_drawing() {
    return RecordInit{"LibrarySymbolDrawing", {{"Enabled", Value{true}},{"Type", Value{std::int64_t{1}}},{"PenWidth", Value{0x1.3333333333333p-2}},{"Locked", Value{false}}}, {{"TextLine", RecordInit{"TextLines", {}, {}}},{"Points_New", RecordInit{"Points", {}, {}}}}};
}
RecordInit default_text_drawing() {
    return RecordInit{"LibrarySymbolDrawing", {{"Enabled", Value{true}},{"Type", Value{std::int64_t{10}}},{"FontSize", Value{std::int64_t{6}}},{"FontColor", Value{std::int64_t{0}}},{"FontType", Value{std::int64_t{0}}},{"FontName", Value{std::u16string{}}},{"TextAngle", Value{std::int64_t{0}}},{"TextHorz", Value{std::int64_t{0}}},{"TextVert", Value{std::int64_t{0}}},{"TextAlign", Value{std::int64_t{0}}},{"LineSpacing", Value{0x1.3333333333333p+0}},{"Locked", Value{false}},{"VectorFont", Value{true}},{"FontWidth", Value{std::int64_t{-1}}},{"FontScale", Value{std::int64_t{1}}},{"FontMono", Value{false}}}, {{"TextLine", RecordInit{"TextLines", {}, {}}},{"Points_New", RecordInit{"Points", {}, {}}}}};
}
RecordInit default_pattern() {
    return RecordInit{"Pattern", {{"Type", Value{std::int64_t{0}}},{"VariableParameter1", Value{false}},{"VariableParameter2", Value{false}},{"VariableParameter3", Value{false}},{"VariableParameter4", Value{false}},{"VariableParameter5", Value{false}},{"Number1", Value{std::int64_t{0}}},{"Number2", Value{std::int64_t{0}}},{"Spacing1", Value{std::int64_t{0}}},{"Spacing2", Value{std::int64_t{0}}},{"Spacing3", Value{std::int64_t{0}}},{"LockProperties", Value{false}},{"PatternOrientation", Value{std::int64_t{0}}},{"OriginCross", Value{true}},{"OriginCircle", Value{true}},{"OriginCommon", Value{std::int64_t{1}}},{"OriginCourtyard", Value{std::int64_t{0}}},{"Name_Description", Value{std::u16string{}}},{"Name_Unique", Value{std::u16string{}}},{"RecoveryCode", Value{std::u16string{}}},{"RecoveryCode_Generator", Value{true}},{"RecoveryCode_Model", Value{true}},{"Pattern_Manufacturer", Value{std::u16string{}}},{"PadCorner", Value{std::int64_t{0}}},{"PadShape_X", Value{std::int64_t{0}}},{"PadShape_Y", Value{std::int64_t{0}}},{"PadWidth", Value{std::int64_t{0}}},{"PadHeight", Value{std::int64_t{0}}},{"PadShape", Value{std::int64_t{0}}},{"SurfacePad", Value{false}},{"PadHole", Value{std::int64_t{0}}},{"PadHoleH", Value{std::int64_t{0}}},{"PadHoleType", Value{std::int64_t{0}}},{"TopMask_State", Value{std::int64_t{0}}},{"BotMask_State", Value{std::int64_t{0}}},{"TopPaste_State", Value{std::int64_t{0}}},{"BotPaste_State", Value{std::int64_t{0}}},{"CustomSwell_New", Value{std::int64_t{-1000}}},{"CustomShrink_New", Value{std::int64_t{-1000}}},{"PadMask_Percent", Value{std::int64_t{50}}},{"PadMask_EdgeGap", Value{0x1.ccccccccccccdp-1}},{"PadMask_SegmentGap", Value{0x1.3333333333333p-1}},{"PadMask_SegmentSide", Value{std::int64_t{3}}},{"OriginX", Value{std::int64_t{0}}},{"OriginY", Value{std::int64_t{0}}},{"Mounting", Value{std::int64_t{-1}}},{"Pattern_CategoryName", Value{std::u16string{}}},{"Pattern_CategoryIndex", Value{std::int64_t{-1}}},{"Sided", Value{false}},{"Name", Value{std::u16string{}}}}, {{"InternalConnections", RecordInit{"InternalConnections", {}, {}}},{"UserFields", RecordInit{"UserFields", {}, {}}},{"PadPoints", RecordInit{"Points", {}, {}}},{"Pattern_Groups", RecordInit{"PatternLocalGroups", {}, {}}},{"PadMask_TopSegments", RecordInit{"PasteSegments", {}, {}}},{"PadMask_BotSegments", RecordInit{"PasteSegments", {}, {}}},{"Dimensions", RecordInit{"LibraryDimensions", {}, {}}},{"PossibleNames", RecordInit{"PossibleNames", {}, {}}},{"Pattern_CategoryTypes", RecordInit{"Classifications", {}, {}}},{"Pads", RecordInit{"LibraryPads", {}, {}}},{"Shapes", RecordInit{"LibraryPatternDrawings", {}, {}}},{"Holes", RecordInit{"LibraryHoles", {}, {}}},{"Model3D", RecordInit{"Model3D", {{"Model3DFile", Value{std::u16string{}}},{"Model3DFile_Variable", Value{std::u16string{}}},{"Mirror", Value{false}},{"NoSearch", Value{false}},{"Units", Value{std::int64_t{0}}},{"IPC_XOff", Value{std::int64_t{0}}},{"IPC_YOff", Value{std::int64_t{0}}},{"AutoHeight", Value{std::int64_t{0}}},{"AutoColor", Value{std::int64_t{4934475}}},{"Type", Value{std::int64_t{0}}},{"KeepPins", Value{false}}}, {{"Offset", RecordInit{"ModelOffset", {{"X", Value{std::int64_t{0}}},{"Y", Value{std::int64_t{0}}},{"Z", Value{std::int64_t{0}}}}, {}}},{"Rotate", RecordInit{"ModelRotate", {{"X", Value{std::int64_t{0}}},{"Y", Value{std::int64_t{0}}},{"Z", Value{std::int64_t{0}}}}, {}}},{"Zoom", RecordInit{"ModelZoom", {{"X", Value{std::int64_t{1}}},{"Y", Value{std::int64_t{1}}},{"Z", Value{std::int64_t{1}}}}, {}}}}}}}};
}
