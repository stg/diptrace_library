# C++ editing API

The C++20 API reads, edits and writes schematics, PCB layouts, component
libraries and pattern libraries. The native Python bindings use the same
records and editing operations. This API is currently experimental.
[Download the SDK](BUILDING.md#use-a-c-sdk-archive) or
[build from source](BUILDING.md#build-the-c-library), then
[link a standalone project](BUILDING.md#link-your-c-application) with `diptrace::core`.

## Open, edit and save

This example opens a PCB with exactly one net named `GND`, renames it and
writes DIPXML. References to that net still point to the same record.

```cpp
#include <diptrace/io.hpp>
#include <diptrace/query.hpp>

int main() {
    using namespace diptrace;
    ConversionReport report;
    auto board = read_file("board.dip", {.diagnostics = {&report}});
    auto net = one(board.root(), R"(/Board/Nets/Net[Name="GND"])");
    net.set("Name", u"Ground");
    write_file("board.dipxml", board, Format::dipxml, {.diagnostics = {&report}});
}
```

`read_file(path, context)` identifies the family and format from the file's
declaration. ASC and XML file reads feed the parser in chunks. `read(bytes,
context)` accepts a byte span or string view.
`write_file(path, document, format, context)` selects the destination format
explicitly. `write(document, format, context)` returns bytes. `write_to()` emits
to a caller-owned binary stream in bounded chunks for every output format.
File saves publish the completed file atomically.
Discard partial stream output if an exception interrupts the write.

## Find records and inspect fields

`select(record, path)` returns matching records in ownership order. `one()`
requires exactly one match. Use a leading `/` to start at the document root,
`//` to search at any descendant depth, or `*` to match any child kind. Path
ordinals such as `Net[2]` start at one. Direct navigation uses zero-based
ordinals, as in `record.child("Net", 1)`. `children()` returns a snapshot of
handles. `find_all(record, kind, true)` searches recursively by kind.

Use `auto walk = record.walk()` to visit descendants in depth-first ownership
order without collecting all the handles. `walk.next()` returns the next record
or `std::nullopt`. Pass `true` to visit the starting record first. You can edit
fields through yielded handles. Collect the handles you need to move or erase
before making structural edits, which invalidate an unfinished walk.

Pass a collection of `Criterion` values as the final selection filter. The
criteria combine with AND. `Comparison::greater`, `less` and their inclusive
forms apply to numeric fields. `present` and `absent` test optional fields.
The PCB example above can also select the net using a typed criterion.

```cpp
const Criterion named_ground[]{ {"Name", Comparison::equal, u"GND"} };
auto net = one(board.root(), "/Board/Nets/Net", named_ground);
```

Use `text()`, `number()`, `integer()` and `boolean()` for known scalar types,
or `get()` for the `Value` variant. Text values are UTF-16 and field names use
ordinary C++ strings. `get(name, fallback)` supplies a value for an absent field.
`has()` distinguishes absence from an explicit null. `field_names(true)` lists
declared fields including absent fields. `field_definition(name)` gives scalar
kind, units, default and constraints where declared.

The immutable catalogue from `document.schema()` also describes types with
no instances in the document. Use `record_types()`, `field_definitions(type)`,
`computed_fields(type)`, `child_definitions(type)` and `reference_targets(type, field)`.
Computed field definitions give the name and whether the view can be assigned. Child
definitions give the owned kind, allowed record types and multiplicity.
Keep the catalogue alive while using its borrowed type names.

Use `UnitRecord(record, LengthUnit::mm)` from `<diptrace/unit_view.hpp>` to read,
edit and filter declared lengths and areas in mm. `LengthUnit::mil` and
`LengthUnit::inch` work the same way. Unit views leave the document's display
settings and serialization units alone.

Use a unit view's `add()`, `append()`, `move_to()` and `copy_to()` to edit
the same ownership tree. `RecordInit` values use canonical units. Owned
records returned by these operations and reference sources from
`incoming()` use the caller's selected units.

## Local geometry

Include `<diptrace/design_geometry.hpp>` for `geometry::symbol_bounds()` and
`geometry::pattern_bounds()`. They read the current symbol or footprint, so a
pad or pin edit is visible on the next call. Both return an optional `Bounds`
in shared coordinates or in the units of a supplied `UnitRecord`. Symbol
bounds use enabled pins and non-text drawings. Footprint bounds use pad
copper, non-text drawings and enabled holes. These are local bounds before
applying the placement transform.

`geometry::circular_arc_bounds()` includes the extrema on the arc through
three points. `geometry::ellipse_points()` samples the ellipse defined by
opposite corners and can repeat its first point to close the contour. These
helpers use the units of their input points.

## Change data and keep references

`set(name, value)` edits one field. `update({{"X", x}, {"Y", y}})` applies the
group of changes atomically. `remove(name)` clears an optional field. `target()`
returns the resolved record or an empty optional for a cleared reference.
For an unresolved reference, `get()` returns `UnresolvedReference` with the
retained selectors and `target()` raises `ReferenceError`. Assign a record of
the expected type and scope to resolve it. `incoming()` finds records that
refer to a target. Changes to a target's name or position update projected
reference values automatically.

`document_refdes(document, u"R")` provides a live view of a designator family
in a schematic or PCB. Use `matches()` to inspect the matching records and
`first_free()` to choose an unused name before creating or renaming an instance.
`next()` and `previous()` accept `RefDesMode::number`, `existing` or `free`.

Family headers expose constructors for records specific to their designs. Use
`parent.add(kind, draft)` to create an attached subtree. `Document::create()`
creates a detached subtree that you can attach with `append()`. `move_to()`
preserves identity. `copy_to()` creates new identities and keeps eligible
references. `detach()` keeps the record available for reuse. `erase()` invalidates
handles to deleted records. Operations that would break reference constraints
raise `ReferenceError`. `Document::clone()` creates an independent document.

Schematic parts, sheet drawings and wires take a page handle when created.
Add a wire to its net's `Lines` collection, then supply its points and any
endpoint references. Use `schematic::new_wire(sheet, true)` for a bus line.

`schematic::coalesce_routes(document, enabled_only)` removes excess
coincident points from ordinary net wires. It keeps both wire endpoints,
direction marks and points used by active-route or segment references.
Each returned `RemovedRoutePoint` holds the line, detached point, and
original zero-based position. The edit is atomic when unresolved
endpoints prevent a change. By default it includes disabled nets.

`Document::validate()` checks ownership, fields and references explicitly.
Ordinary edits maintain these rules without a caller-managed rebuild.

## Versions, options and reports

`format_capabilities(format, family)` queries supported input and output
revisions and the default output. Supply a family for ASC. Call
`output_version(requested)` to resolve an output revision before writing.
`WriteContext::version` overrides the default. An earlier-version fallback
requires an explicit `allow_earlier_version` choice. Unsupported requests raise
`UnsupportedFileError`, which carries the format, family, version and reason
where known.

Pass optional `ReadContext` and `WriteContext` settings for one call. A shared
`ConversionReport` accumulates notices with their severity, operation and
affected paths. Reuse it across reads and writes, or call `clear()` to start
another batch. Check exceptions as well as notices when handling failed I/O.

The examples create a binary file, edit it and write the result as XML. Build
the C++ examples with `-DDIPTRACE_BUILD_EXAMPLES=ON` and pass an output directory
to the executable. See the [examples index](../examples/README.md).

| Document | Edit | C++ | Python |
| --- | --- | --- | --- |
| Schematic | Rename a net through a connected pin | [Source](../examples/schematic/workflow.cpp) | [Walkthrough](../examples/schematic/README.md) |
| PCB | Rename a net through a connected pad | [Source](../examples/pcb/workflow.cpp) | [Walkthrough](../examples/pcb/README.md) |
| Component | Rename a pin and reorder its footprint pads | [Source](../examples/component/workflow.cpp) | [Walkthrough](../examples/component/README.md) |
| Pattern | Change a pad width in millimetres | [Source](../examples/pattern/workflow.cpp) | [Walkthrough](../examples/pattern/README.md) |
