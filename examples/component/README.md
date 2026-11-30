# Component library examples

## Create, edit and convert a file

See the [examples index](../README.md) for setup.

```sh
python "<checkout>/examples/component/create.py" example.eli
python "<checkout>/examples/component/edit.py" example.eli edited.eli
python "<checkout>/examples/convert.py" edited.eli edited.elixml
```

The create script builds a symbol and a footprint with two explicitly linked
pins and pads. The edit script changes the manufacturer and a pin name, then
reorders the pads. The pin still selects the same pad. You can also give the
edit script an existing component ASC or ELIXML file.

The [C++ workflow](workflow.cpp) creates an ELI, renames a pin and moves its pad,
then checks that they remain linked in the edited ELIXML.

See the [library guide](../../doc/LIBRARIES.md) and
[component catalogue](../../doc/COMPONENT.md) for more fields and relationships.
