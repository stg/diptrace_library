"""Inspect and edit the example design, including identity-based relationships."""
import argparse

from diptracelib import RecordInit, read, write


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

    pin = part.one('Pins/Pin')
    net = pin.target('Net')
    net['Name'] = 'ALTERNATE'
    assert net.one('Lines/Line').target('Endpoint1') == pin

    # Copy owned links and geometry; incoming users still refer to the original.
    shapes = design.one('/Schematic/Shapes')
    drawing = shapes.child('Shape').copy_to(shapes, 'Shape')
    drawing.one('Points_New/pt[1]')['Y'] = 18
    design.validate()
    return design


def edit_file(source, output):
    write(edit(read(source)), output)

    # Check the saved relationship through the same file API a caller uses.
    saved = read(output)
    pin = saved.one('/Schematic/Components/Part[RefDes="J1"]/Pins/Pin')
    net = pin.target('Net')
    assert net['Name'] == 'ALTERNATE'
    assert net.one('Lines/Line').target('Endpoint1') == pin


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', help='A file produced by examples.schematic.create')
    parser.add_argument('output')
    args = parser.parse_args()
    edit_file(args.input, args.output)
