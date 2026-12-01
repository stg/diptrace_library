"""Build a logical component with explicit symbol-pin and physical-pad links."""
import argparse

from diptracelib import component, write


def build():
    library = component.new_library('Example components')
    entry = library.one('/Library/Components').add('Component', component.new_component('Two terminals', 'J'))
    entry['Manufacturer'] = 'Example Devices'
    footprint = entry.add('Pattern', component.new_pattern('Two pads'))
    part = entry.one('Parts/Part')
    # Physical geometry and symbol geometry are independent definitions.
    for number, x, label in (('1', -3, 'SIGNAL'), ('2', 3, 'RETURN')):
        pad = footprint.child('Pads').add('Pad', component.new_pad(number, x=x))
        pad.update({'SurfacePad': True, 'PadShape_New': 2,
                    'PadWidth_New': 1.8, 'PadHeight_New': 2.4})
        pin = part.child('Pins').add('Pin', component.new_pin())
        pin.update({'X': x * 3, 'Name': label, 'StringNumber': number,
                    'Orientation': 0 if x < 0 else 2})
        pin['Pad'] = pad  # Select by identity; reordering pads keeps this link.
    library.validate()
    return library


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', help='Output .eli, .asc or .elixml file')
    args = parser.parse_args()
    write(build(), args.output)
