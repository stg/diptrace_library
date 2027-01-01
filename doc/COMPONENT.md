# Component library model reference

Generated from `component_schema()`. Use this as a lookup reference; start with the
[getting started](GETTING_STARTED.md), [API reference](API.md) and [model guide](MODEL.md).

Normal ELI, component ASC and ELIXML imports share these definitions. Record type names
identify schemas; owned-child names are the names used in paths. Fields hold
values, while children hold records or ordered collections. Tuple members are
named below their field. Calculated and forwarded fields are listed separately.

The main hierarchy is `/Library/{Categories,Subfolders,Components}`.
A component owns its shared descriptions, user fields, supplier data,
parts and optional physical pattern. Each part owns its symbol pins,
drawings, groups, value and simulation data. Secondary parts can own
separate descriptions and a separate user field list. The first
part uses the component descriptions and user fields in all three
formats. Shared part accessors refer to the component.
Pin-to-pad selections refer to the component's physical pattern.

Symbol text is authored template content. Selecting a placement field
does not replace that text with a placed component's current value.

Shared lengths use three units per millimetre. Unspecified units and enum
meanings are left unspecified rather than inferred from field names. Descriptions
list established enum meanings; other typed compatibility values remain valid.
Symbol and footprint angles retain their distinct documented units.
A symbol template does not impose the placed schematic quarter-turn rule
on physical pad or 3D geometry.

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

[CatalogCategory](#catalogcategory) · [CatalogSubtype](#catalogsubtype) · [CatalogType](#catalogtype) · [Categories](#categories) · [CategoryType](#categorytype) · [Classifications](#classifications) · [ComponentDocument](#componentdocument) · [ComponentLibrary](#componentlibrary) · [InternalConnections](#internalconnections) · [LibraryClassification](#libraryclassification) · [LibraryClassifications](#libraryclassifications) · [LibraryComponent](#librarycomponent) · [LibraryComponents](#librarycomponents) · [LibraryDimension](#librarydimension) · [LibraryDimensions](#librarydimensions) · [LibraryHole](#libraryhole) · [LibraryHoles](#libraryholes) · [LibraryPad](#librarypad) · [LibraryPads](#librarypads) · [LibraryPart](#librarypart) · [LibraryParts](#libraryparts) · [LibraryPatternDrawing](#librarypatterndrawing) · [LibraryPatternDrawings](#librarypatterndrawings) · [LibraryPin](#librarypin) · [LibraryPins](#librarypins) · [LibrarySubfolder](#librarysubfolder) · [LibrarySymbolDrawing](#librarysymboldrawing) · [LibrarySymbolDrawings](#librarysymboldrawings) · [Model3D](#model3d) · [ModelBody](#modelbody) · [ModelLine](#modelline) · [ModelOffset](#modeloffset) · [ModelRotate](#modelrotate) · [ModelZoom](#modelzoom) · [PadTerminal](#padterminal) · [PasteSegment](#pastesegment) · [PasteSegments](#pastesegments) · [Pattern](#pattern) · [PatternInternalConnection](#patterninternalconnection) · [PatternLocalGroup](#patternlocalgroup) · [PatternLocalGroups](#patternlocalgroups) · [Point](#point) · [Points](#points) · [PossibleName](#possiblename) · [PossibleNames](#possiblenames) · [Prices](#prices) · [Quote](#quote) · [Subfolders](#subfolders) · [Suppliers](#suppliers) · [TextLine](#textline) · [TextLines](#textlines) · [UserField](#userfield) · [UserFields](#userfields)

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

## Classifications

| Child | Record type | Count |
| --- | --- | --- |
| CategoryType | [CategoryType](#categorytype) | 0..many |

## ComponentDocument

| Child | Record type | Count |
| --- | --- | --- |
| Library | [ComponentLibrary](#componentlibrary) | 1..1 |

## ComponentLibrary

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `'Library'` | — | stored |
| Hint | text | yes | no | `'Untitled Library'` | — | stored |

| Child | Record type | Count |
| --- | --- | --- |
| Categories | [Categories](#categories) | 0..1 |
| Subfolders | [Subfolders](#subfolders) | 0..1 |
| Components | [LibraryComponents](#librarycomponents) | 0..1 |

## InternalConnections

| Child | Record type | Count |
| --- | --- | --- |
| IntCon | [PatternInternalConnection](#patterninternalconnection) | 0..many |

## LibraryClassification

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| TypeDefinition | reference | yes | yes | — | — | relationship to `CatalogType` |
| SubTypeDefinition | reference | yes | yes | — | — | relationship to `CatalogSubtype` |

| Calculated or forwarded field | Access |
| --- | --- |
| Type | writable view |
| TypeIndex | writable view |
| SubType | writable view |
| SubTypeIndex | writable view |

## LibraryClassifications

| Child | Record type | Count |
| --- | --- | --- |
| CategoryType | [LibraryClassification](#libraryclassification) | 0..many |

## LibraryComponent

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |
| RefDes | text | yes | no | `''` | — | stored |
| Manufacturer | text | yes | no | `''` | — | stored |
| Datasheet | text | yes | no | `''` | — | stored |
| Folder | reference | yes | yes | — | — | relationship to `LibrarySubfolder` |
| Category | reference | yes | yes | — | — | relationship to `CatalogCategory` |

| Calculated or forwarded field | Access |
| --- | --- |
| SubfolderIndex | read-only |
| UnresolvedSubfolderIndex | writable view |
| Component_CategoryName | writable view |
| Component_CategoryIndex | writable view |

| Child | Record type | Count |
| --- | --- | --- |
| Parts | [LibraryParts](#libraryparts) | 1..1 |
| Pattern | [Pattern](#pattern) | 0..1 |
| Component_CategoryTypes | [LibraryClassifications](#libraryclassifications) | 0..1 |
| UserFields | [UserFields](#userfields) | 0..1 |
| Suppliers | [Suppliers](#suppliers) | 0..1 |

## LibraryComponents

| Child | Record type | Count |
| --- | --- | --- |
| Component | [LibraryComponent](#librarycomponent) | 0..many |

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
| Group | reference | yes | yes | — | — | relationship to `PatternLocalGroup` |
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
| Group | reference | yes | yes | — | — | relationship to `PatternLocalGroup` |

| Calculated or forwarded field | Access |
| --- | --- |
| GroupId | read-only |
| UnresolvedGroupId | writable view |

## LibraryHoles

| Child | Record type | Count |
| --- | --- | --- |
| Hole | [LibraryHole](#libraryhole) | 0..many |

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
| Group | reference | yes | yes | — | — | relationship to `PatternLocalGroup` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| Id | read-only |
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

## LibraryPart

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | — | — | stored |
| PartType | integer | yes | no | — | — | stored |
| PartName | text | yes | no | — | — | stored |
| ShowNumbers | integer | yes | no | — | — | stored |
| Type | integer | yes | no | — | — | stored |
| Number1 | integer | yes | no | — | — | stored |
| Number2 | integer | yes | no | — | — | stored |
| Value | text | no | no | `''` | — | stored |
| LockProperties | boolean | yes | no | — | — | stored |
| Origin_X | number | yes | no | — | shared length | stored |
| Origin_Y | number | yes | no | — | shared length | stored |
| ModelType | integer | yes | no | — | — | stored |
| ModelString | text | yes | no | — | — | stored |
| Verification | tuple | yes | no | `(False, False, False, False, False, False, False)` | — | stored. Seven compatibility verification states in their established order. |
| ↳ items | boolean | — | — | — | — | 7 items |
| SymbolName | text | no | no | — | — | stored. Separate secondary symbol name; absent uses the component name |
| SymbolRefDes | text | no | no | — | — | stored. Separate secondary symbol reference prefix; absent uses the component prefix |
| SymbolDatasheet | text | no | no | — | — | stored. Separate secondary symbol datasheet, including an explicit empty value |
| SymbolManufacturer | text | no | no | — | — | stored. Separate secondary symbol manufacturer, including an explicit empty value |
| SymbolFolder | reference | yes | yes | — | — | relationship to `LibrarySubfolder` |

| Calculated or forwarded field | Access |
| --- | --- |
| Name | writable view |
| RefDes | writable view |
| Manufacturer | writable view |
| Datasheet | writable view |
| Component_CategoryName | writable view |
| Component_CategoryIndex | writable view |
| SubfolderIndex | writable view |
| Width | read-only |
| Height | read-only |
| SymbolSubfolderIndex | read-only |

| Child | Record type | Count |
| --- | --- | --- |
| Pins | [LibraryPins](#librarypins) | 0..1 |
| Shapes | [LibrarySymbolDrawings](#librarysymboldrawings) | 0..1 |
| Groups | [PatternLocalGroups](#patternlocalgroups) | 0..1 |
| ModelBody | [ModelBody](#modelbody) | 0..1 |
| UserFields | [UserFields](#userfields) | 0..1 |

## LibraryParts

| Child | Record type | Count |
| --- | --- | --- |
| Part | [LibraryPart](#librarypart) | 1..many |

## LibraryPatternDrawing

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Type | integer | yes | no | — | — | stored |
| Locked | boolean | yes | no | — | — | stored |
| Layer | integer | yes | no | — | — | stored |
| FontName | text | no | no | — | — | stored |
| VectorFont | boolean | no | no | — | — | stored |
| FontSize | number | no | no | — | font size | stored |
| FontScale | number | no | no | — | ratio | stored |
| FontWidth | number | no | no | — | shared length | stored. Units apply only to nonnegative values. |
| FontMono | boolean | no | no | — | — | stored |
| TextShow | integer | no | no | — | — | stored |
| Width | number | no | no | — | shared length | stored. Geometric drawing stroke; text uses FontWidth and has no Width. Units apply only to nonnegative values. |
| TextAngle | number | no | no | — | radians | stored |
| TextHorz | integer | no | no | — | — | stored |
| TextVert | integer | no | no | — | — | stored |
| TextAlign | integer | no | no | — | — | stored |
| LineSpacing | number | no | no | — | ratio | stored |
| AllLayers | boolean | yes | no | — | — | stored |
| Group | reference | yes | yes | — | — | relationship to `PatternLocalGroup` |
| Pad | reference | yes | yes | — | — | relationship to `LibraryPad` |

| Calculated or forwarded field | Access |
| --- | --- |
| Index | read-only |
| GroupId | read-only |
| UnresolvedGroupId | writable view |
| PadId | read-only |
| UnresolvedPadId | writable view |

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
| StringNumber | text | yes | no | — | — | stored. Authored symbol pin label; independent of the selected physical pad label. |
| ShowName | boolean | yes | no | — | — | stored |
| PinNumXShift | number | yes | no | — | shared length | stored |
| PinNumYShift | number | yes | no | — | shared length | stored |
| PinNameXShift | number | yes | no | — | shared length | stored |
| PinNameYShift | number | yes | no | — | shared length | stored |
| ElectricType | integer | yes | no | — | — | stored |
| NameFontSize | number | yes | no | — | font size | stored |
| NameFontWidth | number | yes | no | — | shared length | stored. Units apply only to nonnegative values. |
| NameFontScale | number | yes | no | — | ratio | stored |
| PinNameRotate | integer | yes | no | — | — | stored. Pin-name orientation choice in the standalone symbol. |
| PinNumRotate | integer | yes | no | — | — | stored. Pin-number orientation choice in the standalone symbol. |
| NameFontMono | boolean | no | no | `False` | — | stored |
| SignalDelay | number | no | no | — | delay | stored |
| X | number | yes | no | `0` | shared length | stored |
| Y | number | yes | no | `0` | shared length | stored |
| Group | reference | yes | yes | — | — | relationship to `PatternLocalGroup` |
| Pad | reference | yes | yes | — | — | relationship to `LibraryPad` |

| Calculated or forwarded field | Access |
| --- | --- |
| GroupId | read-only |
| UnresolvedGroupId | writable view |
| PadId | read-only |
| UnresolvedPadId | writable view |
| Index | read-only |
| Number | read-only |

## LibraryPins

| Child | Record type | Count |
| --- | --- | --- |
| Pin | [LibraryPin](#librarypin) | 0..many |

## LibrarySubfolder

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Name | text | yes | no | `''` | — | stored |

## LibrarySymbolDrawing

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | — | — | stored |
| Type | integer | yes | no | — | — | stored |
| FontSize | number | no | no | — | font size | stored |
| FontColor | integer | no | no | — | — | stored |
| FontName | text | no | no | — | — | stored |
| PenWidth | number | no | no | — | shared length | stored. Geometric drawing stroke; text uses FontWidth and has no PenWidth. Units apply only to nonnegative values. |
| TextAngle | number | no | no | — | radians | stored |
| TextHorz | integer | no | no | — | — | stored |
| TextVert | integer | no | no | — | — | stored |
| TextAlign | integer | no | no | — | — | stored |
| LineSpacing | number | no | no | — | ratio | stored |
| Locked | boolean | yes | no | — | — | stored |
| VectorFont | boolean | no | no | — | — | stored |
| FontWidth | number | no | no | — | shared length | stored. Units apply only to nonnegative values. |
| FontScale | number | no | no | — | ratio | stored |
| FontMono | boolean | no | no | — | — | stored |
| Group | reference | yes | yes | — | — | relationship to `PatternLocalGroup` |
| UserField | integer or reference | no | no | — | — | relationship to `UserField` |

| Calculated or forwarded field | Access |
| --- | --- |
| GroupId | read-only |
| UnresolvedGroupId | writable view |
| Index | read-only |
| FontType | writable view |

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
| Sided | boolean | no | no | `False` | — | stored |
| RefDes | text | no | no | — | — | stored |
| Name | text | yes | no | `''` | — | stored |

| Calculated or forwarded field | Access |
| --- | --- |
| PadTerminalCount | read-only |
| Width | read-only |
| Height | read-only |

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
| Pattern_Groups | [PatternLocalGroups](#patternlocalgroups) | 0..1 |
| InternalConnections | [InternalConnections](#internalconnections) | 0..1 |
| PadPoints | [Points](#points) | 0..1 |
| PadTerminal | [PadTerminal](#padterminal) | 0..many |

## PatternInternalConnection

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Pad1 | reference | yes | yes | — | — | relationship to `LibraryPad` |
| Pad2 | reference | yes | yes | — | — | relationship to `LibraryPad` |

| Calculated or forwarded field | Access |
| --- | --- |
| X | read-only |
| UnresolvedX | writable view |
| Y | read-only |
| UnresolvedY | writable view |

## PatternLocalGroup

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Enabled | boolean | yes | no | `True` | — | stored |
| Position | tuple | no | no | — | — | stored. Explicit X/Y position of a footprint group |
| ↳ X | number | no | yes | — | shared length |  |
| ↳ Y | number | no | yes | — | shared length |  |

| Calculated or forwarded field | Access |
| --- | --- |
| Id | read-only |
| X | read-only |
| Y | read-only |

## PatternLocalGroups

| Child | Record type | Count |
| --- | --- | --- |
| pt | [PatternLocalGroup](#patternlocalgroup) | 0..many |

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

## Quote

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Quantity | integer | yes | no | `0` | — | stored |
| Price | number | yes | no | `0` | currency | stored. Unit price in the supplier currency. |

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

## TextLine

| Field | Type | Required | Nullable | Default | Unit | Access / meaning |
| --- | --- | --- | --- | --- | --- | --- |
| Text | text | yes | no | `''` | — | stored. Literal text, or calculated content while bound to a component field. |

## TextLines

| Child | Record type | Count |
| --- | --- | --- |
| pt | [TextLine](#textline) | 0..many |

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
