"""Create component, pin, net and drawing data without a template file."""
import argparse

from diptracelib import RecordInit, schematic, write


def build():
    design = schematic.new_schematic('Example')
    sheet = design.one('/Schematic/Pages/Page')
    part = design.one('/Schematic/Components').add('Part', schematic.new_part(sheet, 'Connector', 'J1'))
    part.update({'Value': 'Signal input', 'Width': 12, 'Height': 9})
    pin = part.child('Pins').add('Pin', schematic.new_pin())
    pin.update({'Number': 1, 'StringNumber': '1'})
    net = design.one('/Schematic/Nets').add('Net', schematic.new_net('SIGNAL'))
    schematic.assign_net(pin, net)

    # Give the net a visible wire with one end on the pin.
    wire = net.child('Lines').add('Line', schematic.new_wire(sheet))
    terminal_x = pin['X'] - pin['Length']  # The default pin faces left.
    for y, direction in ((0, -1), (12, 1)):
        wire.child('Points').add('pt', RecordInit('WirePoint', fields={'X': terminal_x, 'Y': y, 'Dir': direction}))
    wire['Endpoint1'] = pin

    drawing = design.one('/Schematic/Shapes').add('Shape', schematic.new_shape(sheet))
    drawing['Type'] = 1  # Line. Lengths are three units per millimetre.
    for x, y in ((0, 15), (30, 15)):
        drawing.child('Points_New').add('pt', RecordInit('Point', fields={'X': x, 'Y': y}))
    design.validate()
    return design


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', help='Output .dch, .asc or .dchxml file')
    args = parser.parse_args()
    write(build(), args.output)
