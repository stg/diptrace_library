# Schematic examples

The [Python example](native_edit.py) builds a schematic, edits its component
and net, and writes and reopens it. The [C++ example](native_edit.cpp) runs the
same workflow in the [CMake example build](../../doc/NATIVE_DEVELOPMENT.md).

## Create, edit, and convert a file

Install the [native wheel](../../doc/NATIVE_DEVELOPMENT.md#python-wheel) and
run the scripts from a directory outside the source checkout. Replace
`<checkout>` with the path to your copy of the repository.

```sh
python "<checkout>/examples/schematic/create.py" example.dch
python "<checkout>/examples/schematic/edit.py" example.dch edited.dch
python "<checkout>/examples/schematic/convert.py" edited.dch edited.dchxml --units mm
```

- `create` builds a component with a pin, assigns it to a net, and draws a line.
- `edit` queries named fields, adds a user field, and edits relationships and record order.
- `convert` changes the file format with optional settings and a shared diagnostic report.

Buffer equivalents are `parse(data, format=...)` and `serialize(design, format=...)`.
See [getting started](../../doc/GETTING_STARTED.md) for a first workflow, or the
[API reference](../../doc/API.md) for operations, options and version selection.
