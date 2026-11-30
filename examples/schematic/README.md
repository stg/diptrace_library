# Schematic examples

## Create, edit, and convert a file

See the [examples index](../README.md) for setup.

```sh
python "<checkout>/examples/schematic/create.py" example.dch
python "<checkout>/examples/schematic/edit.py" example.dch edited.dch
python "<checkout>/examples/convert.py" edited.dch edited.dchxml
```

- `create` builds a component, connects its pin to a wire and adds a drawing.
- `edit` queries named fields, adds a user field, renames the linked net and copies the drawing.
- After saving, `edit` reopens the schematic and checks that the pin and wire still link to the renamed net.
- The [schematic conversion example](convert.py) also shows how to select output units.

The [C++ workflow](workflow.cpp) creates a DCH, renames its net, and checks the edited DCHXML.
See [getting started](../../doc/GETTING_STARTED.md) for a first workflow, or the
[API reference](../../doc/API.md) for operations, options and version selection.
