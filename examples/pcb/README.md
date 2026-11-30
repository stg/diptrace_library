# PCB examples

The [Python example](native_edit.py) renames a copper plane's net and checks
the link after converting the board. The [C++ example](native_edit.cpp) runs
the same workflow in the [CMake example build](../../doc/NATIVE_DEVELOPMENT.md).

## Create, edit, and convert a file

Install the [native wheel](../../doc/NATIVE_DEVELOPMENT.md#python-wheel) and
run the scripts from a directory outside the source checkout. Replace
`<checkout>` with the path to your copy of the repository.

```sh
python "<checkout>/examples/pcb/create.py" example.dip
python "<checkout>/examples/pcb/edit.py" example.dip edited.dip
python "<checkout>/examples/pcb/convert.py" edited.dip edited.dipxml
```

The same examples accept PCB ASC and DIPXML. The create example supplies its
trace geometry explicitly. The edit example demonstrates queries, RefDes
allocation, named fields, user data and reference maintenance after reordering.
Conversion accepts an optional output version and shares one diagnostic report
across input and output.

See the [model guide](../../doc/MODEL.md) for editing boundaries, the
[API reference](../../doc/API.md) for shared operations, and the
[PCB catalogue](../../doc/PCB.md) for records and fields.
