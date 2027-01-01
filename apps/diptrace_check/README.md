# Check a design's round trips

Use `diptrace_check` to see what the library changes when it reads and writes
your design. It checks schematics, PCB layouts, component libraries and
pattern libraries. It detects the input format from the file contents and
runs the conversions in memory. Your originals stay untouched.

Follow the [source setup instructions](../README.md#run-the-apps-from-source),
then run from the repository root.

```sh
python -m apps.diptrace_check design.dip --json check.json
```

By default, the checker saves and reopens the input format three times using
the library's default output version. Use `--format` to run a separate
round-trip check for another format. Repeat it to compare several formats.
Use `--version` with a single target format to choose a supported schema
number or DipTrace release.

For a component or pattern ASC file, `--version` can select the receiving
DipTrace release when several releases use the same schema.

```sh
python -m apps.diptrace_check part.asc --format asc --version 4.3.0.5 --json check.json
```

## Check a sequence of conversions

Use `--cycle` when you work back and forth between formats. Each step reads the
preceding step's output. Add `@VERSION` to pin a step's version.

```sh
python -m apps.diptrace_check design.dchxml --cycle dch@46,dchxml@46 --json check.json
```

For component and pattern ASC, you can pin the receiving DipTrace release
on the ASC step. Releases can share the same ASC schema while using different
text layout and compatibility fields. The report records both the release and
the schema used for the step.

```sh
python -m apps.diptrace_check part.asc --cycle lib@26,asc@4.3.0.5 --json check.json
```

The first pass compares each output with that step's input. Later passes
compare with the first output at the same position in the sequence. That
catches cumulative changes, such as a cache that grows each time a design
passes through XML. Use `--cycles` to change the number of passes. It takes
at least two passes, and a third helps distinguish a one-time change from
continued drift. When the checker compares two successive saves to locate
that drift, the report keeps the changes on the affected pass and step.
Successive saves can exceed the tolerance even when each is within tolerance
of the first save. The report keeps both comparisons in that case. When a
change settles, the summary identifies the save and step where it happened.
A difference that crosses the first-save tolerance on a later pass can still
require review even when the immediately preceding save is within tolerance.

## Compare with DipTrace exports

Export the same saved design from DipTrace and supply the files with repeated
`--reference` arguments.

```sh
python -m apps.diptrace_check board.dip --reference board.asc --reference board.dipxml --json check.json
```

You can also supply a binary file saved by DipTrace. For example, start with
DCHXML and supply the DCH that DipTrace saved after opening it. The checker
selects the reference format and matching version, then compares it with the
first library output for that target. Independent round-trip results are
still available for each target. Without a DCH reference, a same-version
schematic ASC can help verify automatic labels added on the first DCH save.
The summary distinguishes labels that need a matching reference from labels
that remain unverified after comparison. The detailed report includes the
reference paths and the individual changes.

If a standalone library export flags a footprint's saved width or height,
use the original ELI or LIB as the input and the DipTrace text export as the
reference when you have both. The paired files let the checker compare the
printed dimensions with the original footprint geometry. When the XML
display units change, the raw rows show each number as written. Check the
recorded units before interpreting the difference as a physical measurement.

Each reference has two views.

- **Model** compares editable fields and the targets of references.
- **Serialized** compares ASC or XML structure, or binary byte ranges.

The model view includes compatibility repairs performed during import.
For example, when a DCH reader restores an unavailable pad assignment
from its label, the JSON notice identifies the file and affected pin paths.
The serialized comparison still shows differences in the saved file.

The coverage summary counts these separately. A failed reference import can
still leave a serialized comparison and an import error in the report. If
the checker can identify a text reference from its header but cannot read its
structure, it reports the error and compares the bytes. A missing file or
unreadable reference header appears under `unavailable_references` with its
error. The checker completes the other comparisons and round trips and
returns exit code `1`.
When several output schemas share the reference
header, the report lists the candidates and the selected version. The default
is the highest matching schema. Use `--format` and `--version` to pin another
matching schema for a single target.

When matching DCHXML or DIPXML footprint declarations move within the
catalogue, the serialized report compares their contents and records the
position change separately. A moved declaration shows its original and
destination paths on affected rows.
For schematic and PCB XML, `footprint_sharing` gives counts and examples when
the same placements or cached parts switch between one shared footprint
declaration and several separate ones. Each example gives the declaration
paths on both sides.
The detailed rows still show any differences in geometry and settings.

For a DCH input, the model report can match reordered components and nets
in a DCH or DipTrace 5.3.5.1 DCHXML reference by their saved identities. It
shows order changes and lists the reference's original paths on the affected
differences. The XML comparison also follows nets by their persistent IDs
when it can confirm the same correspondence in the saved text.

For a PCB, component or pattern ASC reference, include the DipTrace release
if you know which one produced the file. Several releases share an ASC schema.
The release lets the checker match the export's text layout and compatibility
fields.

```sh
python -m apps.diptrace_check part.lib --reference part.asc --reference-application part.asc 4.3.0.5
```

Use `--reference-project-dir` to reproduce the project directory recorded in
schematic or PCB references. Use the directory as it appeared in DipTrace,
including a guest path if applicable. This setting applies to the reference
comparison. If the design uses system fonts, pass `--font-config` with the
same font files used for the DipTrace exports. The checker uses them for
imports and saves. Set `dpi` as well if you know the original measurement
resolution. On older PCB files, the measured width can even determine which
side of a pattern gets an automatically placed reference marking. A legacy
schematic can likewise place a RefDes on a different edge when its width is
close to the symbol width. Add `"hinting": "normal"` to the font configuration
to check an export made using normally hinted text.

```json
{"files": {"Example font": "fonts/example.ttf"}}
```

Font paths are relative to the working directory. An empty family name
selects a fallback. A collection face can be specified as
`["fonts/collection.ttc", 1]`.

Use `--input-options FILE` for known [import adapter settings](../../doc/API.md#configuration)
on the original file. For example, an older DCH may have been opened with a
specific marking size before it was exported. Supply a JSON file containing
`{"font_size": 6}` to check against an export made with that size. If the
reference records a system marking font for that legacy DCH, supply its name
as `font_name` in the same file and the matching font files in `--font-config`.
The checker applies the options to the initial import and records them in the
JSON report.
The reference reads and subsequent saves use ordinary adapter settings.

## Read the result

| Result | Meaning |
| --- | --- |
| Clean | The compared facts agree exactly. |
| Rounding | Numerical differences fit the supplied tolerance. |
| Accepted | Named rules explain the differences. |
| Review | A difference still needs inspection or another save to establish stability. |
| Drift | A later save still changes relative to the preceding save. |

Review can include an unexplained difference that appears once and then
settles. The report retains that difference. Exit code `0` means the checked
results are clean, rounding or accepted. Code `1` means review, drift or a
processing failure. Code `2` means invalid usage.

Drift describes the passes that ran. Increase `--cycles` to see whether later
passes settle. If a change after the second pass settles, the JSON report
records the last changing pass in `settled_after_cycle`.
The default three cycles let the checker compare two repeat saves. With
`--cycles 2`, differences that need both repeats as evidence stay in review.

An accepted result can still carry a warning about a known format limit.
For example, ASC omits editable title blocks. The report can account for
the omission and still show the warning and each affected field.

The JSON report includes the command arguments and working directory in
`invocation`, the resolved formats and versions, and the conversion notices.
The console groups repeated notices from the same conversion step and shows
their count. JSON gives each notice's format, file or in-memory step label,
affected record paths, and recovery details when available.
Use `--all-differences` with `--json` to include every detected change in the
compared views. Reports include accepted changes and their rule names as
well as unexplained changes. A full report can be large. The checker uses
temporary storage beside the report and replaces an existing report once
the new file has finished writing.

For a canonical model difference, `before` is the supplied reference,
`after` is the generated result, and `input_match` shows which agrees with
the input value. The console groups unexplained model changes by which
output matches the input. The JSON report includes those counts in
`unexplained_input_matches`. The examples start with unexplained changes
where DipTrace agrees with the input. Use the individual fields to verify
the cause. When the checker verifies a cache reorder, it follows the source
record across the reorder regardless of the DCHXML version. `input_path` and
`input_target_path` give the original locations. If an order change could
affect a comparison and the report gives only the compared path, check the
record identities in the input and both outputs. Binary comparisons give byte
offsets and short hex previews. For an unsupported input, the JSON error
includes the detected family, format and version when available.
When a first-save rule relies on matching references, `rule_references`
lists those files beside the accepted changes.

Numerical comparisons are exact by default. Use `--tolerance` for the first
conversion and `--drift-tolerance` for later saves. These use each field's
model unit. `--reference-tolerance` uses each numeric field's serialized
unit. These options still report the measured differences. Text, references,
integer settings and structure compare exactly. Use `--report-level` to
filter console diagnostics.

When two XML files declare different display units, the serialized report
includes both declarations under `declared_units`. The delta in that view
compares the numbers as written. Check the model view for physical changes
after converting the two files to common units.

## Share a discrepancy

Round trips assess consistency across the library's own readers and
writers. A matching DipTrace export gives an independent check for data its
format represents. The checker compares stored data and references. Review
rendered text, routing quality and pour calculations in the editor. Format
capabilities and specific acceptance rules are documented in the library references.
[Format capabilities](../../references/FORMAT_CAPABILITIES.txt) ? [Checker rules](../../references/CHECKER_RULES.txt)

If a check fails or something looks wrong, include the command or JSON
report, the DipTrace version and a small design you can share. Include the
matching DipTrace export if you used one. Inspect the JSON for private paths
and design content before sharing it.
[Report a bug](../../README.md#bugs-and-contributions)
