# Native-core development

The C++20 core can read and write binary, ASC and XML for schematics, PCBs,
components and patterns. The C++ and Python APIs edit the same compact record
model. Both expose named fields,
identity references, ordered ownership, search and unit views. File saves and
ASC/XML file reads use bounded chunks. XML readers can re-read embedded
resources from the same file while retaining their place in the main parse.

See the [build guide](BUILDING.md) for Python wheels, the standalone C++ SDK
and CMake consumer projects. The [C++ editing API](CPP_API.md) describes the
public headers and operations. Both the source checkout and the wheel expose
the native Python API as `lib`.

Both interfaces maintain ownership and references as you edit. The standalone
C++ examples and equivalent Python editing checks exercise those operations on
the native model. File operations report OS failures with the requested path using
`std::filesystem::filesystem_error` in C++ and `OSError` in Python. Unsupported
formats and revisions raise `UnsupportedFileError`. Malformed designs raise
`ValueError` in Python, with the decoder's message.
Portable C++ tests cover ownership and fields independently of Python. They
exercise reference scopes, unresolved selections, live names and indices,
record lifetimes, and the atomic rejection of invalid edits. The codec tests
and editing examples cover all four families. The Python checks exercise the
same model through the bindings.
Python's `register_reader` and `register_writer` also work with the native
package. Register a new format name to select your callback by extension or
an explicit `format=`. `read`, `read_source` and `write` call the registered
handler directly. The built-in formats and buffer operations use their own
adapters. A registered reader can return a native `Document` for editing and
saving through any compatible built-in format.

Without a supplied report, meaningful import and export notices are emitted
as Python `ConversionWarning` warnings. Information notices are quiet. File
writes stage the completed output before emitting warnings and publish it only
after Python accepts them. A warning promoted to an exception leaves the
previous destination in place. A supplied report collects the notices
instead of emitting warnings.

Completion requires the full applicable corpus to pass on the native core,
including canonical comparisons and repeated-conversion stability. See the
[migration plan](../references/NATIVE_CORE_PLAN.txt) for the storage, editing,
font measurement and compatibility boundaries. The existing
[model contract](../references/MODEL_CONTRACT.txt) continues to apply.

The record API is declared in `diptrace/model.hpp`. A `Record` is
a view of current data: copying the handle keeps the same identity; `clone()`
copies a self-contained subtree, while `copy_to()` can retain valid external
targets at an attached destination. `Document::clone()` creates an independent
store and remaps its references. A detached clone with links outside its tree
is rejected rather than silently losing them.

Reference properties accept a `Record`, `Null` or explicit `UnresolvedReference`
selectors. Resolved names and indices are computed from the target, so renaming
or reordering it requires no synchronization pass. `get()` exposes unresolved
selectors for investigation; `target()` requires a resolved identity. Retaining
any record view keeps its ownership tree alive, including the relationships
within it. Explicit `erase()` invalidates views of the deleted subtree.

In Python, `record.walk()` yields descendants in depth-first ownership order.
Pass `include_self=True` to start with the record itself. Unit views yield
records in the same units. Field edits are safe during the walk. For moves or
deletions, collect the affected handles first. A structural edit invalidates
an unfinished walk and the next iteration raises `RuntimeError`.

Field declarations are in `diptrace/schema.hpp`. Fixed tuples occupy inline
typed storage, with packed Boolean and presence state; strings live separately.
Integer-or-text fields retain their actual kind. Defaults describe creation
policy and do not turn an absent optional field into a stored value.
`Record::field_names()` lists present stored fields, primary references and
calculated properties. Pass `true` to include absent optional declarations;
`has()` distinguishes absence from a present null. The returned names borrow
the immutable schema retained by the record, without copying field values.

The ASC cursor can read decoded UTF-16, encoded bytes or a seekable stream.
`diptrace::read_file` and the native Python `read` use a bounded page cache for
ASC files and decode scalar text as needed. Cursor copies retain independent
positions over the same source, so an adapter can revisit a section without
creating a syntax tree. ASC diagnostics use byte offsets for encoded input and
UTF-16 code units for decoded text. Decoder assembly writes directly into model
pools and validates before returning a document.

`diptrace::write_to` emits encoded ASC to a binary stream in bounded chunks.
`diptrace::write_file` and the native Python `write` publish a completed file
with one rename. A failed file save leaves the previous destination in place.
When writing to a caller-owned stream, discard any prefix already emitted if
the conversion fails. By default ASC uses Windows-1252. Select `unicode` in
the output context to produce UTF-8 with a byte order mark.

`diptrace/xml.hpp` provides streaming XML events and direct UTF-8 output without
a document tree. Input follows its encoding declaration; DTDs and external
resources are outside the supported grammar. Callback string views last only
until the callback returns. Exceptions propagate after the parser stops.
The parser uses [Expat](https://libexpat.github.io/), under the MIT license.
CMake uses an installed Expat 2.10 or later, or builds the pinned upstream 2.10.0
release in the build directory. An offline build can supply that release with
`FETCHCONTENT_SOURCE_DIR_EXPAT`. Distributions that include its binary must also
include its license notice. Adding this service alone does not enable a family's
XML adapter.

Internal XML import services check declared scalar roles and exact integer
tokens without storing decimal spelling in the model. The library resource pass
loads catalogue definitions into native pools and temporary typed pad styles,
including resources or unit declarations that follow object collections.
The pattern reader then assembles objects and binds their relationships in a
second streaming pass. This allows declarations to follow their consumers
without retaining a document tree.

The shared category, type and subtype catalogue preserves authored keys and
ordering. Classification selections use parent-dependent scopes. A unique key or
label selects the definition. Unavailable or ambiguous input stays as an
unresolved choice. Related edits are validated together, so a rejected change
leaves every affected record unchanged.

An `ancestor_property` declaration provides familiar access to a fact owned by
an enclosing record, without storing another copy. Reads follow the current
owner; detached reads use the declared fallback. Writes require attachment.
An `update()` that combines owner-backed properties and local values validates
the complete proposal and commits it atomically, including reference indexes.
Removing an optional forwarded field removes the owner's value. Required fields
retain their normal removal rules. Moving or copying a child changes its owner
view naturally.

A `related_property` uses a native owner resolver with the same edit
transaction. It forwards to a stored field on the declared target type.
PCB routing width and clearance use this mechanism to edit the first rule of
the currently selected default net class.

`diptrace/pcb.hpp` exposes native DIP conversion.
`diptrace::pcb::read_dip` accepts a byte span and returns an editable
`Document`. The optional `DipInputContext` accepts a conversion report and a
fallback display unit. It also accepts a text layout for measuring older
caption placements. Import can estimate font-dependent placements with vector
metrics and reports when it needs that estimate. `dip_read_versions()`
reports the data revisions the reader accepts. Route, dimension and check
selections follow their model targets when those targets are reordered.

`diptrace::pcb::write_dip` writes a byte vector from an editable PCB document.
`dip_write_versions()` and `dip_default_write_version()` use the writer's
revision catalogue. The optional `DipOutputContext` selects the revision,
report, display units, project directory and fallbacks for absent settings.
Explicit path aliases and a legacy-picture filename table are applied as text.
The encoder derives the outline
bounds, routing-rule order and base net/trace selectors from current records.
The board sections write drawings, groups, sheets, tables, copper boundaries,
supplied fill and dimensions. Schematic and PCB share the binary grid writer,
with title-cell selections resolved by their respective document models.
The PCB writer derives saved checks and their layer masks from the current
targets and supplied measurements.
It writes active and restorable differential pairs, including their attached
pads, trace ranges and separate paths. It also writes the material stack,
calculated length and phase values, meander properties and supplied teardrop
polygons. Selectors are generated from current references.
Disabling a class's length checks keeps the prior measurements editable. DIP
omits those recalculable results and records an informational notice.
Embedded library output follows the cache slot's pin-assignment definition.
The writer puts that definition first in the file and uses the same order for
later pad, group, model and path fields. Variant order in the editable model
remains as authored.
Placed footprints use a per-component output frame and project pads, drawings,
holes, dimensions, mask states and internal connections in current record order.
The frame adjusts the saved placement to preserve board geometry. Schematic
hierarchy paths derive their block IDs from linked records and keep unavailable
IDs as explicit selections.
The global component marking registry preserves authored rules and supplies
hidden defaults for custom fields that have no rule.
The writer can construct missing marking drawings from these rules and the
component's current placement settings. It uses the output context's text
layout when measurement is needed. Missing system-font measurements leave
the settings available for the receiving editor to use.
Recent revisions write panel side gaps, persistent net IDs, shield groups,
picture flips, schematic class synchronization, fractional font choices and
per-net loop permissions. Earlier targets report settings they omit or round.
Native PCB corpus validation is in progress.

`diptrace::pcb::read_asc` and `write_asc` provide PCB ASC
conversion over the same editable model as DIP and DIPXML. The reader
accepts decoded UTF-16. The writer returns text and applies the receiving
encoding policy from the optional context. Use `asc_read_versions()`,
`asc_write_versions()` and `asc_default_write_version()` to query revisions.
The adapter reads and writes the viewport, outline, layers, stackup, groups,
hierarchy declarations, vias, class rules and plane-net references using the
shared PCB model. It also handles panel tabs, sheet dimensions and visibility,
assembly variant names, global markings, grid preferences, routing defaults and
current design rules.
Routing defaults follow the default net class. ASC reports an omission when
the source has independent panel edge gaps, sheet title definitions, or an
outline shield-group assignment.
The adapter also reads and writes placed components, their physical pad,
drawing and hole geometry, 3D transforms, assembly exclusions, hierarchy
links and net pad membership. Connections follow current pad identities
when pads are reordered. Saved positions and named relationships are
projected directly from the current model.
Placed dimensions follow current pads, drawing vertices, holes and pad
terminals. Import clears an unavailable local attachment while keeping
the endpoint coordinates, or removes a radius dimension that needs it.
Selected static vias use their style for drill and copper dimensions.
Ordinary routes, supplied teardrop polygons and saved ratlines follow live
pad, point, layer and via-style identities. ASC regenerates its route keys and
compatibility columns from those identities and current geometry. Trace cleanup
detaches references to removed paths without moving surviving points.
Active and archived differential pairs share the PCB model's pad, segment,
center-point and separate-trace relationships. Independent attachments keep
valid short ordinary routes alive. Unavailable center ranges retain their
selection when the saved format can express it.
Board drawings retain ordered geometry, text lines, and vector pictures.
Copper and custom layer selections, net assignments, and groups follow current
identities. A caller-supplied `legacy_picture_files` table can resolve a picture
reference during ASC output. Without a supplied filename, ASC retains the
reference and reports it.
Copper pours retain their boundary, settings and supplied fill. Fill lines,
spokes and polygons share current region identities. An available empty fill
or classification stays distinct from an unavailable one. ASC saves the poured
choice even when fill is unavailable.
Board dimensions follow current placement, footprint, outline, drawing,
pour, and route targets. ASC and DIP share the projection for footprint
arrays that begin with a generated boundary row. Free endpoints retain their
coordinates, and an unavailable drawing vertex retains its drawing scope.
Board tables retain column and row sizes, cell bounds, editable text and
documentation settings. The writer regenerates the column-major indices and
both ASC text fields from the current grid. Custom layers, groups, component
rows, and assembly variants follow their current identities.
Length policies retain their saved limits and measured connections. The
working rule keeps its own settings. Class-owned results follow the active
class and retain its latest valid measurement rows. The writer derives the
error flags and saved positions from current net and pad relationships.
Saved design checks retain their measurements, rule and class qualifications,
and copper-layer selections. Targets follow the current board records.
Unavailable targets retain their selectors where ASC can express them safely.
If a selector would address an unrelated record after compaction, ASC writes
the measurement with the target detached and reports a warning.
Project-library folders, paths, and their variable expressions survive editing.
Embedded cache slots retain their catalogue and subfolder data. The reader
keeps the active selection order and binds each selection to its cache slot
when available. The writer regenerates those positions after editing. The
cache reader gives each slot's symbol variants a shared primary footprint,
with pin assignments, local groups, and internal connections tied to current
records. ASC output saves one physical footprint and the first symbol's
datasheet per slot. It reports omitted independent footprints or datasheets.
The exported pad and local group positions follow the current records.

`diptrace::pcb::read_dipxml` and `write_dipxml` provide native
XML conversion over the same editable PCB model as DIP. The reader accepts
a byte span or string view and uses the XML declaration to determine encoding.
The writer returns UTF-8 and accepts optional revision, units, diagnostics,
and a filename table for legacy picture references. Query
`xml_read_families()`, `xml_write_versions()` and
`xml_default_write_version()` for the declared revisions.
[PCB editing example](../examples/pcb/native_edit.cpp)

The DIPXML reader loads the board outline, display and sheet
settings, panel options, project paths, hierarchy identities, copper and
custom layers, stack materials, via styles and net-class rules into the
same PCB model. It also loads current and last-used design-rule profiles
and class-to-class clearances. Plane nets and individual rule targets use
live identities. A uniform profile holds one shared rule, and a class
clearance can inherit a value independently of the display units. The
reader checks the XML revision and applies its unit and axis conventions.
Board drawings keep ordered geometry and text, literal picture paths and
supplied vector pictures. Drawings on copper and custom layers use live
layer identities, as do their net and group assignments. Copper pours keep
their boundary, settings and poured state with fill absent. DIP export of
such a pour writes an unfilled boundary and reports the adjustment.
Embedded libraries use the shared XML symbol and footprint readers. The
chosen primary definition supplies the pad identities used by the other
variants. PCB footprint coordinates stay in the library's frame. Independent
footprints and pad styles remain editable alongside cached component slots.
Ordinary placements get their own typed footprint rows. The decoder centers
the local footprint, applies its board side and retains its local pad and
dimension links. Placement marks and direct pad assignments enter the same
model as DIP. Placed pads also retain mask and paste overrides, live copper
layer choices, thermal settings and teardrop parameters. Inheritance follows
the same physical comparison used to import library pads. A contradictory
standard declaration becomes custom and retains the pad's settings.

Static via placements create pads from the XML placement entries. A selected
via style supplies the copper and drill dimensions of a one-pad via. A
compound footprint keeps its independent geometry. A via pad's read-only
`EffectiveBlindLayers` field returns current copper-layer records, calculated
from the selected span and stack. DIP output uses that same span. The editable
`BlindLayer` child rows still need reconciliation when the style changes or
is released.

The DIPXML reader resolves ordered net pad lists against placement and pad
keys, including via pads. A listed pad derives its net from the member
record. A pad assigned outside the list keeps a direct net reference. Both
inputs use the same consistency rules as DIP. Supplied net teardrop polygons
retain their vertex order and current copper-layer references.

Ordinary routes resolve endpoints to current pads or ordered vertices of
other traces. Trace points follow the source revision's length and phase conventions,
and supplied teardrops are referenced by identity. The DIP and DIPXML readers
share cleanup for unusable routes and for net members affected by a missing
placement. Unused short stubs can be removed without moving any surviving
geometry.

Differential pairs and archived pairs enter the same PCB records as DIP.
Segments bind paired pads, center and side points, and ordinary trace ranges.
Separate traces own their peer link and use their revision's width convention.
The import can infer missing automatic pad pairs using the same class rules as
DIP.

Ratlines retain their stored coordinates and optional live pad anchors. Length
rules retain supplied measurements and derive their error flag from the current
results. The working rule keeps its own limits, and an active class owns its
latest supplied results. DIP and DIPXML share the cleanup of stale pad anchors
and results outside their class.

Saved design checks keep their measurements, rule settings, and copper mask.
Both readers bind targets to current objects and preserve unavailable selectors
when they can still be repaired. A check on a placed hole uses its XML footprint
key during loading and follows the placed hole identity thereafter.
DIP and DIPXML write current targets and masks through the same projection.
DIPXML uses the footprint's emitted keys for pads and holes, and writes a
numeric check type when two types share a label. Unavailable mask positions
can be retained. A named layer or class qualification must resolve before
export because the XML reader requires an existing key.

Board dimensions use the same attachment rules in DIP and DIPXML. Placed
drawings, pads and holes, route points, pour boundaries and board outline
points keep their live targets when records move. An unavailable drawing
vertex retains its drawing and point selector. A missing ordinary target
leaves the saved dimension coordinates available, and an unusable radius
dimension is removed. The XML reader applies each revision's arrow and font
width units and keeps group and custom-layer selections in the current model.

PCB sheet title blocks and documentation tables share the schematic XML grid
reader for axes, cells and text lines. A cell in a title block follows its
chosen field as fields are reordered. Documentation rows follow component
identities and auto-update settings follow named assembly variants. PCB table
styles, supplier and column settings, and revision-specific units are read into
the same records used by DIP.

PCB schematic links follow the named block identities stored in the layout.
The PCB model keeps the enclosing steps and the component's schematic ID.
Assembly exclusions follow named variants. Placed pad pairs keep their chosen
pad identities, and the group policy applies to the group formed by those
pairs and matching pad labels. DIP and DIPXML share this loading policy;
serialized ratlines and group numbers are derived from current pad data.
Placed component classifications retain their category, type, and subtype
names and keys separately from the library definition.

The DIPXML writer streams the board outline, physical stack,
display and panel settings, and routing and clearance rules from the current
model. Rule rows follow their layer, via style or net class after reordering.
The writer places the selected default class first and preserves inherited
clearance separately from an explicit zero. Older XML revisions omit a
separate previous DRC profile with a diagnostic. Board drawings, text, vector
pictures and pour boundaries follow current layer, group and net identities.
DIPXML retains the poured setting and emits an informational notice when it
omits supplied calculated fill. Picture references can use literal paths or
a caller-supplied filename table. Embedded category catalogues and subfolders
preserve their declared keys and ordering. Named selections without
declarations receive free keys in their scopes. The working, user and class length
policies export their limits and measurements. Ordinary trace output follows
current trace-point targets, layers, vias and teardrops. An unavailable phase
length stays distinct from an explicit zero. Style-owned static vias with
implicit footprint geometry preserve their independent pad options. Net
members, trace endpoints, ratlines and length results share one placed-pad
address. A global thermal override uses the unassigned layer selector and
stays independent of copper-layer overrides. Ordinary placements and
style-owned vias can use explicit footprint templates. A bottom-side
placement reverses the XML template's reflection and
keeps pad, hole and fixed marking positions on the board when its local frame
changes. Template keys follow pad and dimension targets after reordering.
Pads, drawings, holes and dimensions retain their local footprint group
memberships on import. Export generates consecutive group keys for shared
memberships and reports omitted single-member groups. Groups that can be
recreated from a placement's memberships are written anew from that placement.
An independent cached footprint keeps its group positions and member identities
through saves. Named pad styles retain their names and remain independent of
the styles generated for footprint pads. Cached symbols preserve their own
geometry, origins, local groups and library paths. DIP and DIPXML put the
selected primary definition first on save so every variant can resolve its
pins to the current physical pad keys. The source definition order stays
editable.

PCB sheet output writes the six title positions with the shared schematic XML
grid writer. Each populated title retains its name, axes, cell edges and field
references. Cell selectors follow field identities after reordering. Title
text preserves interior blank lines. Older PCB XML profiles adapt fractional
sizes, monospaced fonts and separate text colors with diagnostics.

PCB documentation tables use the same grid writer. Export derives component
and assembly-variant positions from their current identities, and reports
unavailable selections. Table and cell font settings use the destination's
stroke and line-spacing units. Independent text color and cell text modes
produce diagnostics when the destination can carry only literal text.

PCB dimension output uses the emitted footprint keys for attached pads,
holes and drawings. It preserves authored bounds, group, layer, and point
selectors. A dimension attached to calculated marking geometry keeps its
coordinates and is exported with an unattached endpoint. The report records
this adaptation.

DIPXML writes active and archived differential pairs, their paired pads,
segments, centers, side points and separate traces. Net and trace keys follow
current identities after reordering. The writer validates that a differential
endpoint resolves within the pair and side the receiving editor can address.
Unavailable center ranges retain their indices. Older profiles use shared units
for separate-trace widths. Separate-trace phase lengths are calculated data
and are omitted with an informational notice when present.

The native component model is available through `diptrace/component.hpp`.
Component metadata is owned once and visible from every part. Symbol geometry,
values and simulation data belong to individual parts. Pins can select pads in
their component's attached footprint. Symbol groups are local to each part.
Body size follows enabled pin anchors and ordinary drawing geometry. Group size
also accounts for the pin and text selection envelopes. The component example
creates a multipart component, assigns a pad, saves the library and checks the
assignment after reopening it.
[Component editing example](../examples/component/native_edit.cpp)

`diptrace::component::read_eli` imports a binary component library from a byte
span. Query `eli_read_versions()` for the input revisions. An optional
`EliInputContext` accepts diagnostics and an ANSI decoder for older files.
The reader returns the same editable document as the component constructors.
Each multipart component owns its shared description and primary footprint.
Imported pin and drawing selections refer to current records, and part bounds
follow current symbol geometry.

`diptrace::component::write_eli` produces binary output directly from the same
document. Query `eli_write_versions()` for the writable revisions.
`EliOutputContext` selects the revision, receives diagnostics and can supply
a text layout for group bounds. The default selects the latest supported output.
Output calculates positional links and local frames from the current model.
Older destinations can round font sizes or omit drawing-to-pad links. The
report identifies those projections, and the document retains its editable
values and links.

`diptrace::component::read_asc` imports decoded component ASC text into the
same document type. Query `asc_read_versions()` for its revisions and pass an
optional `AscInputContext` for diagnostics. The returned document owns its
values and references, so the input text can be released after the call. Edits
to an imported component library can be saved with `write_eli` or `write_asc`.

Pattern and component ASC use the same context types. On output,
`target_application` chooses the receiving profile and `text_layout` supplies
measurements when the library uses system fonts. Query the component family's
`asc_write_versions()` and `asc_application_versions()` for its supported
targets. The output is decoded text with Windows-1252 substitutions by default.
`AscEncoding::unicode` preserves Unicode text while applying ASC's quoted-string
rules.

`diptrace::component::read_elixml` accepts XML bytes and an optional diagnostics
context. Query `xml_read_families()` for the supported application families.
The reader uses the same component model as ELI and ASC. Shared XML footprint
definitions become independently editable attachments under their components.
Pin selections and internal connections refer to pads in the owning attachment.
The model keeps missing positive selectors as unresolved references.

`diptrace::component::write_elixml` returns UTF-8 XML. Pattern and component
XML writers share an `XmlOutputContext`, with optional receiving version,
units, diagnostics and text layout. The component writer derives a fresh pad
key table for each attached footprint and uses it for the footprint, pins,
and internal connections. It reserves unavailable keys so they cannot pick
up an unrelated pad after reopening. Query the receiving profiles with
`xml_write_versions()`.

## Reference designators

`diptrace/refdes.hpp` provides a live `RefDesFamily` over a native record
collection. `matches()` returns record handles and retains each authored
spelling. `first_free()` finds an unused counter. `next()` and `previous()`
take a `RefDesMode` for a numeric step, the nearest existing designator, or
the next free counter in the requested direction.

The trailing ASCII digits determine counter identity. Thus `R`, `R0`, and
`R000` occupy the same counter. Prefixes retain their exact spelling, so
`R1-X2` belongs to `R1-X`. The shared edit checks use the proposed ownership
and values to reject collisions before applying a change. Schematic multipart
records can share an authored name. Existing PCB collisions remain inspectable
after import. Use `document_refdes(document, u"R")` from `diptrace/io.hpp` to
query the placed family on a schematic or PCB.

## Finding records

`diptrace/query.hpp` provides `select()`, `one()` and `find_all()` over the
current ownership tree. Relative paths start at the supplied record. A leading
`/` starts at its root and `//` searches descendants in ownership order.
Each step can select a child kind or `*`, with an optional one-based ordinal
or named equality test. Quoted text doubles an embedded matching quote.
`one()` requires exactly one match.

```cpp
auto net = diptrace::one(board.root(), R"(//Net[Name="GND"])");
const std::array filter{diptrace::Criterion{"X", diptrace::Comparison::greater_equal, 30.0}};
auto components = diptrace::find_all(board.root(), "Component", true, filter);
```

Criteria on the final results combine with AND and can compare integers and
reals or check whether fields are present. Length fields use the model's
shared units here. Reference equality compares record identity. Paths use
named model fields.

## Measurement views

`diptrace/unit_view.hpp` provides `UnitRecord` over an existing native
record. Its getters, edits and selectors use mm, mil or inch. Traversal
keeps the selected units. Values with no declared measurement, including
angles and indices, keep their original representation. An optional field's
presence and any special values declared in the field schema also carry
through the view. Use `model()` to access the same record in shared units.

```cpp
auto root_mm = diptrace::UnitRecord{board.root(), diptrace::LengthUnit::mm};
auto component = root_mm.one(R"(//Component[RefDes="J1"])");
component.update({{"X", 30.0}, {"Y", 18.0}});
```

## Schematic authoring

`diptrace/schematic.hpp` provides authoring for sheets,
placed components, pins and net memberships.

```cpp
using namespace diptrace;
auto document = schematic::new_schematic(u"Control");
auto drawing = document.root().child("Schematic");
auto page = drawing.child("Pages").child("Page");
auto part = drawing.child("Components").add("Part",
    schematic::new_part(page, u"Input connector", u"J1"));
auto pin = part.child("Pins").add("Pin", schematic::new_pin());
auto net = drawing.child("Nets").add("Net", schematic::new_net(u"Signal"));
schematic::assign_net(pin, net);
```

A part keeps its sheet identity as pages move. Net membership supplies the
pin’s net and the current component and pin positions. Reassignment moves
the membership to the receiving net. Pass `std::nullopt` to disconnect.
`Record::add` validates new rows and their supplied references together,
including rules that depend on their destination.

A hierarchy block uses `HierarchyPage` for its destination sheet, alongside
`Sheet` for its placement. `Number1` shows the destination's current position.
An enabled hierarchy pin uses `Connector` for its placed connector component.
`Number` and `StringNumber` follow that component's position and reference
designator. If the saved connector is unavailable, the model retains both
selectors on the unresolved link. Clear a pin's independent number before
assigning `Connector`.

Wire endpoints can select a placed pin, a page connector, or two adjacent
vertices on a route. The numbered connection fields reflect the current
order of those objects. Moving the target route within its collection
preserves the attachment. Detach or retarget an attachment before
splitting its segment. Schematic group membership
similarly follows the group identity when its position changes.

Tables use the same sheet and group relationships. Within a title block,
`TitleFieldRef` selects a content record and `FieldId` shows its current
position. A title cell can refer to content in its own block. Cell rows
and columns are derived from their position in the column-major grid.

Differential pairs select schematic nets through `PositiveNet` and
`NegativeNet`, and their net class through `Class`. The numeric fields
`PosNet`, `NegNet`, and `NetClass` show those records' current positions.

Simulation signals use `SignalTarget` for a placed component or a net.
Retargeting updates the projected `signal_tp` and `signal_num` fields.
The simulator's `GroundNet` selects a net and supplies `gndnum`.
A footprint drawing's `Pad` link supplies its `PadId` within the footprint.

A library cache link's `Slot` selects a slot in the schematic cache.
`SlotIndex` shows the slot's current position, or the saved code when the
selection is unavailable. `DesignCache_Count` is the last active link
position, starting at zero. Later links keep literal indices. Expanding the
prefix resolves newly active entries against the current slot order. Release
a live or unavailable selection with `link.set("Slot", diptrace::Null{})`
before shrinking the prefix past it. Releasing keeps the numeric code.
Each cached symbol variant owns its footprint. Moving a pad updates the
references that select it within that variant.

`schematic::read_asc` and `schematic::write_asc` work with the same editable
model as DCH. ASC input takes decoded UTF-16 text and preserves saved wire
visibility. It applies the same route geometry normalization as DCH. Query
revision support with `schematic::asc_read_versions()`,
`schematic::asc_write_versions()` and `schematic::asc_default_write_version()`.

ASC output returns UTF-16 text with Windows-1252 substitutions by default.
Use `wire::encode_windows_1252` for Windows-1252 file bytes or set the output
context's `encoding` to `schematic::AscEncoding::unicode` to keep Unicode text.
The optional context also accepts units, marking style, path variables and a
conversion report. Export compacts inactive records by default and rejects an
omission that would break a live reference. Set `compact_inactive` to `false`
to keep the inactive rows supported by ASC.

`schematic::read_dchxml` accepts bytes or a string view and uses the file's
XML encoding declaration. `schematic::write_dchxml` returns UTF-8 from the
same editable model used for DCH and ASC. Query supported application families
with `schematic::xml_read_families()` and output revisions with
`schematic::xml_write_versions()` and `schematic::xml_default_write_version()`.
The optional `schematic::XmlOutputContext` selects the revision, display units,
active sheet, project settings, marking style, path aliases, text layout and
diagnostics for export.

DCH output selects the first sheet when the design has no active sheet, as
with ASC input. Both readers accept optional diagnostics.

The DCH adapter can open, edit and save a schematic. It
calculates saved keys from the current model, keeps unavailable selections
from picking up new targets and reports version-specific output changes.
The [C++ schematic example](../examples/schematic/native_edit.cpp) creates a
DCH schematic, edits a placed connector and its net, and checks the ASC and
DCHXML results after reopening.

```cpp
using namespace diptrace;
auto design = schematic::read_dch(input_bytes);
auto page = design.root().child("Schematic").child("Pages").child("Page");
page.set("Name", u"Power");

ConversionReport report;
schematic::DchOutputContext output;
output.version = schematic::dch_write_versions().back();
output.diagnostics.report = &report;
auto bytes = schematic::write_dch(design, output);
```

The reader borrows the input bytes during the call. Query
`dch_read_versions()`, `dch_write_versions()` and
`dch_default_write_version()` for binary revision support.

Older DCH files can store an automatic marking position. On import the
text layout measures the caption against the saved symbol width to resolve
its position. A caption near that width can choose a different edge with a
different font file, DPI or hinting setting. To reproduce a specific editor
layout, give the import context its font family and a layout configured
with the same measurement settings. For example, normal hinting at 96 DPI
can match Windows measurements for older system-font captions. The
resolved position becomes an ordinary setting and survives subsequent
exports and reads.

`DchOutputContext` also accepts display units, marking style and layout,
project and resource path choices, legacy picture filenames, user-field
choices and a default supplier preference. The writer retains inactive
records by default. Set `compact_inactive` to omit them where the remaining
references can still be represented. Save-time choices and generated captions
leave the current document unchanged. Provide a system-font layout when an
automatic marking needs system-font measurements.

In the native schematic model, assign an enabled component pin to a pad in
its footprint with `pin.set("Pad", pad)`. `Number` then shows the pad's
current position. Setting `Number` writes a literal and replaces any pad
assignment. For a footprint hole, pad, shape or dimension, set `GroupRef`
to the group record. `Group` shows its current position in the footprint.
Setting `Group` writes a literal code and replaces the selected group.

An active schematic pad's `Number_New` follows its position in `Pads`.
Use `pad.follows_ordinal("Number_New")` to query that state. Setting the
field to the pad's current position or to `diptrace::Null{}` makes it
follow the pad. Other integers are literal inactive markers. Moving or
copying a pad preserves its activity.

The DCH importer converts older global and component label choices during
load. Vector labels use the shared built-in metrics. For system-font
placement, pass a `text::Layout` in `DchInputContext::text_layout`.

Placed symbol captions use the existing `TextLine/pt` records. A caption
bound to a component property or a user field reads `Text` from that source.
For a user field, `UserField` selects its identity and `FontType` shows the
current position plus 20. Changing a component value, a selected user field,
or a suffix setting updates the caption without replacing its drawing or
line. Setting `FontType` to zero makes the displayed text an editable literal.
Remove extra literal lines before binding an existing multiline drawing.

## Path variables

`diptrace/path_variables.hpp` exposes `diptrace::PathVariables` for adapters
that write a resource filename and a separate path expression. Call `select`
with the existing expression, the literal filename and an optional project
directory. It returns the expression to write alongside that filename. The
configuration holds built-in directory choices and ordered custom aliases.
Selection uses the supplied strings and is independent of the host filesystem
and environment.

## File conversion

`diptrace/formats.hpp` provides `identify()` for a byte span or byte string.
It reports the family, format and declared version from a binary signature,
an ASC `Source` record, or an XML root declaration. The inspector can return
a recognized family for a truncated or unsupported document.

`diptrace/io.hpp` exposes `read()` and `write()` for byte buffers across
all four families. The input declaration chooses the adapter. A supplied
family or format must agree with that declaration. Output takes a
destination format and uses the document's family. The [schematic example](../examples/schematic/native_edit.cpp)
uses this API to reopen the same edited model from different formats.

Use `format_capabilities(format, family)` for supported versions and defaults.
ASC requires a family for this query. For XML, `supports_read()` accepts
complete application version declarations. `output_versions_for()` returns
every writer revision that uses the specified output declaration.

Read and write contexts are optional. They can carry an adapter's own options
and a reusable conversion report. A common version or report setting overrides
the corresponding adapter setting for that call. An unsupported output
version raises `UnsupportedFileError`. Set `allow_earlier_version` to permit a
supported earlier numeric version and record a warning. ASC uses Windows-1252
by default. Unicode ASC writes UTF-8 with a byte order mark. On input, that
mark enables automatic UTF-8 selection. A read context can also select UTF-8
explicitly for unmarked ASC.

A common `text_layout` supplies the measurement service to adapters that
measure text on import or export. It takes precedence over a layout in
adapter-specific options. Adapters that need no measurements can share
the same context.

### Converting a file from C++

Include `diptrace/io.hpp` and link `diptrace::core`. This example opens one
board, selects mils for its XML export and collects notices from both calls.
The optional `FileIdentity` receives the declared input format and version.

```cpp
#include <diptrace/io.hpp>

int main() {
    using namespace diptrace;
    ConversionReport report;
    FileIdentity input;
    const auto board = read_file("board.dip", {.diagnostics = {&report}}, &input);
    pcb::XmlOutputContext output;
    output.units = LengthUnit::mil;
    write_file("board.dipxml", board, Format::dipxml,
               {.diagnostics = {&report}, .options = output});
}
```

## Python API

To build the extension directly with CMake, set `DIPTRACE_BUILD_PYTHON=ON`
with CPython 3.12 or later and nanobind. If CMake cannot find nanobind, set
`nanobind_DIR` to its CMake configuration directory. See the
[Python API reference](API.md) for operations, types and examples.

### Python wheel

Follow the [wheel build and installation guide](BUILDING.md#build-a-python-wheel)
for ordinary use. The wheel uses the CMake `PythonNative` component to install
the `lib` facade and family namespaces alongside the compiled extension.
Explicit text inspection is available through `lib.read_source` and
`lib.parse_source`.

With `BUILD_TESTING` and `DIPTRACE_BUILD_PYTHON` enabled, CTest exercises the
direct bindings and separately installs the public Python facade into a
temporary directory inside the build tree. The installed checks cover
family-specific I/O, source inspection, units and document cloning.

The [Python API reference](API.md#configuration) covers contexts, notices and
font layout.

With `DIPTRACE_SYSTEM_FONTS=ON`, construct `FontLayout` from a mapping of
font family names to paths or `(path, face_index)` pairs. Pass the object as
`font_layout` in the import or export context. The same profile can serve many
files and accepts optional DPI, hinting and cache limits. An empty family
name can be mapped explicitly when the design uses it.
Older PCB files can use a system font to choose an automatic caption edge
even when the visible caption uses vector text. Provide the original font
family in the profile to reproduce that placement. The import report
records an estimate if the system font service is unavailable.

## Model internals

`ReferenceDefinition::indexed` declares an integer and identity view over one
compact choice. An ordinal-bound choice uses an offset to distinguish literal
codes from selections into an ordered collection. An explicitly bound choice
treats numeric edits as literal input and accepts identity through the reference
field. Optional absence, a literal, a resolved identity and an unavailable index
stay distinct. An activation condition can defer an ordinal-bound selection
until the record has the appropriate type. Reordering a
selected definition changes its integer projection without changing identity.
Scalar edits, reference edits, optional removal and ownership changes preflight
the complete operation. Clearing a selected or pending indexed choice uses the
declared literal clearing code; clearing an ordinary literal or absent choice
leaves that value unchanged. The native scalar setter coordinates reference
changes directly, including transitions back to a literal.

`diptrace/geometry.hpp` provides binary64 physical envelopes and point transforms.
Native calculation functions and read-only validation previews support domain
rules without Python callbacks. A preview includes proposed stored values,
primary relationships and ownership; validators check inputs rather than asking
for calculated properties. Callbacks cannot mutate the current model.

Shared footprint helpers calculate body and group envelopes and validate group,
drawing-to-pad and internal pad relationships. Native text layout reads current
drawing fields and calculates boxes without retaining another geometry copy.
Pattern `Width` and `Height` are read-only body sizes calculated from current
pads, geometric drawings and holes. Editing or removing those records updates
the sizes immediately. Text, dimensions and drawing strokes do not enlarge this
body. Input size slots are consumed for compatibility; they are not another
editable copy of the geometry.
Vector measurement supports proportional/monospaced text, Unicode fallback,
overbar markers, multiline spacing and the selected receiving profile. Full
dimension endpoint rules and family integration remain under development.

`diptrace/text.hpp` separates drawing layout from font measurement. Vector text
works without external dependencies. The optional `diptrace::fonts` target adds
a portable FreeType/HarfBuzz provider:

```sh
cmake -S . -B build -DDIPTRACE_SYSTEM_FONTS=ON -DCMAKE_PREFIX_PATH=/path/to/dependencies
```

This target requires FreeType 2.11 or later and HarfBuzz 4 or later, built with
FreeType integration and an exported `harfbuzz::harfbuzz` CMake target. Provide
the font files, family aliases and DPI explicitly to reproduce measurements.
The service keeps a bounded cache of faces and font bytes. Missing families
raise an error. In C++, pass a `text::Layout` in the context's `text_layout`
field. In Python, pass a `FontLayout` as `font_layout` in the
[import or export context](API.md#configuration). Different text engines can
produce different calculated bounds.

`FontServiceOptions::hinting` selects `FontHinting::none` (the default), `normal`,
`monochrome` or `light`. This is a font-engine calculation setting, separate from
monospaced vector text. Different modes may give different pixel advances. They
do not change authored font or placement fields.

The provider uses [FreeType](https://freetype.org/) under its FreeType Project
License and [HarfBuzz](https://harfbuzz.github.io/) under its permissive license.
Font files have their own licenses and are supplied separately. The source tree
uses external engine builds. The wheel carries the dependency notices from
`licenses/`, including those for the GNU runtime used by repaired Windows
wheels. Use the notices for the selected dependency builds when rebuilding with
different versions or additional dependencies.

The pattern adapter provides `pattern::read_lib()` and
`pattern::write_lib()`, declared in `diptrace/pattern.hpp`. Input is a borrowed
byte span consumed during the call; output is a newly owned byte vector. The
reader returns the same editable `Document` used by the constructors. The writer
takes a const document and does not change its geometry or selections. Optional
contexts select a supported output revision, text layout and diagnostic report.
`lib_read_versions()` and `lib_write_versions()` report the binary profiles
supported by both APIs.

Older LIB inputs are modernized into the same current model. Legacy ANSI strings
default to portable Windows-1252 decoding; `LibInputContext::ansi_decoder` allows
an explicit alternative decoder. Current Unicode inputs ignore that override.
The Windows-1252 mapping carries the [Unicode data notice](../licenses/Unicode.txt).

`pattern::read_asc()` consumes borrowed decoded UTF16 text and returns the same
owned editable document as the binary reader. It checks counts and named fields,
modernizes physical frames and binds local/catalogue relationships without
keeping a syntax tree. `AscInputContext` can attach a diagnostic report.
`pattern::write_asc()` writes directly from the const model and returns
owned UTF16 text. Its optional context selects the ASC revision, receiving
application profile, text layout and string encoding projection. The default
Windows-1252 projection includes best-fit substitutions; selecting Unicode
retains the full strings for an explicitly chosen Unicode file encoding.
`asc_read_versions()`, `asc_write_versions()` and `asc_application_versions()`
query those implemented choices. File encoding belongs at the byte I/O boundary.
Output numbers use four-place decimal half-even rounding. Derived body sizes
come from the receiving geometry so they agree with the coordinates written.

`pattern::write_libxml()` returns
owned UTF-8 text from the same const native model. `XmlOutputContext` selects an
application profile, mm/mil/inch units, optional text layout and diagnostics;
`xml_write_versions()` queries its implemented profiles. Shared pad styles and
local keys are generated for this output without cloning the design. Authored
strings, geometry and relationships remain in the source model. The matching
`pattern::read_libxml()` accepts borrowed XML bytes or UTF-8 text and returns an
owned editable document. `XmlInputContext` attaches diagnostics, and
`xml_read_families()` queries supported application families. Controlled tests
exercise reference binding, optional fields and repeated XML conversion.

```cpp
auto library = diptrace::pattern::read_lib(input_bytes);
auto pad = library.root().child("Library").child("Patterns")
                  .child("Pattern").child("Pads").child("Pad");
pad.set("Name", u"Signal");
auto output_bytes = diptrace::pattern::write_lib(library);
```

The `diptrace/pattern.hpp` constructors create libraries, footprints,
pads, drawings, groups, dimensions and internal connections in the native model.
The [C++ editing example](../examples/pattern/native_edit.cpp) demonstrates pad
placement, collection reordering, and a LIB round trip that preserves a
drawing's pad selection. Build it with `-DDIPTRACE_BUILD_EXAMPLES=ON`.

Dimension attachments select pad, hole, drawing, terminal or vertex identities.
Their numeric selection fields follow current collection order. Fixed anchor
codes remain independent data; vertex positions do not have a stored duplicate.
An unavailable child can retain its known container identity and a missing
selector. Authored endpoint coordinates remain independent: changing an
attachment does not move its dimension geometry.
