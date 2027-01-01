# Python API reference

Import from `lib` after installing the [native Python wheel](NATIVE_DEVELOPMENT.md#python-wheel).
The wheel exposes the same document model used by the [C++ API](CPP_API.md).
For a guided example, start with [Getting started](GETTING_STARTED.md).

The [model guide](MODEL.md) explains ownership and relationships across the
four families. The [schematic](SCHEMATIC.md), [PCB](PCB.md),
[component](COMPONENT.md) and [pattern](PATTERN.md) catalogues describe
family-specific records and fields.

| To look up | Section |
| --- | --- |
| File and buffer operations | [Reading and writing](#reading-and-writing) |
| Document and record methods | [Documents](#documents), [fields](#fields-and-reflection) |
| Queries, filters and designators | [Searching](#searching), [reference designators](#reference-designators) |
| Create, copy, move and link records | [Construction and ownership](#construction-and-ownership), [relationships](#relationships) |
| Units, layout and adapter settings | [Measurement views](#measurement-views), [configuration](#configuration) |
| Compatibility and diagnostics | [Versions](#versions), [reports](#reports) |
| Lower-level file inspection | [Source inspection](#source-inspection) |

## Reading and writing

| Operation | Result |
| --- | --- |
| `read(path, *, format=None, family=None, context=None, text_layout=None, report=None, label=None, **reader_options)` | Opens a file as a `Document`. |
| `parse(data, *, format=None, family=None, context=None, report=None, label=None, source=None)` | Opens bytes or decoded ASC/XML text as a `Document`. |
| `write(document, path, *, format=None, family=None, version=None, context=None, report=None, label=None, **writer_options)` | Writes a file. With no explicit format the destination suffix selects it. |
| `serialize(document, *, format, family=None, version=None, context=None, report=None, label=None, destination=None)` | Returns bytes. `destination` supplies filename context without writing a file. |

Input format and family come from the content. An explicit selector checks the
file's declaration. Selectors accept strings such as `"asc"` and `"pcb"` or their
`Format` and `Family` enum values. ASC always uses the document's family when
writing. Input operations consume a single supplied design file or buffer and
produce the current, editable model.

```python
from diptracelib import read

board = read("control.dip")
board.write("control.dipxml")
asc_bytes = board.serialize(format="asc")
```

`schematic`, `pcb`, `component` and `pattern` expose the same I/O operations
with their family selected. Use `board.save_dipxml(path)` or
`board.to_dipxml_bytes()` to name a fixed output format. Output settings and
reports are accepted by the format-specific methods as well.

## Documents

A `Document` exposes its `root` record, `family` enum and immutable `schema`.
`validate()` checks the current ownership, fields and references explicitly.
`clone()` creates an independent document. Edits to its records and links
have no effect on the original. Documents support searches starting at
their root and direct export through `write()` and `serialize()`.

## Fields and reflection

| Operation | Behavior |
| --- | --- |
| `record[name]` | Reads a present field. An absent field raises `KeyError`. |
| `record.get(name, default=None)` | Supplies the fallback for an absent field. |
| `name in record` or `record.has(name)` | Tests presence. Present zero, `False`, empty text and null count as present. |
| `record[name] = value` or `record.set(name, value)` | Validates and changes one field. |
| `record.update({...})` | Validates a group of field and reference edits atomically. |
| `del record[name]` or `record.remove(name)` | Removes an optional stored field. |
| `record.field_names(include_absent=False)` | Lists stored and calculated fields and reference roles. |
| `record.field_definition(name)` | Gives a scalar field's type, units and constraints. A computed value or reference with no scalar declaration returns `None`. |

Record access returns Python values, including numbers, strings, tuples and
record handles. Use `record.get("Value", "")` when you want a fallback for
absence. A field that holds `None` still returns `None`. Declared numeric
fields require finite values. Invalid edits fail before the design changes.

A record's `type` identifies its schema definition. The `kind` identifies
its name under its parent. For example, a PCB component record has type
`PcbComponent` and kind `Component`. `path` and `ordinal` are current
positions and may change when siblings move. Compare handles with `==`
when you need to know whether they refer to the same record.

Use `document.schema.record_types()` to list record types,
`field_definitions(type)` to inspect declarations,
`computed_fields(type)` to list calculated and forwarded fields and their editability,
`child_definitions(type)` to check allowed child kinds and counts, and
`reference_targets(type, field)` to look up allowable target types. These
operate on declarations even if the design has no records of that type.
Each family also exposes its catalogue through its corresponding
`schematic_schema()`, `pcb_schema()`, `component_schema()` or
`pattern_schema()` function.

## Searching

`Document` and `Record` support `select(path, *, where=None)`,
`one(path, *, where=None)` and `find_all(kind=None, *, recursive=..., where=None)`.
`find_all()` searches recursively by default on a document and searches
direct children by default on a record.
`select()` returns records in ownership order. `one()` raises
`LookupError` unless there is exactly one match. Leading `/` starts at
the root, `//` searches descendants and `*` matches any child kind.
Paths can select an ordinal such as `Pad[2]` or a field such as
`Component[RefDes="J1"]`.

```python
connector = board.one('/Board/Components/Component[RefDes="J1"]')
pads = connector.select("Pattern/Pads/Pad")
power = board.select("//Net", where={"Name": "GND"})
```

Pass a mapping to require field equalities. Pass a sequence of
`Criterion(field, comparison, value)` to combine comparisons with AND.
`Comparison` supports equality, numeric ordering and field presence.
A callable passed as `where` runs in Python on the records selected by the path.

```python
from diptracelib import Comparison, Criterion

parts = board.in_units("mm").select(
    "/Board/Components/Component",
    where=[Criterion("X", Comparison.greater_equal, 10.0)],
)
```

Navigate directly with `parent`, `child(kind, ordinal=0)`,
`children(kind="")` and `child_count(kind="")`. Path indices start at one.
Direct navigation and insertion ordinals start at zero.
`child()` raises `IndexError` when the requested child is absent.
`walk(include_self=False)` iterates descendants without creating a list of
all handles. Collect handles before making structural edits during a walk.

## Reference designators

`document.refdes(prefix)` returns a live view of a number family in a
schematic or PCB. `split_refdes()` splits a designator into the prefix
and decimal number. The bare prefix and zero use the same numeric key.
Leading zeroes are allowed and resolve to the same key, so `R003` and
`R3` address the same family member.

| Method | Result |
| --- | --- |
| `matches(reference=None)` | Records in the family, optionally narrowed to one normalized designator. |
| `designators()` | Existing designator spellings. |
| `first()`, `last()` | First or last existing designator, or `None`. |
| `first_free(start=1)` | First available designator at or after the number supplied. |
| `next(reference, *, mode)`, `previous(reference, *, mode)` | Move by number with `"number"`, find an existing member with `"existing"`, or find a gap with `"free"`. |

```python
jacks = board.refdes("J")
jack, = jacks.matches("J1")
jack["RefDes"] = jacks.first_free()
```

## Construction and ownership

Each family has a `new_document()` factory and factories for its records.
Create and attach a draft with `parent.add(kind, draft, ordinal=None)`.
Prepare a detached record with `document.create(draft)` and attach it later
with `parent.append(kind, record)`. `RecordInit(type, fields=..., children=...)`
accepts named fields and ordered `(kind, child_draft)` pairs for types without
a convenience factory. Supply required fields for drafts you build directly.

```python
from diptracelib import schematic

design = schematic.new_schematic("Control")
sheet = design.one("/Schematic/Pages/Page")
part = design.one("/Schematic/Components").add(
    "Part", schematic.new_part(sheet, "Connector", "J1"),
)
pin = part.child("Pins").add("Pin", schematic.new_pin())
```

Schematic parts, wires and sheet drawings take a page handle. A wire belongs
under its net's `Lines` collection and takes supplied points and endpoint
references. The [PCB guide](PCB_GUIDE.md) and [library guide](LIBRARIES.md)
show their respective constructors and owners.

| Operation | Effect |
| --- | --- |
| `record.move_to(parent, kind, ordinal=None)` | Moves an existing record and keeps its identity. |
| `record.copy_to(parent, kind, ordinal=None)` | Attaches a copy with new owned identities and eligible references. |
| `record.clone()` | Makes a detached copy. |
| `record.detach()` | Detaches a subtree for later reuse. |
| `record.erase()` | Deletes a subtree and invalidates its handles. |

Ownership changes respect required child counts and incoming relationships.
Inspect those relationships before deleting anything that still has users.

## Relationships

Use `record.target(name)` to follow a resolved relationship. It returns
`None` for an unassigned link and raises `ReferenceError` for an unresolved
selector. Direct field access returns the `UnresolvedReference` and its
`selectors` so you can inspect or repair it. Assign a compatible record
to resolve the link. `unresolved({"Index": key})` constructs an unavailable
numeric selector for roles that support one.

`target.incoming()` lists current reference uses. Each use has a `source`
record and a relationship `name`. Edit that relationship on its source to
retarget it. Changing a target's name or moving it within a collection
leaves existing links pointing to the same record.

```python
net = design.one('/Schematic/Nets').add("Net", schematic.new_net("Clock"))
schematic.assign_net(pin, net)
pin.target("Net")["Name"] = "Clock input"
```

Use `schematic.assign_net(pin, None)` to disconnect a placed pin when the
current geometry permits it. In PCB, use the pad's `DirectNet` to assign
membership and `Net` to inspect it. Trace endpoint relationships such as
`Target1` and `Target2` retain their target identities through renumbering.
The model updates its references as part of an edit. Edit the routing records
directly when an operation needs to reshape their geometry.

## Measurement views

`document.in_units("mm")` and `record.in_units("mil")` return views over the
same model. `"inch"` is also supported. Field reads, writes and numeric
query criteria use the view's units for declared lengths and areas.
Angles, indices and inherited-style sentinels keep their declared meaning.
`view.model` gives the underlying object in shared units, where one mm
equals three length units. Factories and `RecordInit` always accept shared
units, including when attached through a measurement view.

```python
from diptracelib import using_units

with using_units("mil"):
    position = board.in_units().one('/Board/Components/Component[RefDes="J1"]')
    position["X"] += 20
```

`get_default_units()`, `set_default_units(units)` and `using_units(units)`
control subsequent views in the current Python context. Existing views keep
their units. File display settings and export units are selected separately.
Use `LengthUnits(units).from_shared(value)` or `to_shared(value)` to convert an
individual length. Pass `power=2` for an area.

## Configuration

`ImportContext(font_layout=None, asc_encoding=None, adapter_options=None)`
supplies input settings. `read(..., text_layout=layout)` is a convenience
when no import context is supplied. Import adapters may take additional
settings such as `font_size` and `font_name` for a binary schematic, or
`fallback_units` for a binary PCB.

For legacy DCH with system-font markings, `adapter_options={"font_name": ...}`
selects the family for automatic label layout. The selected family is also
available as `Settings.MarkingFontName` for subsequent exports. Leave the
family unset to defer font selection to the receiving environment.

`ExportContext(version=None, allow_earlier_version=False, font_layout=None,
asc_encoding=None, adapter_options=None)` supplies output settings.
`export_context(format, *, family=None, **settings)` validates named adapter
settings for the chosen format. Use `context.validate(format=..., family=...)`
to check a manually constructed context before writing.

```python
from diptracelib import export_context, write

context = export_context("dipxml", units="mil")
write(board, "control.dipxml", context=context)
```

Leave the context out to use the adapter's ordinary settings. Where
supported, `units`, `project_dir`, `path_variables`, or schematic
`marking_style` can override an export setting. Library ASC also accepts
`target_application` where applicable. Check adapter settings by destination.

`FontLayout(files, dpi=..., hinting=..., cached_faces=..., cached_font_bytes=...,
font_scale=...)` accepts a mapping from family names to font paths or
`(path, face_index)` pairs. Pass the layout in a context to reuse it across
files. Use `system_fonts_available` to check whether the build has the
system-font service. `font_layout(...)` also accepts layout settings as
a mapping. To reproduce measurements, use the same font files and settings.

## Versions

`input_identity(data)` reads the envelope and returns a `DocumentIdentity`
with `family`, `format` and `version`. Use
`format_capabilities(format, *, family=None)` for that adapter's
`read_versions`, `write_versions`, `write_declarations` and
`default_write_version`. Supply a family for ASC. Use the query methods
to test support rather than comparing version strings yourself.

| Method | Purpose |
| --- | --- |
| `supports_read(version)`, `supports_write(version)` | Check a specific version. |
| `output_version(requested=None, *, fallback=False)` | Resolve a requested or default output version. |
| `output_versions_for(declaration)` | List known output schemas with a matching public declaration. |

An unsupported requested output version raises `UnsupportedFileError`.
Set `allow_earlier_version=True` in the export context to allow an older
supported revision. An actual fallback produces a warning.

## Reports

Reuse `ConversionReport()` across operations to collect their notices in
order. `report.infos`, `report.warnings` and `report.errors` filter by
severity. `report.clear()` empties a report before a new batch.

```python
from diptracelib import ConversionReport, read, write

report = ConversionReport()
board = read("control.dip", report=report, label="load")
write(board, "control.dipxml", report=report, label="save")
for notice in report.warnings:
    print(notice.rule, notice.message, notice.paths)
```

A notice includes its `rule`, `message`, `severity`, `operation`,
`format`, affected `paths`, `recoverability`, `file` and optional `label`. Information
covers normalization and values the receiver can reconstruct. Warnings
describe meaningful losses or unresolved constraints. With no report,
warnings are emitted as `ConversionWarning`. Errors still raise.

## Geometry

`symbol_bounds(part)` and `pattern_bounds(pattern)` compute local bounds
from the current geometry. They accept record handles or measurement views
and return `Bounds` or `None` when there is no applicable geometry.
`circular_arc_bounds(start, middle, end)` and
`ellipse_points(first, opposite, *, segments=30, closed=False)` use the
coordinate units you supply.

`coalesce_routes(document, *, enabled_only=False)` coalesces consecutive
coincident points in ordinary schematic net wires while retaining endpoints
and protected points. Returned entries record each removal.

## Source inspection

`read_source()` and `parse_source()` return a `SourceDocument` for ASC
and XML. Its `root` supplies search, ordered children and raw values,
including unknown tags. Source spans are available unless you request
`retain_source=False`. For binary input the operation uses the native
document reader.

`project(document, *, format, family=None, version=None, context=None, report=None, label=None)`
returns a detached syntax view of what the ASC or XML writer produces.
Use `serialize()` for bytes and edit the original `Document` to change the design.

## Extensions and failures

`register_reader(format, reader)` and `register_writer(format, writer)`
add file adapters with their own format names. Callers select a custom
adapter by explicit format or registered file extension. Extra reader and
writer keywords are forwarded to these adapters. Built-in format names and
conversions continue to use the native registry.

`UnsupportedFileError` exposes the known `family`, `format`, `version`
and `reason`. Invalid fields, records or relationship edits raise an
exception before mutation. Catch `ReferenceError` for unavailable or
incompatible links. File I/O errors propagate as Python file exceptions.

## Conversion limits

Import modernizes the current design. Export adapts it to the selected
format and revision. Small display or rounding differences can occur when
regenerating a file. See the [format capability reference](../references/FORMAT_CAPABILITIES.txt)
for each representation's behavior and omissions.
