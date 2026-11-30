// Generated from the pattern/common Python declarations and constructors.
// Explicit native behavior bindings; do not edit by hand.
std::vector<RecordDefinition> footprint_library_definitions(FieldCalculation group_coordinate) {
    std::vector<RecordDefinition> records;
    {
        RecordDefinition row{"InternalConnections", {
        }, {
            {"IntCon",{"PatternInternalConnection"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryDimension", {
            FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Layer",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"X1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Y1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"X2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Y2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"XD",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"YD",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"ArrowSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Units",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"VectorFont",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"FontName",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"FontSize",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""},
            FieldDefinition{"FontScale",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""},
            FieldDefinition{"FontWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""},
            FieldDefinition{"ShowUnits",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"angle",{},UnitCondition::always,""},
            FieldDefinition{"ExternalRadius",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"selection",{},UnitCondition::always,""},
            FieldDefinition{"PointerMode",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"PointerText",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},
        }, {
        }, {}, {}};
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"Group", {"PatternLocalGroup"}, "Pattern", false, {}, validate_footprint_group});
        row.computed.push_back({"GroupId", Calculation::reference_ordinal, "Group", "Index", 0, std::int64_t{-1}});
        row.computed.push_back({"UnresolvedGroupId", Calculation::reference_selector, "Group", "Index", 0, Null{}});
        declare_dimension_endpoints(row, "LibraryPad", "LibraryHole", "LibraryPatternDrawing", 1);
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryDimensions", {
        }, {
            {"Dimension",{"LibraryDimension"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryHole", {
            FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},
            FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},
            FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Diam",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Outer diameter."},
            FieldDefinition{"HoleDiam",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Drill diameter."},
        }, {
        }, {}, {}};
        row.references.push_back({"Group", {"PatternLocalGroup"}, "Pattern", false, {}, validate_footprint_group});
        row.computed.push_back({"GroupId", Calculation::reference_ordinal, "Group", "Index", 0, std::int64_t{-1}});
        row.computed.push_back({"UnresolvedGroupId", Calculation::reference_selector, "Group", "Index", 0, Null{}});
        row.reference_inputs = {"Enabled"};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryHoles", {
        }, {
            {"Hole",{"LibraryHole"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPad", {
            FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Sided",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"DisableTopMask",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"DisableBottomMask",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"DisableTopPaste",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"DisableBottomPaste",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"CustomSwell_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""},
            FieldDefinition{"CustomShrink_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{Value{std::int64_t{-1000}}},UnitCondition::always,""},
            FieldDefinition{"PadHole",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadHoleH",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadHoleType",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"SurfacePad",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"PadShape_New",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Pad-shape code: 0 ellipse, 1 obround, 2 rectangle, 3 polygon, 4 D-shape, 5 unnamed, 20 fiducial; other numeric codes remain explicit."},
            FieldDefinition{"PadAngle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"radians",{},UnitCondition::always,""},
            FieldDefinition{"PadShape_X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadShape_Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadCorner",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""},
            FieldDefinition{"PadWidth_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadHeight_New",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Standard",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"PadMask_Percent",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"percent",{},UnitCondition::always,""},
            FieldDefinition{"PadMask_EdgeGap",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadMask_SegmentGap",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"PadMask_SegmentSide",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::always,""},
            FieldDefinition{"StringNumber",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
        }, {
            {"PadMask_TopSegments",{"PasteSegments"},0,1},
            {"PadMask_BotSegments",{"PasteSegments"},0,1},
            {"PadPoints_New",{"Points"},0,1},
            {"PadTerminal",{"PadTerminal"},0,std::nullopt},
        }, {}, {}};
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 1, Null{}});
        row.computed.push_back({"PadTerminalCount", Calculation::child_count, "PadTerminal", {}, 0, Null{}});
        row.references.push_back({"Group", {"PatternLocalGroup"}, "Pattern", false, {}, validate_footprint_group});
        row.computed.push_back({"GroupId", Calculation::reference_ordinal, "Group", "Index", 0, std::int64_t{-1}});
        row.computed.push_back({"UnresolvedGroupId", Calculation::reference_selector, "Group", "Index", 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPads", {
        }, {
            {"Pad",{"LibraryPad"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPatternDrawing", {
            FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Locked",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Layer",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"FontName",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"VectorFont",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"FontSize",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"font size",{},UnitCondition::always,""},
            FieldDefinition{"FontScale",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""},
            FieldDefinition{"FontWidth",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,""},
            FieldDefinition{"FontMono",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"TextShow",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"Width",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"shared length",{},UnitCondition::nonnegative,"Geometric drawing stroke; text uses FontWidth and has no Width."},
            FieldDefinition{"TextAngle",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"radians",{},UnitCondition::always,""},
            FieldDefinition{"TextHorz",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"TextVert",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"TextAlign",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
            FieldDefinition{"LineSpacing",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"ratio",{},UnitCondition::always,""},
            FieldDefinition{"AllLayers",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
        }, {
            {"Points_New",{"Points"},0,1},
            {"TextLine",{"TextLines"},0,1},
        }, {}, {}};
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.references.push_back({"Group", {"PatternLocalGroup"}, "Pattern", false, {}, validate_footprint_group});
        row.computed.push_back({"GroupId", Calculation::reference_ordinal, "Group", "Index", 0, std::int64_t{-1}});
        row.computed.push_back({"UnresolvedGroupId", Calculation::reference_selector, "Group", "Index", 0, Null{}});
        row.references.push_back({"Pad", {"LibraryPad"}, "Pattern", false, {}, validate_drawing_pad});
        row.computed.push_back({"PadId", Calculation::reference_ordinal, "Pad", "Index", 1, std::int64_t{-1}});
        row.computed.push_back({"UnresolvedPadId", Calculation::reference_selector, "Pad", "Index", 0, Null{}});
        row.reference_inputs = {"Type"};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"LibraryPatternDrawings", {
        }, {
            {"Shape",{"LibraryPatternDrawing"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Model3D", {
            FieldDefinition{"Model3DFile",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"Model3DFile_Variable",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"Mirror",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},
            FieldDefinition{"NoSearch",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},
            FieldDefinition{"Units",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""},
            FieldDefinition{"IPC_XOff",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"IPC_YOff",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"AutoHeight",FieldKind::number,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"AutoColor",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{4934475}},"",{},UnitCondition::always,""},
            FieldDefinition{"Type",FieldKind::integer,false,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""},
            FieldDefinition{"KeepPins",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},Value{false},"",{},UnitCondition::always,""},
        }, {
            {"Offset",{"ModelOffset"},0,1},
            {"Rotate",{"ModelRotate"},0,1},
            {"Zoom",{"ModelZoom"},0,1},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelOffset", {
            FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Model offset on this axis."},
            FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Model offset on this axis."},
            FieldDefinition{"Z",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,"Model offset on this axis."},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelRotate", {
            FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Model rotate on this axis."},
            FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Model rotate on this axis."},
            FieldDefinition{"Z",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Model rotate on this axis."},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"ModelZoom", {
            FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{1}},"ratio",{},UnitCondition::always,"Model zoom on this axis."},
            FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{1}},"ratio",{},UnitCondition::always,"Model zoom on this axis."},
            FieldDefinition{"Z",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{1}},"ratio",{},UnitCondition::always,"Model zoom on this axis."},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PadTerminal", {
            FieldDefinition{"Type",FieldKind::integer_or_text,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"Terminal shape code or a public text selection, including empty text."},
            FieldDefinition{"Angle",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"angle",{},UnitCondition::always,"Unquantized terminal angle in its public field representation."},
            FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"ShapeWidth",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"ShapeHeight",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"ShapeCorner",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"percent",{},UnitCondition::always,""},
        }, {
            {"ShapePoints",{"Points"},0,1},
        }, {}, {}};
        row.computed.push_back({"Index", Calculation::ordinal, {}, {}, 0, Null{}});
        row.reference_inputs = {"Type"};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PasteSegment", {
            FieldDefinition{"X1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Y1",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"X2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Y2",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PasteSegments", {
        }, {
            {"pt",{"PasteSegment"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PatternInternalConnection", {
        }, {
        }, {}, {}};
        row.references.push_back({"Pad1", {"LibraryPad"}, "Pattern", false, {}, validate_internal_pad});
        row.computed.push_back({"X", Calculation::reference_ordinal, "Pad1", "Index", 1, std::int64_t{-1}});
        row.computed.push_back({"UnresolvedX", Calculation::reference_selector, "Pad1", "Index", 0, Null{}});
        row.references.push_back({"Pad2", {"LibraryPad"}, "Pattern", false, {}, validate_internal_pad});
        row.computed.push_back({"Y", Calculation::reference_ordinal, "Pad2", "Index", 1, std::int64_t{-1}});
        row.computed.push_back({"UnresolvedY", Calculation::reference_selector, "Pad2", "Index", 0, Null{}});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PatternLocalGroup", {
            FieldDefinition{"Enabled",FieldKind::boolean,true,false,{},std::nullopt,std::nullopt,{},Value{true},"",{},UnitCondition::always,""},
        }, {
        }, {}, {}};
        row.computed.push_back({"Id", Calculation::ordinal, {}, {}, 0, Null{}});
        row.computed.push_back({"X", Calculation::function, {}, {}, 0, Null{}, group_coordinate});
        row.computed.push_back({"Y", Calculation::function, {}, {}, 0, Null{}, group_coordinate});
        row.reference_inputs = {"Enabled"};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PatternLocalGroups", {
        }, {
            {"pt",{"PatternLocalGroup"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Point", {
            FieldDefinition{"X",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
            FieldDefinition{"Y",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"shared length",{},UnitCondition::always,""},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Points", {
        }, {
            {"pt",{"Point"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PossibleName", {
            FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PossibleNames", {
        }, {
            {"PossibleName",{"PossibleName"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Prices", {
        }, {
            {"Quote",{"Quote"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Quote", {
            FieldDefinition{"Quantity",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,""},
            FieldDefinition{"Price",FieldKind::number,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"currency",{},UnitCondition::always,"Unit price in the supplier currency."},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Suppliers", {
            FieldDefinition{"PartNumber",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"Manufacturer",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"Pattern",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"Supplier",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"SourceLocator",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"Currency",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,""},
            FieldDefinition{"MainSupplier",FieldKind::boolean,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,""},
        }, {
            {"Prices",{"Prices"},0,1},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TextLine", {
            FieldDefinition{"Text",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Literal text, or calculated content while bound to a component field."},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"TextLines", {
        }, {
            {"pt",{"TextLine"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"UserField", {
            FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"User-visible field name."},
            FieldDefinition{"Value",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{}},"",{},UnitCondition::always,"Field text or link."},
            FieldDefinition{"Type",FieldKind::integer,true,false,{},std::nullopt,std::nullopt,{},Value{std::int64_t{0}},"",{},UnitCondition::always,"0 Text, 1 Link."},
        }, {
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"UserFields", {
        }, {
            {"UserField",{"UserField"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    return records;
}
std::vector<RecordDefinition> pattern_definitions() {
    auto records = catalogue_definitions();
    for (auto& row : classification_definitions("Pattern")) records.push_back(std::move(row));
    for (auto& row : footprint_library_definitions(footprint_group_coordinate)) records.push_back(std::move(row));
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
            FieldDefinition{"Value",FieldKind::text,false,false,{},std::nullopt,std::nullopt,{},std::nullopt,"",{},UnitCondition::always,"Default value of this unplaced pattern."},
            FieldDefinition{"Verification",FieldKind::tuple,true,false,{},FieldKind::boolean,std::uint32_t{4},{},Value{Tuple{Value{false},Value{false},Value{false},Value{false}}},"",{},UnitCondition::always,"Four saved pattern verification states."},
        }, {
            {"Pattern_CategoryTypes",{"LibraryClassifications"},0,1},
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
            {"Suppliers",{"Suppliers"},0,1},
        }, {}, {}};
        row.computed.push_back({"PadTerminalCount", Calculation::child_count, "PadTerminal", {}, 0, Null{}});
        bind_category_selection(row, "Pattern_CategoryIndex", "Pattern_CategoryName");
        row.computed.push_back({"Width", Calculation::function, {}, {}, 0, Null{}, footprint_body_size});
        row.computed.push_back({"Height", Calculation::function, {}, {}, 0, Null{}, footprint_body_size});
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PatternDocument", {
        }, {
            {"Library",{"PatternLibrary"},1,1},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"PatternLibrary", {
            FieldDefinition{"Name",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(76),char16_t(105),char16_t(98),char16_t(114),char16_t(97),char16_t(114),char16_t(121)}},"",{},UnitCondition::always,""},
            FieldDefinition{"Hint",FieldKind::text,true,false,{},std::nullopt,std::nullopt,{},Value{std::u16string{char16_t(85),char16_t(110),char16_t(116),char16_t(105),char16_t(116),char16_t(108),char16_t(101),char16_t(100),char16_t(32),char16_t(76),char16_t(105),char16_t(98),char16_t(114),char16_t(97),char16_t(114),char16_t(121)}},"",{},UnitCondition::always,""},
        }, {
            {"Categories",{"Categories"},0,1},
            {"Patterns",{"Patterns"},0,1},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    {
        RecordDefinition row{"Patterns", {
        }, {
            {"Pattern",{"Pattern"},0,std::nullopt},
        }, {}, {}};
        records.push_back(std::move(row));
    }
    return records;
}
RecordInit default_library() {
    return RecordInit{"PatternDocument", {}, {{"Library", RecordInit{"PatternLibrary", {{"Name", Value{std::u16string{char16_t(76),char16_t(105),char16_t(98),char16_t(114),char16_t(97),char16_t(114),char16_t(121)}}},{"Hint", Value{std::u16string{char16_t(85),char16_t(110),char16_t(116),char16_t(105),char16_t(116),char16_t(108),char16_t(101),char16_t(100),char16_t(32),char16_t(76),char16_t(105),char16_t(98),char16_t(114),char16_t(97),char16_t(114),char16_t(121)}}}}, {{"Categories", RecordInit{"Categories", {}, {}}},{"Patterns", RecordInit{"Patterns", {}, {}}}}}}}};
}
RecordInit default_pattern() {
    return RecordInit{"Pattern", {{"Type", Value{std::int64_t{0}}},{"VariableParameter1", Value{false}},{"VariableParameter2", Value{false}},{"VariableParameter3", Value{false}},{"VariableParameter4", Value{false}},{"VariableParameter5", Value{false}},{"Number1", Value{std::int64_t{0}}},{"Number2", Value{std::int64_t{0}}},{"Spacing1", Value{std::int64_t{0}}},{"Spacing2", Value{std::int64_t{0}}},{"Spacing3", Value{std::int64_t{0}}},{"LockProperties", Value{false}},{"PatternOrientation", Value{std::int64_t{0}}},{"OriginCross", Value{true}},{"OriginCircle", Value{true}},{"OriginCommon", Value{std::int64_t{1}}},{"OriginCourtyard", Value{std::int64_t{0}}},{"Name_Description", Value{std::u16string{}}},{"Name_Unique", Value{std::u16string{}}},{"RecoveryCode", Value{std::u16string{}}},{"RecoveryCode_Generator", Value{true}},{"RecoveryCode_Model", Value{true}},{"Pattern_Manufacturer", Value{std::u16string{}}},{"PadCorner", Value{std::int64_t{0}}},{"PadShape_X", Value{std::int64_t{0}}},{"PadShape_Y", Value{std::int64_t{0}}},{"PadWidth", Value{std::int64_t{0}}},{"PadHeight", Value{std::int64_t{0}}},{"PadShape", Value{std::int64_t{0}}},{"SurfacePad", Value{false}},{"PadHole", Value{std::int64_t{0}}},{"PadHoleH", Value{std::int64_t{0}}},{"PadHoleType", Value{std::int64_t{0}}},{"TopMask_State", Value{std::int64_t{0}}},{"BotMask_State", Value{std::int64_t{0}}},{"TopPaste_State", Value{std::int64_t{0}}},{"BotPaste_State", Value{std::int64_t{0}}},{"CustomSwell_New", Value{std::int64_t{-1000}}},{"CustomShrink_New", Value{std::int64_t{-1000}}},{"PadMask_Percent", Value{std::int64_t{50}}},{"PadMask_EdgeGap", Value{0x1.ccccccccccccdp-1}},{"PadMask_SegmentGap", Value{0x1.3333333333333p-1}},{"PadMask_SegmentSide", Value{std::int64_t{3}}},{"OriginX", Value{std::int64_t{0}}},{"OriginY", Value{std::int64_t{0}}},{"Mounting", Value{std::int64_t{-1}}},{"Sided", Value{false}},{"Name", Value{std::u16string{}}},{"Verification", Value{Tuple{Value{false},Value{false},Value{false},Value{false}}}}}, {{"InternalConnections", RecordInit{"InternalConnections", {}, {}}},{"UserFields", RecordInit{"UserFields", {}, {}}},{"PadPoints", RecordInit{"Points", {}, {}}},{"Pattern_Groups", RecordInit{"PatternLocalGroups", {}, {}}},{"PadMask_TopSegments", RecordInit{"PasteSegments", {}, {}}},{"PadMask_BotSegments", RecordInit{"PasteSegments", {}, {}}},{"Dimensions", RecordInit{"LibraryDimensions", {}, {}}},{"PossibleNames", RecordInit{"PossibleNames", {}, {}}},{"Pattern_CategoryTypes", RecordInit{"LibraryClassifications", {}, {}}},{"Pads", RecordInit{"LibraryPads", {}, {}}},{"Shapes", RecordInit{"LibraryPatternDrawings", {}, {}}},{"Holes", RecordInit{"LibraryHoles", {}, {}}},{"Model3D", RecordInit{"Model3D", {{"Model3DFile", Value{std::u16string{}}},{"Model3DFile_Variable", Value{std::u16string{}}},{"Mirror", Value{false}},{"NoSearch", Value{false}},{"Units", Value{std::int64_t{0}}},{"IPC_XOff", Value{std::int64_t{0}}},{"IPC_YOff", Value{std::int64_t{0}}},{"AutoHeight", Value{std::int64_t{0}}},{"AutoColor", Value{std::int64_t{4934475}}},{"Type", Value{std::int64_t{0}}},{"KeepPins", Value{false}}}, {{"Offset", RecordInit{"ModelOffset", {{"X", Value{std::int64_t{0}}},{"Y", Value{std::int64_t{0}}},{"Z", Value{std::int64_t{0}}}}, {}}},{"Rotate", RecordInit{"ModelRotate", {{"X", Value{std::int64_t{0}}},{"Y", Value{std::int64_t{0}}},{"Z", Value{std::int64_t{0}}}}, {}}},{"Zoom", RecordInit{"ModelZoom", {{"X", Value{std::int64_t{1}}},{"Y", Value{std::int64_t{1}}},{"Z", Value{std::int64_t{1}}}}, {}}}}}}}};
}
RecordInit default_pad() {
    return RecordInit{"LibraryPad", {{"Locked", Value{false}},{"Sided", Value{false}},{"DisableTopMask", Value{std::int64_t{0}}},{"DisableBottomMask", Value{std::int64_t{0}}},{"DisableTopPaste", Value{std::int64_t{0}}},{"DisableBottomPaste", Value{std::int64_t{0}}},{"CustomSwell_New", Value{std::int64_t{-1000}}},{"CustomShrink_New", Value{std::int64_t{-1000}}},{"PadHole", Value{std::int64_t{0}}},{"PadHoleH", Value{std::int64_t{0}}},{"PadHoleType", Value{std::int64_t{0}}},{"SurfacePad", Value{false}},{"PadShape_New", Value{std::int64_t{0}}},{"PadAngle", Value{std::int64_t{0}}},{"PadShape_X", Value{std::int64_t{0}}},{"PadShape_Y", Value{std::int64_t{0}}},{"PadCorner", Value{std::int64_t{0}}},{"PadWidth_New", Value{std::int64_t{0}}},{"PadHeight_New", Value{std::int64_t{0}}},{"Standard", Value{false}},{"PadMask_Percent", Value{std::int64_t{50}}},{"PadMask_EdgeGap", Value{0x1.ccccccccccccdp-1}},{"PadMask_SegmentGap", Value{0x1.3333333333333p-1}},{"PadMask_SegmentSide", Value{std::int64_t{3}}},{"StringNumber", Value{std::u16string{}}},{"Name", Value{std::u16string{}}},{"X", Value{std::int64_t{0}}},{"Y", Value{std::int64_t{0}}}}, {{"PadPoints_New", RecordInit{"Points", {}, {}}},{"PadMask_TopSegments", RecordInit{"PasteSegments", {}, {}}},{"PadMask_BotSegments", RecordInit{"PasteSegments", {}, {}}}}};
}
RecordInit default_drawing() {
    return RecordInit{"LibraryPatternDrawing", {{"Type", Value{std::int64_t{1}}},{"Locked", Value{false}},{"Layer", Value{std::int64_t{0}}},{"Width", Value{0x1.3333333333333p-2}},{"AllLayers", Value{false}}}, {{"TextLine", RecordInit{"TextLines", {}, {}}},{"Points_New", RecordInit{"Points", {}, {}}}}};
}
RecordInit default_text_drawing() {
    return RecordInit{"LibraryPatternDrawing", {{"Type", Value{std::int64_t{7}}},{"Locked", Value{false}},{"Layer", Value{std::int64_t{0}}},{"FontName", Value{std::u16string{}}},{"VectorFont", Value{true}},{"FontSize", Value{std::int64_t{6}}},{"FontScale", Value{std::int64_t{1}}},{"FontWidth", Value{std::int64_t{-1}}},{"FontMono", Value{false}},{"TextShow", Value{std::int64_t{0}}},{"TextAngle", Value{std::int64_t{0}}},{"TextHorz", Value{std::int64_t{0}}},{"TextVert", Value{std::int64_t{0}}},{"TextAlign", Value{std::int64_t{0}}},{"LineSpacing", Value{0x1.3333333333333p+0}},{"AllLayers", Value{false}}}, {{"TextLine", RecordInit{"TextLines", {}, {}}},{"Points_New", RecordInit{"Points", {}, {}}}}};
}
RecordInit default_group() {
    return RecordInit{"PatternLocalGroup", {{"Enabled", Value{true}}}, {}};
}
RecordInit default_internal_connection() {
    return RecordInit{"PatternInternalConnection", {}, {}};
}
RecordInit default_dimension() {
    return RecordInit{"LibraryDimension", {{"Enabled", Value{true}},{"Locked", Value{false}},{"Type", Value{std::int64_t{0}}},{"Layer", Value{std::int64_t{0}}},{"X1", Value{0x0.0p+0}},{"Y1", Value{-0x0.0p+0}},{"X2", Value{0x0.0p+0}},{"Y2", Value{-0x0.0p+0}},{"XD", Value{0x0.0p+0}},{"YD", Value{-0x0.0p+0}},{"ArrowSize", Value{0x0.0p+0}},{"Units", Value{std::int64_t{0}}},{"VectorFont", Value{true}},{"FontName", Value{std::u16string{}}},{"FontSize", Value{std::int64_t{6}}},{"FontScale", Value{std::int64_t{1}}},{"FontWidth", Value{std::int64_t{-1}}},{"ShowUnits", Value{true}},{"Angle", Value{std::int64_t{0}}},{"ExternalRadius", Value{std::int64_t{0}}},{"PointerMode", Value{std::int64_t{0}}},{"PointerText", Value{std::u16string{}}},{"FontMono", Value{false}},{"Anchor1", Null{}},{"Anchor2", Null{}}}, {}};
}
