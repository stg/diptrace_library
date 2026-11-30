// Generated from the PCB model catalogue.
std::vector<RecordDefinition> pcb_preamble_definitions() {
    std::vector<RecordDefinition> records;
    records.reserve(216);
    {
        RecordDefinition row{"PcbDocument", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Units",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{Value{std::u16string{char16_t(109),char16_t(109)}},Value{std::u16string{char16_t(109),char16_t(105),char16_t(108)}},Value{std::u16string{char16_t(105),char16_t(110),char16_t(99),char16_t(104)}}},Value{std::u16string{char16_t(109),char16_t(109)}},"",{},UnitCondition::always,"Display units; stored coordinates remain in shared length units."});
        row.fields.push_back(FieldDefinition{"Scale",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{100}},"%",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Xpos",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Ypos",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.children.push_back({"Board",{"Board"},1,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Board", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"RefDes_Global_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_Global_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_Global_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_Global_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_Global_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_Global_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_Global_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_Global_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_Global_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_Global_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_Global_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_Global_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_Global_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_Global_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_Global_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_Global_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_Global_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_Global_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_Global_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_Global_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_Global_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_Global_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_Global_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_Global_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RelSchem",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RelSchem_Variable",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ProjectDir",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CompFontName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"UserField1",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"UserField2",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ProjectLibs_Name",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Toplock",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Bottomlock",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PanelExclude",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RailShow",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PatternFontVector",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyObjSilk",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyObjBorders",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyObjMarking",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyObjBoard",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyObjPads",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CompRotate",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LockNetStructure",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SchemNetClasses",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ProjectLibs_Sorted",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CompFontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PanelX",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PanelY",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ProjectLibs_Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ProjectLibs_Content",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PanelDX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PanelDY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RailLeft",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RailRight",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RailTop",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RailBottom",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CompFontSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PatternFontWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"PatternFontScale",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LayerStackName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ClassToClass",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.children.push_back({"Points",{"PcbOutlinePoints"},0,1});
        row.children.push_back({"Layers",{"PcbCopperLayers"},0,1});
        row.children.push_back({"NonSignals",{"PcbNonSignalLayers"},0,1});
        row.children.push_back({"HierarchySheets",{"SchematicHierarchySheets"},0,1});
        row.children.push_back({"ViaStyles",{"PcbViaStyles"},0,1});
        row.children.push_back({"NetClasses",{"PcbNetClasses"},0,1});
        row.children.push_back({"ClassClearances",{"PcbClassClearances"},0,1});
        row.children.push_back({"Components",{"PcbComponents"},1,1});
        row.children.push_back({"Nets",{"PcbNets"},1,1});
        row.children.push_back({"Ratlines",{"PcbRatlines"},0,1});
        row.children.push_back({"Shapes",{"PcbBoardDrawings"},0,1});
        row.children.push_back({"Groups",{"PcbGroups"},0,1});
        row.children.push_back({"SheetSettings",{"PcbSheetSettings"},0,1});
        row.children.push_back({"Tables",{"PcbTables"},0,1});
        row.children.push_back({"CopperPours",{"PcbCopperPours"},0,1});
        row.children.push_back({"Dimensions",{"PcbDimensions"},0,1});
        row.children.push_back({"Settings",{"PcbSettings"},0,1});
        row.children.push_back({"DRC",{"PcbDesignRules"},0,1});
        row.children.push_back({"LastDRC",{"PcbDesignRules"},0,1});
        row.children.push_back({"ConnectivityCheck",{"PcbConnectivityCheck"},0,1});
        row.children.push_back({"DesignErrors",{"PcbDesignErrors"},0,1});
        row.children.push_back({"ProjectLibs_Folders",{"ProjectFolders"},0,1});
        row.children.push_back({"ProjectLibs_Libs",{"ProjectLibraries"},0,1});
        row.children.push_back({"DesignCache_Links",{"DesignCacheLinks"},0,1});
        row.children.push_back({"CacheLib",{"CacheLibrary"},0,1});
        row.children.push_back({"DifferentialPairs",{"PcbDifferentialPairs"},0,1});
        row.children.push_back({"RemovedDifferentialPairs",{"PcbRemovedDifferentialPairs"},0,1});
        row.children.push_back({"LayerStackItems",{"PcbLayerStackItems"},0,1});
        row.children.push_back({"MainLengthRule",{"PcbLengthRule"},0,1});
        row.children.push_back({"LengthRules",{"PcbLengthRules"},0,1});
        row.children.push_back({"Userfields_Global",{"PcbGlobalUserFields"},0,1});
        row.children.push_back({"AssemblyVariants",{"PcbAssemblyVariants"},0,1});
        row.children.push_back({"Panel",{"PcbPanel"},0,1});
        declare_board_selections(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbOutlinePoints", {}, {}, {}, {}};
        row.children.push_back({"pt",{"PcbOutlinePoint"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbOutlinePoint", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Arc",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbCopperLayers", {}, {}, {}, {}};
        row.children.push_back({"Layer",{"PcbCopperLayer"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbCopperLayer", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Color",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HoleType",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HoleRing",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.computed.push_back({"Number", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_layer_net(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbNonSignalLayers", {}, {}, {}, {}};
        row.children.push_back({"NonSignal",{"PcbNonSignalLayer"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbNonSignalLayer", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Color",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Side",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Visible",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Optional layer-panel visibility supplied by the document."});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SchematicHierarchySheets", {}, {}, {}, {}};
        row.children.push_back({"HSheet",{"SchematicHierarchySheet"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SchematicHierarchySheet", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Number",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Linked schematic sheet identifier, independent of PCB order."});
        row.children.push_back({"UpdateIds",{"SchematicHierarchyBlocks"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SchematicHierarchyBlocks", {}, {}, {}, {}};
        row.children.push_back({"UId",{"SchematicHierarchyBlock"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SchematicHierarchyBlock", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Id",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbViaStyles", {}, {}, {}, {}};
        row.children.push_back({"ViaStyle",{"PcbViaStyle"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbViaStyle", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Size",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HoleSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_via_span(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbNetClasses", {}, {}, {}, {}};
        row.children.push_back({"NetClass",{"PcbNetClass"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbNetClass", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HiddenID",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PriorityValue",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MaxViasValue",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AllLayers",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckLength",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AllVias",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PerformDRC",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RoutePriority",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RouteMaxVias",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RouteMaxIncorrectWay",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RouteAllLayers",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MaxUncoupledLength",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Tolerance",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Phase",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Phase_ErrorLength",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LengthDelta",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{0x1.e7ae147ae147bp+2},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FixedLength",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MaxIncorrectWayValue",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"unscaled",{},UnitCondition::always,"Autorouting limit scalar, independent of display length units."});
        row.children.push_back({"LayProperties",{"PcbClassLayerProperties"},0,1});
        row.children.push_back({"AllowedVias",{"PcbAllowedVias"},0,1});
        row.children.push_back({"RouteLayers",{"PcbRouteLayers"},0,1});
        row.children.push_back({"LengthResults",{"PcbClassLengthResults"},0,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_check_eligibility(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbClassLayerProperties", {}, {}, {}, {}};
        row.children.push_back({"LayProperty",{"PcbClassLayerProperty"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbClassLayerProperty", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MinWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MaxWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Clearance",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DifClearance",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Neck_Width",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Neck_DifClearance",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Neck_MaxLength",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.children.push_back({"ClearanceDetails",{"PcbClassClearanceDetails"},0,1});
        declare_rule_layer(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbClassClearanceDetails", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"TraceToTrace",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceToVia",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceToPad",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceToSmd",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceToCopper",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaToVia",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaToPad",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaToSmd",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaToCopper",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadToPad",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadToSmd",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadToCopper",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SmdToSmd",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SmdToCopper",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbAllowedVias", {}, {}, {}, {}};
        row.children.push_back({"ViaStyle",{"PcbAllowedVia"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbAllowedVia", {}, {}, {}, {}};
        declare_allowed_via(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbRouteLayers", {}, {}, {}, {}};
        row.children.push_back({"Item",{"PcbRouteLayer"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbRouteLayer", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        declare_rule_layer(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbClassLengthResults", {}, {}, {}, {}};
        row.children.push_back({"Rules",{"PcbLengthConnections"},0,1});
        declare_length_result(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbLengthConnections", {}, {}, {}, {}};
        row.children.push_back({"Rule",{"PcbLengthConnection"},0,std::nullopt});
        declare_guarded_check_scope(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbLengthConnection", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Length",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Error",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        declare_length_connection(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbClassClearances", {}, {}, {}, {}};
        row.children.push_back({"Cell",{"PcbClassClearance"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbClassClearance", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"AllLayers",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Clearance",FieldKind::number,false,true,{},std::nullopt,std::nullopt,{},Value{Null{}},"shared length",{},UnitCondition::always,""});
        row.children.push_back({"LayerClearances",{"PcbLayerClearances"},0,1});
        declare_class_clearance(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbLayerClearances", {}, {}, {}, {}};
        row.children.push_back({"LayerClearance",{"PcbLayerClearance"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbLayerClearance", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Clearance",FieldKind::number,false,true,{},std::nullopt,std::nullopt,{},Value{Null{}},"shared length",{},UnitCondition::always,""});
        declare_rule_layer(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbComponents", {}, {}, {}, {}};
        row.children.push_back({"Component",{"PcbComponent"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbComponent", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"RefDes_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_SilkHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_SilkVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_SilkX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_SilkY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_SilkAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_AssyHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_AssyVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_AssyX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_AssyY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes_AssyAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_SilkHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_SilkVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_SilkX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_SilkY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_SilkAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_AssyHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_AssyVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_AssyX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_AssyY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_AssyAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_SilkHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_SilkVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_SilkX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_SilkY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_SilkAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_AssyHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_AssyVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_AssyX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_AssyY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value_AssyAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_SilkHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_SilkVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_SilkX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_SilkY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_SilkAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_AssyHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_AssyVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_AssyX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_AssyY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_AssyAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_SilkHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_SilkVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_SilkX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_SilkY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_SilkAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_AssyHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_AssyVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_AssyX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_AssyY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer_AssyAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_SilkHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_SilkVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_SilkX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_SilkY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_SilkAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_AssyHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_AssyVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_AssyX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_AssyY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet_AssyAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BaseName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LibPath",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LibPath_Variable",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Manufacturer",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PanelExclude",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BottomSide",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Flipped",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HorizontalFlip",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomMarkingFont",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MarkingFontAll",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HiddenId",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"GsType",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowFiducial",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PlacementClearance",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MarkingFontSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{5}},"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Component_CategoryName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Component_CategoryIndex",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.children.push_back({"Pattern",{"PcbPattern"},1,1});
        row.children.push_back({"Suppliers",{"Suppliers"},0,1});
        row.children.push_back({"AssemblyExclude",{"PcbAssemblyExclusions"},0,1});
        row.children.push_back({"UserFields",{"PcbUserFields"},0,1});
        row.children.push_back({"IntConRecords",{"PcbInternalConnectionDefinitions"},0,1});
        row.children.push_back({"HierarchyPath",{"SchematicHierarchyPath"},0,1});
        row.children.push_back({"InternalConnections",{"PcbInternalConnectionPolicies"},0,1});
        row.children.push_back({"Component_CategoryTypes",{"Classifications"},0,1});
        row.computed.push_back({"Number", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_placement_selections(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPattern", {}, {}, {}, {}};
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
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,true,true,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Height",FieldKind::number,true,true,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginCross",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginCircle",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginCommon",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginCourtyard",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_Description",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name_Unique",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RecoveryCode",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RecoveryCode_Generator",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RecoveryCode_Model",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_Manufacturer",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadCorner",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadWidth",FieldKind::number,true,true,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHeight",FieldKind::number,true,true,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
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
        row.fields.push_back(FieldDefinition{"Pattern_CategoryName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Pattern_CategoryIndex",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Datasheet",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Sided",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RefDes",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.children.push_back({"Pattern_CategoryTypes",{"Classifications"},0,1});
        row.children.push_back({"PossibleNames",{"PossibleNames"},0,1});
        row.children.push_back({"PadMask_TopSegments",{"PasteSegments"},0,1});
        row.children.push_back({"PadMask_BotSegments",{"PasteSegments"},0,1});
        row.children.push_back({"Pads",{"PcbPads"},0,1});
        row.children.push_back({"Shapes",{"PcbPatternDrawings"},0,1});
        row.children.push_back({"Holes",{"PcbHoles"},0,1});
        row.children.push_back({"Dimensions",{"PcbPatternDimensions"},0,1});
        row.children.push_back({"Model3D",{"Model3D"},0,1});
        row.children.push_back({"PadPoints",{"Points"},0,1});
        row.children.push_back({"PadTerminal",{"PadTerminal"},0,std::nullopt});
        row.computed.push_back({"PadTerminalCount", Calculation::child_count, "PadTerminal", {}, 0, Null{}});
        declare_static_via_pattern(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Classifications", {}, {}, {}, {}};
        row.children.push_back({"CategoryType",{"CategoryType"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"CategoryType", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Type",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Classification type name."});
        row.fields.push_back(FieldDefinition{"SubType",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Classification subtype name."});
        row.fields.push_back(FieldDefinition{"TypeIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared type key."});
        row.fields.push_back(FieldDefinition{"SubTypeIndex",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared subtype key."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PossibleNames", {}, {}, {}, {}};
        row.children.push_back({"PossibleName",{"PossibleName"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PossibleName", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PasteSegments", {}, {}, {}, {}};
        row.children.push_back({"pt",{"PasteSegment"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PasteSegment", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPads", {}, {}, {}, {}};
        row.children.push_back({"Pad",{"PcbPad"},0,std::nullopt});
        declare_static_via_pads(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPad", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Sided",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisableTopMask",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisableBottomMask",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisableTopPaste",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisableBottomPaste",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomSwell_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomShrink_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHole",FieldKind::number,true,true,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHoleH",FieldKind::number,true,true,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadHoleType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SurfacePad",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_New",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Pad-shape code: 0 ellipse, 1 obround, 2 rectangle, 3 polygon, 4 D-shape, 5 unnamed, 20 fiducial; other numeric codes remain explicit."});
        row.fields.push_back(FieldDefinition{"PadAngle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadShape_Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadCorner",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadWidth_New",FieldKind::number,true,true,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,"Main copper dimension; None means unavailable geometry."});
        row.fields.push_back(FieldDefinition{"PadHeight_New",FieldKind::number,true,true,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,"Main copper dimension; None means unavailable geometry."});
        row.fields.push_back(FieldDefinition{"Group",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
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
        row.fields.push_back(FieldDefinition{"ShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SignalDelay",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"delay",{},UnitCondition::always,""});
        row.children.push_back({"PadMask_TopSegments",{"PasteSegments"},0,1});
        row.children.push_back({"PadMask_BotSegments",{"PasteSegments"},0,1});
        row.children.push_back({"PadPoints_New",{"Points"},0,1});
        row.children.push_back({"PadTerminal",{"PadTerminal"},0,std::nullopt});
        row.children.push_back({"HideLayer",{"HiddenPadLayers"},0,1});
        row.children.push_back({"BlindLayer",{"BlindPadLayers"},0,1});
        row.children.push_back({"CustomSpokes",{"PadThermals"},0,1});
        row.children.push_back({"TeardropParams",{"TeardropParameters"},0,1});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.computed.push_back({"PadTerminalCount", Calculation::child_count, "PadTerminal", {}, 0, Null{}});
        declare_pad_net(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Points", {}, {}, {}, {}};
        row.children.push_back({"pt",{"Point"},0,std::nullopt});
        declare_pcb_points(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Point", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PadTerminal", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer_or_text,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Terminal shape code or a public text selection, including empty text."});
        row.fields.push_back(FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Unquantized terminal angle in its public field representation."});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShapeWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShapeHeight",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShapeCorner",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"percent",{},UnitCondition::always,""});
        row.children.push_back({"ShapePoints",{"Points"},0,1});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_local_attachment_target(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"HiddenPadLayers", {}, {}, {}, {}};
        row.children.push_back({"Item",{"PcbPadLayer"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPadLayer", {}, {}, {}, {}};
        declare_rule_layer(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"BlindPadLayers", {}, {}, {}, {}};
        row.children.push_back({"Item",{"PcbPadLayer"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PadThermals", {}, {}, {}, {}};
        row.children.push_back({"CustomSpoke",{"PcbPadThermal"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPadThermal", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Spoke",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        declare_rule_layer(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TeardropParameters", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"PadVia",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Smd",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Trace",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TJunc",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadViaWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadViaLength",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SmdWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SmdLength",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceLength",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"percent",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TJuncLength",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"percent",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPatternDrawings", {}, {}, {}, {}};
        row.children.push_back({"Shape",{"PcbPatternDrawing"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPatternDrawing", {}, {}, {}, {}};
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
        row.fields.push_back(FieldDefinition{"Group",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MarkingGenerated",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.children.push_back({"Points_New",{"Points"},0,1});
        row.children.push_back({"TextLine",{"TextLines"},0,1});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_placement_drawing(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TextLines", {}, {}, {}, {}};
        row.children.push_back({"pt",{"TextLine"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TextLine", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Text",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Literal text, or calculated content while bound to a component field."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbHoles", {}, {}, {}, {}};
        row.children.push_back({"Hole",{"Hole"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Hole", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Diam",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Outer diameter."});
        row.fields.push_back(FieldDefinition{"HoleDiam",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Drill diameter."});
        row.fields.push_back(FieldDefinition{"Group",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Managed pattern-group index; -1 means no group."});
        declare_local_attachment_target(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPatternDimensions", {}, {}, {}, {}};
        row.children.push_back({"Dimension",{"PcbPatternDimension"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPatternDimension", {}, {}, {}, {}};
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
        row.fields.push_back(FieldDefinition{"Group",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_placement_dimension(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Model3D", {}, {}, {}, {}};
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
        RecordDefinition row{"ModelOffset", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Model offset on this axis."});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Model offset on this axis."});
        row.fields.push_back(FieldDefinition{"Z",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Model offset on this axis."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelRotate", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Model rotate on this axis."});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Model rotate on this axis."});
        row.fields.push_back(FieldDefinition{"Z",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Model rotate on this axis."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelZoom", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{1}},"ratio",{},UnitCondition::always,"Model zoom on this axis."});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{1}},"ratio",{},UnitCondition::always,"Model zoom on this axis."});
        row.fields.push_back(FieldDefinition{"Z",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{1}},"ratio",{},UnitCondition::always,"Model zoom on this axis."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Suppliers", {}, {}, {}, {}};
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
        RecordDefinition row{"Prices", {}, {}, {}, {}};
        row.children.push_back({"Quote",{"Quote"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Quote", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Quantity",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Price",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"currency",{},UnitCondition::always,"Unit price in the supplier currency."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbAssemblyExclusions", {}, {}, {}, {}};
        row.children.push_back({"Item",{"PcbAssemblyExclusion"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbAssemblyExclusion", {}, {}, {}, {}};
        declare_assembly_exclusion(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbUserFields", {}, {}, {}, {}};
        row.children.push_back({"UserField",{"PcbUserField"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbUserField", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"User-visible field name."});
        row.fields.push_back(FieldDefinition{"Value",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Field text or link."});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Text, 1 Link."});
        row.fields.push_back(FieldDefinition{"SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SilkHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SilkVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SilkX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SilkY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SilkAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbInternalConnectionDefinitions", {}, {}, {}, {}};
        row.children.push_back({"Item",{"PcbInternalConnectionDefinition"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbInternalConnectionDefinition", {}, {}, {}, {}};
        declare_internal_connection(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SchematicHierarchyPath", {}, {}, {}, {}};
        row.children.push_back({"Item",{"SchematicHierarchyPathItem"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"SchematicHierarchyPathItem", {}, {}, {}, {}};
        declare_hierarchy_step(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbInternalConnectionPolicies", {}, {}, {}, {}};
        row.children.push_back({"IntCon",{"PcbInternalConnectionPolicy"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbInternalConnectionPolicy", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"ConnectAll",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        declare_internal_policy(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbNets", {}, {}, {}, {}};
        row.children.push_back({"Net",{"PcbNet"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbNet", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HideRatlines",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowLength",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomColor",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AllowLoops",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Highlighted",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HiddenId",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RouteMode",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceColor",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ActiveLine",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ActivePoint",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Clearance",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MeanderGap",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.children.push_back({"Pads",{"PcbNetMembers"},1,1});
        row.children.push_back({"Traces",{"PcbTraces"},1,1});
        row.children.push_back({"TeardropParams",{"TeardropParameters"},0,1});
        row.children.push_back({"Teardrops",{"PcbTeardrops"},0,1});
        row.computed.push_back({"Number", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_net_class(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbNetMembers", {}, {}, {}, {}};
        row.children.push_back({"Item",{"PcbNetMember"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbNetMember", {}, {}, {}, {}};
        declare_net_member(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTraces", {}, {}, {}, {}};
        row.children.push_back({"Trace",{"PcbTrace"},0,std::nullopt});
        declare_guarded_check_scope(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTrace", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.children.push_back({"Points",{"PcbTracePoints"},1,1});
        row.children.push_back({"ConnectedTeardrops",{"PcbTraceTeardrops"},0,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_trace(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTracePoints", {}, {}, {}, {}};
        row.children.push_back({"Point",{"PcbTracePoint"},0,std::nullopt});
        declare_pcb_trace_points(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTracePoint", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Jumper",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Meander",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Arc",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PairNecked",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PhaseFwd",FieldKind::number,false,true,{},std::nullopt,std::nullopt,{},Value{Null{}},"shared length",{},UnitCondition::always,"Calculated phase length, absent when unavailable."});
        row.fields.push_back(FieldDefinition{"PhaseBack",FieldKind::number,false,true,{},std::nullopt,std::nullopt,{},Value{Null{}},"shared length",{},UnitCondition::always,"Calculated phase length, absent when unavailable."});
        row.fields.push_back(FieldDefinition{"MeanderAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,""});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_ordinary_trace_point(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTraceTeardrops", {}, {}, {}, {}};
        row.children.push_back({"Item",{"PcbTraceTeardrop"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTraceTeardrop", {}, {}, {}, {}};
        declare_trace_teardrop(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTeardrops", {}, {}, {}, {}};
        row.children.push_back({"Teardrop",{"PcbTeardrop"},0,std::nullopt});
        declare_guarded_check_scope(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTeardrop", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"DrawX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DrawY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.children.push_back({"Points",{"Points"},0,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_teardrop(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbRatlines", {}, {}, {}, {}};
        row.children.push_back({"Ratline",{"PcbRatline"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbRatline", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Hidden",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X1",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y1",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X2",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y2",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_ratline(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbBoardDrawings", {}, {}, {}, {}};
        row.children.push_back({"Shape",{"PcbBoardDrawing"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbBoardDrawing", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AllLayers",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VectorFont",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PanelExclude",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Inverted",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PictureProportions",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PictureRaster",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PictureFlipped",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Layer",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Color",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BrushColor",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontColor",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PenWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"FontSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"FontScale",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LineSpacing",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PictureWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PictureHeight",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PictureTransparent",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"opacity",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Picture_File",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Picture_File_Variable",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BitmapIndex",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Unresolved external companion-table reference; -1 when file-backed or unassigned."});
        row.children.push_back({"Points",{"Points"},0,1});
        row.children.push_back({"TextLine",{"TextLines"},0,1});
        row.children.push_back({"PictureVector",{"PcbVectorPicture"},0,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_board_drawing(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbVectorPicture", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Height",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.children.push_back({"Polygons",{"PcbVectorPolygons"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbVectorPolygons", {}, {}, {}, {}};
        row.children.push_back({"Polygon",{"PcbVectorPolygon"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbVectorPolygon", {}, {}, {}, {}};
        row.children.push_back({"Points",{"PcbVectorPoints"},0,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbVectorPoints", {}, {}, {}, {}};
        row.children.push_back({"Item",{"PcbVectorPoint"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbVectorPoint", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbGroups", {}, {}, {}, {}};
        row.children.push_back({"Group",{"PcbGroup"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbGroup", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_check_eligibility(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbSheetSettings", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"SheetWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SheetHeight",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LeftMargin",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopMargin",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RightMargin",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BottomMargin",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisplayTitles",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DisplaySheet",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.children.push_back({"BorderZones",{"PcbBorderZones"},0,1});
        row.children.push_back({"TitleBlocks",{"PcbTitleBlocks"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbBorderZones", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Visible",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Border",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HorzZones",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VertZones",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Standard",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HorzBorderSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VertBorderSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontLineWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTitleBlocks", {}, {}, {}, {}};
        row.children.push_back({"TitleBlock",{"PcbTitleBlock"},0,6});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTitleBlock", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Height",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.children.push_back({"Cells",{"PcbTitleCells"},0,1});
        row.children.push_back({"Contents",{"PcbTitleFields"},0,1});
        row.children.push_back({"ColWidths",{"ColumnWidths"},0,1});
        row.children.push_back({"RowHeights",{"RowHeights"},0,1});
        row.computed.push_back({"Position", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTitleCells", {}, {}, {}, {}};
        row.children.push_back({"Cell",{"PcbTitleCell"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTitleCell", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Edges",FieldKind::tuple,true,false,{FieldDefinition{"TopLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},FieldDefinition{"BottomLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},FieldDefinition{"LeftLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},FieldDefinition{"RightLine",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""}},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        declare_pcb_title_cell(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTitleFields", {}, {}, {}, {}};
        row.children.push_back({"Content",{"TitleField"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TitleField", {}, {}, {}, {}};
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
        RecordDefinition row{"ColumnWidths", {}, {}, {}, {}};
        row.children.push_back({"pt",{"ColumnWidth"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ColumnWidth", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"RowHeights", {}, {}, {}, {}};
        row.children.push_back({"pt",{"RowHeight"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"RowHeight", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Height",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTables", {}, {}, {}, {}};
        row.children.push_back({"Table",{"PcbTable"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTable", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefVectorFont",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HideBorder",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PanelExclude",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefFontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Layer",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Orientation",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefFontColor",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DocType",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DocUnits",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefFontSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefCellWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefCellHeight",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X1",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y1",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X2",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y2",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefFontWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"DefFontScale",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefLineSpacing",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DefFontName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Supplier",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.children.push_back({"Cells",{"TableCells"},0,1});
        row.children.push_back({"ColWidths",{"ColumnWidths"},0,1});
        row.children.push_back({"RowHeights",{"RowHeights"},0,1});
        row.children.push_back({"AutoUpdate",{"PcbTableUpdate"},0,1});
        row.children.push_back({"RowComponents",{"PcbTableComponentRows"},0,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_document_layer(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TableCells", {}, {}, {}, {}};
        row.children.push_back({"Cell",{"Cell"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Cell", {}, {}, {}, {}};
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
        declare_grid_position(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTableUpdate", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"RowType",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PickOffX",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PickOffY",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Header",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BomRowNumber",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BomTotal",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PickMirror",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PickOrigin",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssemblyName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Separator",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.children.push_back({"Columns",{"PcbTableUpdateColumns"},0,1});
        declare_table_update(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTableUpdateColumns", {}, {}, {}, {}};
        row.children.push_back({"Column",{"PcbTableUpdateColumn"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTableUpdateColumn", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Title",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTableComponentRows", {}, {}, {}, {}};
        row.children.push_back({"Row",{"PcbTableComponentRow"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTableComponentRow", {}, {}, {}, {}};
        row.children.push_back({"Item",{"PcbTableRowComponent"},0,std::nullopt});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbTableRowComponent", {}, {}, {}, {}};
        declare_table_component(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbCopperPours", {}, {}, {}, {}};
        row.children.push_back({"CopperPour",{"PcbCopperPour"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbCopperPour", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Poured",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"UseNetClearance",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SnapToBoard",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"IslandRegion",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"IslandInternal",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"IslandConnection",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaDirect",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SMD_Separate",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PanelExclude",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Spoke",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SMD_Spoke",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Priority",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RatlineMode",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LineWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Clearance",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LineSpacing",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SpokeWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BoardClearance",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SMD_SpokeWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MinimumArea",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length squared",{},UnitCondition::always,""});
        row.children.push_back({"Points",{"Points"},0,1});
        row.children.push_back({"Fill",{"PcbPourFill"},0,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_copper_pour(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPourFill", {}, {}, {}, {}};
        row.children.push_back({"Lines",{"PcbFillLines"},0,1});
        row.children.push_back({"SpokeLine",{"PcbSpokeLines"},0,1});
        row.children.push_back({"Polygons",{"PcbFillPolygons"},0,1});
        row.children.push_back({"Regions",{"PcbPourRegions"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbFillLines", {}, {}, {}, {}};
        row.children.push_back({"Line",{"PcbFillLine"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbFillLine", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X1",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y1",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X2",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y2",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        declare_fill_region(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbSpokeLines", {}, {}, {}, {}};
        row.children.push_back({"Line",{"PcbSpokeLine"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbSpokeLine", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X1",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y1",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X2",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y2",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Width",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        declare_fill_region(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbFillPolygons", {}, {}, {}, {}};
        row.children.push_back({"Poly",{"PcbFillPolygon"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbFillPolygon", {}, {}, {}, {}};
        row.children.push_back({"Points",{"Points"},0,1});
        declare_fill_region(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPourRegions", {}, {}, {}, {}};
        row.children.push_back({"Region",{"PcbPourRegion"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPourRegion", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Number",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Nonnegative classification label, unique within this fill."});
        declare_region_number(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbDimensions", {}, {}, {}, {}};
        row.children.push_back({"Dimension",{"PcbDimension"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbDimension", {}, {}, {}, {}};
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
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PanelExclude",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_board_dimension(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbSettings", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"GridEnabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"GridSnap",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"YGridIdentical",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"OriginEnabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FlipTextAuto",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyPads",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssySilk",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyPatBorders",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyBoardOutline",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"EditInactiveLayer",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"StackLength",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SignalDelayLength",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowCompFiducials",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AxisColor",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"JumperLayer",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LayerDisplayMode",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"GridSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"YGridSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SilkLineWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TableLineWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TitlesLineWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BoardOutlineWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssemblyWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CompOutlineWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CourtyardWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SolderMaskSwell",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PasteMaskShrink",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.children.push_back({"Routing",{"PcbRoutingSettings"},0,1});
        row.children.push_back({"LayerPanel",{"PcbLayerPanel"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbRoutingSettings", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"PadClearance",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BoardClearance",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FanoutLength",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaHole",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Router",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaApply",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        declare_routing_settings(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbLayerPanel", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"TopAssy",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopMask",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopPaste",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BotAssy",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BotMask",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BotPaste",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Board",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopTerminals",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BotTerminals",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopCourtyard",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BotCourtyard",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopOutline",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BotOutline",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopDimensions",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BotDimensions",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbDesignRules", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckClearance",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckSize",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckJumpers",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckCopperPours",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckClassToClass",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckSilk",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckLength",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AllLayers",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowList",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckKeepouts",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckSameNet",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckSameComponentPads",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CheckCourtyard",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DRCDone",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RealTimeMode",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SilkClearance",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.children.push_back({"LayClearances",{"PcbDrcLayerClearances"},0,1});
        row.children.push_back({"LaySizes",{"PcbDrcLayerSizes"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbDrcLayerClearances", {}, {}, {}, {}};
        row.children.push_back({"LayClearance",{"PcbDrcLayerClearance"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbDrcLayerClearance", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"SameTraceToTrace",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SameSmdToVia",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SameSmdToPad",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SameSmdToSmd",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.children.push_back({"ClearanceDetails",{"PcbDrcClearanceDetails"},0,1});
        declare_rule_layer(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbDrcClearanceDetails", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"TraceToTrace",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceToVia",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceToPad",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceToSmd",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceToCopper",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceToDrill",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceToBoard",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaToVia",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaToPad",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaToSmd",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaToCopper",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaToDrill",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ViaToBoard",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadToPad",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadToSmd",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadToCopper",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadToDrill",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PadToBoard",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SmdToSmd",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SmdToCopper",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SmdToDrill",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SmdToBoard",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CopperToCopper",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CopperToDrill",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CopperToBoard",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DrillToDrill",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"DrillToBoard",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbDrcLayerSizes", {}, {}, {}, {}};
        row.children.push_back({"LaySize",{"PcbDrcLayerSize"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbDrcLayerSize", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"MinTrace",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MinDrill",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MinRing",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MaxRing",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MaxPlatedHole",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MaxNonPlatedHole",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{Value{std::int64_t{-1}}},UnitCondition::always,""});
        declare_rule_layer(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbConnectivityCheck", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Traces",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Shapes",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CopperPours",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbDesignErrors", {}, {}, {}, {}};
        row.children.push_back({"DesignError",{"PcbDesignError"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbDesignError", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Value",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Rule",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RuleType",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ObjectType1",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ObjectType2",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.children.push_back({"Layers",{"PcbErrorLayers"},0,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_check_result(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbErrorLayers", {}, {}, {}, {}};
        row.children.push_back({"Layer",{"PcbErrorLayer"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbErrorLayer", {}, {}, {}, {}};
        declare_error_layer(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ProjectFolders", {}, {}, {}, {}};
        row.children.push_back({"Folder",{"LibraryPath"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPath", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Path",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VariablePath",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ProjectLibraries", {}, {}, {}, {}};
        row.children.push_back({"Lib",{"LibraryPath"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"DesignCacheLinks", {}, {}, {}, {}};
        row.children.push_back({"Link",{"DesignCacheLink"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"DesignCacheLink", {}, {}, {}, {}};
        declare_cache_link(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"CacheLibrary", {}, {}, {}, {}};
        row.children.push_back({"Categories",{"Categories"},0,1});
        row.children.push_back({"PatternCategories",{"Categories"},0,1});
        row.children.push_back({"Subfolders",{"Subfolders"},0,1});
        row.children.push_back({"Slots",{"Slots"},0,1});
        row.children.push_back({"Patterns",{"Patterns"},0,1});
        row.children.push_back({"PadStyles",{"PadStyles"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Categories", {}, {}, {}, {}};
        row.children.push_back({"Category",{"CatalogCategory"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"CatalogCategory", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Index",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared catalog key; independent of collection position."});
        row.children.push_back({"Type",{"CatalogType"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"CatalogType", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Index",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared catalog key; independent of collection position."});
        row.children.push_back({"Subtype",{"CatalogSubtype"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"CatalogSubtype", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Index",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,"Declared catalog key; independent of collection position."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Subfolders", {}, {}, {}, {}};
        row.children.push_back({"Folder",{"LibrarySubfolder"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibrarySubfolder", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Slots", {}, {}, {}, {}};
        row.children.push_back({"Slot",{"LibrarySlot"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibrarySlot", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"LibPath",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Library path associated with this slot."});
        row.fields.push_back(FieldDefinition{"VariablePath",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Model3DFile_Variable",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Model path retained on a slot without a definition."});
        row.children.push_back({"Definition",{"LibraryDefinition"},0,std::nullopt});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_cached_slot(row);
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
        RecordDefinition row{"CachedPart", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PartName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowNumbers",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Number1",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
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
        row.children.push_back({"Pins",{"LibraryPins"},0,1});
        row.children.push_back({"Shapes",{"LibrarySymbolDrawings"},0,1});
        row.children.push_back({"UserFields",{"ComponentUserFields"},0,1});
        row.children.push_back({"Groups",{"PcbLocalGroups"},0,1});
        row.children.push_back({"ModelBody",{"ModelBody"},0,1});
        row.children.push_back({"Suppliers",{"Suppliers"},0,1});
        declare_cached_symbol(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPins", {}, {}, {}, {}};
        row.children.push_back({"Pin",{"LibraryPin"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPin", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ModelSig",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Orientation",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Length",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"StringNumber",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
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
        declare_cached_pin(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibrarySymbolDrawings", {}, {}, {}, {}};
        row.children.push_back({"Shape",{"LibrarySymbolDrawing"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibrarySymbolDrawing", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontColor",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PenWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"TextAngle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"radians",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextHorz",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextVert",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TextAlign",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LineSpacing",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShowPart",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MarkingGenerated",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VectorFont",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""});
        row.fields.push_back(FieldDefinition{"FontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.children.push_back({"Points_New",{"Points"},0,1});
        row.children.push_back({"TextLine",{"TextLines"},0,1});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_cache_group(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ComponentUserFields", {}, {}, {}, {}};
        row.children.push_back({"UserField",{"ComponentUserField"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ComponentUserField", {}, {}, {}, {}};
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
        RecordDefinition row{"PcbLocalGroups", {}, {}, {}, {}};
        row.children.push_back({"pt",{"PcbLocalGroup"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbLocalGroup", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelBody", {}, {}, {}, {}};
        row.children.push_back({"Line",{"ModelLine"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelLine", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Text",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Pattern", {}, {}, {}, {}};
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
        row.fields.push_back(FieldDefinition{"Value",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Default value supplied by an unplaced footprint template."});
        row.children.push_back({"Pattern_CategoryTypes",{"Classifications"},0,1});
        row.children.push_back({"PossibleNames",{"PossibleNames"},0,1});
        row.children.push_back({"PadMask_TopSegments",{"PasteSegments"},0,1});
        row.children.push_back({"PadMask_BotSegments",{"PasteSegments"},0,1});
        row.children.push_back({"Pads",{"LibraryPads"},0,1});
        row.children.push_back({"Shapes",{"LibraryPatternDrawings"},0,1});
        row.children.push_back({"Holes",{"LibraryHoles"},0,1});
        row.children.push_back({"Dimensions",{"LibraryDimensions"},0,1});
        row.children.push_back({"UserFields",{"UserFields"},0,1});
        row.children.push_back({"Model3D",{"Model3D"},0,1});
        row.children.push_back({"Pattern_Groups",{"PcbLocalGroups"},0,1});
        row.children.push_back({"InternalConnections",{"LibraryInternalConnections"},0,1});
        row.children.push_back({"PadPoints",{"Points"},0,1});
        row.children.push_back({"PadTerminal",{"PadTerminal"},0,std::nullopt});
        row.computed.push_back({"PadTerminalCount", Calculation::child_count, "PadTerminal", {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPads", {}, {}, {}, {}};
        row.children.push_back({"Pad",{"LibraryPad"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPad", {}, {}, {}, {}};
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
        declare_cache_group(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPatternDrawings", {}, {}, {}, {}};
        row.children.push_back({"Shape",{"LibraryPatternDrawing"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPatternDrawing", {}, {}, {}, {}};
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
        row.fields.push_back(FieldDefinition{"ShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.children.push_back({"Points_New",{"Points"},0,1});
        row.children.push_back({"TextLine",{"TextLines"},0,1});
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_cached_drawing(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryHoles", {}, {}, {}, {}};
        row.children.push_back({"Hole",{"LibraryHole"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryHole", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Diam",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Outer diameter."});
        row.fields.push_back(FieldDefinition{"HoleDiam",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Drill diameter."});
        declare_cache_group(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryDimensions", {}, {}, {}, {}};
        row.children.push_back({"Dimension",{"LibraryDimension"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryDimension", {}, {}, {}, {}};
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
        declare_cached_dimension(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"UserFields", {}, {}, {}, {}};
        row.children.push_back({"UserField",{"UserField"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"UserField", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"User-visible field name."});
        row.fields.push_back(FieldDefinition{"Value",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Field text or link."});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Text, 1 Link."});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryInternalConnections", {}, {}, {}, {}};
        row.children.push_back({"IntCon",{"PcbInternalConnectionDefinition"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Patterns", {}, {}, {}, {}};
        row.children.push_back({"Pattern",{"Pattern"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PadStyles", {}, {}, {}, {}};
        row.children.push_back({"PadStyle",{"PadStyle"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PadStyle", {}, {}, {}, {}};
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
        RecordDefinition row{"PcbDifferentialPairs", {}, {}, {}, {}};
        row.children.push_back({"DifferentialPair",{"PcbDifferentialPair"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbDifferentialPair", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomColor",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceColor",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AutoPadPoints",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RouteMode",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.children.push_back({"PadPoints",{"PcbPairedPads"},0,1});
        row.children.push_back({"Segments",{"PcbPairSegments"},0,1});
        row.children.push_back({"PosSeparateTraces",{"PcbPositiveTraces"},0,1});
        row.children.push_back({"NegSeparateTraces",{"PcbNegativeTraces"},0,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_pair(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPairedPads", {}, {}, {}, {}};
        row.children.push_back({"PadPoint",{"PcbPairedPad"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPairedPad", {}, {}, {}, {}};
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_paired_pad(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPairSegments", {}, {}, {}, {}};
        row.children.push_back({"Segment",{"PcbPairSegment"},0,std::nullopt});
        declare_guarded_check_scope(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPairSegment", {}, {}, {}, {}};
        row.children.push_back({"CenterPoints",{"PcbPairCenters"},1,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_pair_segment(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPairCenters", {}, {}, {}, {}};
        row.children.push_back({"CenterPoint",{"PcbPairCenter"},0,std::nullopt});
        declare_guarded_check_scope(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPairCenter", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PosTraceSide",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PosShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"NegShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Necked",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PhaseError",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.children.push_back({"PosPoints",{"PcbPositivePoints"},0,1});
        row.children.push_back({"NegPoints",{"PcbNegativePoints"},0,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_pair_center(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPositivePoints", {}, {}, {}, {}};
        row.children.push_back({"PosPoint",{"PcbPairSidePoint"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPairSidePoint", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Meander",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"ShieldGroup",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Arc",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"MeanderAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Necked",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_trace_point(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbNegativePoints", {}, {}, {}, {}};
        row.children.push_back({"NegPoint",{"PcbPairSidePoint"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPositiveTraces", {}, {}, {}, {}};
        row.children.push_back({"PosTrace",{"PcbSeparateTrace"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbSeparateTrace", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Selected",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.children.push_back({"Points",{"PcbTracePoints"},1,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_trace(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbNegativeTraces", {}, {}, {}, {}};
        row.children.push_back({"NegTrace",{"PcbSeparateTrace"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbRemovedDifferentialPairs", {}, {}, {}, {}};
        row.children.push_back({"RemovedDifferentialPair",{"PcbRemovedDifferentialPair"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbRemovedDifferentialPair", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Enabled",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CustomColor",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceColor",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""});
        row.children.push_back({"PadPoints",{"PcbPairedPads"},0,1});
        row.children.push_back({"Segments",{"PcbPairSegments"},0,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_pair(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbLayerStackItems", {}, {}, {}, {}};
        row.children.push_back({"LayerStackItem",{"PcbLayerStackItem"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbLayerStackItem", {}, {}, {}, {}};
        row.children.push_back({"Material",{"PcbLayerMaterial"},1,1});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        declare_stack_layer(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbLayerMaterial", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"VariableThickness",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Constant",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"ratio",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Thickness",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TraceWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""});
        declare_material(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbLengthRule", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"FixedLength",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{-1}},"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"Delta",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{0x1.e7ae147ae147bp+2},"shared length",{},UnitCondition::always,""});
        row.children.push_back({"Rules",{"PcbLengthConnections"},0,1});
        declare_length_rule(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbLengthRules", {}, {}, {}, {}};
        row.children.push_back({"LengthRule",{"PcbLengthRule"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbGlobalUserFields", {}, {}, {}, {}};
        row.children.push_back({"UserField",{"PcbGlobalUserField"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbGlobalUserField", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SilkShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"SilkAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"AssyAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        declare_pcb_global_field(row);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbAssemblyVariants", {}, {}, {}, {}};
        row.children.push_back({"AssemblyVariant",{"PcbAssemblyVariant"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbAssemblyVariant", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPanel", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BorderTabs",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TabsDone",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"KeepMaterial",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"PanelizeSingle",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TabWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TabRadius",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TabStep",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HoleDiam",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HoleStep",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HoleInset",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"HoleKeepout",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"CombinedRadius",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"LeftGap",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"RightGap",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"TopGap",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.fields.push_back(FieldDefinition{"BottomGap",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        row.children.push_back({"HorzTabsX",{"PcbPanelTabPositions"},0,1});
        row.children.push_back({"VertTabsY",{"PcbPanelTabPositions"},0,1});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPanelTabPositions", {}, {}, {}, {}};
        row.children.push_back({"Item",{"PcbPanelTabPosition"},0,std::nullopt});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PcbPanelTabPosition", {}, {}, {}, {}};
        row.fields.push_back(FieldDefinition{"Position",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""});
        records.push_back(std::move(row));
    }
    return records;
}
