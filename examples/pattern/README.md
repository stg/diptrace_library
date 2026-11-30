# Pattern library examples

## Create, edit and convert a file

See the [examples index](../README.md) for setup.

```sh
python "<checkout>/examples/pattern/create.py" example.lib
python "<checkout>/examples/pattern/edit.py" example.lib edited.lib
python "<checkout>/examples/convert.py" edited.lib edited.libxml
```

The create script builds a footprint with two surface pads. The edit script
finds a pad by number, names it and changes its width using a millimetre view.
You can also give the edit script an existing pattern ASC or LIBXML file.

The [C++ workflow](workflow.cpp) creates a LIB, edits pad 1, and checks the pad
width in the edited LIBXML.

See the [library guide](../../doc/LIBRARIES.md) and
[pattern catalogue](../../doc/PATTERN.md) for more fields and relationships.
