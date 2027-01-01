# PCB model reference

Generated from `pcb_schema()`. Use this as a lookup reference; start with the
[getting started](GETTING_STARTED.md), [API reference](API.md) and [model guide](MODEL.md).

Normal DIP, PCB ASC and DIPXML imports share these definitions. Record type names
identify schemas; owned-child names are the names used in paths. Fields hold
values, while children hold records or ordered collections. Tuple members are
named below their field. Calculated and forwarded fields are listed separately.

The main hierarchy is `/Board/{Components,Nets,NetClasses,DifferentialPairs,
CopperPours,Shapes,Tables,Groups,Layers,CacheLib}`. Components own their physical
patterns and pads; nets own pad membership and routed traces. The cache owns
unplaced symbol and footprint definitions. Layer, class and pad selections use
managed identities.

Supplied pour fill and check results remain editable data. Editing a boundary
does not calculate fill, and editing geometry does not rerun checks or routing.

Shared lengths use three units per millimetre. Unspecified units and enum
meanings are left unspecified rather than inferred from field names. Descriptions
list established enum meanings; other typed compatibility values remain valid.
Component Angle uses radians. Other angle domains remain separate; PCB placement
does not use the schematic quarter-turn rule.

`Required` concerns field presence. An absent field and a present `None` are distinct.
A listed default is an adapter or construction fallback. Constructors can also
supply initial authoring choices. A dash indicates that the schema supplies no fallback.
Calculated fields derive their value when read.
Assignments to stored fields and writable views remain subject to their constraints.

Child cardinalities permit incremental construction. Writers enforce complete
destination requirements. Collection order determines calculated positions.
In-memory `uid` identifies a record during editing. Resolved links use target identity.
Unresolved keys and compatibility values remain explicit data until resolved.

For relationship ownership, scope, lifecycle and validation see the
[model guide](MODEL.md#ownership-and-relationships).

## Record index

[BlindPadLayers](#blindpadlayers) · [Board](#board) · [CacheLibrary](#cachelibrary) · [CachedPart](#cachedpart) · [CatalogCategory](#catalogcategory) · [CatalogSubtype](#catalogsubtype) · [CatalogType](#catalogtype) · [Categories](#categories) · [CategoryType](#categorytype) · [Cell](#cell) · [Classifications](#classifications) · [ColumnWidth](#columnwidth) · [ColumnWidths](#columnwidths) · [ComponentUserField](#componentuserfield) · [ComponentUserFields](#componentuserfields) · [DesignCacheLink](#designcachelink) · [DesignCacheLinks](#designcachelinks) · [HiddenPadLayers](#hiddenpadlayers) · [Hole](#hole) · [LibraryDefinition](#librarydefinition) · [LibraryDimension](#librarydimension) · [LibraryDimensions](#librarydimensions) · [LibraryHole](#libraryhole) · [LibraryHoles](#libraryholes) · [LibraryInternalConnections](#libraryinternalconnections) · [LibraryPad](#librarypad) · [LibraryPads](#librarypads) · [LibraryPath](#librarypath) · [LibraryPatternDrawing](#librarypatterndrawing) · [LibraryPatternDrawings](#librarypatterndrawings) · [LibraryPin](#librarypin) · [LibraryPins](#librarypins) · [LibrarySlot](#libraryslot) · [LibrarySubfolder](#librarysubfolder) · [LibrarySymbolDrawing](#librarysymboldrawing) · [LibrarySymbolDrawings](#librarysymboldrawings) · [Model3D](#model3d) · [ModelBody](#modelbody) · [ModelLine](#modelline) · [ModelOffset](#modeloffset) · [ModelRotate](#modelrotate) · [ModelZoom](#modelzoom) · [PadStyle](#padstyle) · [PadStyles](#padstyles) · [PadTerminal](#padterminal) · [PadThermals](#padthermals) · [PasteSegment](#pastesegment) · [PasteSegments](#pastesegments) · [Pattern](#pattern) · [Patterns](#patterns) · [PcbAllowedVia](#pcballowedvia) · [PcbAllowedVias](#pcballowedvias) · [PcbAssemblyExclusion](#pcbassemblyexclusion) · [PcbAssemblyExclusions](#pcbassemblyexclusions) · [PcbAssemblyVariant](#pcbassemblyvariant) · [PcbAssemblyVariants](#pcbassemblyvariants) · [PcbBoardDrawing](#pcbboarddrawing) · [PcbBoardDrawings](#pcbboarddrawings) · [PcbBorderZones](#pcbborderzones) · [PcbClassClearance](#pcbclassclearance) · [PcbClassClearanceDetails](#pcbclassclearancedetails) · [PcbClassClearances](#pcbclassclearances) · [PcbClassLayerProperties](#pcbclasslayerproperties) · [PcbClassLayerProperty](#pcbclasslayerproperty) · [PcbClassLengthResults](#pcbclasslengthresults) · [PcbComponent](#pcbcomponent) · [PcbComponents](#pcbcomponents) · [PcbConnectivityCheck](#pcbconnectivitycheck) · [PcbCopperLayer](#pcbcopperlayer) · [PcbCopperLayers](#pcbcopperlayers) · [PcbCopperPour](#pcbcopperpour) · [PcbCopperPours](#pcbcopperpours) · [PcbDesignError](#pcbdesignerror) · [PcbDesignErrors](#pcbdesignerrors) · [PcbDesignRules](#pcbdesignrules) · [PcbDifferentialPair](#pcbdifferentialpair) · [PcbDifferentialPairs](#pcbdifferentialpairs) · [PcbDimension](#pcbdimension) · [PcbDimensions](#pcbdimensions) · [PcbDocument](#pcbdocument) · [PcbDrcClearanceDetails](#pcbdrcclearancedetails) · [PcbDrcLayerClearance](#pcbdrclayerclearance) · [PcbDrcLayerClearances](#pcbdrclayerclearances) · [PcbDrcLayerSize](#pcbdrclayersize) · [PcbDrcLayerSizes](#pcbdrclayersizes) · [PcbErrorLayer](#pcberrorlayer) · [PcbErrorLayers](#pcberrorlayers) · [PcbFillLine](#pcbfillline) · [PcbFillLines](#pcbfilllines) · [PcbFillPolygon](#pcbfillpolygon) · [PcbFillPolygons](#pcbfillpolygons) · [PcbGlobalUserField](#pcbglobaluserfield) · [PcbGlobalUserFields](#pcbglobaluserfields) · [PcbGroup](#pcbgroup) · [PcbGroups](#pcbgroups) · [PcbHoles](#pcbholes) · [PcbInternalConnectionDefinition](#pcbinternalconnectiondefinition) · [PcbInternalConnectionDefinitions](#pcbinternalconnectiondefinitions) · [PcbInternalConnectionPolicies](#pcbinternalconnectionpolicies) · [PcbInternalConnectionPolicy](#pcbinternalconnectionpolicy) · [PcbLayerClearance](#pcblayerclearance) · [PcbLayerClearances](#pcblayerclearances) · [PcbLayerMaterial](#pcblayermaterial) · [PcbLayerPanel](#pcblayerpanel) · [PcbLayerStackItem](#pcblayerstackitem) · [PcbLayerStackItems](#pcblayerstackitems) · [PcbLengthConnection](#pcblengthconnection) · [PcbLengthConnections](#pcblengthconnections) · [PcbLengthRule](#pcblengthrule) · [PcbLengthRules](#pcblengthrules) · [PcbLocalGroup](#pcblocalgroup) · [PcbLocalGroups](#pcblocalgroups) · [PcbNegativePoints](#pcbnegativepoints) · [PcbNegativeTraces](#pcbnegativetraces) · [PcbNet](#pcbnet) · [PcbNetClass](#pcbnetclass) · [PcbNetClasses](#pcbnetclasses) · [PcbNetMember](#pcbnetmember) · [PcbNetMembers](#pcbnetmembers) · [PcbNets](#pcbnets) · [PcbNonSignalLayer](#pcbnonsignallayer) · [PcbNonSignalLayers](#pcbnonsignallayers) · [PcbOutlinePoint](#pcboutlinepoint) · [PcbOutlinePoints](#pcboutlinepoints) · [PcbPad](#pcbpad) · [PcbPadLayer](#pcbpadlayer) · [PcbPadThermal](#pcbpadthermal) · [PcbPads](#pcbpads) · [PcbPairCenter](#pcbpaircenter) · [PcbPairCenters](#pcbpaircenters) · [PcbPairSegment](#pcbpairsegment) · [PcbPairSegments](#pcbpairsegments) · [PcbPairSidePoint](#pcbpairsidepoint) · [PcbPairedPad](#pcbpairedpad) · [PcbPairedPads](#pcbpairedpads) · [PcbPanel](#pcbpanel) · [PcbPanelTabPosition](#pcbpaneltabposition) · [PcbPanelTabPositions](#pcbpaneltabpositions) · [PcbPattern](#pcbpattern) · [PcbPatternDimension](#pcbpatterndimension) · [PcbPatternDimensions](#pcbpatterndimensions) · [PcbPatternDrawing](#pcbpatterndrawing) · [PcbPatternDrawings](#pcbpatterndrawings) · [PcbPositivePoints](#pcbpositivepoints) · [PcbPositiveTraces](#pcbpositivetraces) · [PcbPourFill](#pcbpourfill) · [PcbPourRegion](#pcbpourregion) · [PcbPourRegions](#pcbpourregions) · [PcbRatline](#pcbratline) · [PcbRatlines](#pcbratlines) · [PcbRemovedDifferentialPair](#pcbremoveddifferentialpair) · [PcbRemovedDifferentialPairs](#pcbremoveddifferentialpairs) · [PcbRouteLayer](#pcbroutelayer) · [PcbRouteLayers](#pcbroutelayers) · [PcbRoutingSettings](#pcbroutingsettings) · [PcbSeparateTrace](#pcbseparatetrace) · [PcbSettings](#pcbsettings) · [PcbSheetSettings](#pcbsheetsettings) · [PcbSpokeLine](#pcbspokeline) · [PcbSpokeLines](#pcbspokelines) · [PcbTable](#pcbtable) · [PcbTableComponentRow](#pcbtablecomponentrow) · [PcbTableComponentRows](#pcbtablecomponentrows) · [PcbTableRowComponent](#pcbtablerowcomponent) · [PcbTableUpdate](#pcbtableupdate) · [PcbTableUpdateColumn](#pcbtableupdatecolumn) · [PcbTableUpdateColumns](#pcbtableupdatecolumns) · [PcbTables](#pcbtables) · [PcbTeardrop](#pcbteardrop) · [PcbTeardrops](#pcbteardrops) · [PcbTitleBlock](#pcbtitleblock) · [PcbTitleBlocks](#pcbtitleblocks) · [PcbTitleCell](#pcbtitlecell) · [PcbTitleCells](#pcbtitlecells) · [PcbTitleFields](#pcbtitlefields) · [PcbTrace](#pcbtrace) · [PcbTracePoint](#pcbtracepoint) · [PcbTracePoints](#pcbtracepoints) · [PcbTraceTeardrop](#pcbtraceteardrop) · [PcbTraceTeardrops](#pcbtraceteardrops) · [PcbTraces](#pcbtraces) · [PcbUserField](#pcbuserfield) · [PcbUserFields](#pcbuserfields) · [PcbVectorPicture](#pcbvectorpicture) · [PcbVectorPoint](#pcbvectorpoint) · [PcbVectorPoints](#pcbvectorpoints) · [PcbVectorPolygon](#pcbvectorpolygon) · [PcbVectorPolygons](#pcbvectorpolygons) · [PcbViaStyle](#pcbviastyle) · [PcbViaStyles](#pcbviastyles) · [Point](#point) · [Points](#points) · [PossibleName](#possiblename) · [PossibleNames](#possiblenames) · [Prices](#prices) · [ProjectFolders](#projectfolders) · [ProjectLibraries](#projectlibraries) · [Quote](#quote) · [RowHeight](#rowheight) · [RowHeights](#rowheights) · [SchematicHierarchyBlock](#schematichierarchyblock) · [SchematicHierarchyBlocks](#schematichierarchyblocks) · [SchematicHierarchyPath](#schematichierarchypath) · [SchematicHierarchyPathItem](#schematichierarchypathitem) · [SchematicHierarchySheet](#schematichierarchysheet) · [SchematicHierarchySheets](#schematichierarchysheets) · [Slots](#slots) · [Subfolders](#subfolders) · [Suppliers](#suppliers) · [TableCells](#tablecells) · [TeardropParameters](#teardropparameters) · [TextLine](#textline) · [TextLines](#textlines) · [TitleField](#titlefield) · [UserField](#userfield) · [UserFields](#userfields)

## BlindPadLayers

| Child | Record type | Count |
| --- | --- | --- |
| Item | [PcbPadLayer](#pcbpadlayer) | 0..many |

## Board

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| RefDes_Global_SilkShow | integer | no | no | — | — | stored |
| RefDes_Global_SilkAlign | integer | no | no | — | — | stored |
| RefDes_Global_AssyShow | integer | no | no | — | — | stored |
| RefDes_Global_AssyAlign | integer | no | no | — | — | stored |
| Name_Global_SilkShow | integer | no | no | — | — | stored |
| Name_Global_SilkAlign | integer | no | no | — | — | stored |
| Name_Global_AssyShow | integer | no | no | — | — | stored |
| Name_Global_AssyAlign | integer | no | no | — | — | stored |
| Value_Global_SilkShow | integer | no | no | — | — | stored |
| Value_Global_SilkAlign | integer | no | no | — | — | stored |
| Value_Global_AssyShow | integer | no | no | — | — | stored |
| Value_Global_AssyAlign | integer | no | no | — | — | stored |
| Pattern_Global_SilkShow | integer | no | no | — | — | stored |
| Pattern_Global_SilkAlign | integer | no | no | — | — | stored |
| Pattern_Global_AssyShow | integer | no | no | — | — | stored |
| Pattern_Global_AssyAlign | integer | no | no | — | — | stored |
| Manufacturer_Global_SilkShow | integer | no | no | — | — | stored |
| Manufacturer_Global_SilkAlign | integer | no | no | — | — | stored |
| Manufacturer_Global_AssyShow | integer | no | no | — | — | stored |
| Manufacturer_Global_AssyAlign | integer | no | no | — | — | stored |
| Datasheet_Global_SilkShow | integer | no | no | — | — | stored |
| Datasheet_Global_SilkAlign | integer | no | no | — | — | stored |
| Datasheet_Global_AssyShow | integer | no | no | — | — | stored |
| Datasheet_Global_AssyAlign | integer | no | no | — | — | stored |
| RelSchem | text | no | no | — | — | stored |
| RelSchem_Variable | text | no | no | — | — | stored |
| ProjectDir | text | no | no | — | — | stored |
| CompFontName | text | no | no | — | — | stored |
| UserField1 | text | no | no | — | — | stored |
| UserField2 | text | no | no | — | — | stored |
| ProjectLibs_Name | text | no | no | — | — | stored |
| Locked | boolean | no | no | — | — | stored |
| Toplock | boolean | no | no | — | — | stored |
| Bottomlock | boolean | no | no | — | — | stored |
| PanelExclude | boolean | no | no | — | — | stored |
| RailShow | boolean | no | no | — | — | stored |
| PatternFontVector | boolean | no | no | — | — | stored |
| AssyObjSilk | boolean | no | no | — | — | stored |
| AssyObjBorders | boolean | no | no | — | — | stored |
| AssyObjMarking | boolean | no | no | — | — | stored |
| AssyObjBoard | boolean | no | no | — | — | stored |
| AssyObjPads | boolean | no | no | — | — | stored |
| CompRotate | boolean | no | no | — | — | stored |
| LockNetStructure | boolean | no | no | — | — | stored |
| SchemNetClasses | boolean | no | no | — | — | stored |
| ProjectLibs_Sorted | boolean | no | no | — | — | stored |
| CompFontMono | boolean | no | no | `False` | — | stored |
| PanelX | integer | no | no | — | — | stored |
| PanelY | integer | no | no | — | — | stored |
| ProjectLibs_Type | integer | no | no | — | — | stored |
| ProjectLibs_Content | integer | no | no | — | — | stored |
| PanelDX | number | no | no | — | shared length | stored |
| PanelDY | number | no | no | — | shared length | stored |
| RailLeft | number | no | no | — | shared length | stored |
| RailRight | number | no | no | — | shared length | stored |
| RailTop | number | no | no | — | shared length | stored |
| RailBottom | number | no | no | — | shared length | stored |
| OriginX | number | no | no | — | shared length | stored |
| OriginY | number | no | no | — | shared length | stored |
| CompFontSize | number | no | no | — | font size | stored |
| PatternFontWidth | number | no | no | — | shared length | stored. Units apply only to nonnegative values. |
| PatternFontScale | number | no | no | — | ratio | stored |
| Enabled | boolean | no | no | `True` | — | stored |
| Selected | boolean | no | no | `False` | — | stored |
| ShieldGroup | integer | no | no | `-1` | — | stored |
| LayerStackName | text | no | no | `''` | — | stored |
| ClassToClass | boolean | no | no | `False` | — | stored |
| DefaultClass | reference | yes | yes | — | — | relationship to `PcbNetClass` |

| Calculated or forwarded field | Access |
| --- | --- |
| DesignCache_Count | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Points | [PcbOutlinePoints](#pcboutlinepoints) | 0..1 |
| Layers | [PcbCopperLayers](#pcbcopperlayers) | 0..1 |
| NonSignals | [PcbNonSignalLayers](#pcbnonsignallayers) | 0..1 |
| HierarchySheets | [SchematicHierarchySheets](#schematichierarchysheets) | 0..1 |
| ViaStyles | [PcbViaStyles](#pcbviastyles) | 0..1 |
| NetClasses | [PcbNetClasses](#pcbnetclasses) | 0..1 |
| ClassClearances | [PcbClassClearances](#pcbclassclearances) | 0..1 |
| Components | [PcbComponents](#pcbcomponents) | 1..1 |
| Nets | [PcbNets](#pcbnets) | 1..1 |
| Ratlines | [PcbRatlines](#pcbratlines) | 0..1 |
| Shapes | [PcbBoardDrawings](#pcbboarddrawings) | 0..1 |
| Groups | [PcbGroups](#pcbgroups) | 0..1 |
| SheetSettings | [PcbSheetSettings](#pcbsheetsettings) | 0..1 |
| Tables | [PcbTables](#pcbtables) | 0..1 |
| CopperPours | [PcbCopperPours](#pcbcopperpours) | 0..1 |
| Dimensions | [PcbDimensions](#pcbdimensions) | 0..1 |
| Settings | [PcbSettings](#pcbsettings) | 0..1 |
| DRC | [PcbDesignRules](#pcbdesignrules) | 0..1 |
| LastDRC | [PcbDesignRules](#pcbdesignrules) | 0..1 |
| ConnectivityCheck | [PcbConnectivityCheck](#pcbconnectivitycheck) | 0..1 |
| DesignErrors | [PcbDesignErrors](#pcbdesignerrors) | 0..1 |
| ProjectLibs_Folders | [ProjectFolders](#projectfolders) | 0..1 |
| ProjectLibs_Libs | [ProjectLibraries](#projectlibraries) | 0..1 |
| DesignCache_Links | [DesignCacheLinks](#designcachelinks) | 0..1 |
| CacheLib | [CacheLibrary](#cachelibrary) | 0..1 |
| DifferentialPairs | [PcbDifferentialPairs](#pcbdifferentialpairs) | 0..1 |
| RemovedDifferentialPairs | [PcbRemovedDifferentialPairs](#pcbremoveddifferentialpairs) | 0..1 |
| LayerStackItems | [PcbLayerStackItems](#pcblayerstackitems) | 0..1 |
| MainLengthRule | [PcbLengthRule](#pcblengthrule) | 0..1 |
| LengthRules | [PcbLengthRules](#pcblengthrules) | 0..1 |
| Userfields_Global | [PcbGlobalUserFields](#pcbglobaluserfields) | 0..1 |
| AssemblyVariants | [PcbAssemblyVariants](#pcbassemblyvariants) | 0..1 |
| Panel | [PcbPanel](#pcbpanel) | 0..1 |

## CacheLibrary

| Child | Record type | Count |
| --- | --- | --- |
| Categories | [Categories](#categories) | 0..1 |
| PatternCategories | [Categories](#categories) | 0..1 |
| Subfolders | [Subfolders](#subfolders) | 0..1 |
| Slots | [Slots](#slots) | 0..1 |
| Patterns | [Patterns](#patterns) | 0..1 |
| PadStyles | [PadStyles](#padstyles) | 0..1 |

## CachedPart

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | — | — | stored |
| PartType | integer | yes | no | — | — | stored |
| PartName | text | yes | no | — | — | stored |
| ShowNumbers | integer | yes | no | — | — | stored |
| Type | integer | yes | no | — | — | stored |
| Number1 | integer | yes | no | — | — | stored |
| Number2 | integer | yes | no | — | — | stored |
| Width | number | yes | no | — | shared length | stored |
| Height | number | yes | no | — | shared length | stored |
| Value | text | no | no | `''` | — | stored |
| LockProperties | boolean | yes | no | — | — | stored |
| Origin_X | number | yes | no | — | shared length | stored |
| Origin_Y | number | yes | no | — | shared length | stored |
| ModelType | integer | yes | no | — | — | stored |
| ModelString | text | yes | no | — | — | stored |
| SubfolderIndex | integer | yes | no | — | — | stored |
| Manufacturer | text | no | no | `''` | — | stored |
| Component_CategoryName | text | yes | no | — | — | stored |
| Component_CategoryIndex | integer | yes | no | — | — | stored |
| Datasheet | text | no | no | — | — | stored |
| Name | text | yes | no | `''` | — | stored |
| RefDes | text | yes | no | `''` | — | stored |
| Verification | tuple | yes | no | `(False, False, False, False, False, False, False)` | — | stored. Seven compatibility verification states in their established order. |
| ↳ items | boolean | — | — | — | — | 7 items |

| Child | Record type | Count |
| --- | --- | --- |
| Component_CategoryTypes | [Classifications](#classifications) | 0..1 |
| Pins | [LibraryPins](#librarypins) | 0..1 |
| Shapes | [LibrarySymbolDrawings](#librarysymboldrawings) | 0..1 |
| UserFields | [ComponentUserFields](#componentuserfields) | 0..1 |
| Groups | [PcbLocalGroups](#pcblocalgroups) | 0..1 |
| ModelBody | [ModelBody](#modelbody) | 0..1 |
| Suppliers | [Suppliers](#suppliers) | 0..1 |

## CatalogCategory

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |
| Index | integer | yes | no | `-1` | — | stored. Declared catalog key; independent of collection position. |

| Child | Record type | Count |
| --- | --- | --- |
| Type | [CatalogType](#catalogtype) | 0..many |

## CatalogSubtype

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |
| Index | integer | yes | no | `-1` | — | stored. Declared catalog key; independent of collection position. |

## CatalogType

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |
| Index | integer | yes | no | `-1` | — | stored. Declared catalog key; independent of collection position. |

| Child | Record type | Count |
| --- | --- | --- |
| Subtype | [CatalogSubtype](#catalogsubtype) | 0..many |

## Categories

| Child | Record type | Count |
| --- | --- | --- |
| Category | [CatalogCategory](#catalogcategory) | 0..many |

## CategoryType

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Type | text | yes | no | `''` | — | stored. Classification type name. |
| SubType | text | yes | no | `''` | — | stored. Classification subtype name. |
| TypeIndex | integer | yes | no | `-1` | — | stored. Declared type key. |
| SubTypeIndex | integer | yes | no | `-1` | — | stored. Declared subtype key. |

## Cell

A table cell with authored bounds and derived grid position.

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| FOrientation | boolean | yes | no | — | — | stored |
| FontSize | number | yes | no | — | font size | stored |
| FontType | integer | yes | no | — | — | stored |
| Align | integer | yes | no | — | — | stored |
| FontColor | integer | yes | no | — | — | stored |
| Text | text | yes | no | — | — | stored |
| FontName | text | yes | no | — | — | stored |
| VectorFont | boolean | yes | no | — | — | stored |
| FontWidth | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| FontScale | number | yes | no | — | ratio | stored |
| LineSpacing | number | yes | no | — | ratio | stored |
| FontMono | boolean | no | no | `False` | — | stored |
| X1 | number | yes | no | `0` | shared length | stored |
| Y1 | number | yes | no | `0` | shared length | stored |
| X2 | number | yes | no | `0` | shared length | stored |
| Y2 | number | yes | no | `0` | shared length | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| Column | read-only |
| Row | read-only |

## Classifications

| Child | Record type | Count |
| --- | --- | --- |
| CategoryType | [CategoryType](#categorytype) | 0..many |

## ColumnWidth

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Width | number | yes | no | `0` | shared length | stored |

## ColumnWidths

| Child | Record type | Count |
| --- | --- | --- |
| pt | [ColumnWidth](#columnwidth) | 0..many |

## ComponentUserField

Component user text/link and its label display and placement.

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored. User-visible field name. |
| Value | text | yes | no | `''` | — | stored. Field text or link. |
| Type | integer | yes | no | `0` | — | stored. 0 Text, 1 Link. |
| Show | integer | yes | no | `0` | — | stored. Display choice: 0 Common, 1 Show, 2 Hide. |
| Align | integer | yes | no | `0` | — | stored. 0 Common, 1 Center, 2 Top, 3 Bottom, 4 Left, 5 Right, 6 Corner, 7 Auto, 8 Position. |
| Horz | integer | yes | no | `0` | — | stored. Horizontal text alignment: 0 Center, 1 Right, -1 or 2 Left. |
| Vert | integer | yes | no | `0` | — | stored. Vertical text alignment: 0 Center, 1 Bottom, -1 or 2 Top. |
| X | number | yes | no | `0` | shared length | stored. Local horizontal offset. |
| Y | number | yes | no | `0` | shared length | stored. Local vertical offset. |
| Angle | number | yes | no | `0` | radians | stored. Local text angle. |

## ComponentUserFields

| Child | Record type | Count |
| --- | --- | --- |
| UserField | [ComponentUserField](#componentuserfield) | 0..many |

## DesignCacheLink

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Slot | integer or reference | yes | no | — | — | relationship to `LibrarySlot` |

| Calculated or forwarded field | Access |
| --- | --- |
| SlotIndex | writable view |

## DesignCacheLinks

| Child | Record type | Count |
| --- | --- | --- |
| Link | [DesignCacheLink](#designcachelink) | 0..many |

## HiddenPadLayers

| Child | Record type | Count |
| --- | --- | --- |
| Item | [PcbPadLayer](#pcbpadlayer) | 0..many |

## Hole

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | `False` | — | stored |
| Locked | boolean | yes | no | `False` | — | stored |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| Diam | number | yes | no | `0` | shared length | stored. Outer diameter. |
| HoleDiam | number | yes | no | `0` | shared length | stored. Drill diameter. |
| Group | integer | yes | no | `-1` | — | stored. Managed pattern-group index; -1 means no group. |

## LibraryDefinition

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Part | [CachedPart](#cachedpart) | 0..1 |
| Pattern | [Pattern](#pattern) | 0..1 |

## LibraryDimension

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | — | — | stored |
| Locked | boolean | yes | no | — | — | stored |
| Type | integer | yes | no | — | — | stored |
| Layer | integer | yes | no | — | — | stored |
| X1 | number | yes | no | — | shared length | stored |
| Y1 | number | yes | no | — | shared length | stored |
| X2 | number | yes | no | — | shared length | stored |
| Y2 | number | yes | no | — | shared length | stored |
| XD | number | yes | no | — | shared length | stored |
| YD | number | yes | no | — | shared length | stored |
| ArrowSize | number | yes | no | — | shared length | stored |
| Units | integer | yes | no | — | — | stored |
| VectorFont | boolean | yes | no | — | — | stored |
| FontName | text | yes | no | — | — | stored |
| FontSize | number | yes | no | — | font size | stored |
| FontScale | number | yes | no | — | ratio | stored |
| FontWidth | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| ShowUnits | boolean | yes | no | — | — | stored |
| Angle | number | yes | no | — | angle | stored |
| ExternalRadius | number | yes | no | — | selection | stored |
| PointerMode | integer | yes | no | — | — | stored |
| PointerText | text | yes | no | — | — | stored |
| FontMono | boolean | no | no | `False` | — | stored |
| Anchor1 | integer | yes | yes | `None` | — | stored. Fixed anchor on a physical attachment. Vertices have their own identity. |
| Anchor2 | integer | yes | yes | `None` | — | stored. Fixed anchor on a physical attachment. Vertices have their own identity. |
| Group | reference | yes | yes | — | — | relationship to `PcbLocalGroup` |
| Attachment1 | reference | yes | yes | — | — | relationship to `LibraryPad`, `LibraryHole`, `LibraryPatternDrawing`, `PadTerminal`, `Point` |
| AttachmentContainer1 | reference | yes | yes | — | — | relationship to `LibraryPad`, `LibraryPatternDrawing`, `PadTerminal` |
| Attachment2 | reference | yes | yes | — | — | relationship to `LibraryPad`, `LibraryHole`, `LibraryPatternDrawing`, `PadTerminal`, `Point` |
| AttachmentContainer2 | reference | yes | yes | — | — | relationship to `LibraryPad`, `LibraryPatternDrawing`, `PadTerminal` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| GroupId | read-only |
| UnresolvedGroupId | writable view |
| Connected1 | read-only |
| Object1 | read-only |
| SubObject1 | read-only |
| Point1 | read-only |
| Connected2 | read-only |
| Object2 | read-only |
| SubObject2 | read-only |
| Point2 | read-only |

## LibraryDimensions

| Child | Record type | Count |
| --- | --- | --- |
| Dimension | [LibraryDimension](#librarydimension) | 0..many |

## LibraryHole

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | `False` | — | stored |
| Locked | boolean | yes | no | `False` | — | stored |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| Diam | number | yes | no | `0` | shared length | stored. Outer diameter. |
| HoleDiam | number | yes | no | `0` | shared length | stored. Drill diameter. |
| Group | reference | yes | yes | — | — | relationship to `PcbLocalGroup` |

| Calculated or forwarded field | Access |
| --- | --- |
| GroupId | read-only |
| UnresolvedGroupId | writable view |

## LibraryHoles

| Child | Record type | Count |
| --- | --- | --- |
| Hole | [LibraryHole](#libraryhole) | 0..many |

## LibraryInternalConnections

| Child | Record type | Count |
| --- | --- | --- |
| IntCon | [PcbInternalConnectionDefinition](#pcbinternalconnectiondefinition) | 0..many |

## LibraryPad

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Locked | boolean | yes | no | — | — | stored |
| Sided | boolean | yes | no | — | — | stored |
| DisableTopMask | integer | yes | no | — | — | stored |
| DisableBottomMask | integer | yes | no | — | — | stored |
| DisableTopPaste | integer | yes | no | — | — | stored |
| DisableBottomPaste | integer | yes | no | — | — | stored |
| CustomSwell_New | number | yes | no | — | shared length | stored. Unit-independent selections are -1000. |
| CustomShrink_New | number | yes | no | — | shared length | stored. Unit-independent selections are -1000. |
| PadHole | number | yes | no | — | shared length | stored |
| PadHoleH | number | yes | no | — | shared length | stored |
| PadHoleType | integer | yes | no | — | — | stored |
| SurfacePad | boolean | yes | no | — | — | stored |
| PadShape_New | integer | yes | no | — | — | stored. Pad-shape code: 0 ellipse, 1 obround, 2 rectangle, 3 polygon, 4 D-shape, 5 unnamed, 20 fiducial; other numeric codes remain explicit. |
| PadAngle | number | yes | no | — | radians | stored |
| PadShape_X | number | yes | no | — | shared length | stored |
| PadShape_Y | number | yes | no | — | shared length | stored |
| PadCorner | number | yes | no | — | percent | stored |
| PadWidth_New | number | yes | no | — | shared length | stored |
| PadHeight_New | number | yes | no | — | shared length | stored |
| Standard | boolean | yes | no | — | — | stored |
| PadMask_Percent | number | yes | no | — | percent | stored |
| PadMask_EdgeGap | number | yes | no | — | shared length | stored |
| PadMask_SegmentGap | number | yes | no | — | shared length | stored |
| PadMask_SegmentSide | number | yes | no | — | shared length | stored |
| StringNumber | text | yes | no | `''` | — | stored |
| Name | text | yes | no | `''` | — | stored |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| Id | integer | no | no | — | — | stored. Optional persistent public pad key; positional writers generate their own indices. |
| Group | reference | yes | yes | — | — | relationship to `PcbLocalGroup` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| PadTerminalCount | read-only |
| GroupId | read-only |
| UnresolvedGroupId | writable view |

| Child | Record type | Count |
| --- | --- | --- |
| PadMask_TopSegments | [PasteSegments](#pastesegments) | 0..1 |
| PadMask_BotSegments | [PasteSegments](#pastesegments) | 0..1 |
| PadPoints_New | [Points](#points) | 0..1 |
| PadTerminal | [PadTerminal](#padterminal) | 0..many |

## LibraryPads

| Child | Record type | Count |
| --- | --- | --- |
| Pad | [LibraryPad](#librarypad) | 0..many |

## LibraryPath

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Path | text | yes | no | `''` | — | stored |
| VariablePath | text | no | no | `''` | — | stored |

## LibraryPatternDrawing

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Type | integer | yes | no | — | — | stored |
| Locked | boolean | yes | no | — | — | stored |
| Layer | integer | yes | no | — | — | stored |
| FontName | text | yes | no | — | — | stored |
| VectorFont | boolean | yes | no | — | — | stored |
| FontSize | number | yes | no | — | font size | stored |
| FontScale | number | yes | no | — | ratio | stored |
| FontWidth | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| FontMono | boolean | no | no | `False` | — | stored |
| TextShow | integer | yes | no | — | — | stored |
| Width | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| TextAngle | number | yes | no | — | radians | stored |
| TextHorz | integer | yes | no | — | — | stored |
| TextVert | integer | yes | no | — | — | stored |
| TextAlign | integer | yes | no | — | — | stored |
| LineSpacing | number | yes | no | — | ratio | stored |
| AllLayers | boolean | yes | no | — | — | stored |
| ShieldGroup | integer | no | no | `-1` | — | stored |
| Group | reference | yes | yes | — | — | relationship to `PcbLocalGroup` |
| Pad | reference | yes | yes | — | — | relationship to `LibraryPad` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| GroupId | read-only |
| UnresolvedGroupId | writable view |
| PadId | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Points_New | [Points](#points) | 0..1 |
| TextLine | [TextLines](#textlines) | 0..1 |

## LibraryPatternDrawings

| Child | Record type | Count |
| --- | --- | --- |
| Shape | [LibraryPatternDrawing](#librarypatterndrawing) | 0..many |

## LibraryPin

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | — | — | stored |
| Locked | boolean | yes | no | — | — | stored |
| ModelSig | text | yes | no | — | — | stored |
| Type | integer | yes | no | — | — | stored |
| Orientation | integer | yes | no | — | — | stored |
| Length | number | yes | no | — | shared length | stored |
| Name | text | yes | no | — | — | stored |
| StringNumber | text | yes | no | — | — | stored |
| ShowName | boolean | yes | no | — | — | stored |
| PinNumXShift | number | yes | no | — | shared length | stored |
| PinNumYShift | number | yes | no | — | shared length | stored |
| PinNameXShift | number | yes | no | — | shared length | stored |
| PinNameYShift | number | yes | no | — | shared length | stored |
| ElectricType | integer | yes | no | — | — | stored |
| NameFontSize | number | yes | no | — | font size | stored |
| NameFontWidth | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| NameFontScale | number | yes | no | — | ratio | stored |
| PinNameRotate | number | yes | no | — | angle | stored |
| PinNumRotate | number | yes | no | — | angle | stored |
| NameFontMono | boolean | no | no | `False` | — | stored |
| SignalDelay | number | no | no | — | delay | stored |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| Group | reference | yes | yes | — | — | relationship to `PcbLocalGroup` |
| Pad | integer or reference | yes | no | — | — | relationship to `LibraryPad` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| GroupId | read-only |
| UnresolvedGroupId | writable view |
| Number | writable view |

## LibraryPins

| Child | Record type | Count |
| --- | --- | --- |
| Pin | [LibraryPin](#librarypin) | 0..many |

## LibrarySlot

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| LibPath | text | yes | no | `''` | — | stored. Library path associated with this slot. |
| VariablePath | text | no | no | `''` | — | stored |
| Model3DFile_Variable | text | no | no | `''` | — | stored. Model path retained on a slot without a definition. |
| PinDefinition | reference | yes | yes | — | — | relationship to `LibraryDefinition` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Definition | [LibraryDefinition](#librarydefinition) | 0..many |

## LibrarySubfolder

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |

## LibrarySymbolDrawing

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | — | — | stored |
| Type | integer | yes | no | — | — | stored |
| FontSize | number | yes | no | — | font size | stored |
| FontColor | integer | yes | no | — | — | stored |
| FontType | integer | yes | no | — | — | stored |
| FontName | text | yes | no | — | — | stored |
| PenWidth | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| TextAngle | number | yes | no | — | radians | stored |
| TextHorz | integer | yes | no | — | — | stored |
| TextVert | integer | yes | no | — | — | stored |
| TextAlign | integer | yes | no | — | — | stored |
| LineSpacing | number | yes | no | — | ratio | stored |
| ShowPart | boolean | yes | no | — | — | stored |
| MarkingGenerated | boolean | yes | no | — | — | stored |
| Locked | boolean | yes | no | — | — | stored |
| VectorFont | boolean | yes | no | — | — | stored |
| FontWidth | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| FontScale | number | yes | no | — | ratio | stored |
| FontMono | boolean | no | no | `False` | — | stored |
| Group | reference | yes | yes | — | — | relationship to `PcbLocalGroup` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| GroupId | read-only |
| UnresolvedGroupId | writable view |

| Child | Record type | Count |
| --- | --- | --- |
| Points_New | [Points](#points) | 0..1 |
| TextLine | [TextLines](#textlines) | 0..1 |

## LibrarySymbolDrawings

| Child | Record type | Count |
| --- | --- | --- |
| Shape | [LibrarySymbolDrawing](#librarysymboldrawing) | 0..many |

## Model3D

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Model3DFile | text | no | no | `''` | — | stored |
| Model3DFile_Variable | text | no | no | `''` | — | stored |
| Mirror | boolean | no | no | `False` | — | stored |
| NoSearch | boolean | no | no | `False` | — | stored |
| Units | integer | no | no | `0` | — | stored |
| IPC_XOff | number | no | no | `0` | shared length | stored |
| IPC_YOff | number | no | no | `0` | shared length | stored |
| AutoHeight | number | no | no | `0` | shared length | stored |
| AutoColor | integer | no | no | `4934475` | — | stored |
| Type | integer | no | no | `0` | — | stored |
| KeepPins | boolean | no | no | `False` | — | stored |

| Child | Record type | Count |
| --- | --- | --- |
| Offset | [ModelOffset](#modeloffset) | 0..1 |
| Rotate | [ModelRotate](#modelrotate) | 0..1 |
| Zoom | [ModelZoom](#modelzoom) | 0..1 |

## ModelBody

| Child | Record type | Count |
| --- | --- | --- |
| Line | [ModelLine](#modelline) | 0..many |

## ModelLine

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Text | text | yes | no | `''` | — | stored |

## ModelOffset

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X | number | yes | no | `0` | shared length | stored. Model offset on this axis. |
| Y | number | yes | no | `0` | shared length | stored. Model offset on this axis. |
| Z | number | yes | no | `0` | shared length | stored. Model offset on this axis. |

## ModelRotate

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X | number | yes | no | `0` | angle | stored. Model rotate on this axis. |
| Y | number | yes | no | `0` | angle | stored. Model rotate on this axis. |
| Z | number | yes | no | `0` | angle | stored. Model rotate on this axis. |

## ModelZoom

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X | number | yes | no | `1` | ratio | stored. Model zoom on this axis. |
| Y | number | yes | no | `1` | ratio | stored. Model zoom on this axis. |
| Z | number | yes | no | `1` | ratio | stored. Model zoom on this axis. |

## PadStyle

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| SurfacePad | boolean | yes | no | — | — | stored |
| Sided | boolean | yes | no | — | — | stored |
| PadHoleType | integer | yes | no | — | — | stored |
| PadHole | number | yes | no | — | shared length | stored |
| PadHoleH | number | yes | no | — | shared length | stored |
| PadShape | integer | yes | no | — | — | stored. Pad-shape code: 0 ellipse, 1 obround, 2 rectangle, 3 polygon, 4 D-shape, 5 unnamed, 20 fiducial; other numeric codes remain explicit. |
| PadWidth | number | yes | no | — | shared length | stored |
| PadHeight | number | yes | no | — | shared length | stored |
| PadCorner | number | yes | no | — | percent | stored |
| PadShape_X | number | yes | no | — | shared length | stored |
| PadShape_Y | number | yes | no | — | shared length | stored |
| TopMask_State | integer | yes | no | — | — | stored |
| BotMask_State | integer | yes | no | — | — | stored |
| TopPaste_State | integer | yes | no | — | — | stored |
| BotPaste_State | integer | yes | no | — | — | stored |
| CustomSwell_New | number | yes | no | — | shared length | stored. Unit-independent selections are -1000. |
| CustomShrink_New | number | yes | no | — | shared length | stored. Unit-independent selections are -1000. |
| PadMask_Percent | number | yes | no | — | percent | stored |
| PadMask_EdgeGap | number | yes | no | — | shared length | stored |
| PadMask_SegmentGap | number | yes | no | — | shared length | stored |
| PadMask_SegmentSide | number | yes | no | — | shared length | stored |
| Name | text | yes | no | `''` | — | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| PadTerminalCount | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| PadMask_TopSegments | [PasteSegments](#pastesegments) | 0..1 |
| PadMask_BotSegments | [PasteSegments](#pastesegments) | 0..1 |
| PadPoints | [Points](#points) | 0..1 |
| PadTerminal | [PadTerminal](#padterminal) | 0..many |

## PadStyles

| Child | Record type | Count |
| --- | --- | --- |
| PadStyle | [PadStyle](#padstyle) | 0..many |

## PadTerminal

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Type | integer or text | yes | no | `0` | — | stored. Terminal shape code or a public text selection, including empty text. |
| Angle | number | yes | no | `0` | angle | stored. Unquantized terminal angle in its public field representation. |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| ShapeWidth | number | yes | no | `0` | shared length | stored |
| ShapeHeight | number | yes | no | `0` | shared length | stored |
| ShapeCorner | number | yes | no | `0` | percent | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| ShapePoints | [Points](#points) | 0..1 |

## PadThermals

| Child | Record type | Count |
| --- | --- | --- |
| CustomSpoke | [PcbPadThermal](#pcbpadthermal) | 0..many |

## PasteSegment

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X1 | number | yes | no | `0` | shared length | stored |
| Y1 | number | yes | no | `0` | shared length | stored |
| X2 | number | yes | no | `0` | shared length | stored |
| Y2 | number | yes | no | `0` | shared length | stored |

## PasteSegments

| Child | Record type | Count |
| --- | --- | --- |
| pt | [PasteSegment](#pastesegment) | 0..many |

## Pattern

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Type | integer | yes | no | — | — | stored |
| VariableParameter1 | boolean | yes | no | — | — | stored |
| VariableParameter2 | boolean | yes | no | — | — | stored |
| VariableParameter3 | boolean | yes | no | — | — | stored |
| VariableParameter4 | boolean | yes | no | — | — | stored |
| VariableParameter5 | boolean | yes | no | — | — | stored |
| Number1 | integer | yes | no | — | — | stored |
| Number2 | integer | yes | no | — | — | stored |
| Spacing1 | number | yes | no | — | shared length | stored |
| Spacing2 | number | yes | no | — | shared length | stored |
| Spacing3 | number | yes | no | — | shared length | stored |
| LockProperties | boolean | yes | no | — | — | stored |
| PatternOrientation | number | yes | no | — | orientation | stored |
| Width | number | yes | no | — | shared length | stored |
| Height | number | yes | no | — | shared length | stored |
| OriginCross | boolean | yes | no | — | — | stored |
| OriginCircle | boolean | yes | no | — | — | stored |
| OriginCommon | integer | yes | no | — | — | stored |
| OriginCourtyard | integer | yes | no | — | — | stored |
| Name_Description | text | yes | no | — | — | stored |
| Name_Unique | text | yes | no | — | — | stored |
| RecoveryCode | text | yes | no | — | — | stored |
| RecoveryCode_Generator | boolean | yes | no | — | — | stored |
| RecoveryCode_Model | boolean | yes | no | — | — | stored |
| Pattern_Manufacturer | text | yes | no | — | — | stored |
| PadCorner | number | yes | no | — | percent | stored |
| PadShape_X | number | yes | no | — | shared length | stored |
| PadShape_Y | number | yes | no | — | shared length | stored |
| PadWidth | number | yes | no | — | shared length | stored |
| PadHeight | number | yes | no | — | shared length | stored |
| PadShape | integer | yes | no | — | — | stored. Pad-shape code: 0 ellipse, 1 obround, 2 rectangle, 3 polygon, 4 D-shape, 5 unnamed, 20 fiducial; other numeric codes remain explicit. |
| SurfacePad | boolean | yes | no | — | — | stored |
| PadHole | number | yes | no | — | shared length | stored |
| PadHoleH | number | yes | no | — | shared length | stored |
| PadHoleType | integer | yes | no | — | — | stored |
| TopMask_State | integer | yes | no | — | — | stored |
| BotMask_State | integer | yes | no | — | — | stored |
| TopPaste_State | integer | yes | no | — | — | stored |
| BotPaste_State | integer | yes | no | — | — | stored |
| CustomSwell_New | number | yes | no | — | shared length | stored. Unit-independent selections are -1000. |
| CustomShrink_New | number | yes | no | — | shared length | stored. Unit-independent selections are -1000. |
| PadMask_Percent | number | yes | no | — | percent | stored |
| PadMask_EdgeGap | number | yes | no | — | shared length | stored |
| PadMask_SegmentGap | number | yes | no | — | shared length | stored |
| PadMask_SegmentSide | number | yes | no | — | shared length | stored |
| OriginX | number | yes | no | — | shared length | stored |
| OriginY | number | yes | no | — | shared length | stored |
| Mounting | integer | yes | no | — | — | stored |
| Pattern_CategoryName | text | yes | no | — | — | stored |
| Pattern_CategoryIndex | integer | yes | no | — | — | stored |
| Datasheet | text | no | no | — | — | stored |
| Sided | boolean | no | no | — | — | stored |
| RefDes | text | no | no | — | — | stored |
| Name | text | yes | no | `''` | — | stored |
| Value | text | no | no | — | — | stored. Default value supplied by an unplaced footprint template. |

| Calculated or forwarded field | Access |
| --- | --- |
| PadTerminalCount | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Pattern_CategoryTypes | [Classifications](#classifications) | 0..1 |
| PossibleNames | [PossibleNames](#possiblenames) | 0..1 |
| PadMask_TopSegments | [PasteSegments](#pastesegments) | 0..1 |
| PadMask_BotSegments | [PasteSegments](#pastesegments) | 0..1 |
| Pads | [LibraryPads](#librarypads) | 0..1 |
| Shapes | [LibraryPatternDrawings](#librarypatterndrawings) | 0..1 |
| Holes | [LibraryHoles](#libraryholes) | 0..1 |
| Dimensions | [LibraryDimensions](#librarydimensions) | 0..1 |
| UserFields | [UserFields](#userfields) | 0..1 |
| Model3D | [Model3D](#model3d) | 0..1 |
| Pattern_Groups | [PcbLocalGroups](#pcblocalgroups) | 0..1 |
| InternalConnections | [LibraryInternalConnections](#libraryinternalconnections) | 0..1 |
| PadPoints | [Points](#points) | 0..1 |
| PadTerminal | [PadTerminal](#padterminal) | 0..many |

## Patterns

| Child | Record type | Count |
| --- | --- | --- |
| Pattern | [Pattern](#pattern) | 0..many |

## PcbAllowedVia

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Via | reference | yes | yes | — | — | relationship to `PcbViaStyle` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |

## PcbAllowedVias

| Child | Record type | Count |
| --- | --- | --- |
| ViaStyle | [PcbAllowedVia](#pcballowedvia) | 0..many |

## PcbAssemblyExclusion

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Variant | reference | yes | yes | — | — | relationship to `PcbAssemblyVariant` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| UnresolvedIndex | writable view |

## PcbAssemblyExclusions

| Child | Record type | Count |
| --- | --- | --- |
| Item | [PcbAssemblyExclusion](#pcbassemblyexclusion) | 0..many |

## PcbAssemblyVariant

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |

## PcbAssemblyVariants

| Child | Record type | Count |
| --- | --- | --- |
| AssemblyVariant | [PcbAssemblyVariant](#pcbassemblyvariant) | 0..many |

## PcbBoardDrawing

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | no | no | `False` | — | stored |
| Selected | boolean | no | no | `False` | — | stored |
| AllLayers | boolean | no | no | `False` | — | stored |
| Locked | boolean | no | no | `False` | — | stored |
| VectorFont | boolean | no | no | `False` | — | stored |
| PanelExclude | boolean | no | no | `False` | — | stored |
| Inverted | boolean | no | no | `False` | — | stored |
| PictureProportions | boolean | no | no | `False` | — | stored |
| PictureRaster | boolean | no | no | `False` | — | stored |
| PictureFlipped | boolean | no | no | `False` | — | stored |
| FontMono | boolean | no | no | `False` | — | stored |
| Layer | integer | no | no | `0` | — | stored |
| Type | integer | no | no | `0` | — | stored |
| Color | integer | no | no | `0` | — | stored |
| BrushColor | integer | no | no | `0` | — | stored |
| FontColor | integer | no | no | `0` | — | stored |
| TextHorz | integer | no | no | `0` | — | stored |
| TextVert | integer | no | no | `0` | — | stored |
| TextAlign | integer | no | no | `0` | — | stored |
| ShieldGroup | integer | no | no | `-1` | — | stored |
| PenWidth | number | no | no | `0` | shared length | stored. Units apply only to nonnegative values. |
| FontSize | number | no | no | `0` | font size | stored |
| FontWidth | number | no | no | `0` | shared length | stored. Units apply only to nonnegative values. |
| FontScale | number | no | no | `0` | ratio | stored |
| LineSpacing | number | no | no | `0` | ratio | stored |
| TextAngle | number | no | no | `0` | radians | stored |
| PictureWidth | number | no | no | `0` | shared length | stored |
| PictureHeight | number | no | no | `0` | shared length | stored |
| PictureTransparent | number | no | no | `0` | opacity | stored |
| FontName | text | no | no | `''` | — | stored |
| Picture_File | text | no | no | `''` | — | stored |
| Picture_File_Variable | text | no | no | `''` | — | stored |
| BitmapIndex | integer | no | no | `-1` | — | stored. Unresolved external companion-table reference; -1 when file-backed or unassigned. |
| Group | reference | yes | yes | — | — | relationship to `PcbGroup` |
| Net | reference | yes | yes | — | — | relationship to `PcbNet` |
| LayerTarget | reference | yes | yes | — | — | relationship to `PcbCopperLayer`, `PcbNonSignalLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| GroupId | read-only |
| NetNumber | read-only |
| NetId | read-only |
| LayId | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Points | [Points](#points) | 0..1 |
| TextLine | [TextLines](#textlines) | 0..1 |
| PictureVector | [PcbVectorPicture](#pcbvectorpicture) | 0..1 |

## PcbBoardDrawings

| Child | Record type | Count |
| --- | --- | --- |
| Shape | [PcbBoardDrawing](#pcbboarddrawing) | 0..many |

## PcbBorderZones

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Visible | boolean | no | no | — | — | stored |
| Border | boolean | no | no | — | — | stored |
| HorzZones | integer | no | no | — | — | stored |
| VertZones | integer | no | no | — | — | stored |
| Standard | integer | no | no | — | — | stored |
| FontName | text | no | no | — | — | stored |
| FontSize | number | no | no | — | font size | stored |
| HorzBorderSize | number | no | no | — | shared length | stored |
| VertBorderSize | number | no | no | — | shared length | stored |
| FontLineWidth | number | no | no | — | shared length | stored |

## PcbClassClearance

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| AllLayers | boolean | no | no | `True` | — | stored |
| Clearance | number | no | yes | `None` | shared length | stored |
| Class1 | reference | yes | yes | — | — | relationship to `PcbNetClass` |
| Class2 | reference | yes | yes | — | — | relationship to `PcbNetClass` |

| Calculated or forwarded field | Access |
| --- | --- |
| NetClass1 | read-only |
| NetClass2 | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| LayerClearances | [PcbLayerClearances](#pcblayerclearances) | 0..1 |

## PcbClassClearanceDetails

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| TraceToTrace | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| TraceToVia | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| TraceToPad | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| TraceToSmd | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| TraceToCopper | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| ViaToVia | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| ViaToPad | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| ViaToSmd | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| ViaToCopper | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| PadToPad | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| PadToSmd | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| PadToCopper | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| SmdToSmd | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| SmdToCopper | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |

## PcbClassClearances

| Child | Record type | Count |
| --- | --- | --- |
| Cell | [PcbClassClearance](#pcbclassclearance) | 0..many |

## PcbClassLayerProperties

| Child | Record type | Count |
| --- | --- | --- |
| LayProperty | [PcbClassLayerProperty](#pcbclasslayerproperty) | 0..many |

## PcbClassLayerProperty

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Width | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| MinWidth | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| MaxWidth | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| Clearance | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| DifClearance | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| Neck_Width | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| Neck_DifClearance | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| Neck_MaxLength | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Lay | read-only |
| LayerName | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| ClearanceDetails | [PcbClassClearanceDetails](#pcbclassclearancedetails) | 0..1 |

## PcbClassLengthResults

| Calculated or forwarded field | Access |
| --- | --- |
| AnyError | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Rules | [PcbLengthConnections](#pcblengthconnections) | 0..1 |

## PcbComponent

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| RefDes_SilkShow | integer | no | no | `0` | — | stored |
| RefDes_SilkAlign | integer | no | no | `0` | — | stored |
| RefDes_SilkHorz | integer | no | no | `0` | — | stored |
| RefDes_SilkVert | integer | no | no | `0` | — | stored |
| RefDes_SilkX | number | no | no | `0` | shared length | stored |
| RefDes_SilkY | number | no | no | `0` | shared length | stored |
| RefDes_SilkAngle | number | no | no | `0` | radians | stored |
| RefDes_AssyShow | integer | no | no | `0` | — | stored |
| RefDes_AssyAlign | integer | no | no | `0` | — | stored |
| RefDes_AssyHorz | integer | no | no | `0` | — | stored |
| RefDes_AssyVert | integer | no | no | `0` | — | stored |
| RefDes_AssyX | number | no | no | `0` | shared length | stored |
| RefDes_AssyY | number | no | no | `0` | shared length | stored |
| RefDes_AssyAngle | number | no | no | `0` | radians | stored |
| Name_SilkShow | integer | no | no | `0` | — | stored |
| Name_SilkAlign | integer | no | no | `0` | — | stored |
| Name_SilkHorz | integer | no | no | `0` | — | stored |
| Name_SilkVert | integer | no | no | `0` | — | stored |
| Name_SilkX | number | no | no | `0` | shared length | stored |
| Name_SilkY | number | no | no | `0` | shared length | stored |
| Name_SilkAngle | number | no | no | `0` | radians | stored |
| Name_AssyShow | integer | no | no | `0` | — | stored |
| Name_AssyAlign | integer | no | no | `0` | — | stored |
| Name_AssyHorz | integer | no | no | `0` | — | stored |
| Name_AssyVert | integer | no | no | `0` | — | stored |
| Name_AssyX | number | no | no | `0` | shared length | stored |
| Name_AssyY | number | no | no | `0` | shared length | stored |
| Name_AssyAngle | number | no | no | `0` | radians | stored |
| Value_SilkShow | integer | no | no | `0` | — | stored |
| Value_SilkAlign | integer | no | no | `0` | — | stored |
| Value_SilkHorz | integer | no | no | `0` | — | stored |
| Value_SilkVert | integer | no | no | `0` | — | stored |
| Value_SilkX | number | no | no | `0` | shared length | stored |
| Value_SilkY | number | no | no | `0` | shared length | stored |
| Value_SilkAngle | number | no | no | `0` | radians | stored |
| Value_AssyShow | integer | no | no | `0` | — | stored |
| Value_AssyAlign | integer | no | no | `0` | — | stored |
| Value_AssyHorz | integer | no | no | `0` | — | stored |
| Value_AssyVert | integer | no | no | `0` | — | stored |
| Value_AssyX | number | no | no | `0` | shared length | stored |
| Value_AssyY | number | no | no | `0` | shared length | stored |
| Value_AssyAngle | number | no | no | `0` | radians | stored |
| Pattern_SilkShow | integer | no | no | `0` | — | stored |
| Pattern_SilkAlign | integer | no | no | `0` | — | stored |
| Pattern_SilkHorz | integer | no | no | `0` | — | stored |
| Pattern_SilkVert | integer | no | no | `0` | — | stored |
| Pattern_SilkX | number | no | no | `0` | shared length | stored |
| Pattern_SilkY | number | no | no | `0` | shared length | stored |
| Pattern_SilkAngle | number | no | no | `0` | radians | stored |
| Pattern_AssyShow | integer | no | no | `0` | — | stored |
| Pattern_AssyAlign | integer | no | no | `0` | — | stored |
| Pattern_AssyHorz | integer | no | no | `0` | — | stored |
| Pattern_AssyVert | integer | no | no | `0` | — | stored |
| Pattern_AssyX | number | no | no | `0` | shared length | stored |
| Pattern_AssyY | number | no | no | `0` | shared length | stored |
| Pattern_AssyAngle | number | no | no | `0` | radians | stored |
| Manufacturer_SilkShow | integer | no | no | `0` | — | stored |
| Manufacturer_SilkAlign | integer | no | no | `0` | — | stored |
| Manufacturer_SilkHorz | integer | no | no | `0` | — | stored |
| Manufacturer_SilkVert | integer | no | no | `0` | — | stored |
| Manufacturer_SilkX | number | no | no | `0` | shared length | stored |
| Manufacturer_SilkY | number | no | no | `0` | shared length | stored |
| Manufacturer_SilkAngle | number | no | no | `0` | radians | stored |
| Manufacturer_AssyShow | integer | no | no | `0` | — | stored |
| Manufacturer_AssyAlign | integer | no | no | `0` | — | stored |
| Manufacturer_AssyHorz | integer | no | no | `0` | — | stored |
| Manufacturer_AssyVert | integer | no | no | `0` | — | stored |
| Manufacturer_AssyX | number | no | no | `0` | shared length | stored |
| Manufacturer_AssyY | number | no | no | `0` | shared length | stored |
| Manufacturer_AssyAngle | number | no | no | `0` | radians | stored |
| Datasheet_SilkShow | integer | no | no | `0` | — | stored |
| Datasheet_SilkAlign | integer | no | no | `0` | — | stored |
| Datasheet_SilkHorz | integer | no | no | `0` | — | stored |
| Datasheet_SilkVert | integer | no | no | `0` | — | stored |
| Datasheet_SilkX | number | no | no | `0` | shared length | stored |
| Datasheet_SilkY | number | no | no | `0` | shared length | stored |
| Datasheet_SilkAngle | number | no | no | `0` | radians | stored |
| Datasheet_AssyShow | integer | no | no | `0` | — | stored |
| Datasheet_AssyAlign | integer | no | no | `0` | — | stored |
| Datasheet_AssyHorz | integer | no | no | `0` | — | stored |
| Datasheet_AssyVert | integer | no | no | `0` | — | stored |
| Datasheet_AssyX | number | no | no | `0` | shared length | stored |
| Datasheet_AssyY | number | no | no | `0` | shared length | stored |
| Datasheet_AssyAngle | number | no | no | `0` | radians | stored |
| Name | text | no | no | `''` | — | stored |
| RefDes | text | no | no | `''` | — | stored |
| Value | text | no | no | `''` | — | stored |
| BaseName | text | no | no | `''` | — | stored |
| LibPath | text | no | no | `''` | — | stored |
| LibPath_Variable | text | no | no | `''` | — | stored |
| Manufacturer | text | no | no | `''` | — | stored |
| Datasheet | text | no | no | `''` | — | stored |
| Selected | boolean | no | no | `False` | — | stored |
| Locked | boolean | no | no | `False` | — | stored |
| PanelExclude | boolean | no | no | `False` | — | stored |
| BottomSide | boolean | no | no | `False` | — | stored |
| Flipped | boolean | no | no | `False` | — | stored |
| HorizontalFlip | boolean | no | no | `False` | — | stored |
| CustomMarkingFont | boolean | no | no | `False` | — | stored |
| MarkingFontAll | boolean | no | no | `False` | — | stored |
| HiddenId | integer | no | no | `0` | — | stored |
| GsType | integer | no | no | `0` | — | stored |
| ShowFiducial | integer | no | no | `0` | — | stored |
| ShieldGroup | integer | no | no | `-1` | — | stored |
| Enabled | boolean | yes | no | `True` | — | stored |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| Angle | number | yes | no | `0` | radians | stored |
| PlacementClearance | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| MarkingFontSize | number | no | no | `5` | font size | stored |
| Component_CategoryName | text | no | no | `''` | — | stored |
| Component_CategoryIndex | integer | no | no | `-1` | — | stored |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |
| Via | reference | yes | yes | — | — | relationship to `PcbViaStyle` |
| Group | reference | yes | yes | — | — | relationship to `PcbGroup` |

| Calculated or forwarded field | Access |
| --- | --- |
| Number | read-only |
| ConnectedLayer | read-only |
| ViaStyle | read-only |
| GroupId | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Pattern | [PcbPattern](#pcbpattern) | 1..1 |
| Suppliers | [Suppliers](#suppliers) | 0..1 |
| AssemblyExclude | [PcbAssemblyExclusions](#pcbassemblyexclusions) | 0..1 |
| UserFields | [PcbUserFields](#pcbuserfields) | 0..1 |
| IntConRecords | [PcbInternalConnectionDefinitions](#pcbinternalconnectiondefinitions) | 0..1 |
| HierarchyPath | [SchematicHierarchyPath](#schematichierarchypath) | 0..1 |
| InternalConnections | [PcbInternalConnectionPolicies](#pcbinternalconnectionpolicies) | 0..1 |
| Component_CategoryTypes | [Classifications](#classifications) | 0..1 |

## PcbComponents

| Child | Record type | Count |
| --- | --- | --- |
| Component | [PcbComponent](#pcbcomponent) | 0..many |

## PcbConnectivityCheck

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Traces | boolean | no | no | — | — | stored |
| Shapes | boolean | no | no | — | — | stored |
| CopperPours | boolean | no | no | — | — | stored |

## PcbCopperLayer

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |
| Enabled | boolean | no | no | `True` | — | stored |
| Color | integer | no | no | `0` | — | stored |
| Type | integer | no | no | `0` | — | stored |
| HoleType | integer | no | no | `0` | — | stored |
| HoleRing | number | no | no | `0` | shared length | stored |
| Locked | boolean | no | no | `False` | — | stored |
| Net | reference | yes | yes | — | — | relationship to `PcbNet` |

| Calculated or forwarded field | Access |
| --- | --- |
| Number | read-only |
| NetNumber | read-only |

## PcbCopperLayers

| Child | Record type | Count |
| --- | --- | --- |
| Layer | [PcbCopperLayer](#pcbcopperlayer) | 0..many |

## PcbCopperPour

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | no | no | `False` | — | stored |
| Selected | boolean | no | no | `False` | — | stored |
| Poured | boolean | no | no | `False` | — | stored |
| UseNetClearance | boolean | no | no | `False` | — | stored |
| Locked | boolean | no | no | `False` | — | stored |
| SnapToBoard | boolean | no | no | `False` | — | stored |
| IslandRegion | boolean | no | no | `False` | — | stored |
| IslandInternal | boolean | no | no | `False` | — | stored |
| IslandConnection | boolean | no | no | `False` | — | stored |
| ViaDirect | boolean | no | no | `False` | — | stored |
| SMD_Separate | boolean | no | no | `False` | — | stored |
| PanelExclude | boolean | no | no | `False` | — | stored |
| Type | integer | no | no | `0` | — | stored |
| Spoke | integer | no | no | `0` | — | stored |
| SMD_Spoke | integer | no | no | `0` | — | stored |
| Priority | integer | no | no | `0` | — | stored |
| RatlineMode | integer | no | no | `0` | — | stored |
| ShieldGroup | integer | no | no | `-1` | — | stored |
| TraceShieldGroup | integer | no | no | `-1` | — | stored |
| LineWidth | number | no | no | `0` | shared length | stored |
| Clearance | number | no | no | `0` | shared length | stored |
| LineSpacing | number | no | no | `0` | shared length | stored |
| SpokeWidth | number | no | no | `0` | shared length | stored |
| BoardClearance | number | no | no | `0` | shared length | stored |
| SMD_SpokeWidth | number | no | no | `0` | shared length | stored |
| MinimumArea | number | no | no | `0` | shared length squared | stored |
| Group | reference | yes | yes | — | — | relationship to `PcbGroup` |
| Net | reference | yes | yes | — | — | relationship to `PcbNet` |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| GroupId | read-only |
| NetNumber | read-only |
| NetId | read-only |
| Lay | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Points | [Points](#points) | 0..1 |
| Fill | [PcbPourFill](#pcbpourfill) | 0..1 |

## PcbCopperPours

| Child | Record type | Count |
| --- | --- | --- |
| CopperPour | [PcbCopperPour](#pcbcopperpour) | 0..many |

## PcbDesignError

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | no | no | `True` | — | stored |
| X | number | no | no | `0` | shared length | stored |
| Y | number | no | no | `0` | shared length | stored |
| Value | number | no | no | `0` | shared length | stored |
| Rule | number | no | no | `0` | shared length | stored |
| Type | integer | no | no | `0` | — | stored |
| RuleType | integer | no | no | `-1` | — | stored |
| ObjectType1 | integer | no | no | `-1` | — | stored |
| ObjectType2 | integer | no | no | `-1` | — | stored |
| RuleLayer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |
| NetClass1 | reference | yes | yes | — | — | relationship to `PcbNetClass` |
| NetClass2 | reference | yes | yes | — | — | relationship to `PcbNetClass` |
| Target1 | reference | yes | yes | — | — | relationship to `Board`, `PcbOutlinePoint`, `PcbPad`, `Hole`, `PcbTrace`, `PcbTracePoint`, `PcbBoardDrawing`, `PcbComponent`, `PcbCopperPour`, `PcbTeardrop`, `PcbPairCenter`, `PcbLengthConnection` |
| TargetScope1 | reference | yes | yes | — | — | relationship to `PcbNet`, `PcbTrace`, `PcbDifferentialPair`, `PcbPairSegment`, `PcbClassLengthResults`, `PcbLengthRule` |
| Target2 | reference | yes | yes | — | — | relationship to `Board`, `PcbOutlinePoint`, `PcbPad`, `Hole`, `PcbTrace`, `PcbTracePoint`, `PcbBoardDrawing`, `PcbComponent`, `PcbCopperPour`, `PcbTeardrop`, `PcbPairCenter`, `PcbLengthConnection` |
| TargetScope2 | reference | yes | yes | — | — | relationship to `PcbNet`, `PcbTrace`, `PcbDifferentialPair`, `PcbPairSegment`, `PcbClassLengthResults`, `PcbLengthRule` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| RuleLay | read-only |
| ObjectNetClass1 | read-only |
| ObjectNetClass2 | read-only |
| UnresolvedRuleLay | writable view |
| UnresolvedObjectNetClass1 | writable view |
| UnresolvedObjectNetClass2 | writable view |
| Object1 | read-only |
| SubObject1 | read-only |
| Point1 | read-only |
| ExtObject1 | read-only |
| Object2 | read-only |
| SubObject2 | read-only |
| Point2 | read-only |
| ExtObject2 | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Layers | [PcbErrorLayers](#pcberrorlayers) | 0..1 |

## PcbDesignErrors

| Child | Record type | Count |
| --- | --- | --- |
| DesignError | [PcbDesignError](#pcbdesignerror) | 0..many |

## PcbDesignRules

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | no | no | `''` | — | stored |
| CheckClearance | boolean | no | no | `False` | — | stored |
| CheckSize | boolean | no | no | `False` | — | stored |
| CheckJumpers | boolean | no | no | `False` | — | stored |
| CheckCopperPours | boolean | no | no | `False` | — | stored |
| CheckClassToClass | boolean | no | no | `False` | — | stored |
| CheckSilk | boolean | no | no | `False` | — | stored |
| CheckLength | boolean | no | no | `False` | — | stored |
| AllLayers | boolean | no | no | `False` | — | stored |
| ShowList | boolean | no | no | `False` | — | stored |
| CheckKeepouts | boolean | no | no | `False` | — | stored |
| CheckSameNet | boolean | no | no | `False` | — | stored |
| CheckSameComponentPads | boolean | no | no | `False` | — | stored |
| CheckCourtyard | boolean | no | no | `False` | — | stored |
| DRCDone | boolean | no | no | `False` | — | stored |
| RealTimeMode | integer | no | no | `0` | — | stored |
| SilkClearance | number | no | no | `0` | shared length | stored |

| Child | Record type | Count |
| --- | --- | --- |
| LayClearances | [PcbDrcLayerClearances](#pcbdrclayerclearances) | 0..1 |
| LaySizes | [PcbDrcLayerSizes](#pcbdrclayersizes) | 0..1 |

## PcbDifferentialPair

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | no | no | `''` | — | stored |
| Enabled | boolean | no | no | `True` | — | stored |
| CustomColor | boolean | no | no | `False` | — | stored |
| TraceColor | integer | no | no | `0` | — | stored |
| AutoPadPoints | boolean | no | no | `True` | — | stored |
| RouteMode | integer | no | no | `0` | — | stored |
| Class | reference | yes | yes | — | — | relationship to `PcbNetClass` |
| PosNet | reference | yes | yes | — | — | relationship to `PcbNet` |
| NegNet | reference | yes | yes | — | — | relationship to `PcbNet` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| NetClass | read-only |
| PosNetIndex | read-only |
| NegNetIndex | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| PadPoints | [PcbPairedPads](#pcbpairedpads) | 0..1 |
| Segments | [PcbPairSegments](#pcbpairsegments) | 0..1 |
| PosSeparateTraces | [PcbPositiveTraces](#pcbpositivetraces) | 0..1 |
| NegSeparateTraces | [PcbNegativeTraces](#pcbnegativetraces) | 0..1 |

## PcbDifferentialPairs

| Child | Record type | Count |
| --- | --- | --- |
| DifferentialPair | [PcbDifferentialPair](#pcbdifferentialpair) | 0..many |

## PcbDimension

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | — | — | stored |
| Locked | boolean | yes | no | — | — | stored |
| Type | integer | yes | no | — | — | stored |
| Layer | integer | yes | no | — | — | stored |
| X1 | number | yes | no | — | shared length | stored |
| Y1 | number | yes | no | — | shared length | stored |
| X2 | number | yes | no | — | shared length | stored |
| Y2 | number | yes | no | — | shared length | stored |
| XD | number | yes | no | — | shared length | stored |
| YD | number | yes | no | — | shared length | stored |
| ArrowSize | number | yes | no | — | shared length | stored |
| Units | integer | yes | no | — | — | stored |
| VectorFont | boolean | yes | no | — | — | stored |
| FontName | text | yes | no | — | — | stored |
| FontSize | number | yes | no | — | font size | stored |
| FontScale | number | yes | no | — | ratio | stored |
| FontWidth | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| ShowUnits | boolean | yes | no | — | — | stored |
| Angle | number | yes | no | — | angle | stored |
| ExternalRadius | number | yes | no | — | selection | stored |
| PointerMode | integer | yes | no | — | — | stored |
| PointerText | text | yes | no | — | — | stored |
| FontMono | boolean | no | no | `False` | — | stored |
| Selected | boolean | no | no | `False` | — | stored |
| PanelExclude | boolean | no | no | `False` | — | stored |
| Anchor1 | integer | yes | yes | `None` | — | stored |
| PanelAnchor1 | tuple | no | no | — | — | stored |
| ↳ Object | integer | yes | no | — | — |  |
| ↳ SubObject | integer | yes | no | — | — |  |
| ↳ Point | integer | yes | no | — | — |  |
| Anchor2 | integer | yes | yes | `None` | — | stored |
| PanelAnchor2 | tuple | no | no | — | — | stored |
| ↳ Object | integer | yes | no | — | — |  |
| ↳ SubObject | integer | yes | no | — | — |  |
| ↳ Point | integer | yes | no | — | — |  |
| Group | reference | yes | yes | — | — | relationship to `PcbGroup` |
| NonSignalLayer | reference | yes | yes | — | — | relationship to `PcbNonSignalLayer` |
| Attachment1 | reference | yes | yes | — | — | relationship to `PcbPad`, `PcbPatternDrawing`, `Hole`, `PcbTracePoint`, `Point`, `PcbBoardDrawing`, `PcbOutlinePoint`, `PcbComponent` |
| AttachmentContainer1 | reference | yes | yes | — | — | relationship to `PcbBoardDrawing`, `PcbPatternDrawing` |
| Attachment2 | reference | yes | yes | — | — | relationship to `PcbPad`, `PcbPatternDrawing`, `Hole`, `PcbTracePoint`, `Point`, `PcbBoardDrawing`, `PcbOutlinePoint`, `PcbComponent` |
| AttachmentContainer2 | reference | yes | yes | — | — | relationship to `PcbBoardDrawing`, `PcbPatternDrawing` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| GroupId | read-only |
| NonSignal | read-only |
| Connected1 | read-only |
| Object1 | read-only |
| SubObject1 | read-only |
| Point1 | read-only |
| Connected2 | read-only |
| Object2 | read-only |
| SubObject2 | read-only |
| Point2 | read-only |

## PcbDimensions

| Child | Record type | Count |
| --- | --- | --- |
| Dimension | [PcbDimension](#pcbdimension) | 0..many |

## PcbDocument

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Units | text | yes | no | `'mm'` | — | stored. Display units; stored coordinates remain in shared length units. Allowed values are 'mm', 'mil', 'inch'. |
| Scale | number | no | no | `100` | % | stored |
| Xpos | number | no | no | `0` | shared length | stored |
| Ypos | number | no | no | `0` | shared length | stored |

| Child | Record type | Count |
| --- | --- | --- |
| Board | [Board](#board) | 1..1 |

## PcbDrcClearanceDetails

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| TraceToTrace | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| TraceToVia | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| TraceToPad | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| TraceToSmd | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| TraceToCopper | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| TraceToDrill | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| TraceToBoard | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| ViaToVia | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| ViaToPad | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| ViaToSmd | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| ViaToCopper | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| ViaToDrill | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| ViaToBoard | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| PadToPad | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| PadToSmd | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| PadToCopper | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| PadToDrill | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| PadToBoard | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| SmdToSmd | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| SmdToCopper | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| SmdToDrill | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| SmdToBoard | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| CopperToCopper | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| CopperToDrill | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| CopperToBoard | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| DrillToDrill | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| DrillToBoard | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |

## PcbDrcLayerClearance

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| SameTraceToTrace | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| SameSmdToVia | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| SameSmdToPad | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| SameSmdToSmd | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Lay | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| ClearanceDetails | [PcbDrcClearanceDetails](#pcbdrcclearancedetails) | 0..1 |

## PcbDrcLayerClearances

| Child | Record type | Count |
| --- | --- | --- |
| LayClearance | [PcbDrcLayerClearance](#pcbdrclayerclearance) | 0..many |

## PcbDrcLayerSize

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| MinTrace | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| MinDrill | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| MinRing | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| MaxRing | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| MaxPlatedHole | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| MaxNonPlatedHole | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Lay | read-only |

## PcbDrcLayerSizes

| Child | Record type | Count |
| --- | --- | --- |
| LaySize | [PcbDrcLayerSize](#pcbdrclayersize) | 0..many |

## PcbErrorLayer

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| UnresolvedIndex | writable view |

## PcbErrorLayers

| Child | Record type | Count |
| --- | --- | --- |
| Layer | [PcbErrorLayer](#pcberrorlayer) | 0..many |

## PcbFillLine

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X1 | number | no | no | `0` | shared length | stored |
| Y1 | number | no | no | `0` | shared length | stored |
| X2 | number | no | no | `0` | shared length | stored |
| Y2 | number | no | no | `0` | shared length | stored |
| Region | reference | yes | yes | — | — | relationship to `PcbPourRegion` |

| Calculated or forwarded field | Access |
| --- | --- |
| RegionId | read-only |

## PcbFillLines

| Child | Record type | Count |
| --- | --- | --- |
| Line | [PcbFillLine](#pcbfillline) | 0..many |

## PcbFillPolygon

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Region | reference | yes | yes | — | — | relationship to `PcbPourRegion` |

| Calculated or forwarded field | Access |
| --- | --- |
| RegionId | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Points | [Points](#points) | 0..1 |

## PcbFillPolygons

| Child | Record type | Count |
| --- | --- | --- |
| Poly | [PcbFillPolygon](#pcbfillpolygon) | 0..many |

## PcbGlobalUserField

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |
| SilkShow | integer | no | no | — | — | stored |
| SilkAlign | integer | no | no | — | — | stored |
| AssyShow | integer | no | no | — | — | stored |
| AssyAlign | integer | no | no | — | — | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| Value | read-only |

## PcbGlobalUserFields

| Child | Record type | Count |
| --- | --- | --- |
| UserField | [PcbGlobalUserField](#pcbglobaluserfield) | 0..many |

## PcbGroup

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | no | no | `False` | — | stored |
| Selected | boolean | no | no | `False` | — | stored |
| X | number | no | no | `0` | shared length | stored |
| Y | number | no | no | `0` | shared length | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |

## PcbGroups

| Child | Record type | Count |
| --- | --- | --- |
| Group | [PcbGroup](#pcbgroup) | 0..many |

## PcbHoles

| Child | Record type | Count |
| --- | --- | --- |
| Hole | [Hole](#hole) | 0..many |

## PcbInternalConnectionDefinition

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Pad1 | reference | yes | yes | — | — | relationship to `LibraryPad`, `PcbPad` |
| Pad2 | reference | yes | yes | — | — | relationship to `LibraryPad`, `PcbPad` |

| Calculated or forwarded field | Access |
| --- | --- |
| X | read-only |
| Y | read-only |

## PcbInternalConnectionDefinitions

| Child | Record type | Count |
| --- | --- | --- |
| Item | [PcbInternalConnectionDefinition](#pcbinternalconnectiondefinition) | 0..many |

## PcbInternalConnectionPolicies

| Child | Record type | Count |
| --- | --- | --- |
| IntCon | [PcbInternalConnectionPolicy](#pcbinternalconnectionpolicy) | 0..many |

## PcbInternalConnectionPolicy

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| ConnectAll | boolean | no | no | `False` | — | stored |
| Pad | reference | yes | yes | — | — | relationship to `PcbPad` |

## PcbLayerClearance

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Clearance | number | no | yes | `None` | shared length | stored |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Lay | read-only |

## PcbLayerClearances

| Child | Record type | Count |
| --- | --- | --- |
| LayerClearance | [PcbLayerClearance](#pcblayerclearance) | 0..many |

## PcbLayerMaterial

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | no | no | `''` | — | stored |
| VariableThickness | boolean | no | no | `False` | — | stored |
| Constant | number | no | no | `0` | ratio | stored |
| Thickness | number | no | no | `0` | shared length | stored |
| TraceWidth | number | no | no | `0` | shared length | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| Type | read-only |

## PcbLayerPanel

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| TopAssy | boolean | no | no | — | — | stored |
| TopMask | boolean | no | no | — | — | stored |
| TopPaste | boolean | no | no | — | — | stored |
| BotAssy | boolean | no | no | — | — | stored |
| BotMask | boolean | no | no | — | — | stored |
| BotPaste | boolean | no | no | — | — | stored |
| Board | boolean | no | no | — | — | stored |
| TopTerminals | boolean | no | no | — | — | stored |
| BotTerminals | boolean | no | no | — | — | stored |
| TopCourtyard | boolean | no | no | — | — | stored |
| BotCourtyard | boolean | no | no | — | — | stored |
| TopOutline | boolean | no | no | — | — | stored |
| BotOutline | boolean | no | no | — | — | stored |
| TopDimensions | boolean | no | no | — | — | stored |
| BotDimensions | boolean | no | no | — | — | stored |

## PcbLayerStackItem

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| Lay | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Material | [PcbLayerMaterial](#pcblayermaterial) | 1..1 |

## PcbLayerStackItems

| Child | Record type | Count |
| --- | --- | --- |
| LayerStackItem | [PcbLayerStackItem](#pcblayerstackitem) | 0..many |

## PcbLengthConnection

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Length | number | no | no | `0` | shared length | stored |
| Error | boolean | no | no | `False` | — | stored |
| Net | reference | yes | yes | — | — | relationship to `PcbNet` |
| Pad1 | reference | yes | yes | — | — | relationship to `PcbPad` |
| Pad2 | reference | yes | yes | — | — | relationship to `PcbPad` |

| Calculated or forwarded field | Access |
| --- | --- |
| NetId | read-only |
| PadIndex1 | read-only |
| Component1 | read-only |
| ComponentIndex1 | read-only |
| PadIndex2 | read-only |
| Component2 | read-only |
| ComponentIndex2 | read-only |

## PcbLengthConnections

| Child | Record type | Count |
| --- | --- | --- |
| Rule | [PcbLengthConnection](#pcblengthconnection) | 0..many |

## PcbLengthRule

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | no | no | `''` | — | stored |
| FixedLength | number | no | no | `-1` | shared length | stored |
| Delta | number | no | no | `7.62` | shared length | stored |
| Class | reference | yes | yes | — | — | relationship to `PcbNetClass` |

| Calculated or forwarded field | Access |
| --- | --- |
| NetClass | read-only |
| AnyError | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Rules | [PcbLengthConnections](#pcblengthconnections) | 0..1 |

## PcbLengthRules

| Child | Record type | Count |
| --- | --- | --- |
| LengthRule | [PcbLengthRule](#pcblengthrule) | 0..many |

## PcbLocalGroup

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | `True` | — | stored |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |

## PcbLocalGroups

| Child | Record type | Count |
| --- | --- | --- |
| pt | [PcbLocalGroup](#pcblocalgroup) | 0..many |

## PcbNegativePoints

| Child | Record type | Count |
| --- | --- | --- |
| NegPoint | [PcbPairSidePoint](#pcbpairsidepoint) | 0..many |

## PcbNegativeTraces

| Child | Record type | Count |
| --- | --- | --- |
| NegTrace | [PcbSeparateTrace](#pcbseparatetrace) | 0..many |

## PcbNet

Width and Clearance are read-only views of positive assigned-class rules on the top copper layer, with independent fallbacks to the board defaults. Edit the class rules or assign a different class.

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |
| Enabled | boolean | yes | no | `True` | — | stored |
| Locked | boolean | no | no | `False` | — | stored |
| HideRatlines | boolean | no | no | `False` | — | stored |
| ShowLength | boolean | no | no | `False` | — | stored |
| CustomColor | boolean | no | no | `False` | — | stored |
| AllowLoops | boolean | no | no | `False` | — | stored |
| Highlighted | boolean | no | no | `False` | — | stored |
| HiddenId | integer | no | no | `-1` | — | stored |
| RouteMode | integer | no | no | `0` | — | stored |
| TraceColor | integer | no | no | `0` | — | stored |
| ActiveLine | integer | no | no | `-1` | — | stored |
| ActivePoint | integer | no | no | `-1` | — | stored |
| MeanderGap | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| Class | reference | yes | yes | — | — | relationship to `PcbNetClass` |

| Calculated or forwarded field | Access |
| --- | --- |
| Number | read-only |
| NetClass | read-only |
| Width | read-only |
| Clearance | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Pads | [PcbNetMembers](#pcbnetmembers) | 1..1 |
| Traces | [PcbTraces](#pcbtraces) | 1..1 |
| TeardropParams | [TeardropParameters](#teardropparameters) | 0..1 |
| Teardrops | [PcbTeardrops](#pcbteardrops) | 0..1 |

## PcbNetClass

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |
| Type | integer | no | no | `0` | — | stored |
| HiddenID | integer | no | no | `0` | — | stored |
| PriorityValue | integer | no | no | `0` | — | stored |
| MaxViasValue | integer | no | no | `0` | — | stored |
| AllLayers | boolean | no | no | `False` | — | stored |
| CheckLength | boolean | no | no | `False` | — | stored |
| AllVias | boolean | no | no | `False` | — | stored |
| PerformDRC | boolean | no | no | `False` | — | stored |
| RoutePriority | boolean | no | no | `False` | — | stored |
| RouteMaxVias | boolean | no | no | `False` | — | stored |
| RouteMaxIncorrectWay | boolean | no | no | `False` | — | stored |
| RouteAllLayers | boolean | no | no | `False` | — | stored |
| MaxUncoupledLength | number | no | no | `0` | shared length | stored |
| Tolerance | number | no | no | `0` | shared length | stored |
| Phase | number | no | no | `0` | shared length | stored |
| Phase_ErrorLength | number | no | no | `0` | shared length | stored |
| LengthDelta | number | no | no | `7.62` | shared length | stored |
| FixedLength | number | no | no | `-1` | shared length | stored |
| MaxIncorrectWayValue | number | no | no | `0` | unscaled | stored. Autorouting limit scalar, independent of display length units. |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| LayProperties | [PcbClassLayerProperties](#pcbclasslayerproperties) | 0..1 |
| AllowedVias | [PcbAllowedVias](#pcballowedvias) | 0..1 |
| RouteLayers | [PcbRouteLayers](#pcbroutelayers) | 0..1 |
| LengthResults | [PcbClassLengthResults](#pcbclasslengthresults) | 0..1 |

## PcbNetClasses

| Child | Record type | Count |
| --- | --- | --- |
| NetClass | [PcbNetClass](#pcbnetclass) | 0..many |

## PcbNetMember

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Pad | reference | yes | yes | — | — | relationship to `PcbPad` |

| Calculated or forwarded field | Access |
| --- | --- |
| PadIndex | read-only |
| ComponentIndex | read-only |

## PcbNetMembers

| Child | Record type | Count |
| --- | --- | --- |
| Item | [PcbNetMember](#pcbnetmember) | 0..many |

## PcbNets

| Child | Record type | Count |
| --- | --- | --- |
| Net | [PcbNet](#pcbnet) | 0..many |

## PcbNonSignalLayer

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | no | no | `''` | — | stored |
| Color | integer | no | no | `0` | — | stored |
| Side | integer | no | no | `0` | — | stored |
| Visible | boolean | no | no | — | — | stored. Optional layer-panel visibility supplied by the document. |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |

## PcbNonSignalLayers

| Child | Record type | Count |
| --- | --- | --- |
| NonSignal | [PcbNonSignalLayer](#pcbnonsignallayer) | 0..many |

## PcbOutlinePoint

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| Arc | boolean | yes | no | `False` | — | stored |

## PcbOutlinePoints

| Child | Record type | Count |
| --- | --- | --- |
| pt | [PcbOutlinePoint](#pcboutlinepoint) | 0..many |

## PcbPad

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Locked | boolean | yes | no | — | — | stored |
| Sided | boolean | yes | no | — | — | stored |
| DisableTopMask | integer | yes | no | — | — | stored |
| DisableBottomMask | integer | yes | no | — | — | stored |
| DisableTopPaste | integer | yes | no | — | — | stored |
| DisableBottomPaste | integer | yes | no | — | — | stored |
| CustomSwell_New | number | yes | no | — | shared length | stored. Unit-independent selections are -1000. |
| CustomShrink_New | number | yes | no | — | shared length | stored. Unit-independent selections are -1000. |
| PadHole | number | yes | yes | — | shared length | stored |
| PadHoleH | number | yes | yes | — | shared length | stored |
| PadHoleType | integer | yes | no | — | — | stored |
| SurfacePad | boolean | yes | no | — | — | stored |
| PadShape_New | integer | yes | no | — | — | stored. Pad-shape code: 0 ellipse, 1 obround, 2 rectangle, 3 polygon, 4 D-shape, 5 unnamed, 20 fiducial; other numeric codes remain explicit. |
| PadAngle | number | yes | no | — | radians | stored |
| PadShape_X | number | yes | no | — | shared length | stored |
| PadShape_Y | number | yes | no | — | shared length | stored |
| PadCorner | number | yes | no | — | percent | stored |
| PadWidth_New | number | yes | yes | — | shared length | stored. Main copper dimension; None means unavailable geometry. |
| PadHeight_New | number | yes | yes | — | shared length | stored. Main copper dimension; None means unavailable geometry. |
| Group | integer | yes | no | — | — | stored |
| Standard | boolean | yes | no | — | — | stored |
| PadMask_Percent | number | yes | no | — | percent | stored |
| PadMask_EdgeGap | number | yes | no | — | shared length | stored |
| PadMask_SegmentGap | number | yes | no | — | shared length | stored |
| PadMask_SegmentSide | number | yes | no | — | shared length | stored |
| StringNumber | text | yes | no | `''` | — | stored |
| Name | text | yes | no | `''` | — | stored |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| Id | integer | no | no | — | — | stored. Optional persistent public pad key; positional writers generate their own indices. |
| ShieldGroup | integer | no | no | `-1` | — | stored |
| SignalDelay | number | no | no | `0` | delay | stored |
| DirectNet | reference | yes | yes | — | — | relationship to `PcbNet` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| PadTerminalCount | read-only |
| Net | read-only |
| NetNumber | read-only |
| EffectiveBlindLayers | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| PadMask_TopSegments | [PasteSegments](#pastesegments) | 0..1 |
| PadMask_BotSegments | [PasteSegments](#pastesegments) | 0..1 |
| PadPoints_New | [Points](#points) | 0..1 |
| PadTerminal | [PadTerminal](#padterminal) | 0..many |
| HideLayer | [HiddenPadLayers](#hiddenpadlayers) | 0..1 |
| BlindLayer | [BlindPadLayers](#blindpadlayers) | 0..1 |
| CustomSpokes | [PadThermals](#padthermals) | 0..1 |
| TeardropParams | [TeardropParameters](#teardropparameters) | 0..1 |

## PcbPadLayer

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Lay | read-only |

## PcbPadThermal

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Type | integer | no | no | `0` | — | stored |
| Spoke | integer | no | no | `0` | — | stored |
| Width | number | no | no | `0` | shared length | stored |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Lay | read-only |

## PcbPads

| Child | Record type | Count |
| --- | --- | --- |
| Pad | [PcbPad](#pcbpad) | 0..many |

## PcbPairCenter

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| Type | integer | no | no | `0` | — | stored |
| PosTraceSide | integer | no | no | `-1` | — | stored |
| PosShieldGroup | integer | no | no | `-1` | — | stored |
| NegShieldGroup | integer | no | no | `-1` | — | stored |
| Necked | boolean | no | no | `False` | — | stored |
| Selected | boolean | no | no | `False` | — | stored |
| PhaseError | boolean | no | no | `False` | — | stored |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |
| Via | reference | yes | yes | — | — | relationship to `PcbViaStyle` |
| PosStartPoint | reference | yes | yes | — | — | relationship to `PcbTracePoint` |
| PosEndPoint | reference | yes | yes | — | — | relationship to `PcbTracePoint` |
| NegStartPoint | reference | yes | yes | — | — | relationship to `PcbTracePoint` |
| NegEndPoint | reference | yes | yes | — | — | relationship to `PcbTracePoint` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| Lay | read-only |
| ViaStyle | read-only |
| PosTrace_StartPoint | read-only |
| UnresolvedPosStartPointIndex | writable view |
| PosTrace_EndPoint | read-only |
| UnresolvedPosEndPointIndex | writable view |
| NegTrace_StartPoint | read-only |
| UnresolvedNegStartPointIndex | writable view |
| NegTrace_EndPoint | read-only |
| UnresolvedNegEndPointIndex | writable view |

| Child | Record type | Count |
| --- | --- | --- |
| PosPoints | [PcbPositivePoints](#pcbpositivepoints) | 0..1 |
| NegPoints | [PcbNegativePoints](#pcbnegativepoints) | 0..1 |

## PcbPairCenters

| Child | Record type | Count |
| --- | --- | --- |
| CenterPoint | [PcbPairCenter](#pcbpaircenter) | 0..many |

## PcbPairSegment

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| PosTrace | reference | yes | yes | — | — | relationship to `PcbTrace` |
| NegTrace | reference | yes | yes | — | — | relationship to `PcbTrace` |
| Start | reference | yes | yes | — | — | relationship to `PcbPairedPad`, `PcbPairCenter` |
| End | reference | yes | yes | — | — | relationship to `PcbPairedPad`, `PcbPairCenter` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| PosTraceIndex | read-only |
| NegTraceIndex | read-only |
| StartPoint | read-only |
| StartSegment | read-only |
| EndPoint | read-only |
| EndSegment | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| CenterPoints | [PcbPairCenters](#pcbpaircenters) | 1..1 |

## PcbPairSegments

| Child | Record type | Count |
| --- | --- | --- |
| Segment | [PcbPairSegment](#pcbpairsegment) | 0..many |

## PcbPairSidePoint

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| Meander | integer | no | no | `0` | — | stored |
| ShieldGroup | integer | no | no | `-1` | — | stored |
| Arc | boolean | no | no | `False` | — | stored |
| Selected | boolean | no | no | `False` | — | stored |
| MeanderAngle | number | no | no | `0` | angle | stored |
| Necked | boolean | no | no | `False` | — | stored |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |
| Via | reference | yes | yes | — | — | relationship to `PcbViaStyle` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| Lay | read-only |
| ViaStyle | read-only |

## PcbPairedPad

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| PosPad | reference | yes | yes | — | — | relationship to `PcbPad` |
| NegPad | reference | yes | yes | — | — | relationship to `PcbPad` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| PosPadIndex | read-only |
| PosComponentIndex | read-only |
| NegPadIndex | read-only |
| NegComponentIndex | read-only |

## PcbPairedPads

| Child | Record type | Count |
| --- | --- | --- |
| PadPoint | [PcbPairedPad](#pcbpairedpad) | 0..many |

## PcbPanel

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Type | integer | no | no | — | — | stored |
| BorderTabs | integer | no | no | — | — | stored |
| TabsDone | boolean | no | no | — | — | stored |
| KeepMaterial | boolean | no | no | — | — | stored |
| PanelizeSingle | boolean | no | no | — | — | stored |
| TabWidth | number | no | no | — | shared length | stored |
| TabRadius | number | no | no | — | shared length | stored |
| TabStep | number | no | no | — | shared length | stored |
| HoleDiam | number | no | no | — | shared length | stored |
| HoleStep | number | no | no | — | shared length | stored |
| HoleInset | number | no | no | — | shared length | stored |
| HoleKeepout | number | no | no | — | shared length | stored |
| CombinedRadius | number | no | no | — | shared length | stored |
| LeftGap | number | no | no | — | shared length | stored |
| RightGap | number | no | no | — | shared length | stored |
| TopGap | number | no | no | — | shared length | stored |
| BottomGap | number | no | no | — | shared length | stored |

| Child | Record type | Count |
| --- | --- | --- |
| HorzTabsX | [PcbPanelTabPositions](#pcbpaneltabpositions) | 0..1 |
| VertTabsY | [PcbPanelTabPositions](#pcbpaneltabpositions) | 0..1 |

## PcbPanelTabPosition

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Position | number | yes | no | — | shared length | stored |

## PcbPanelTabPositions

| Child | Record type | Count |
| --- | --- | --- |
| Item | [PcbPanelTabPosition](#pcbpaneltabposition) | 0..many |

## PcbPattern

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Type | integer | yes | no | — | — | stored |
| VariableParameter1 | boolean | yes | no | — | — | stored |
| VariableParameter2 | boolean | yes | no | — | — | stored |
| VariableParameter3 | boolean | yes | no | — | — | stored |
| VariableParameter4 | boolean | yes | no | — | — | stored |
| VariableParameter5 | boolean | yes | no | — | — | stored |
| Number1 | integer | yes | no | — | — | stored |
| Number2 | integer | yes | no | — | — | stored |
| Spacing1 | number | yes | no | — | shared length | stored |
| Spacing2 | number | yes | no | — | shared length | stored |
| Spacing3 | number | yes | no | — | shared length | stored |
| LockProperties | boolean | yes | no | — | — | stored |
| PatternOrientation | number | yes | no | — | orientation | stored |
| Width | number | yes | yes | — | shared length | stored |
| Height | number | yes | yes | — | shared length | stored |
| OriginCross | boolean | yes | no | — | — | stored |
| OriginCircle | boolean | yes | no | — | — | stored |
| OriginCommon | integer | yes | no | — | — | stored |
| OriginCourtyard | integer | yes | no | — | — | stored |
| Name_Description | text | yes | no | — | — | stored |
| Name_Unique | text | yes | no | — | — | stored |
| RecoveryCode | text | yes | no | — | — | stored |
| RecoveryCode_Generator | boolean | yes | no | — | — | stored |
| RecoveryCode_Model | boolean | yes | no | — | — | stored |
| Pattern_Manufacturer | text | no | no | — | — | stored |
| PadCorner | number | yes | no | — | percent | stored |
| PadShape_X | number | yes | no | — | shared length | stored |
| PadShape_Y | number | yes | no | — | shared length | stored |
| PadWidth | number | yes | yes | — | shared length | stored |
| PadHeight | number | yes | yes | — | shared length | stored |
| PadShape | integer | yes | no | — | — | stored. Pad-shape code: 0 ellipse, 1 obround, 2 rectangle, 3 polygon, 4 D-shape, 5 unnamed, 20 fiducial; other numeric codes remain explicit. |
| SurfacePad | boolean | yes | no | — | — | stored |
| PadHole | number | yes | no | — | shared length | stored |
| PadHoleH | number | yes | no | — | shared length | stored |
| PadHoleType | integer | yes | no | — | — | stored |
| TopMask_State | integer | yes | no | — | — | stored |
| BotMask_State | integer | yes | no | — | — | stored |
| TopPaste_State | integer | yes | no | — | — | stored |
| BotPaste_State | integer | yes | no | — | — | stored |
| CustomSwell_New | number | yes | no | — | shared length | stored. Unit-independent selections are -1000. |
| CustomShrink_New | number | yes | no | — | shared length | stored. Unit-independent selections are -1000. |
| PadMask_Percent | number | yes | no | — | percent | stored |
| PadMask_EdgeGap | number | yes | no | — | shared length | stored |
| PadMask_SegmentGap | number | yes | no | — | shared length | stored |
| PadMask_SegmentSide | number | yes | no | — | shared length | stored |
| OriginX | number | yes | no | — | shared length | stored |
| OriginY | number | yes | no | — | shared length | stored |
| Mounting | integer | yes | no | — | — | stored |
| Pattern_CategoryName | text | no | no | — | — | stored |
| Pattern_CategoryIndex | integer | no | no | — | — | stored |
| Datasheet | text | no | no | — | — | stored |
| Sided | boolean | no | no | — | — | stored |
| RefDes | text | no | no | — | — | stored |
| Name | text | yes | no | `''` | — | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| PadTerminalCount | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Pattern_CategoryTypes | [Classifications](#classifications) | 0..1 |
| PossibleNames | [PossibleNames](#possiblenames) | 0..1 |
| PadMask_TopSegments | [PasteSegments](#pastesegments) | 0..1 |
| PadMask_BotSegments | [PasteSegments](#pastesegments) | 0..1 |
| Pads | [PcbPads](#pcbpads) | 0..1 |
| Shapes | [PcbPatternDrawings](#pcbpatterndrawings) | 0..1 |
| Holes | [PcbHoles](#pcbholes) | 0..1 |
| Dimensions | [PcbPatternDimensions](#pcbpatterndimensions) | 0..1 |
| Model3D | [Model3D](#model3d) | 0..1 |
| PadPoints | [Points](#points) | 0..1 |
| PadTerminal | [PadTerminal](#padterminal) | 0..many |

## PcbPatternDimension

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | — | — | stored |
| Locked | boolean | yes | no | — | — | stored |
| Type | integer | yes | no | — | — | stored |
| Layer | integer | yes | no | — | — | stored |
| X1 | number | yes | no | — | shared length | stored |
| Y1 | number | yes | no | — | shared length | stored |
| X2 | number | yes | no | — | shared length | stored |
| Y2 | number | yes | no | — | shared length | stored |
| XD | number | yes | no | — | shared length | stored |
| YD | number | yes | no | — | shared length | stored |
| ArrowSize | number | yes | no | — | shared length | stored |
| Units | integer | yes | no | — | — | stored |
| VectorFont | boolean | yes | no | — | — | stored |
| FontName | text | yes | no | — | — | stored |
| FontSize | number | yes | no | — | font size | stored |
| FontScale | number | yes | no | — | ratio | stored |
| FontWidth | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| ShowUnits | boolean | yes | no | — | — | stored |
| Angle | number | yes | no | — | angle | stored |
| ExternalRadius | number | yes | no | — | selection | stored |
| PointerMode | integer | yes | no | — | — | stored |
| PointerText | text | yes | no | — | — | stored |
| Group | integer | yes | no | — | — | stored |
| FontMono | boolean | no | no | `False` | — | stored |
| Anchor1 | integer | yes | yes | `None` | — | stored. Fixed anchor on a physical attachment. Vertices have their own identity. |
| Anchor2 | integer | yes | yes | `None` | — | stored. Fixed anchor on a physical attachment. Vertices have their own identity. |
| Attachment1 | reference | yes | yes | — | — | relationship to `PcbPad`, `Hole`, `PcbPatternDrawing`, `PadTerminal`, `Point` |
| AttachmentContainer1 | reference | yes | yes | — | — | relationship to `PcbPad`, `PcbPatternDrawing`, `PadTerminal` |
| Attachment2 | reference | yes | yes | — | — | relationship to `PcbPad`, `Hole`, `PcbPatternDrawing`, `PadTerminal`, `Point` |
| AttachmentContainer2 | reference | yes | yes | — | — | relationship to `PcbPad`, `PcbPatternDrawing`, `PadTerminal` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| Connected1 | read-only |
| Object1 | read-only |
| SubObject1 | read-only |
| Point1 | read-only |
| Connected2 | read-only |
| Object2 | read-only |
| SubObject2 | read-only |
| Point2 | read-only |

## PcbPatternDimensions

| Child | Record type | Count |
| --- | --- | --- |
| Dimension | [PcbPatternDimension](#pcbpatterndimension) | 0..many |

## PcbPatternDrawing

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Type | integer | yes | no | — | — | stored |
| Locked | boolean | yes | no | — | — | stored |
| Layer | integer | yes | no | — | — | stored |
| FontName | text | yes | no | — | — | stored |
| VectorFont | boolean | yes | no | — | — | stored |
| FontSize | number | yes | no | — | font size | stored |
| FontScale | number | yes | no | — | ratio | stored |
| FontWidth | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| FontMono | boolean | no | no | `False` | — | stored |
| Width | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| TextAngle | number | yes | no | — | radians | stored |
| TextHorz | integer | yes | no | — | — | stored |
| TextVert | integer | yes | no | — | — | stored |
| TextAlign | integer | yes | no | — | — | stored |
| LineSpacing | number | yes | no | — | ratio | stored |
| AllLayers | boolean | yes | no | — | — | stored |
| Group | integer | yes | no | — | — | stored |
| MarkingGenerated | boolean | no | no | `False` | — | stored |
| ShieldGroup | integer | no | no | `-1` | — | stored |
| Pad | reference | yes | yes | — | — | relationship to `PcbPad` |
| UserField | integer or reference | yes | no | — | — | relationship to `PcbUserField` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| PadId | read-only |
| TextShow | writable view |

| Child | Record type | Count |
| --- | --- | --- |
| Points_New | [Points](#points) | 0..1 |
| TextLine | [TextLines](#textlines) | 0..1 |

## PcbPatternDrawings

| Child | Record type | Count |
| --- | --- | --- |
| Shape | [PcbPatternDrawing](#pcbpatterndrawing) | 0..many |

## PcbPositivePoints

| Child | Record type | Count |
| --- | --- | --- |
| PosPoint | [PcbPairSidePoint](#pcbpairsidepoint) | 0..many |

## PcbPositiveTraces

| Child | Record type | Count |
| --- | --- | --- |
| PosTrace | [PcbSeparateTrace](#pcbseparatetrace) | 0..many |

## PcbPourFill

| Child | Record type | Count |
| --- | --- | --- |
| Lines | [PcbFillLines](#pcbfilllines) | 0..1 |
| SpokeLine | [PcbSpokeLines](#pcbspokelines) | 0..1 |
| Polygons | [PcbFillPolygons](#pcbfillpolygons) | 0..1 |
| Regions | [PcbPourRegions](#pcbpourregions) | 0..1 |

## PcbPourRegion

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Number | integer | yes | no | `0` | — | stored. Nonnegative classification label, unique within this fill. |

## PcbPourRegions

Available calculated classification. Absence means unavailable, including when fill geometry exists.

| Child | Record type | Count |
| --- | --- | --- |
| Region | [PcbPourRegion](#pcbpourregion) | 0..many |

## PcbRatline

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | no | no | `True` | — | stored |
| Hidden | boolean | no | no | `False` | — | stored |
| X1 | number | no | no | `0` | shared length | stored |
| Y1 | number | no | no | `0` | shared length | stored |
| X2 | number | no | no | `0` | shared length | stored |
| Y2 | number | no | no | `0` | shared length | stored |
| Pad1 | reference | yes | yes | — | — | relationship to `PcbPad` |
| Pad2 | reference | yes | yes | — | — | relationship to `PcbPad` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| PadIndex1 | read-only |
| Component1 | read-only |
| ComponentIndex1 | read-only |
| PadIndex2 | read-only |
| Component2 | read-only |
| ComponentIndex2 | read-only |

## PcbRatlines

| Child | Record type | Count |
| --- | --- | --- |
| Ratline | [PcbRatline](#pcbratline) | 0..many |

## PcbRemovedDifferentialPair

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | no | no | `''` | — | stored |
| Enabled | boolean | no | no | `True` | — | stored |
| CustomColor | boolean | no | no | `False` | — | stored |
| TraceColor | integer | no | no | `0` | — | stored |
| Class | reference | yes | yes | — | — | relationship to `PcbNetClass` |
| PosNet | reference | yes | yes | — | — | relationship to `PcbNet` |
| NegNet | reference | yes | yes | — | — | relationship to `PcbNet` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| NetClass | read-only |
| PosNetIndex | read-only |
| NegNetIndex | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| PadPoints | [PcbPairedPads](#pcbpairedpads) | 0..1 |
| Segments | [PcbPairSegments](#pcbpairsegments) | 0..1 |

## PcbRemovedDifferentialPairs

| Child | Record type | Count |
| --- | --- | --- |
| RemovedDifferentialPair | [PcbRemovedDifferentialPair](#pcbremoveddifferentialpair) | 0..many |

## PcbRouteLayer

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | no | no | `True` | — | stored |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Lay | read-only |

## PcbRouteLayers

| Child | Record type | Count |
| --- | --- | --- |
| Item | [PcbRouteLayer](#pcbroutelayer) | 0..many |

## PcbRoutingSettings

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| PadClearance | number | no | no | `0` | shared length | stored |
| BoardClearance | number | no | no | `0` | shared length | stored |
| ViaSize | number | no | no | `0` | shared length | stored |
| FanoutLength | number | no | no | `0` | shared length | stored |
| ViaHole | number | no | no | `0` | shared length | stored |
| Router | integer | no | no | `0` | — | stored |
| ViaApply | integer | no | no | `0` | — | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| TraceWidth | writable view |
| TraceClearance | writable view |

## PcbSeparateTrace

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Selected | boolean | no | no | `False` | — | stored |
| Group | reference | yes | yes | — | — | relationship to `PcbGroup` |
| NetTrace | reference | yes | yes | — | — | relationship to `PcbTrace` |
| Target1 | reference | yes | yes | — | — | relationship to `PcbPad`, `PcbTracePoint`, `PcbPairCenter`, `PcbPairSidePoint` |
| Target2 | reference | yes | yes | — | — | relationship to `PcbPad`, `PcbTracePoint`, `PcbPairCenter`, `PcbPairSidePoint` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| GroupId | read-only |
| TraceId | read-only |
| Connected1 | read-only |
| Object1 | read-only |
| SubObject1 | read-only |
| Point1 | read-only |
| Connected2 | read-only |
| Object2 | read-only |
| SubObject2 | read-only |
| Point2 | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Points | [PcbTracePoints](#pcbtracepoints) | 1..1 |

## PcbSettings

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| GridEnabled | boolean | no | no | — | — | stored |
| GridSnap | boolean | no | no | — | — | stored |
| YGridIdentical | boolean | no | no | — | — | stored |
| OriginEnabled | boolean | no | no | — | — | stored |
| FlipTextAuto | boolean | no | no | — | — | stored |
| AssyPads | boolean | no | no | — | — | stored |
| AssySilk | boolean | no | no | — | — | stored |
| AssyPatBorders | boolean | no | no | — | — | stored |
| AssyBoardOutline | boolean | no | no | — | — | stored |
| EditInactiveLayer | boolean | no | no | — | — | stored |
| StackLength | boolean | no | no | — | — | stored |
| SignalDelayLength | boolean | no | no | — | — | stored |
| ShowCompFiducials | boolean | no | no | — | — | stored |
| AxisColor | integer | no | no | — | — | stored |
| JumperLayer | integer | no | no | — | — | stored |
| LayerDisplayMode | integer | no | no | — | — | stored |
| GridSize | number | no | no | — | shared length | stored |
| YGridSize | number | no | no | — | shared length | stored |
| SilkLineWidth | number | no | no | — | shared length | stored |
| TableLineWidth | number | no | no | — | shared length | stored |
| TitlesLineWidth | number | no | no | — | shared length | stored |
| BoardOutlineWidth | number | no | no | — | shared length | stored |
| AssemblyWidth | number | no | no | — | shared length | stored |
| CompOutlineWidth | number | no | no | — | shared length | stored |
| CourtyardWidth | number | no | no | — | shared length | stored |
| SolderMaskSwell | number | no | no | — | shared length | stored |
| PasteMaskShrink | number | no | no | — | shared length | stored |

| Child | Record type | Count |
| --- | --- | --- |
| Routing | [PcbRoutingSettings](#pcbroutingsettings) | 0..1 |
| LayerPanel | [PcbLayerPanel](#pcblayerpanel) | 0..1 |

## PcbSheetSettings

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| SheetWidth | number | no | no | — | shared length | stored |
| SheetHeight | number | no | no | — | shared length | stored |
| LeftMargin | number | no | no | — | shared length | stored |
| TopMargin | number | no | no | — | shared length | stored |
| RightMargin | number | no | no | — | shared length | stored |
| BottomMargin | number | no | no | — | shared length | stored |
| DisplayTitles | boolean | no | no | — | — | stored |
| DisplaySheet | boolean | no | no | — | — | stored |

| Child | Record type | Count |
| --- | --- | --- |
| BorderZones | [PcbBorderZones](#pcbborderzones) | 0..1 |
| TitleBlocks | [PcbTitleBlocks](#pcbtitleblocks) | 0..1 |

## PcbSpokeLine

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X1 | number | no | no | `0` | shared length | stored |
| Y1 | number | no | no | `0` | shared length | stored |
| X2 | number | no | no | `0` | shared length | stored |
| Y2 | number | no | no | `0` | shared length | stored |
| Width | number | no | no | `0` | shared length | stored |
| Region | reference | yes | yes | — | — | relationship to `PcbPourRegion` |

| Calculated or forwarded field | Access |
| --- | --- |
| RegionId | read-only |

## PcbSpokeLines

| Child | Record type | Count |
| --- | --- | --- |
| Line | [PcbSpokeLine](#pcbspokeline) | 0..many |

## PcbTable

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | no | no | `False` | — | stored |
| Selected | boolean | no | no | `False` | — | stored |
| Locked | boolean | no | no | `False` | — | stored |
| DefVectorFont | boolean | no | no | `False` | — | stored |
| HideBorder | boolean | no | no | `False` | — | stored |
| PanelExclude | boolean | no | no | `False` | — | stored |
| DefFontMono | boolean | no | no | `False` | — | stored |
| Layer | integer | no | no | `0` | — | stored |
| DefAlign | integer | no | no | `0` | — | stored |
| Orientation | integer | no | no | `0` | — | stored |
| DefFontColor | integer | no | no | `0` | — | stored |
| DocType | integer | no | no | `0` | — | stored |
| DocUnits | integer | no | no | `0` | — | stored |
| DefFontSize | number | no | no | `0` | font size | stored |
| DefCellWidth | number | no | no | `0` | shared length | stored |
| DefCellHeight | number | no | no | `0` | shared length | stored |
| X1 | number | no | no | `0` | shared length | stored |
| Y1 | number | no | no | `0` | shared length | stored |
| X2 | number | no | no | `0` | shared length | stored |
| Y2 | number | no | no | `0` | shared length | stored |
| DefFontWidth | number | no | no | `0` | shared length | stored. Units apply only to nonnegative values. |
| DefFontScale | number | no | no | `0` | ratio | stored |
| DefLineSpacing | number | no | no | `0` | ratio | stored |
| DefFontName | text | no | no | `''` | — | stored |
| Name | text | no | no | `''` | — | stored |
| Supplier | text | no | no | `''` | — | stored |
| Group | reference | yes | yes | — | — | relationship to `PcbGroup` |
| NonSignalLayer | reference | yes | yes | — | — | relationship to `PcbNonSignalLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| GroupId | read-only |
| NonSignal | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Cells | [TableCells](#tablecells) | 0..1 |
| ColWidths | [ColumnWidths](#columnwidths) | 0..1 |
| RowHeights | [RowHeights](#rowheights) | 0..1 |
| AutoUpdate | [PcbTableUpdate](#pcbtableupdate) | 0..1 |
| RowComponents | [PcbTableComponentRows](#pcbtablecomponentrows) | 0..1 |

## PcbTableComponentRow

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Item | [PcbTableRowComponent](#pcbtablerowcomponent) | 0..many |

## PcbTableComponentRows

| Child | Record type | Count |
| --- | --- | --- |
| Row | [PcbTableComponentRow](#pcbtablecomponentrow) | 0..many |

## PcbTableRowComponent

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Component | reference | yes | yes | — | — | relationship to `PcbComponent` |

| Calculated or forwarded field | Access |
| --- | --- |
| ComponentIndex | read-only |
| UnresolvedComponentIndex | writable view |

## PcbTableUpdate

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| RowType | integer | no | no | — | — | stored |
| PickOffX | number | no | no | — | shared length | stored |
| PickOffY | number | no | no | — | shared length | stored |
| Header | boolean | no | no | — | — | stored |
| BomRowNumber | boolean | no | no | — | — | stored |
| BomTotal | boolean | no | no | — | — | stored |
| PickMirror | boolean | no | no | — | — | stored |
| PickOrigin | boolean | no | no | — | — | stored |
| AssemblyName | text | no | no | — | — | stored |
| Separator | text | no | no | — | — | stored |
| Variant | reference | yes | yes | — | — | relationship to `PcbAssemblyVariant` |

| Calculated or forwarded field | Access |
| --- | --- |
| AssemblyVariant | read-only |
| UnresolvedAssemblyVariant | writable view |

| Child | Record type | Count |
| --- | --- | --- |
| Columns | [PcbTableUpdateColumns](#pcbtableupdatecolumns) | 0..1 |

## PcbTableUpdateColumn

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Type | integer | no | no | — | — | stored |
| TextAlign | integer | no | no | — | — | stored |
| Width | number | no | no | — | shared length | stored |
| Name | text | no | no | `''` | — | stored |
| Title | text | no | no | `''` | — | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |

## PcbTableUpdateColumns

| Child | Record type | Count |
| --- | --- | --- |
| Column | [PcbTableUpdateColumn](#pcbtableupdatecolumn) | 0..many |

## PcbTables

| Child | Record type | Count |
| --- | --- | --- |
| Table | [PcbTable](#pcbtable) | 0..many |

## PcbTeardrop

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| DrawX | number | no | no | `0` | shared length | stored |
| DrawY | number | no | no | `0` | shared length | stored |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| Lay | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Points | [Points](#points) | 0..1 |

## PcbTeardrops

| Child | Record type | Count |
| --- | --- | --- |
| Teardrop | [PcbTeardrop](#pcbteardrop) | 0..many |

## PcbTitleBlock

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |
| Width | number | yes | no | `0` | shared length | stored |
| Height | number | yes | no | `0` | shared length | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| Position | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Cells | [PcbTitleCells](#pcbtitlecells) | 0..1 |
| Contents | [PcbTitleFields](#pcbtitlefields) | 0..1 |
| ColWidths | [ColumnWidths](#columnwidths) | 0..1 |
| RowHeights | [RowHeights](#rowheights) | 0..1 |

## PcbTitleBlocks

| Child | Record type | Count |
| --- | --- | --- |
| TitleBlock | [PcbTitleBlock](#pcbtitleblock) | 0..6 |

## PcbTitleCell

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Edges | tuple | yes | no | — | — | stored |
| ↳ TopLine | boolean | yes | no | False | — |  |
| ↳ BottomLine | boolean | yes | no | False | — |  |
| ↳ LeftLine | boolean | yes | no | False | — |  |
| ↳ RightLine | boolean | yes | no | False | — |  |
| Field | reference | yes | yes | — | — | relationship to `TitleField` |

| Calculated or forwarded field | Access |
| --- | --- |
| Column | read-only |
| Row | read-only |
| FieldId | read-only |

## PcbTitleCells

| Child | Record type | Count |
| --- | --- | --- |
| Cell | [PcbTitleCell](#pcbtitlecell) | 0..many |

## PcbTitleFields

| Child | Record type | Count |
| --- | --- | --- |
| Content | [TitleField](#titlefield) | 0..many |

## PcbTrace

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Selected | boolean | no | no | `False` | — | stored |
| Group | reference | yes | yes | — | — | relationship to `PcbGroup` |
| Target1 | reference | yes | yes | — | — | relationship to `PcbPad`, `PcbTracePoint`, `PcbPairCenter`, `PcbPairSidePoint` |
| Target2 | reference | yes | yes | — | — | relationship to `PcbPad`, `PcbTracePoint`, `PcbPairCenter`, `PcbPairSidePoint` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| GroupId | read-only |
| SeparateTrace | read-only |
| PairSeparateTrace | read-only |
| Connected1 | read-only |
| Object1 | read-only |
| SubObject1 | read-only |
| Point1 | read-only |
| Connected2 | read-only |
| Object2 | read-only |
| SubObject2 | read-only |
| Point2 | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Points | [PcbTracePoints](#pcbtracepoints) | 1..1 |
| ConnectedTeardrops | [PcbTraceTeardrops](#pcbtraceteardrops) | 0..1 |

## PcbTracePoint

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| Width | number | no | no | `-1` | shared length | stored. Unit-independent selections are -1. |
| Jumper | integer | no | no | `0` | — | stored |
| Meander | integer | no | no | `0` | — | stored |
| ShieldGroup | integer | no | no | `-1` | — | stored |
| Arc | boolean | no | no | `False` | — | stored |
| Selected | boolean | no | no | `False` | — | stored |
| PairNecked | boolean | no | no | `False` | — | stored |
| PhaseFwd | number | no | yes | `None` | shared length | stored. Calculated phase length, absent when unavailable. |
| PhaseBack | number | no | yes | `None` | shared length | stored. Calculated phase length, absent when unavailable. |
| MeanderAngle | number | no | no | `0` | angle | stored |
| Layer | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |
| Via | reference | yes | yes | — | — | relationship to `PcbViaStyle` |
| PairTarget | reference | yes | yes | — | — | relationship to `PcbPairCenter`, `PcbPairSidePoint` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| Lay | read-only |
| ViaStyle | read-only |
| PairPoint | read-only |
| PairSubPoint | read-only |

## PcbTracePoints

| Child | Record type | Count |
| --- | --- | --- |
| Point | [PcbTracePoint](#pcbtracepoint) | 0..many |

## PcbTraceTeardrop

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Teardrop | reference | yes | yes | — | — | relationship to `PcbTeardrop` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |

## PcbTraceTeardrops

| Child | Record type | Count |
| --- | --- | --- |
| Item | [PcbTraceTeardrop](#pcbtraceteardrop) | 0..many |

## PcbTraces

| Child | Record type | Count |
| --- | --- | --- |
| Trace | [PcbTrace](#pcbtrace) | 0..many |

## PcbUserField

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored. User-visible field name. |
| Value | text | yes | no | `''` | — | stored. Field text or link. |
| Type | integer | yes | no | `0` | — | stored. 0 Text, 1 Link. |
| SilkShow | integer | no | no | `0` | — | stored |
| SilkAlign | integer | no | no | `0` | — | stored |
| SilkHorz | integer | no | no | `0` | — | stored |
| SilkVert | integer | no | no | `0` | — | stored |
| SilkX | number | no | no | `0` | shared length | stored |
| SilkY | number | no | no | `0` | shared length | stored |
| SilkAngle | number | no | no | `0` | radians | stored |
| AssyShow | integer | no | no | `0` | — | stored |
| AssyAlign | integer | no | no | `0` | — | stored |
| AssyHorz | integer | no | no | `0` | — | stored |
| AssyVert | integer | no | no | `0` | — | stored |
| AssyX | number | no | no | `0` | shared length | stored |
| AssyY | number | no | no | `0` | shared length | stored |
| AssyAngle | number | no | no | `0` | radians | stored |

## PcbUserFields

| Child | Record type | Count |
| --- | --- | --- |
| UserField | [PcbUserField](#pcbuserfield) | 0..many |

## PcbVectorPicture

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Width | number | no | no | `0` | shared length | stored |
| Height | number | no | no | `0` | shared length | stored |

| Child | Record type | Count |
| --- | --- | --- |
| Polygons | [PcbVectorPolygons](#pcbvectorpolygons) | 0..1 |

## PcbVectorPoint

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |

## PcbVectorPoints

| Child | Record type | Count |
| --- | --- | --- |
| Item | [PcbVectorPoint](#pcbvectorpoint) | 0..many |

## PcbVectorPolygon

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Points | [PcbVectorPoints](#pcbvectorpoints) | 0..1 |

## PcbVectorPolygons

| Child | Record type | Count |
| --- | --- | --- |
| Polygon | [PcbVectorPolygon](#pcbvectorpolygon) | 0..many |

## PcbViaStyle

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |
| Size | number | yes | no | `0` | shared length | stored |
| HoleSize | number | yes | no | `0` | shared length | stored |
| SpanFrom | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |
| SpanTo | reference | yes | yes | — | — | relationship to `PcbCopperLayer` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| Span | read-only |
| Through | read-only |
| FromLayer | read-only |
| ToLayer | read-only |
| Lay1 | read-only |
| Lay2 | read-only |

## PcbViaStyles

| Child | Record type | Count |
| --- | --- | --- |
| ViaStyle | [PcbViaStyle](#pcbviastyle) | 0..many |

## Point

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |

## Points

| Child | Record type | Count |
| --- | --- | --- |
| pt | [Point](#point) | 0..many |

## PossibleName

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |

## PossibleNames

| Child | Record type | Count |
| --- | --- | --- |
| PossibleName | [PossibleName](#possiblename) | 0..many |

## Prices

| Child | Record type | Count |
| --- | --- | --- |
| Quote | [Quote](#quote) | 0..many |

## ProjectFolders

| Child | Record type | Count |
| --- | --- | --- |
| Folder | [LibraryPath](#librarypath) | 0..many |

## ProjectLibraries

| Child | Record type | Count |
| --- | --- | --- |
| Lib | [LibraryPath](#librarypath) | 0..many |

## Quote

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Quantity | integer | yes | no | `0` | — | stored |
| Price | number | yes | no | `0` | currency | stored. Unit price in the supplier currency. |

## RowHeight

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Height | number | yes | no | `0` | shared length | stored |

## RowHeights

| Child | Record type | Count |
| --- | --- | --- |
| pt | [RowHeight](#rowheight) | 0..many |

## SchematicHierarchyBlock

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Id | integer | yes | no | — | — | stored |
| Name | text | yes | no | `''` | — | stored |

## SchematicHierarchyBlocks

| Child | Record type | Count |
| --- | --- | --- |
| UId | [SchematicHierarchyBlock](#schematichierarchyblock) | 0..many |

## SchematicHierarchyPath

| Child | Record type | Count |
| --- | --- | --- |
| Item | [SchematicHierarchyPathItem](#schematichierarchypathitem) | 0..many |

## SchematicHierarchyPathItem

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Block | reference | yes | yes | — | — | relationship to `SchematicHierarchyBlock` |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |

## SchematicHierarchySheet

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |
| Number | integer | yes | no | — | — | stored. Linked schematic sheet identifier, independent of PCB order. |

| Child | Record type | Count |
| --- | --- | --- |
| UpdateIds | [SchematicHierarchyBlocks](#schematichierarchyblocks) | 0..1 |

## SchematicHierarchySheets

| Child | Record type | Count |
| --- | --- | --- |
| HSheet | [SchematicHierarchySheet](#schematichierarchysheet) | 0..many |

## Slots

| Child | Record type | Count |
| --- | --- | --- |
| Slot | [LibrarySlot](#libraryslot) | 0..many |

## Subfolders

| Child | Record type | Count |
| --- | --- | --- |
| Folder | [LibrarySubfolder](#librarysubfolder) | 0..many |

## Suppliers

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| PartNumber | text | no | no | `''` | — | stored |
| Manufacturer | text | no | no | `''` | — | stored |
| Pattern | text | no | no | `''` | — | stored |
| Supplier | text | no | no | `''` | — | stored |
| SourceLocator | text | no | no | `''` | — | stored |
| Currency | text | no | no | `''` | — | stored |
| MainSupplier | boolean | no | no | — | — | stored |

| Child | Record type | Count |
| --- | --- | --- |
| Prices | [Prices](#prices) | 0..1 |

## TableCells

| Child | Record type | Count |
| --- | --- | --- |
| Cell | [Cell](#cell) | 0..many |

## TeardropParameters

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| PadVia | integer | no | no | `0` | — | stored |
| Smd | integer | no | no | `0` | — | stored |
| Trace | integer | no | no | `0` | — | stored |
| TJunc | integer | no | no | `0` | — | stored |
| PadViaWidth | number | no | no | `0` | percent | stored |
| PadViaLength | number | no | no | `0` | percent | stored |
| SmdWidth | number | no | no | `0` | percent | stored |
| SmdLength | number | no | no | `0` | percent | stored |
| TraceLength | number | no | no | `0` | percent | stored |
| TJuncLength | number | no | no | `0` | percent | stored |

## TextLine

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Text | text | no | yes | `''` | — | stored. Literal text, or calculated content while bound to a component field. |

## TextLines

| Child | Record type | Count |
| --- | --- | --- |
| pt | [TextLine](#textline) | 0..many |

## TitleField

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| FOrientation | boolean | yes | no | — | — | stored |
| FontSize | number | yes | no | — | font size | stored |
| FontType | integer | yes | no | — | — | stored |
| Align | integer | yes | no | — | — | stored |
| FontColor | integer | yes | no | — | — | stored |
| Text | text | yes | no | — | — | stored |
| FontName | text | yes | no | — | — | stored |
| VectorFont | boolean | yes | no | — | — | stored |
| FontWidth | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| FontScale | number | yes | no | — | ratio | stored |
| LineSpacing | number | yes | no | — | ratio | stored |
| Placement | tuple | yes | no | — | — | stored |
| ↳ X1 | number | yes | no | 0 | shared length |  |
| ↳ Y1 | number | yes | no | 0 | shared length |  |
| ↳ X2 | number | yes | no | 0 | shared length |  |
| ↳ Y2 | number | yes | no | 0 | shared length |  |
| FontMono | boolean | no | no | `False` | — | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |

## UserField

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored. User-visible field name. |
| Value | text | yes | no | `''` | — | stored. Field text or link. |
| Type | integer | yes | no | `0` | — | stored. 0 Text, 1 Link. |

## UserFields

| Child | Record type | Count |
| --- | --- | --- |
| UserField | [UserField](#userfield) | 0..many |
