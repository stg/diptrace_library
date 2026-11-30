"""Reorder footprint pads while keeping a drawing linked to its original pad."""

from lib import RecordInit, pattern


def main():
    library = pattern.new_library('Example library')
    footprint = library.one('/Library/Patterns').add('Pattern', pattern.new_pattern('Two pads'))
    pads = footprint.child('Pads')
    first = pads.add('Pad', pattern.new_pad('1', 'Signal', -2, 0))
    second = pads.add('Pad', pattern.new_pad('2', 'Return', 2, 0))
    for pad in (first, second):
        pad.update({'PadWidth_New': 2., 'PadHeight_New': 1.})

    drawing = footprint.child('Shapes').add('Shape', pattern.new_drawing())
    points = drawing.child('Points_New')
    for x in (-2., 2.):
        points.add('pt', RecordInit('Point', fields={'X': x, 'Y': 2.}))
    drawing['Pad'] = first

    second.move_to(pads, 'Pad', 0)
    assert drawing.target('Pad') == first
    assert drawing['PadId'] == 2

    # Moving the pad edits its coordinates. The line keeps its own geometry.
    first['X'] = -3.
    assert points.child('pt')['X'] == -2.
    library.validate()

    saved = pattern.parse(library.to_lib_bytes()).one('/Library/Patterns/Pattern')
    assert saved.one('Shapes/Shape').target('Pad') == saved.one('Pads/Pad[2]')
    print('Reordered and edited footprint pads, then verified the drawing link in LIB.')


if __name__ == '__main__':
    main()
