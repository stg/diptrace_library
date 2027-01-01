"""Read ASC drawing geometry and verify footprint coordinates."""
from bisect import bisect_left
from collections import defaultdict
from fractions import Fraction
import math
import re

from .asc_slots import (
    _pad_slots, _retained_dimension_rows, asc_component_model_path, dimension_slot_projections, dimension_target_fields,
    drawing_frame_references_match, matching_pad_references,
)

_RULE = 'standalone-asc-coordinate-frame'
_LEGACY_DRAWING_TIE = 'standalone-asc-legacy-drawing-grid-tie'
_LEGACY_ROUNDED_FRAME = 'standalone-asc-legacy-rounded-frame'
_LEGACY_COMPONENT_FRAME = 'component-asc-legacy-physical-frame'
_LEGACY_DRAWING_EXTENT = 'standalone-asc-legacy-drawing-extent'
_DERIVED_FOOTPRINT_SIZE = 'standalone-asc-derived-footprint-size'
_LEGACY_SAVED_SIZE = 'standalone-asc-legacy-saved-footprint-size'
_EMPTY_LEGACY_ATTACHMENT_SIZE = 'component-asc-saved-empty-footprint-size'
_SOURCE_MEASURED_SIZE = 'standalone-asc-source-measured-footprint-size'
_COMPONENT_REMEASURED_SIZE = 'component-asc-remeasured-footprint-size'
_PATTERN_REMEASURED_SIZE = 'pattern-asc-remeasured-footprint-size'
_LENGTH = ('number', 'shared length')
_ASC_TICK = Fraction(1, 10_000)
_PATTERN = re.compile(r'^(/Library\[1\]/(?:Patterns\[1\]/Pattern\[\d+\]|'
                      r'Components\[1\]/Component\[\d+\]/Pattern\[1\]))/')
_PAD_GEOMETRY = ('Number_New', 'PadShape_New', 'PadWidth_New', 'PadHeight_New', 'PadAngle',
                 'PadShape_X', 'PadShape_Y', 'PadCorner', 'SurfacePad', 'Group')


def has_legacy_drawing_coordinates(identity):
    # These standalone binary revisions expand drawing points from normalized
    # coordinates using the saved footprint size.
    return ((identity.family, identity.format) == ('pattern', 'lib') and identity.version in (17, 18, 19)
            or (identity.family, identity.format) == ('component', 'eli') and identity.version in (23, 24, 25, 26))


def accepted_asc_coordinate(rules, before_path, after_path):
    field = before_path if before_path == after_path else (before_path, after_path)
    return rules.get(field) in (_RULE, _LEGACY_DRAWING_TIE, _LEGACY_ROUNDED_FRAME, _LEGACY_COMPONENT_FRAME)


def asc_fields(nodes):
    fields = {}
    for row in nodes:
        fields.setdefault(row.kind, []).append(row)
    return fields


def asc_shape_groups(table, shape_tag='Shape'):
    shapes = []
    for row in table.children():
        if row.kind == shape_tag:
            shapes.append((row, []))
        elif shapes:
            shapes[-1][1].append(row)
    return shapes


def asc_scalar(owner, name):
    fields = owner.children(name)
    if len(fields) == 1 and len(fields[0].arguments) == 1 and not fields[0].children():
        return fields[0]
    return None


def asc_placement_frame(wire, component, pattern):
    """Read the pivot and origin from the identified PCB ASC placement."""
    refdes, name = component.get('RefDes'), component.get('Name')
    label = wire.arguments
    if (wire.scalar('Number') != component.ordinal or wire.scalar('Pattern') != pattern['Name']
            or len(label) != (2 if refdes else 1) or label[0].kind != 'string' or label[0].value != name
            or (refdes and (label[1].kind == 'string' or label[1].lexeme != refdes))):
        return None
    tokens = [asc_scalar(wire, field) for field in ('X', 'Y', 'OriginX', 'OriginY', 'Angle')]
    if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit for token in tokens):
        return None
    x, y, ox, oy, angle = (float(token.values[0]) for token in tokens)
    return ((x, y), (ox, oy)) if angle == component['Angle'] else None


def asc_live_placed_drawings(placement):
    table = placement.child('Shapes')
    if table is None:
        return ()
    groups = asc_shape_groups(table)
    if (not groups or groups[0][0] != table.children()[0]
            or any(len(head.arguments) != 18 or type(head.values[0]) is not int for head, _ in groups)):
        return ()
    return tuple((head, fields) for head, fields in groups if head.values[0] > 0)


def asc_drawing_points(wire, drawing, *, cached=False):
    header, fields = wire
    tokens = header.arguments
    fields = asc_fields(fields)
    prefix = 'cl_' if cached else ''
    if (header.values[:3] != (drawing['Type'], 'Y' if drawing['Locked'] else 'N', drawing['Layer'])
            or any(prefix+name in fields for name in ('FontMono', 'Layer', 'TextAngle'))):
        return None
    for i, name in ((12, 'FontSize'), (13, 'FontScale'), (14, 'FontWidth'), (15, 'TextAngle'), (16, 'Width')):
        if tokens[i].kind != 'number' or tokens[i].unit or float(tokens[i].value) != drawing[name]:
            return None
    if (header.values[10] != drawing['FontName']
            or header.values[11] != ('Y' if drawing['VectorFont'] else 'N')):
        return None
    tables = fields.get('cl_Point' if cached else 'Points', ())
    if len(tables) != 1 or tables[0].arguments:
        return None
    points = tables[0].children()
    if any(row.kind != prefix+'pt' or len(row.arguments) != 2 or row.children()
           or any(token.kind != 'number' or token.unit for token in row.arguments) for row in points):
        return None
    return tuple(tuple(map(float, row.values)) for row in points)


def asc_flat_shapes(table, shape_tag='Shape'):
    return [(shape, asc_fields(fields)) for shape, fields in asc_shape_groups(table, shape_tag)]


def _fields(row, names):
    return tuple(tuple(field.values for field in row.children(name)) for name in names)


def _number(row, index):
    argument = row.arguments[index]
    if argument.kind != 'number' or argument.unit:
        raise ValueError('coordinate must use standalone ASC length units')
    return Fraction(argument.value), row.path+f'/@{index}'


def _named_number(row, field):
    value = row.one(field)
    if value.children() or len(value.arguments) != 1:
        raise ValueError('expected one coordinate')
    return _number(value, 0)


def active_pad_rows(pattern, attached):
    pads = pattern.select('Pads/Pad')
    if attached:
        pads = pads[1:-1]
    return [row for row in pads if row.values[0] == row.scalar('Number_New')]


def _footprint_coordinates(pattern, attached, *, dimensions=None):
    """Map wire coordinates to the corresponding editable records."""
    coords = {'X': {}, 'Y': {}}
    identity = [pattern.values]
    for axis, index in (('X', 12), ('Y', 13)):
        coords[axis]['/Origin'+axis] = _named_number(pattern, 'Origin'+axis)
        name = '/Model3D[1]/IPC_'+axis+'Off'
        coords[axis][name] = _number(pattern.one('Model3D/pt'), index)

    for ordinal, row in enumerate(active_pad_rows(pattern, attached), 1):
        identity.append(('Pad', row.values[:3], _fields(row, _PAD_GEOMETRY)))
        for axis, index in (('X', 3), ('Y', 4)):
            coords[axis][f'/Pads[1]/Pad[{ordinal}]/{axis}'] = _number(row, index)

    holes = [row for row in pattern.select('Holes/Hole')
             if 'Y' in row.values[:2] or any(row.values[2:6])]
    for ordinal, row in enumerate(holes, 1):
        identity.append(('Hole', row.values[:2], row.values[4:]))
        for axis, index in (('X', 2), ('Y', 3)):
            coords[axis][f'/Holes[1]/Hole[{ordinal}]/{axis}'] = _number(row, index)

    shapes = ((row, fields) for row, fields in asc_flat_shapes(pattern.one('Shapes')) if row.values[0] > 0)
    for ordinal, (row, fields) in enumerate(shapes, 1):
        lists = fields.get('Points_New', ())
        if len(lists) > 1 or any(points.arguments for points in lists):
            raise ValueError('invalid current drawing coordinates')
        vertices = lists[0].children() if lists else ()
        keys = tuple(tuple(item.values for item in fields.get(name, ())) for name in ('Layer', 'Group'))
        identity.append(('Shape', row.values[:2], keys, len(vertices)))
        for point, vertex in enumerate(vertices, 1):
            if vertex.kind != 'pt' or vertex.children() or len(vertex.arguments) != 2:
                raise ValueError('invalid current drawing point')
            for axis, index in (('X', 0), ('Y', 1)):
                path = f'/Shapes[1]/Shape[{ordinal}]/Points_New[1]/pt[{point}]/{axis}'
                coords[axis][path] = _number(vertex, index)

    if dimensions is None:
        dimensions = pattern.select('Dimensions/Dimension')
    for ordinal, row in enumerate(dimensions, 1):
        identity.append(('Dimension', _fields(row, dimension_target_fields(row))))
        for axis in coords:
            for suffix in ('1', '2', 'D'):
                field = axis+suffix
                coords[axis][f'/Dimensions[1]/Dimension[{ordinal}]/{field}'] = _named_number(row, field)
    return coords, identity


def _same_frame_identity(previous, current, old, new, attached, *, dimensions=None):
    if dimensions is None:
        dimensions = tuple(pattern.select('Dimensions/Dimension') for pattern in (previous, current))

    def physical(records, rows):
        # Standalone pads repeat their local slot in the header and Number_New.
        geometry = [('Pad', row[1][1:], row[2][1:]) if row[0] == 'Pad' else row
                    for row in records[1:] if row[0] != 'Dimension']
        selectors = [_fields(row, dimension_target_fields(row, include_pad_keys=False, include_drawing_keys=False))
                     for row in rows]
        return records[0], geometry, selectors

    if old != new:
        if physical(old, dimensions[0]) != physical(new, dimensions[1]):
            return False
        slots = tuple(_pad_slots(row.one('Pads'), attached) for row in (previous, current))
        if None in slots or matching_pad_references(previous, current, slots, attached, require_dormant=True,
                                                   dimensions=dimensions) is None:
            return False
    return drawing_frame_references_match(previous, current, dimensions)


def _lookup_number(model, path):
    if isinstance(model, dict):
        fact = model.get(path)
        return fact[2] if fact is not None and fact[:2] == _LENGTH else None
    owner, field = path.rsplit('/', 1)
    return getattr(model, 'model', model).one(owner).get(field)


def footprint_frame_origins(reference, generated, left, right):
    """Capture origin witnesses before releasing the reference document."""
    owners = set()
    for path in left.keys() & right.keys():
        if left[path] != right[path] and left[path][:2] == right[path][:2] == _LENGTH:
            if match := _PATTERN.match(path):
                owners.add(match[1])
    origins = {}
    for owner in sorted(owners):
        try:
            origins[owner] = {axis: tuple(_lookup_number(model, owner+'/Origin'+axis)
                                          for model in (reference, generated)) for axis in ('X', 'Y')}
        except (ValueError, LookupError):
            continue
    return origins


def asc_owner_model_agreement(changed_paths):
    pending = sorted(changed_paths)

    def agrees(owner=None, *, independent_fields=()):
        if owner is None:
            return not pending
        prefix = asc_component_model_path(owner) + '/'
        start = bisect_left(pending, prefix)
        while start < len(pending) and pending[start].startswith(prefix):
            if pending[start][len(prefix):] not in independent_fields:
                return False
            start += 1
        return True

    return agrees


def footprint_extent_bounds(reference, generated, left, right, measure):
    """Keep bounding edges only for extents the model comparison flagged."""
    owners = set()
    for path in left.keys() & right.keys():
        if path.endswith(('/Width', '/Height')) and left[path] != right[path] and (match := _PATTERN.match(path)):
            if path.rsplit('/', 1)[0] == match[1]:
                owners.add(match[1])
    bounds = {}
    for owner in sorted(owners):
        try:
            pair = tuple(measure(model.one(owner)) for model in (reference, generated))
        except (ValueError, LookupError):
            continue
        if all(box is not None for box in pair):
            bounds[owner] = pair
    return bounds


def _rounding_cell(number):
    if type(number) not in (int, float) or not math.isfinite(number):
        return None
    before, after = math.nextafter(number, -math.inf), math.nextafter(number, math.inf)
    if not all(map(math.isfinite, (before, after))):
        return None
    value = Fraction(number)
    return (value + Fraction(before))/2, (value + Fraction(after))/2


def _legacy_drawing_tie(grid, path, before, after):
    if (grid is None or '/Points_New[1]/pt[' not in path or abs(before - after) != _ASC_TICK
            or (before/_ASC_TICK).denominator != 1):
        return False
    return (before + after)/_ASC_TICK == grid()[0].get(path)


def _asc_rounding_cell_contains(token, number):
    if (token/_ASC_TICK).denominator != 1 or (cell := _rounding_cell(number)) is None:
        return False
    radius = _ASC_TICK/2
    return token-radius <= cell[1] and cell[0] <= token+radius


def _legacy_origin_print_tie(frame, source_origin, token):
    if frame is None:
        return False
    _, origin, center = frame
    if not all(map(math.isfinite, (origin, center))) or source_origin != origin - center:
        return False
    # Subtract the saved grid origin and the measured half-grid center exactly.
    # The decoded subtraction can put an exact tie outside the float's rounding cell.
    origin, center = Fraction(str(origin)), Fraction(str(center))
    return ((origin/_ASC_TICK).denominator == 1 and (2*center/_ASC_TICK).denominator == 1
            and (token/_ASC_TICK).denominator == 1 and abs(token - (origin - center)) == _ASC_TICK/2)


def _legacy_rounded_coordinates(source, owner, name, anchor, before, after, paths, *, shared_points=False,
                                native_frame=None):
    """Find coordinates explained by the loaded and origin-relative save frames."""
    footprint = source.one(owner)
    if footprint.get('Name') != name:
        return ()
    saved_origin = after[anchor][0]
    source_origin = footprint.get(anchor[1:])
    printed_origin = before[anchor][0]
    tied_origin = printed_origin == saved_origin and _legacy_origin_print_tie(native_frame, source_origin, printed_origin)
    verified = []
    unchanged_points = []
    for path in paths:
        token, _ = before[path]
        saved = after[path][0]
        record, field = path.rsplit('/', 1)
        point = footprint.one(record[1:]) if record else footprint
        value = point.get(field)
        if not _asc_rounding_cell_contains(saved-saved_origin, value-source_origin):
            continue
        if (_asc_rounding_cell_contains(token, value)
                or (tied_origin and value == source_origin and token == saved == saved_origin)):
            verified.append(path)
        elif shared_points and token == saved and '/Points_New[1]/pt[' in path:
            unchanged_points.append(path)
    # An unchanged printed drawing point can still move on reopen when the
    # measured center changes. Use this evidence only on a complete axis.
    if len(verified) + len(unchanged_points) == len(paths):
        verified.extend(unchanged_points)
    return tuple(verified)


def _legacy_extent(previous, current, axis, a, b, ties, left, right, bounds):
    if len(ties) < 2 or bounds is None:
        return None
    field = 'Width' if axis == 'X' else 'Height'
    owner = previous.path
    path = owner+'/'+field
    limits = tuple((box.left, box.right) if axis == 'X' else (box.top, box.bottom) for box in bounds)
    if any(facts.get(path, ())[2:] != (high - low,) for facts, (low, high) in zip((left, right), limits)):
        return None
    # Each edge must come from the same proven drawing coordinate in both
    # models. A pad, hole or curve with a different extent cannot stand in.
    edges = [next((p for p in ties if left.get(owner+p, ())[2:] == (reference_edge,)
                                    and right.get(owner+p, ())[2:] == (generated_edge,)), None)
             for reference_edge, generated_edge in zip(*limits)]
    lower, upper = edges
    if lower is None or upper is None or lower == upper:
        return None
    original_span = a[upper][0] - a[lower][0]
    saved_span = b[upper][0] - b[lower][0]
    try:
        old, old_path = _named_number(previous, field)
        new, new_path = _named_number(current, field)
    except (IndexError, LookupError, TypeError, ValueError):
        return None
    if old_path == new_path and old == (original_span + saved_span)/2 and new == saved_span:
        return path, new_path
    return None


def shared_decode_shift(positions, model):
    """Check that the values admit one subtraction with IEEE rounding."""
    low, high = None, None
    arguments = []
    for path, number in model.items():
        cell = _rounding_cell(number)
        if cell is None:
            return False
        decoded = float(positions[path])
        if not math.isfinite(decoded):
            return False
        wire = Fraction(decoded)
        arguments.append((wire, number))
        minimum, maximum = wire - cell[1], wire - cell[0]
        low = minimum if low is None else max(low, minimum)
        high = maximum if high is None else min(high, maximum)
        if low > high:
            return False
    if low is None:
        return False
    try:
        candidate = float(low)
    except OverflowError:
        return False
    if not math.isfinite(candidate):
        return False
    if Fraction(candidate) < low:
        candidate = math.nextafter(candidate, math.inf)
    # The first representable shift can coincide with a rounding tie. If
    # that tie cannot produce the stored values, try the next shift.
    for shift in (candidate, math.nextafter(candidate, math.inf)):
        if math.isfinite(shift):
            exact = Fraction(shift)
            if exact <= high and all(float(wire - exact) == value for wire, value in arguments):
                return True
    return False


def _has_current_drawing_geometry(*patterns):
    # A legacy drawing without its current vertices can depend on the very
    # extent being compared, because the reader must expand the old ratios.
    return all(shape.values[0] <= 0 or any(row.children('pt') for row in fields.get('Points_New', ()))
               for pattern in patterns for shape, fields in asc_flat_shapes(pattern.one('Shapes')))


def _legacy_saved_extent_fields(previous, current, saved, measure):
    candidates = []
    for axis, (name, ticks) in enumerate(zip(('Width', 'Height'), saved, strict=True)):
        try:
            old, old_path = _named_number(previous, name)
            new, new_path = _named_number(current, name)
        except (IndexError, LookupError, TypeError, ValueError):
            continue
        if old_path == new_path and old != new and ticks > 0 and old == ticks * _ASC_TICK:
            candidates.append((axis, new_path, new))
    if not candidates:
        return
    if not _has_current_drawing_geometry(previous, current):
        return
    if (bounds := measure(current.path)) is None:
        return
    sizes = bounds.right - bounds.left, bounds.bottom - bounds.top
    for axis, path, value in candidates:
        size = sizes[axis]
        if math.isfinite(size) and size > 0:
            ticks = max(1, math.floor(Fraction(size) / _ASC_TICK + Fraction(1, 2)))
            if value == ticks * _ASC_TICK:
                yield path, _LEGACY_SAVED_SIZE


def _legacy_empty_extent_fields(previous, current, saved):
    for name, ticks in zip(('Width', 'Height'), saved, strict=True):
        old, old_path = _named_number(previous, name)
        new, new_path = _named_number(current, name)
        if old_path == new_path and new == _ASC_TICK and ticks > 1 and old == ticks * _ASC_TICK:
            yield new_path, _EMPTY_LEGACY_ATTACHMENT_SIZE


def _changed_declared_extents(previous, current):
    for axis, field in enumerate(('Width', 'Height')):
        try:
            old, old_path = _named_number(previous, field)
            new, new_path = _named_number(current, field)
        except (IndexError, LookupError, TypeError, ValueError):
            continue
        if old_path == new_path and min(old, new) > 0 and old != new:
            yield axis, new_path, old, new


def _source_measured_extent_fields(previous, current, measure_source, measure_generated):
    candidates = list(_changed_declared_extents(previous, current))
    if not candidates or not _has_current_drawing_geometry(previous, current):
        return
    try:
        original, projected = (measure(current.path) for measure in (measure_source, measure_generated))
    except LookupError:
        return
    if original is None or projected is None:
        return
    measures = [(box.right - box.left, box.bottom - box.top) for box in (original, projected)]
    for axis, path, old, new in candidates:
        sizes = [data[axis] for data in measures]
        if all(math.isfinite(value) and value > 0 for value in sizes):
            saved = tuple(max(1, round(Fraction(str(value)) / _ASC_TICK)) * _ASC_TICK for value in sizes)
            if (old, new) == saved:
                yield path, _SOURCE_MEASURED_SIZE


def asc_remeasured_sizes(before, after, *, attached, model_agrees, measure):
    """Verify width and height reprints on the same editable footprint."""
    scope = '/Library/Components/Component/Pattern' if attached else '/Library/Patterns/Pattern'
    rule = _COMPONENT_REMEASURED_SIZE if attached else _PATTERN_REMEASURED_SIZE
    saved = {owner.path: owner for owner in after.select(scope)}
    rules = {}
    for previous in before.select(scope):
        current = saved.get(previous.path)
        if current is None or previous.values != current.values:
            continue
        candidates = [(axis, path, new) for axis, path, old, new in _changed_declared_extents(previous, current)
                      if abs(old - new) == _ASC_TICK]
        if not candidates or not model_agrees(previous.path):
            continue
        try:
            if not _has_current_drawing_geometry(previous, current):
                continue
            original, reopened = measure(current.path)
        except (IndexError, LookupError, TypeError, ValueError):
            continue
        if original is None or reopened is None:
            continue
        axes = ((original.width, reopened.width), (original.height, reopened.height))
        for axis, path, new in candidates:
            measured = axes[axis]
            if all(math.isfinite(size) and size > 0 and new == round(Fraction(str(size)) / _ASC_TICK) * _ASC_TICK
                   for size in measured):
                rules[path] = rule
    return rules


def asc_fiducial_extents(before, after, *, attached, model_agrees, measure, omitted_asc_slots=None):
    """Verify historical mask-inclusive extents and current copper extents."""
    scope = '/Library/Components/Component/Pattern' if attached else '/Library/Patterns/Pattern'
    rule = 'component-asc-fiducial-mask-extent' if attached else 'pattern-asc-fiducial-mask-extent'
    saved = {owner.path: owner for owner in after.select(scope)}
    rules = {}
    for previous in before.select(scope):
        path = previous.path
        current = saved.get(path)
        if current is None or previous.values != current.values:
            continue
        try:
            fields = []
            for name in ('Width', 'Height'):
                old, _ = _named_number(previous, name)
                new, address = _named_number(current, name)
                if old > new > 0:
                    fields.append((name.lower(), old, new, address))
            if not fields or not model_agrees(path) or not _has_current_drawing_geometry(previous, current):
                continue
            old_pads, new_pads = (active_pad_rows(row, attached) for row in (previous, current))
            if not any(row.scalar('PadShape_New') == 20 and row.scalar('SurfacePad') == 'Y' for row in new_pads):
                continue
            dimensions = None
            if layout := (omitted_asc_slots or {}).get(path+'/Dimensions[1]'):
                dimensions = _retained_dimension_rows(previous, current, omitted_asc_slots,
                                                      compacted_first=layout.compacted_first)
                if dimensions is None:
                    continue
            earlier, written = (_footprint_coordinates(row, attached, dimensions=rows) for row, rows in zip(
                (previous, current), dimensions or (None, None), strict=True))
            if not _same_frame_identity(previous, current, earlier[1], written[1], attached, dimensions=dimensions):
                continue
            if any(a.keys() != b.keys() or len({a[k][0]-b[k][0] for k in a}) != 1
                   for a, b in zip(earlier[0].values(), written[0].values(), strict=True)):
                continue
            if any(_fields(a, ('PadHole', 'PadHoleH')) != _fields(b, ('PadHole', 'PadHoleH'))
                   for a, b in zip(old_pads, new_pads, strict=True) if b.scalar('PadShape_New') == 20):
                continue
            bounds = measure(path)
        except (IndexError, LookupError, TypeError, ValueError):
            continue
        if bounds is None:
            continue
        for axis, old, new, address in fields:
            sizes = (getattr(box, axis) for box in bounds)
            printed = tuple(math.floor(Fraction(size)/_ASC_TICK + Fraction(1, 2))*_ASC_TICK for size in sizes)
            if (old, new) == printed:
                rules[address] = rule
    return rules


def asc_footprint_frames(before, after, left, right, origins, *, attached, legacy_grid=None, extent_bounds=None,
                         measure_generated=None, measure_source=None, source_model=None, legacy_attached=False,
                         omitted_asc_slots=None, legacy_frames=None):
    modeled, serialized = {}, {}
    geometry_changes = defaultdict(set)
    if extent_bounds or legacy_grid is not None:
        for path in left.keys() | right.keys():
            if (match := _PATTERN.match(path)) and left.get(path) != right.get(path):
                if path.startswith(('Pads[1]/', 'Holes[1]/', 'Shapes[1]/'), match.end()):
                    geometry_changes[match[1]].add(path)
    scope = '/Library/Components/Component/Pattern' if attached else '/Library/Patterns/Pattern'
    # Compare coordinates at the same dimension ordinals after a verified
    # omission. The separate slot comparison still includes every row.
    retained_dimensions = {}
    compacted_references = set()
    if omitted_asc_slots:
        for table, _, first, last, omitted in dimension_slot_projections(
                before, after, scope, omitted_asc_slots=omitted_asc_slots):
            if omitted:
                retained_dimensions[table.parent.path] = tuple(
                    tuple(slot.nodes[0] for slot in slots if slot.path not in omitted) for slots in (first, last))
                if omitted_asc_slots[table.path].compacted_first:
                    compacted_references.add(table.parent.path)
    saved = {node.path: node for node in after.select(scope)}
    empty_owner_agrees = (asc_owner_model_agreement(left.keys() | right.keys())
                         if attached and legacy_grid is not None and measure_source is not None
                         and measure_generated is not None else None)
    for previous in before.select(scope):
        owner = previous.path
        current = saved.get(owner)
        if current is None or previous.values != current.values:
            continue
        try:
            saved_size_changed = legacy_grid is not None and (
                _fields(previous, ('Width', 'Height')) != _fields(current, ('Width', 'Height')))
            if (not saved_size_changed and owner not in origins and
                    _fields(previous, ('OriginX', 'OriginY')) == _fields(current, ('OriginX', 'OriginY'))):
                continue
            dimensions = retained_dimensions.get(owner)
            old, old_id = _footprint_coordinates(previous, attached, dimensions=dimensions[0] if dimensions else None)
            new, new_id = _footprint_coordinates(current, attached, dimensions=dimensions[1] if dimensions else None)
            if not _same_frame_identity(previous, current, old_id, new_id, attached, dimensions=dimensions):
                continue
            if (saved_size_changed and empty_owner_agrees is not None and current.values == ('',)
                    and len(old_id) == len(new_id) == 1 and empty_owner_agrees(owner)):
                # The editor can print the stored compatibility dimensions of a
                # pad preset even when there is no measurable footprint body.
                size = legacy_grid()[1].get(owner)
                if size is not None:
                    fields = dict(_legacy_empty_extent_fields(previous, current, size))
                    if fields and measure_source(owner) is None and measure_generated(owner) is None:
                        serialized.update(fields)
        except (IndexError, LookupError, TypeError, ValueError):
            continue
        verified_axes = 0
        bounds = extent_bounds.get(owner) if extent_bounds else None
        for axis_index, axis in enumerate(('X', 'Y')):
            a, b = old[axis], new[axis]
            anchor = '/Origin'+axis
            shift = a[anchor][0] - b[anchor][0]
            if len(a) < 3 or a.keys() != b.keys():
                continue
            ties = {p for p in a if a[p][0] - b[p][0] != shift}
            compared = a.keys()
            rule = _RULE
            complete_axis = True
            if any(not _legacy_drawing_tie(legacy_grid, owner+p,
                                           a[p][0] - a[anchor][0], b[p][0] - b[anchor][0]) for p in ties):
                if source_model is None or legacy_grid is None or (attached and not legacy_attached):
                    continue
                rule = _LEGACY_ROUNDED_FRAME
                if attached:
                    # The 3D position has its own comparison. An older ASC
                    # export can print it independently of the 2D geometry.
                    ipc_offset = f'/Model3D[1]/IPC_{axis}Off'
                    compared = tuple(p for p in a if p != ipc_offset)
                    rule = _LEGACY_COMPONENT_FRAME
                try:
                    native = legacy_frames().get(owner) if legacy_frames is not None else None
                    verified = _legacy_rounded_coordinates(source_model, owner, previous.values[0], anchor,
                                                           a, b, compared, shared_points=not attached,
                                                           native_frame=native[axis_index] if native else None)
                except (IndexError, LookupError, TypeError, ValueError):
                    continue
                if anchor not in verified:
                    continue
                complete_axis = len(verified) == len(compared)
                compared = verified
            # The compacted reference proof already checked every surviving
            # dimension. The raw comparison still uses its original address.
            changes = [p for p in compared if left.get(owner+p) != right.get(owner+p)
                       and not (owner in compacted_references and p.startswith('/Dimensions['))]
            if changes:
                origin = origins.get(owner)
                if origin is None or any(side.get(owner+p, ())[:2] != _LENGTH
                                         for side in (left, right) for p in changes):
                    continue
                models = tuple({anchor: value, **{p: side[owner+p][2] for p in changes}}
                               for side, value in zip((left, right), origin[axis]))
                if not all(shared_decode_shift({p: wire[p][0] for p in values}, values)
                           for wire, values in zip((a, b), models)):
                    continue
                modeled.update({owner+p: _LEGACY_DRAWING_TIE if rule == _RULE and p in ties else rule
                                for p in changes})
            verified_axes += complete_axis
            for p in compared:
                if shift or p in ties:
                    before_path, after_path = a[p][1], b[p][1]
                    field = before_path if before_path == after_path else (before_path, after_path)
                    serialized[field] = _LEGACY_DRAWING_TIE if rule == _RULE and p in ties else rule
            if rule == _RULE and (extent := _legacy_extent(previous, current, axis, a, b, ties, left, right, bounds)):
                path, serialized_path = extent
                modeled[path] = serialized[serialized_path] = _LEGACY_DRAWING_EXTENT
        # A tie on either axis can affect both dimensions of an arc's bounds.
        # Verify the full defining geometry and evaluate the two extents separately.
        if verified_axes != 2 or geometry_changes[owner] - modeled.keys():
            continue
        if bounds is not None:
            for name, sizes in (('Width', tuple(box.right-box.left for box in bounds)),
                                ('Height', tuple(box.bottom-box.top for box in bounds))):
                path = owner+'/'+name
                if (path not in modeled and left.get(path) != right.get(path) and
                        all(size > 0 and (fact := facts.get(path, ()))[:1] == ('number',) and fact[2] == size
                            for facts, size in zip((left, right), sizes, strict=True))):
                    modeled[path] = _DERIVED_FOOTPRINT_SIZE
        if saved_size_changed and measure_generated is not None:
            size = legacy_grid()[1].get(owner)
            if size is not None:
                for path, rule in _legacy_saved_extent_fields(previous, current, size, measure_generated):
                    serialized.setdefault(path, rule)
            if measure_source is not None:
                for path, rule in _source_measured_extent_fields(previous, current, measure_source, measure_generated):
                    serialized.setdefault(path, rule)
    return modeled, serialized
