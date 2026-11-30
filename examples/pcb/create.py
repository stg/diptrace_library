"""Create component, pad, net and explicit trace data without a template file."""
import argparse

from lib import pcb, write


def build():
    design = pcb.new_document()
    board = design.one('/Board')
    connector = board.child('Components').add('Component', pcb.new_component('Connector', 'J1'))
    connector.update({'Value': 'Signal input', 'X': 30, 'Y': 60})
    pads = []
    for number, x in (('1', -3), ('2', 3)):
        pad = connector.one('Pattern/Pads').add('Pad', pcb.new_pad(number, x=x))
        pad.update({'SurfacePad': True, 'PadWidth_New': 3, 'PadHeight_New': 3})  # One millimetre.
        pads.append(pad)

    signal = board.child('Nets').add('Net', pcb.new_net('SIGNAL'))
    for pad in pads:
        pad['DirectNet'] = signal

    # Supply the trace coordinates explicitly in board space.
    trace = signal.child('Traces').add('Trace', pcb.new_trace())
    top = board.one('Layers/Layer[1]')
    for x in (27, 33):
        point = trace.child('Points').add('Point', pcb.new_point(x=x, y=60, width=.6))
        point['Layer'] = top
    trace.update({'Target1': pads[0], 'Target2': pads[1]})
    design.validate()
    return design


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', help='Output .dip, .asc or .dipxml file')
    args = parser.parse_args()
    write(build(), args.output)
