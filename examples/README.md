# Examples

Each walkthrough creates a DipTrace file, edits it, and converts it. The edit
step reopens the saved result and checks the edited data and its references.

| Family | Python walkthrough | C++ source |
| --- | --- | --- |
| Schematic | [Rename a net through a connected pin](schematic/README.md) | [workflow.cpp](schematic/workflow.cpp) |
| PCB layout | [Rename a net through a connected pad](pcb/README.md) | [workflow.cpp](pcb/workflow.cpp) |
| Component library | [Rename a pin and reorder its footprint pads](component/README.md) | [workflow.cpp](component/workflow.cpp) |
| Pattern library | [Change a footprint pad's width in millimetres](pattern/README.md) | [workflow.cpp](pattern/workflow.cpp) |

Install the [Python wheel](../doc/BUILDING.md#install-a-python-wheel) and run the
scripts from a directory outside the checkout. In the commands, replace
`<checkout>` with the path to your copy of this repository.

The create scripts build documents from scratch. The walkthroughs start in the
native binary formats. To use your own page layout or board rules, read a blank
file saved with that setup in DipTrace, add the records you need and save to a
new path. Use binary or XML for a completely empty schematic or library you
want to reopen in DipTrace. In 5.3.5.1, ASC import requires design objects or
library entries in those editors.

The [shared conversion example](convert.py) takes an input and an output path.
The input contents identify the family, so the same script can write schematic,
PCB, component or pattern ASC. Pass `--version` to select a supported output
revision. See the [support tables](../README.md#supported-formats) for choices.

## Run a C++ workflow

Follow the [C++ build guide](../doc/BUILDING.md#build-the-c-library) to enable
the example targets. From the repository root, run one with an output directory.

```sh
./build/cpp/lib/native/diptrace_schematic_workflow example-output
```

Use the `.exe` suffix on Windows. The other targets are `diptrace_pcb_workflow`,
`diptrace_component_workflow`, and `diptrace_pattern_workflow`. Each writes an
original binary file and an edited XML file into the given directory.
