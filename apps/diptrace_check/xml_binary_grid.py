"""Recover possible legacy binary coordinates from six-place inch XML."""

from fractions import Fraction
from math import ceil, floor

from .acceptance import _XML_INCH_GRID, _footprint_xml_positions, _wire_grid
from .asc_frames import shared_decode_shift


_WIRE_TICK = Fraction(1, 10_000)
XML_VERTEX_TAGS = {'4.3.0.5': 'Item', '4.9.5.0': 'Point', '5.3.5.1': 'Point'}
STANDALONE_BINARY_FOOTPRINT_VERTICES = 'standalone-xml-binary-footprint-vertex-elements'


def xml_number(token):
    if token is not None and token.arguments[0].kind == 'number' and not token.arguments[0].unit:
        return Fraction(str(token.values[0]))
    return None


def inch_print(value):
    return round(Fraction(str(value)) / _XML_INCH_GRID) * _XML_INCH_GRID


def xml_vertex_aliases(versions):
    tags = tuple(XML_VERTEX_TAGS.get(version) for version in versions)
    return tags if all(tags) and tags[0] != tags[1] else ()


def matching_xml_vertex_tables(before, after, tags):
    """Check the Item and Point structure around a pair of coordinate lists."""
    earlier, saved = (table.children() for table in (before, after))
    return (len(earlier) == len(saved) == len(before.items) == len(after.items)
            and all(row.kind == tag and len(row.items) == 2
                    and sorted(field.kind for field in row.children()) == ['X', 'Y']
                    for points, tag in zip((earlier, saved), tags, strict=True) for row in points))


def printed_footprint_body(pattern, model):
    """Gather the printed and decoded positions used to measure a footprint."""
    positions = _footprint_xml_positions(pattern, '')
    if positions is None:
        return None
    raw, _ = positions
    measured = {axis: {'Origin'+axis: model['Origin'+axis]} for axis in 'XY'}
    members = [*model.select('Pads/Pad'), *model.select('Holes/Hole'), *model.select('Shapes/Shape/Points_New/pt')]
    for row in members:
        role = row.path[len(model.path):].lstrip('/')
        for axis in 'XY':
            measured[axis][role+'/'+axis] = row[axis]
    body = {axis: {role.lstrip('/'): value for role, value in raw[axis].items()
                  if role.startswith(('/Origin', '/Pads[', '/Holes[', '/Shapes['))} for axis in 'XY'}
    return body, measured


def binary_footprint_matches_printed_positions(pattern, model, units):
    """Check that the saved body fits every legacy print interval in one frame."""
    positions = printed_footprint_body(pattern, model)
    if positions is None:
        return False
    printed, saved = positions
    scale = Fraction(str(units.to_shared(1)))
    for axis, sign in (('X', 1), ('Y', -1)):
        tokens, coordinates = printed[axis], saved[axis]
        if 'Origin'+axis not in tokens or tokens.keys() != coordinates.keys():
            return False
        centers = []
        for slot, token in tokens.items():
            value = xml_number(token)
            if value is None or (value / _XML_INCH_GRID).denominator != 1:
                return False
            centers.append(Fraction(str(coordinates[slot])) - sign*scale*value)
        # Each possible translation is within half a print tick of the
        # corresponding center. A common interior avoids rounding ties.
        if max(centers) - min(centers) >= scale*_XML_INCH_GRID:
            return False
    return True


def binary_axis_shifts(tokens, modeled, axis, units):
    """Find every coordinate-grid alignment consistent with the printed positions."""
    if tokens.keys() != modeled.keys():
        return ()
    sign = -1 if axis == 'Y' else 1
    step = Fraction(str(units.to_shared(1))) / _WIRE_TICK
    half = step * _XML_INCH_GRID / 2
    raw = {}
    for path, token in tokens.items():
        value = xml_number(token)
        if value is None or (value / _XML_INCH_GRID).denominator != 1:
            return ()
        raw[path] = sign*value
    decoded = {path: units.to_shared(float(value)) for path, value in raw.items()}
    if decoded != modeled and not shared_decode_shift(decoded, modeled):
        return ()

    origin = 'Origin'+axis
    relative = {path: (value-raw[origin])*step for path, value in raw.items()}
    # Each difference is printed relative to the independently rounded origin.
    # Intersect the possible corrections to that origin with every member's
    # print interval. Within each surviving window the tick at each slot is fixed.
    windows = [(-half, half)]
    for value in relative.values():
        possible = [(tick-value-half, tick-value+half)
                    for tick in range(ceil(value-2*half), floor(value+2*half)+1)]
        windows = [(max(a, c), min(b, d)) for a, b in windows for c, d in possible if max(a, c) <= min(b, d)]
        if not windows:
            return ()

    shifts = []
    for low, high in windows:
        correction = (low+high) / 2
        shift = modeled[origin]-float(correction*_WIRE_TICK)
        if any(_wire_grid(modeled[path]-shift) != float(round(value+correction)*_WIRE_TICK) for path, value in relative.items()):
            return ()
        shifts.append(shift)
    return shifts
