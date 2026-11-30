"""Inspect and edit the example design, including identity-based relationships."""
import argparse

from lib import RecordInit, read, schematic, write


def edit(design):
    parts = design.select('/Schematic/Components/Part')
    for part in parts:
        print(part['RefDes'], part.get('Value', ''), len(part.child('Pins').children('Pin')))
    for part in design.select('/Schematic/Components/Part[Value="Signal input"]'):
        part['Value'] = 'Edited input'
    part = design.one('/Schematic/Components/Part[RefDes="J1"]')
    field = RecordInit('ComponentUserField', fields={
        'Name': 'Assembly', 'Value': 'Fit', 'Type': 0,  # Text field
        'Show': 0, 'Align': 0, 'Horz': 0, 'Vert': 0,
        'X': 0., 'Y': 0., 'Angle': 0.,
    })
    part.child('UserFields').add('UserField', field)

    nets = design.one('/Schematic/Nets')
    alternate = nets.add('Net', schematic.new_net('ALTERNATE'))
    pin = part.one('Pins/Pin')
    schematic.assign_net(pin, alternate)
    member = alternate.one('Parts/pt')
    replacement = part.child('Pins').add('Pin', schematic.new_pin())
    replacement.update({'Number': 2, 'StringNumber': '2'})
    member['Pin'] = replacement
    alternate.move_to(nets, 'Net', 0)  # Membership still names this same net.

    # Copy owned links and geometry; incoming users still refer to the original.
    shapes = design.one('/Schematic/Shapes')
    drawing = shapes.child('Shape').copy_to(shapes, 'Shape')
    drawing.one('Points_New/pt[1]')['Y'] = 18
    design.validate()
    return design


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', help='A file produced by examples.schematic.create')
    parser.add_argument('output')
    args = parser.parse_args()
    write(edit(read(args.input)), args.output)
