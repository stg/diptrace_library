"""Inspect and edit PCB data while the model maintains references."""
import argparse

from diptracelib import pcb


def edit(design):
    for part in design.select('/Board/Components/Component', where=lambda part: part['X'] >= 0):
        print(part['RefDes'], part.get('Value', ''))
        for pad in part.select('Pattern/Pads/Pad'):
            net = pad['Net']
            print(' ', pad['StringNumber'], net['Name'] if net is not None else '(unassigned)')

    connector = design.one('/Board/Components/Component[RefDes="J1"]')
    connector['RefDes'] = design.refdes('J').first_free()
    connector['Value'] = 'Edited input'
    connector.child('UserFields').add('UserField', pcb.new_user_field('Assembly', 'Fit'))

    pad = connector.one('Pattern/Pads/Pad[1]')
    signal = pad['Net']
    signal['Name'] = 'INPUT'
    nets = design.one('/Board/Nets')
    unused = nets.add('Net', pcb.new_net('UNUSED'))
    unused['Class'] = signal.target('Class')
    signal.move_to(nets, 'Net', 1)
    # Pads and trace endpoints still reference the same objects. Serialized
    # selectors follow the new order without a rebuild or manual renumbering.
    assert pad.target('Net') == signal
    assert signal.one('Traces/Trace').target('Target1') == pad
    design.validate()
    return design


def edit_file(source, output):
    pcb.write(edit(pcb.read(source)), output)

    saved = pcb.read(output)
    net = saved.one('/Board/Nets/Net[Name="INPUT"]')
    pad = net.one('Traces/Trace').target('Target1')
    assert pad['StringNumber'] == '1'
    assert pad.target('Net') == net


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', help='A file produced by examples.pcb.create')
    parser.add_argument('output')
    args = parser.parse_args()
    edit_file(args.input, args.output)
