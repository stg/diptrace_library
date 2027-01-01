# DipTrace library

Build a reusable library for reading, inspecting, searching, editing, converting
and writing DipTrace design data. Its scope is schematics, PCB layouts,
components and patterns. `lib/` owns the library; `apps/` contains its consumers.

## Scope and boundaries

The C++20 core supports all four families through the C++ API and Python
bindings. Document supported formats, revisions and limits by family. Keep
unpublished implementations private until the user confirms their readiness.
Keep existing public placeholder files tracked.

This Git repository contains portable code, tests, examples and documentation.
Keep development utilities, reference designs, research material and private
validation runners in the surrounding workspace, outside the repository.

## Layout

- `lib/native/` owns the C++ core, public headers and portable native tests.
  Share generic model, reference, search, geometry and text infrastructure.
  RefDes rules are shared across schematic and PCB models.
  Keep family-specific schema and format rules with their respective adapters.
- `lib/bindings/` exposes the same core to Python. The `diptracelib` package
  lives in `lib/python/diptracelib/`.
- `lib/deprecated/` archives the retired Python core and earlier attempts
  with their callers. Their source is available for historical context.
- `apps/` contains applications. Shared CLI reporting, file checks and component
  selection belong in `apps/common/`; adapter/version policy stays in `lib/`.
- Keep CTest cases in `lib/native/tests/`, binding tests in
  `lib/bindings/tests/`, and Python API and integration tests in `lib/tests/`.
  Application tests live with their application.
- `examples/<family>/` contains a small, focused set of runnable workflows.

Move callers and resources with implementations. Do not retain forwarding trees
or duplicate active implementations solely for old imports.

## Documentation

Human-facing Markdown belongs in `doc/`:

- `GETTING_STARTED.md` provides a progressive read/inspect/edit/write workflow,
  introducing further detail when useful and linking to reference material.
- `API.md` is a lookup reference: signatures, arguments, results, constraints
  and focused independent examples.
- `CPP_API.md` covers the native editing interface. `BUILDING.md` covers
  installing and building the Python package and C++ SDK.
- `MODEL.md` separates shared model concepts from document-family overviews.
- `SCHEMATIC.md`, `PCB.md`, `COMPONENT.md` and `PATTERN.md` are the family
  field and ownership catalogues, generated from the model schemas.

These documents must cover the supported public API/model without requiring
implementation notes. Keep examples executable. Link to the support table and
version query rather than repeating version ranges throughout the guides.

Plain `.txt` implementation/AI material belongs in `references/`. Maintain the
model contract and capability register as behavior changes. `DEVELOPMENT.txt`
is a development record, not an active checklist or a second source of rules.
Link to the generated catalogue rather than maintaining another copy.

## Model and conversion rules

Follow [MODEL_CONTRACT.txt](references/MODEL_CONTRACT.txt) and maintain
[FORMAT_CAPABILITIES.txt](references/FORMAT_CAPABILITIES.txt).

All serializations of a family use its same searchable, editable current model.
Use public ASCII/XML vocabulary for field names where applicable. Keep one
authoritative representation per meaningful fact, identity and ordering.
Derive redundant indices and reverse views. Missing optional/calculated data
is absent, without duplicate availability flags.

Import modernizes supported older representations; export adapts a detached view.
Do not retain source bytes, obsolete snapshots or contradictory historical values
for reconstruction. Diagnostic metadata must not choose writers, grant output
eligibility or control binding. Import consumes one supplied file without
companion discovery. Explicit syntax inspection is separate from normal editing.

Named and structural edits preflight affected constraints and maintain references,
keys and bound text incrementally. Invalid edits must be atomic. Ordinary edits
and saves require no manual rebuild. Private indexes/caches are implementation
state, not authored or serialized facts. Literal text remains independent of
calculated labels.

Contexts are optional overrides. Schematic fallbacks are mm, vector text and font
size 2, with stored settings taking precedence. Keep capability queries and
adapters on the same version declarations. Report equivalent normalization and
reconstructable omissions as info, meaningful loss or unresolved constraints as
warnings, and invalid/unimplemented operations as errors. Errors still raise.

The library provides data editing. Routing, wire following, pour calculation and
other high-level editing algorithms are a separate layer. Keep angle rules with
their family: schematic export normalizes/rounds to quarter turns; footprint and
3D angle domains remain separate.

## Independent implementation and observable evidence

Independently design our code, algorithms, data structures and measurement data.
Derive interoperability rules and necessary numerical metrics from ordinary
design files and observable application behavior, including controlled edits and
canonical conversions using installed, licensed DipTrace software.

Every included interoperability rule, format constant or measurement must have
a concrete external derivation: explain how files, conversions, fixtures or
calculations can produce it. Merely asserting that something could be measured
is insufficient. Describe evidence accurately; a proposed measurement is not a
performed experiment.

Use our own representations for published format facts and measurement datasets.
Include only facts and numerical values needed for interoperability whose
derivation can be demonstrated through design files and observable conversions.
File-format constants and measurable results may naturally agree; correctness
does not require making them different. Apply this rule across all document
families and measurements, including font/layout metrics.

Prefer general verified rules. A corpus mismatch alone does not justify an
exception. Do not invent filename, fixture, version or arbitrary-threshold
heuristics. Bounded layout/rounding differences are acceptable when meaning and
repeated-conversion stability hold. Do not reproduce incidental application bugs
solely to recover byte identity.

Keep private designs, local reference filenames, machine-specific paths and
private development material outside the repository. Apply the same publication
boundary to deprecated material. Public explanations must stand on observable
files and behavior without requiring private inputs.

## Verification

Build the native core and run CTest using [the build guide](doc/BUILDING.md).
With the native bindings available, run the Python API and app tests from the
repository root:

```sh
python -m unittest discover -s lib -t .
python -m unittest discover -s apps -t .
```

Run checks appropriate to the change. Use the native core for current corpus
validation and DipTrace as the reference for format behavior. Archived Python
code may be consulted for context. Keep portable fixtures self-contained and
private saved-reference checks outside the repository. Use normal Python
bytecode caching. `.gitignore` excludes caches and compiled files.
