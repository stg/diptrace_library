"""Build an editable footprint library without a template file."""
import argparse

from diptracelib import pattern, write


def build():
    library = pattern.new_library('Example footprints')
    footprint = library.one('/Library/Patterns').add('Pattern', pattern.new_pattern('Two pads'))
    # Shared lengths are three units per millimetre: these centres are 1 mm apart.
    for number, x in (('1', -1.5), ('2', 1.5)):
        pad = footprint.child('Pads').add('Pad', pattern.new_pad(number, x=x))
        pad.update({'SurfacePad': True, 'PadShape_New': 2,  # Rectangle.
                    'PadWidth_New': 1.8, 'PadHeight_New': 2.4})
    library.validate()
    return library


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', help='Output .lib, .asc or .libxml file')
    args = parser.parse_args()
    write(build(), args.output)
