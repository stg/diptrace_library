"""Verify placement coordinates and derived extents in two PCB ASC saves."""
from collections import Counter, defaultdict
from decimal import Decimal
from fractions import Fraction
import math

from diptracelib import _diptrace_native, pattern_bounds
from diptracelib.common.asc import load_indexed_source

from .acceptance import _BINARY_COORDINATE_LIMIT, _PCB_PLACED_OWNER, _pcb_rotation, _same_pcb_world_anchor, _within_extent_roundoff
from .asc_frames import asc_drawing_points, asc_live_placed_drawings, asc_placement_frame, asc_scalar
from .pcb_drawing_precision import pcb_asc_reordered_board_boxes
from .pcb_generated_markings import asc_saved_caption
from .pcb_placement_precision import (
    _BODY_COLLECTIONS, _EXTENT_IDENTITY, _asc_fixed_marking_point, _asc_placed_holes, _asc_placements,
    _asc_record_contents, _hides_fiducials, _placement_anchors, _placement_identity,
    positional_placement_frame, positional_placement_point, preserves_polygon_winding, same_drawing_vertex_topology,
)
from .project_xml_inactive_members import asc_positional_pad_roster


PCB_ASC_SAVED_FRAME = 'pcb-asc-equivalent-saved-placement-frame'
PCB_ASC_SAVED_PAD_ANCHOR = 'pcb-asc-saved-pad-anchor'
PCB_ASC_DIP_SAVED_FRAME = 'pcb-asc-return-after-verified-dip-placement-frame'
_DRAWING_ANCHOR_RULE = 'pcb-asc-saved-drawing-anchor'
_EXTENT_RULE = 'pcb-asc-equivalent-saved-placement-extent'
_LEGACY_EXTENT_RULE = 'pcb-asc-preprint-pad-angle-extent'
_CAPTION_ANCHOR_RULE = 'pcb-asc-saved-caption-anchor'
_REBUILT_REFDES_RULE = 'pcb-asc-rebuilt-automatic-refdes-anchor'
_STATIC_VIA_TEMPLATE_RULE = 'pcb-asc-static-via-template-size'
_STATIC_VIA_TEMPLATE_FIELDS = ('PadWidth', 'PadHeight')
_PLACEMENTS = '/Board/Components/Component'
_XY = ('X', 'Y')
_ORIGIN = ('OriginX', 'OriginY')
_POSE = ('Angle', 'BottomSide', 'Flipped', 'HorizontalFlip', 'Enabled')
_PAD_RELATIONSHIPS = ('Id', 'Net', 'DirectNet', 'Group')
_DRAWING_RELATIONSHIPS = ('Group', 'Pad')
_MARKINGS = tuple(f'{label}_{side}' for label in ('RefDes', 'Name', 'Value', 'Pattern', 'Manufacturer', 'Datasheet')
                  for side in ('Silk', 'Assy'))
_UNROTATED = (1., 0.)


def _named_pair(row, fields):
    a, b = (asc_scalar(row, name) for name in fields)
    if any(field is None or field.arguments[0].kind != 'number' or field.arguments[0].unit
           for field in (a, b)):
        return None
    return (a.values[0], b.values[0]), (a.path+'/@0', b.path+'/@0')


def _model_anchor(row, fields):
    return tuple(row[name] for name in fields), tuple(row.path+'/'+name for name in fields)


def _same_relationships(old, new, fields, left, right):
    return old.path == new.path and all(left.get(old.path+'/'+name) == right.get(new.path+'/'+name)
                                        for name in fields)


def _same_incoming(old, new):
    return {(use.source.path, use.name) for use in old.incoming()} == {
        (use.source.path, use.name) for use in new.incoming()}


def _matched_pads(wires, patterns, left, right):
    rosters = [asc_positional_pad_roster(row.select('Pads/Pad'), 'Number') for row in wires]
    pads = [row.select('Pads/Pad') for row in patterns]
    if any(roster is None for roster in rosters) or len({len(table) for table in (*rosters, *pads)}) != 1:
        return None
    matches = list(zip(*rosters, *pads, strict=True))
    for first, last, old, new in matches:
        labels = (old['StringNumber'], old['Name'])
        if (first.values[:3] != last.values[:3] or first.values[1:3] != labels
                or labels != (new['StringNumber'], new['Name']) or first.path != last.path
                or not _same_relationships(old, new, _PAD_RELATIONSHIPS, left, right)):
            return None
    return matches


def _pad_coordinates(first, last, old, new):
    raw = [(row.values[3:5], (row.path+'/@3', row.path+'/@4')) for row in (first, last)]
    return raw, [_model_anchor(row, _XY) for row in (old, new)]


def _pad_anchors(wires, patterns, left, right):
    matches = _matched_pads(wires, patterns, left, right)
    return None if matches is None else [_pad_coordinates(*rows) for rows in matches]


def _drawing_anchors(wires, patterns, left, right, *, generated=False, compare_fields=False):
    raw_shapes = [[row for row in asc_live_placed_drawings(wire)
                   if any(field.kind == 'Marking_Generated' and field.values == ('Y',)
                          for field in row[1]) == generated] for wire in wires]
    shapes = [[shape for shape in pattern.select('Shapes/Shape') if shape.get('MarkingGenerated', False) == generated]
              for pattern in patterns]
    if len({len(rows) for rows in (*raw_shapes, *shapes)}) != 1:
        return None
    anchors = []
    for first, last, old, new in zip(*raw_shapes, *shapes, strict=True):
        if generated or compare_fields:
            a, b = [tuple(_asc_record_contents(field) for field in fields if field.kind != 'Points')
                    for _, fields in (first, last)]
            if a != b or not _same_incoming(old, new):
                return None
        if generated and (old['Type'] != 7 or new['Type'] != 7):
            return None
        if (first[0].path != last[0].path or first[0].values != last[0].values
                or not _same_relationships(old, new, _DRAWING_RELATIONSHIPS, left, right)
                or any(asc_drawing_points(raw, shape) is None for raw, shape in ((first, old), (last, new)))):
            return None
        wire_points = [next(field for field in fields if field.kind == 'Points').children()
                       for _, fields in (first, last)]
        model_points = [shape.select('Points_New/pt') for shape in (old, new)]
        if (len({len(rows) for rows in (*wire_points, *model_points)}) != 1
                or (generated and len(wire_points[0]) != 1)):
            return None
        for index, (a, b, x, y) in enumerate(zip(*wire_points, *model_points, strict=True), 1):
            slot = f'{last[0].path}/Points[1]/pt[{index}]'
            address = slot+'/@0', slot+'/@1'
            anchors.append(([(a.values, address), (b.values, address)],
                            [_model_anchor(row, _XY) for row in (x, y)]))
    return anchors


def _imported_refdes_coordinates(wires, components, bodies, left, right, repaired):
    """Verify the first saved point of a reference marking repaired on import."""
    first, last = components
    source_frame = asc_placement_frame(wires[0], first, bodies[0])
    if source_frame is None:
        return {}
    pivot, origin = source_frame
    model_pivot, _ = _model_anchor(first, _XY)
    model_origin, _ = _model_anchor(bodies[0], _ORIGIN)
    rotation = _pcb_rotation(first['Angle'])
    if not _same_pcb_world_anchor(pivot, model_pivot, origin, model_origin, rotation):
        return {}
    destination = (positional_placement_frame(first, last, wires[1], rebased=False)
                   or positional_placement_frame(first, last, wires[1], rebased=True))
    if destination is None:
        return {}

    # Match the raw and editable rosters before resolving a diagnostic path.
    drawings = [pattern.select('Shapes/Shape') for pattern in bodies]
    saved = [asc_live_placed_drawings(wire) for wire in wires]
    if len({len(rows) for rows in (*saved, *drawings)}) != 1:
        return {}
    anchors = _drawing_anchors(wires, bodies, left, right, generated=True) or ()
    by_shape = {model[0][1][0].partition('/Points_New[1]/')[0]: (raw, model) for raw, model in anchors}
    rules = {}
    for before, after in zip(*drawings, strict=True):
        if before.path not in repaired or before.path not in by_shape or before.path != after.path:
            continue
        role = before['Type'], before['Layer'], before['TextShow']
        if (role not in ((7, 0, 2), (7, 1, 2)) or first['RefDes'] != last['RefDes']
                or any(sum((row['Type'], row['Layer'], row['TextShow']) == role for row in rows) != 1 for rows in drawings)
                or any(not asc_saved_caption(rows[caption.ordinal], caption, generated=True)
                       for rows, caption in zip(saved, (before, after), strict=True))):
            continue
        raw, model = by_shape[before.path]
        source_point, _ = raw[0]
        written, _ = raw[1]
        source_point = tuple(map(float, source_point))
        written = tuple(map(float, written))
        if (_same_pcb_world_anchor(pivot, model_pivot, source_point, model[0][0], rotation)
                or not positional_placement_point(destination, model[0][0], written, model[1][0])):
            continue
        rules.update(_changed_coordinates((raw,), _REBUILT_REFDES_RULE))
    return rules


def _hole_anchors(wires, patterns, left, right):
    wire_holes = list(map(_asc_placed_holes, wires))
    holes = [[hole for hole in pattern.select('Holes/Hole') if hole['Enabled']] for pattern in patterns]
    if len({len(rows) for rows in (*wire_holes, *holes)}) != 1:
        return None
    anchors = []
    for a, b, old, new in zip(*wire_holes, *holes, strict=True):
        if (a.path != b.path or not _same_relationships(old, new, ('Group', 'Locked'), left, right)
                or any(len(row.arguments) != 7 or row.children()
                       or any(token.kind != 'number' or token.unit for token in row.arguments[2:4])
                       for row in (a, b))):
            return None
        anchors.append(([(row.values[2:4], (row.path+'/@2', row.path+'/@3')) for row in (a, b)],
                        [_model_anchor(row, _XY) for row in (old, new)]))
    return anchors


def _fixed_marks(wires, records, prefixes, *, user=False):
    anchors = []
    for prefix in prefixes:
        align = [row.get(prefix+'Align', 0) for row in records]
        if 8 not in align:
            continue
        if align[0] != align[1] or any(records[0].get(prefix+key) != records[1].get(prefix+key)
                                        for key in ('Show', 'Angle', 'Horz', 'Vert')):
            return None
        if not all(_asc_fixed_marking_point(wire, record, prefix, user=user) is not None
                   for wire, record in zip(wires, records, strict=True)):
            return None
        owners = [wire.one(f'UserFields/UserField[{record.ordinal+1}]')
                  for wire, record in zip(wires, records, strict=True)] if user else wires
        fields = prefix+'X', prefix+'Y'
        raw = [_named_pair(wire, fields) for wire in owners]
        if None in raw:
            return None
        anchors.append((raw, [_model_anchor(record, fields) for record in records]))
    return anchors


def _marking_anchors(wires, components):
    marks = _fixed_marks(wires, components, _MARKINGS)
    if marks is None:
        return None
    fields = [part.select('UserFields/UserField') for part in components]
    if len(fields[0]) != len(fields[1]):
        return None
    for a, b in zip(*fields, strict=True):
        user = _fixed_marks(wires, (a, b), ('Silk', 'Assy'), user=True)
        if user is None:
            return None
        marks.extend(user)
    return marks


def _verify_anchor(wire_pivots, model_pivots, offset, coordinates):
    raw, model = coordinates
    # ASC literals are decimal. Check their translation exactly before
    # allowing the binary arithmetic used when reopening the saved values.
    if any(Fraction(a)-Fraction(b) != delta for a, b, delta in zip(raw[0][0], raw[1][0], offset, strict=True)):
        return False
    for pivot, model_pivot, (point, _), (model_point, _) in zip(
            wire_pivots, model_pivots, raw, model, strict=True):
        if not _same_pcb_world_anchor(tuple(map(float, pivot)), model_pivot, tuple(map(float, point)),
                                      model_point, _UNROTATED):
            return False
    return _same_pcb_world_anchor(*model_pivots, model[0][0], model[1][0], _UNROTATED)


def _changed_coordinates(anchors, rule=PCB_ASC_SAVED_FRAME):
    return {path: rule for (old, _), (new, paths) in anchors
            for a, b, path in zip(old, new, paths, strict=True) if a != b}


def _saved_grid_anchors(wires, components, bodies, pivots, origins, left, right, changed, *, drawing_wire):
    first, last = components
    rotated = first['Angle'] != 0
    point_changes = any('/Shapes[1]/' in path and '/Points_New[1]/' in path for path in changed)
    if not rotated and not point_changes:
        return {}, {}
    projection = positional_placement_frame(first, last, wires[1], rebased=True)
    if projection is None:
        return {}, {}
    source_pivot = tuple(map(float, pivots[0][0]))
    reopened_pivot = first['X'], first['Y']
    rotation = _pcb_rotation(first['Angle'])
    source_origin = tuple(map(float, origins[0][0]))
    reopened_origin = bodies[0]['OriginX'], bodies[0]['OriginY']
    if not _same_pcb_world_anchor(source_pivot, reopened_pivot, source_origin, reopened_origin, rotation):
        return {}, {}
    offset = tuple(Fraction(a)-Fraction(b) for a, b in zip(origins[0][0], origins[1][0], strict=True))

    def matches_grid(raw, model):
        (earlier, _), (saved, _) = raw
        return (all(Fraction(a)-Fraction(b) == delta for a, b, delta in zip(earlier, saved, offset, strict=True))
                and _same_pcb_world_anchor(source_pivot, reopened_pivot, tuple(map(float, earlier)), model[0][0], rotation)
                and positional_placement_point(projection, model[0][0], tuple(map(float, saved)), model[1][0]))

    modeled, serialized = {}, {}
    for generated in ((False, True) if drawing_wire else (True,)):
        drawings = defaultdict(list)
        for raw, model in _drawing_anchors(wires, bodies, left, right, generated=generated, compare_fields=True) or ():
            owner = model[1][1][0].partition('/Points_New[1]/')[0]
            drawings[owner].append((raw, model))
        for owner, anchors in drawings.items():
            if not generated and not any(raw[0][0] != raw[1][0] for raw, _ in anchors):
                continue
            paths = {path for _, model in anchors for path in model[1][1]}
            if (any(path.startswith(owner+'/') and path not in paths for path in changed)
                    or not _retained_drawing(components, owner)
                    or not all(matches_grid(raw, model) for raw, model in anchors)):
                continue
            if drawing_wire:
                serialized.update(_changed_coordinates((raw for raw, _ in anchors), _DRAWING_ANCHOR_RULE))
            if generated:
                modeled.update((path, _CAPTION_ANCHOR_RULE) for path in paths if path in changed)

    pads = (_matched_pads(wires, bodies, left, right) or ()) if rotated else ()
    for a, b, old, new in pads:
        if (a.values[3:5] == b.values[3:5] or not _same_incoming(old, new)
                or any(a.scalar(field) != b.scalar(field) for field in ('NetNumber', 'IntOwner', 'Group'))):
            continue
        raw, model = _pad_coordinates(a, b, old, new)
        if (any(path.startswith(old.path+'/') and path not in model[1][1] for path in changed)
                or not matches_grid(raw, model)):
            continue
        serialized.update(_changed_coordinates((raw,), PCB_ASC_SAVED_PAD_ANCHOR))
    return modeled, serialized


def _asc_anchors_after_dip(wires, components, bodies, pivots, origins, left, right, via_dip):
    """Follow checked binary coordinates into the actual return ASC records."""
    dip, verified, rebased_asc = via_dip
    first, last = components
    first_pivot, pivot_paths = _model_anchor(first, _XY)
    matches = dip.select(first.path)
    if len(matches) != 1:
        return {}
    middle = matches[0]
    pattern = middle.one('Pattern')
    if (_placement_identity(middle) != _placement_identity(first)
            or any(middle.get(name) != first.get(name) for name in _POSE)
            or any(pattern[name] != bodies[0][name] for name in ('Type', 'Name'))):
        return {}
    dip_pivot, _ = _model_anchor(middle, _XY)
    if any(old != saved and path not in verified
           for old, saved, path in zip(first_pivot, dip_pivot, pivot_paths, strict=True)):
        return {}
    frame = positional_placement_frame(middle, last, wires[1], last.path in rebased_asc)
    if frame is None:
        return {}
    source_pivot = tuple(map(float, pivots[0][0]))
    rotation = _pcb_rotation(first['Angle'])
    intermediate = dict(_placement_anchors(middle))

    def verified_anchor(raw, model):
        (old, _), (saved, _) = raw
        (first_point, paths), (last_point, _) = model
        dip_point = intermediate.get(paths)
        if (dip_point is None or any(a != b and path not in verified
                                     for a, b, path in zip(first_point, dip_point, paths, strict=True))):
            return False
        return (_same_pcb_world_anchor(source_pivot, first_pivot, tuple(map(float, old)), first_point, rotation)
                and positional_placement_point(frame, dip_point, tuple(map(float, saved)), last_point))

    origin = origins, [_model_anchor(body, _ORIGIN) for body in bodies]
    if not verified_anchor(*origin):
        return {}
    anchors = [pivots, origins]
    parts = first, middle, last
    drawings = {}
    for collection in (_pad_anchors(wires, bodies, left, right), _hole_anchors(wires, bodies, left, right),
                       _drawing_anchors(wires, bodies, left, right, compare_fields=True),
                       _drawing_anchors(wires, bodies, left, right, generated=True)):
        for raw, model in collection or ():
            if raw[0][0] == raw[1][0] or not verified_anchor(raw, model):
                continue
            owner = model[0][1][0].rsplit('/', 1)[0]
            drawing, points, _ = owner.partition('/Points_New[1]/')
            if points:
                if drawing not in drawings:
                    drawings[drawing] = _retained_drawing(parts, drawing)
                if not drawings[drawing]:
                    continue
            earlier, saved, reopened = (part.one(owner) for part in parts)
            if _same_incoming(earlier, saved) and _same_incoming(saved, reopened):
                anchors.append(raw)
    return _changed_coordinates(anchors, PCB_ASC_DIP_SAVED_FRAME)


def _retained_drawing(placements, owner):
    shapes = [part.one(owner) for part in placements]
    kind = shapes[0]['Type']
    vertices = [tuple((point['X'], point['Y']) for point in shape.select('Points_New/pt'))
                for shape in shapes]
    for i, (a, b) in enumerate(zip(vertices, vertices[1:])):
        if (shapes[i+1]['Type'] != kind or not _same_incoming(shapes[i], shapes[i+1])
                or not same_drawing_vertex_topology(kind, a, b)):
            return False
        if kind == 9 and not preserves_polygon_winding(placements[i], placements[i+1], owner+'/Points_New/pt',
                                                       retained_coincidences=True):
            return False
    return True


def _static_via_template_sizes(wires, components, bodies, via_styles, left, right):
    selectors = [asc_scalar(wire, 'ViaStyle') for wire in wires]
    styles = [part.get('Via') for part in components]
    if (None in selectors or None in styles or styles[0].path != styles[1].path
            or any(selector.arguments[0].unit or type(selector.values[0]) is not int
                   or selector.values[0] != style.ordinal or not 0 <= style.ordinal < len(rows)
                   for selector, style, rows in zip(selectors, styles, via_styles, strict=True))):
        return {}
    style_rows = [rows[style.ordinal] for style, rows in zip(styles, via_styles, strict=True)]
    size, drill = styles[0]['Size'], styles[0]['HoleSize']
    if (_asc_record_contents(style_rows[0]) != _asc_record_contents(style_rows[1]) or size <= 0 or drill <= 0
            or any(len(row.arguments) != 6 or row.children()
                   or any(atom.kind != 'number' or atom.unit for atom in row.arguments[2:4])
                   or row.values[0] != style['Name'] or tuple(map(float, row.values[2:4])) != (size, drill)
                   or (style['Size'], style['HoleSize']) != (size, drill)
                   for row, style in zip(style_rows, styles, strict=True))):
        return {}
    matches = _matched_pads(wires, bodies, left, right)
    if matches is None or len(matches) != 1 or any(components[0][axis] != components[1][axis] for axis in _XY):
        return {}
    first, last, old, new = matches[0]
    stored = {'PadWidth': size, 'PadHeight': size, 'PadHole': drill, 'PadHoleH': drill}
    if (first.values != last.values or not _same_incoming(old, new)
            or any(first.scalar(name) != last.scalar(name) for name in ('NetNumber', 'IntOwner', 'Group'))
            or any((token := asc_scalar(wire, name)) is None or token.arguments[0].kind != 'number'
                   or token.arguments[0].unit or float(token.values[0]) != value
                   for wire in (first, last) for name, value in stored.items())
            or any(pad[field] != expected for pad in (old, new) for field, expected in (
                ('PadWidth_New', size), ('PadHeight_New', size), ('PadHole', drill), ('PadHoleH', drill)))):
        return {}
    rules = {}
    for field in _STATIC_VIA_TEMPLATE_FIELDS:
        before, after = [asc_scalar(wire, field) for wire in wires]
        if (before is not None and after is not None and before.values != after.values
                and all(row.arguments[0].kind == 'number' and not row.arguments[0].unit and row.values[0] > 0
                        for row in (before, after))
                and all(body[field] == size for body in bodies) and float(after.values[0]) == size):
            rules[after.path+'/@0'] = _STATIC_VIA_TEMPLATE_RULE
    return rules


def _measured_extents(wires, documents, parts, patterns, *, legacy_cardinal=False):
    if any(_hides_fiducials(doc, part, pattern) for doc, part, pattern in zip(documents, parts, patterns, strict=True)):
        return
    try:
        bounds = list(map(pattern_bounds, patterns))
        preprint = (_diptrace_native._pcb_cardinal_footprint_bounds(patterns[0], binary_grid=False)
                    if legacy_cardinal else None)
    except (LookupError, ValueError):
        return
    if None in bounds:
        return
    for axis in ('Width', 'Height'):
        sizes = [getattr(box, axis.lower()) for box in bounds]
        stored = [pat[axis] for pat in patterns]
        raw = [asc_scalar(wire, axis) for wire in wires]
        if (None in raw or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in raw)
                or not _within_extent_roundoff(*sizes)
                or not _within_extent_roundoff(*stored)
                or not all(_within_extent_roundoff(a, b) for a, b in zip(stored, sizes, strict=True))):
            continue
        measured = [Decimal(str(value)) for value in sizes]
        old, new = (row.values[0] for row in raw)
        if new != round(measured[1], 4):
            continue
        if old in (round(measured[0], 3), round(measured[0], 4)):
            yield axis, stored, raw, _EXTENT_RULE
        elif preprint is not None and old == round(Decimal(str(getattr(preprint, axis.lower()))), 3):
            yield axis, stored, raw, _LEGACY_EXTENT_RULE


def _legacy_cardinal_pad_angles(wires, bodies, left, right):
    """Find rounded quarter turns that could explain an older declaration."""
    matches = _matched_pads(wires, bodies, left, right)
    if matches is None:
        return False
    recovered = False
    quarter = math.pi / 2
    for first, last, old, new in matches:
        declarations = [asc_scalar(pad, 'Angle') for pad in (first, last)]
        point = tuple(map(float, first.values[3:5]))
        if (first.values[3:5] != last.values[3:5] or point != (old['X'], old['Y'])
                or point != (new['X'], new['Y'])
                or any(row is None or row.arguments[0].kind != 'number' or row.arguments[0].unit
                       for row in declarations)):
            return False
        a, b = (row.values[0] for row in declarations)
        if a != b or abs(a) > _BINARY_COORDINATE_LIMIT or not (float(a) == old['PadAngle'] == new['PadAngle']):
            return False
        cardinal = round(float(a) / quarter) * quarter
        recovered |= cardinal != float(a) and round(Decimal(str(cardinal)), 3) == a
    return recovered


def pcb_asc_saved_frames(source, output, before, after, left, right, *, via_dip=None, repaired_refdes=()):
    """Prove unchanged anchors or equivalent saved extents on a PCB ASC save."""
    if source == output or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}, {}
    old, new = map(load_indexed_source, (source, output))
    if (any(tuple(row.values for row in doc.root.children('Source')) != (('DipTrace-PCBN', 53),)
            for doc in (old, new)) or old.root.scalar('Units') != new.root.scalar('Units')):
        return {}, {}
    documents = before, after
    records = [{row.path: row for row in doc.select(_PLACEMENTS)} for doc in documents]
    identities = [Counter(map(_placement_identity, rows.values())) for rows in records]
    via_styles = [doc.select('/Board/ViaStyles/ViaStyle') for doc in (old, new)]
    repaired_owners = defaultdict(set)
    for path in repaired_refdes:
        if owner := _PCB_PLACED_OWNER.match(path):
            repaired_owners[owner[0]].add(path)
    body_changes = defaultdict(set)
    for path in left.keys() | right.keys():
        if left.get(path) == right.get(path) or (owner := _PCB_PLACED_OWNER.match(path)) is None:
            continue
        field = path[owner.end():]
        if field.startswith((*_BODY_COLLECTIONS, '/Pattern[1]/Dimensions[1]')) or field[1:] in _EXTENT_IDENTITY:
            body_changes[owner[0]].add(path)
    modeled, serialized = pcb_asc_reordered_board_boxes(
        (old, new), documents, left, right, binary=via_dip[0] if via_dip is not None else None)
    for first, last in _asc_placements(old, new):
        wires = first, last
        pivots = [_named_pair(row, _XY) for row in wires]
        if None in pivots:
            continue
        shifted = pivots[0][0] != pivots[1][0]
        dip_pivot = via_dip is not None and any(first.path+'/'+axis in via_dip[1] for axis in _XY)
        static_size = (first.scalar('Type') == last.scalar('Type') == 16
                       and any(first.scalar(name) != last.scalar(name) for name in _STATIC_VIA_TEMPLATE_FIELDS))
        repaired = repaired_owners.get(first.path)
        if (not repaired and not static_size and not dip_pivot and not shifted
                and all(first.scalar(axis) == last.scalar(axis) for axis in ('Width', 'Height'))):
            continue
        components = [rows.get(first.path) for rows in records]
        if None in components:
            continue
        a, b = components
        identity = _placement_identity(a)
        if (identity != _placement_identity(b) or any(tally[identity] != 1 for tally in identities)
                or any(a.get(name) != b.get(name) for name in _POSE)):
            continue
        bodies = [row.one('Pattern') for row in components]
        body_type = bodies[0]['Type']
        if (body_type == 15 or any(wire.scalar('Type') != body_type or body['Type'] != body_type
                or asc_placement_frame(wire, part, body) is None
                for wire, part, body in zip(wires, components, bodies, strict=True))
                or bodies[0]['Name'] != bodies[1]['Name']
                or any(dimension['Enabled'] for body in bodies for dimension in body.select('Dimensions/Dimension'))):
            continue
        if body_type == 16:
            if static_size and not shifted:
                serialized.update(_static_via_template_sizes(wires, components, bodies, via_styles, left, right))
            continue
        origins = [_named_pair(row, _ORIGIN) for row in wires]
        if None in origins:
            continue
        if dip_pivot:
            serialized.update(_asc_anchors_after_dip(wires, components, bodies, pivots, origins, left, right, via_dip))
        if repaired:
            serialized.update(_imported_refdes_coordinates(wires, components, bodies, left, right, repaired))
        if not shifted:
            if (body_changes.get(first.path) or origins[0][0] != origins[1][0]
                    or any(a[axis] != b[axis] for axis in _XY)
                    or any(bodies[0][axis] != bodies[1][axis] for axis in _ORIGIN)):
                continue
            legacy_cardinal = _legacy_cardinal_pad_angles(wires, bodies, left, right)
            for _, _, declarations, rule in _measured_extents(
                    wires, documents, components, bodies, legacy_cardinal=legacy_cardinal):
                if declarations[0].values != declarations[1].values:
                    serialized[declarations[1].path+'/@0'] = rule
            continue
        grid_model, grid_wire = _saved_grid_anchors(wires, components, bodies, pivots, origins,
                                                   left, right, body_changes.get(first.path, ()),
                                                   drawing_wire=via_dip is None)
        modeled.update(grid_model)
        serialized.update(grid_wire)
        if a['Angle'] != 0:
            continue
        pads = _pad_anchors(wires, bodies, left, right)
        drawings = _drawing_anchors(wires, bodies, left, right)
        holes = _hole_anchors(wires, bodies, left, right)
        marks = _marking_anchors(wires, components)
        if any(anchors is None for anchors in (pads, drawings, holes, marks)):
            continue
        local = [(origins, [_model_anchor(body, _ORIGIN) for body in bodies]), *pads, *drawings, *holes, *marks]
        model_pivots = [_model_anchor(component, _XY) for component in components]
        wire_positions = [point for point, _ in pivots]
        model_positions = [point for point, _ in model_pivots]
        offset = tuple(Fraction(b)-Fraction(a) for a, b in zip(*wire_positions, strict=True))
        if not all(_verify_anchor(wire_positions, model_positions, offset, pair) for pair in local):
            continue
        captions = _drawing_anchors(wires, bodies, left, right, generated=True) or ()
        local.extend(pair for pair in captions if _verify_anchor(wire_positions, model_positions, offset, pair))
        serialized.update(_changed_coordinates([pivots, *(raw for raw, _ in local)]))
        modeled.update(_changed_coordinates([model_pivots, *(model for _, model in local)]))
        # A matched generated text point can move independently of the measured body.
        caption_points = {path for _, model in captions for path in model[1][1]}
        if any(path not in modeled and path not in caption_points for path in body_changes.get(first.path, ())):
            continue
        for axis, sizes, declarations, rule in _measured_extents(wires, documents, components, bodies):
            if sizes[0] != sizes[1]:
                modeled[bodies[1].path+'/'+axis] = rule
            if declarations[0].values != declarations[1].values:
                serialized[declarations[1].path+'/@0'] = rule
    return modeled, serialized
