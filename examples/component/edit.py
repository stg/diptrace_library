"""Rename a symbol pin and reorder its footprint pads."""
import argparse

from diptracelib import component


def edit(library):
    entry = library.one('/Library/Components/Component[Name="Two terminals"]')
    pin = entry.one('Parts/Part/Pins/Pin[StringNumber="1"]')
    pad = pin.target('Pad')
    pads = entry.one('Pattern/Pads')

    entry['Manufacturer'] = 'Example Devices Ltd'
    pin['Name'] = 'INPUT'
    # Change the list order and keep the pin linked to its original pad.
    pad.move_to(pads, 'Pad', 1)
    assert pin.target('Pad') == pad
    library.validate()
    return library


def edit_file(source, output):
    component.write(edit(component.read(source)), output)

    saved = component.read(output)
    entry = saved.one('/Library/Components/Component[Name="Two terminals"]')
    pin = entry.one('Parts/Part/Pins/Pin[Name="INPUT"]')
    pad = entry.one('Pattern/Pads/Pad[2]')
    assert pad['StringNumber'] == '1'
    assert pin.target('Pad') == pad


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', help='A file produced by the component create example')
    parser.add_argument('output')
    args = parser.parse_args()
    edit_file(args.input, args.output)
