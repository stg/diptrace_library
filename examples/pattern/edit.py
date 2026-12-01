"""Edit a reusable footprint's pad in millimetres."""
import argparse
from math import isclose

from diptracelib import pattern


def edit(library):
    footprint = library.in_units('mm').one('/Library/Patterns/Pattern[Name="Two pads"]')
    pad = footprint.one('Pads/Pad[StringNumber="1"]')
    # Unit views edit the same record and handle the stored length scale.
    pad['Name'] = 'Signal'
    pad['PadWidth_New'] = 0.75
    library.validate()
    return library


def edit_file(source, output):
    pattern.write(edit(pattern.read(source)), output)

    saved = pattern.read(output).in_units('mm')
    pad = saved.one('/Library/Patterns/Pattern[Name="Two pads"]/Pads/Pad[StringNumber="1"]')
    assert pad['Name'] == 'Signal'
    assert isclose(pad['PadWidth_New'], 0.75)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', help='A file produced by the pattern create example')
    parser.add_argument('output')
    args = parser.parse_args()
    edit_file(args.input, args.output)
