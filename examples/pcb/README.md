# PCB examples

## Create, edit, and convert a file

See the [examples index](../README.md) for setup.

```sh
python "<checkout>/examples/pcb/create.py" example.dip
python "<checkout>/examples/pcb/edit.py" example.dip edited.dip
python "<checkout>/examples/convert.py" edited.dip edited.dipxml
```

The create example supplies its net class, via style and trace geometry
explicitly. The edit example demonstrates queries, RefDes allocation, named
fields, user data and reference maintenance after reordering. You can also
give it an existing PCB ASC or DIPXML file.
The [PCB conversion example](convert.py) also shows how to select output units.

The [C++ workflow](workflow.cpp) creates a DIP, renames a net through its pad,
and checks the pad and trace links in the edited DIPXML.

See the [model guide](../../doc/MODEL.md) for editing boundaries, the
[API reference](../../doc/API.md) for shared operations, and the
[PCB catalogue](../../doc/PCB.md) for records and fields.
