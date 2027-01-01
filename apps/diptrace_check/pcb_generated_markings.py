"""Verify calculated PCB markings against the editable placement."""

from collections import Counter, defaultdict
import math
import re

from diptracelib import Format, pattern_bounds

from ..common.cli import PROCESSING_ERRORS
from .acceptance import (
    _BINARY_COORDINATE_LIMIT, _PCB_DISABLED, _PCB_PLACED_PATH, _binary_degree_angle, _number_equals, _pcb_rotation,
    _same_pcb_world_anchor, _wire_grid,
)
from .asc_frames import asc_drawing_points, asc_fields, asc_live_placed_drawings, asc_placement_frame, asc_scalar


RULE = 'calculated-marking-geometry'
REFDES_POSITION = 'pcb-generated-refdes-position'
VECTOR_PROFILE_POSITION = 'pcb-marking-vector-profile'
OMITTED = 'generated-marking-geometry'
EMPTY_GENERATED_MARKING = 'pcb-xml-empty-generated-marking'
GENERATED_MARKING_GROUPS = 'pcb-xml-generated-caption-groups'
RECONSTRUCTED_REFERENCE_CAPTION = 'pcb-xml-reconstructed-legacy-caption'
_EXPLICIT_DEFAULT_RULE = 'pcb-placed-explicit-marking-default'
ASC_PLACED_DRAWING_PROPORTIONAL_FONT = 'pcb-asc-placed-drawing-proportional-font'
_EXPLICIT_ANGLE_GRID = 'pcb-asc-explicit-marking-angle-grid'
_DIP_EXPLICIT_ANGLE_GRID = 'pcb-dip-explicit-marking-angle-grid'
_EXPLICIT_MARKING_FLAG = re.compile(
    rf'(?P<placement>{_PCB_PLACED_PATH})/Pattern\[1\]/Shapes\[1\]/Shape\[\d+\]/MarkingGenerated')
_PLACED_MARKING = re.compile(rf'(?P<placement>{_PCB_PLACED_PATH})/Pattern\[1\]/Shapes\[1\]/Shape\[\d+\]')
_OWNER = re.compile(_PCB_PLACED_PATH)
_SIDES = {0: 'Silk', 1: 'Assy'}
_DEFAULTS = {'Type': 7, 'Locked': False, 'MarkingGenerated': True, 'AllLayers': False,
             'TextAlign': -1, 'Group': -1, 'PadId': -1, 'Pad': None, 'UserField': None,
             'Width': -1., 'LineSpacing': 1.}
_FONT_FIELDS = ('FontName', 'VectorFont', 'FontSize', 'FontScale', 'FontWidth', 'FontMono')
_PROPERTIES = set(_DEFAULTS) | set(_FONT_FIELDS) | {
    '@record', 'Layer', 'Index', 'ShieldGroup', 'TextAngle', 'TextHorz', 'TextVert', 'TextShow', 'Points_New[1]/@record',
    'Points_New[1]/pt[1]/@record', 'Points_New[1]/pt[1]/X', 'Points_New[1]/pt[1]/Y',
    'TextLine[1]/@record', 'TextLine[1]/pt[1]/@record', 'TextLine[1]/pt[1]/Text',
}
_PLACEMENT = ('@record', 'RefDes', 'HiddenId', 'Group', 'Enabled')
_SIDE_FLAGS = ('BottomSide', 'Flipped', 'HorizontalFlip')


def _stored_number(value, expected):
    return value == expected or (abs(expected) <= _BINARY_COORDINATE_LIMIT and value == _wire_grid(expected))


def _anchor(part, board, side):
    local, shared = 'RefDes_' + side, 'RefDes_Global_' + side
    show = part.get(local+'Show', 0) or board.get(shared+'Show', 1 if side == 'Silk' else 2)
    align = part.get(local+'Align', 0) or board.get(shared+'Align', 7)
    if show != 1:
        return None
    if align == 8:
        return tuple(part.get(local+field, 0) for field in ('X', 'Y', 'Angle', 'Horz', 'Vert'))
    if align == 1:
        try:
            bounds = pattern_bounds(part.one('Pattern'))
        except ValueError:
            return None
        if bounds is not None:
            return (*bounds.center, math.pi / 2 if bounds.height > bounds.width else 0., 0, 0)
    return None


def _calculated_shape(row, *, compare_group=True, serialized=False):
    return row.get('ShieldGroup', -1) == -1 and all(
        row.get(field) == value for field, value in _DEFAULTS.items()
        if (compare_group or field != 'Group') and (not serialized or field != 'MarkingGenerated'))


def _label_key(shape):
    return shape['Type'], shape['Layer'], shape['TextShow']


def _dip_caption_frame(part, saved, rebased):
    angle = part['Angle']
    if saved['Angle'] not in (angle, _binary_degree_angle(angle)):
        return None
    original, written = (tuple(row.one('Pattern').get('Origin'+axis, 0.) for axis in 'XY') for row in (part, saved))
    if rebased:
        dx, dy = (math.fsum((a, -b)) for a, b in zip(original, written, strict=True))
        cosine, sine = _pcb_rotation(angle)
    else:
        if not all(_stored_number(value, expected) for value, expected in zip(written, original, strict=True)):
            return None
        dx = dy = 0.
        cosine, sine = 1., 0.
        original = written = (0., 0.)
    x = math.fsum((part['X'], cosine*dx, sine*dy))
    y = math.fsum((part['Y'], -sine*dx, cosine*dy))
    return (written, original) if _stored_number(saved['X'], x) and _stored_number(saved['Y'], y) else None


def _asc_caption_placement(part, saved, wire, shift):
    source_pattern, saved_pattern = (record.one('Pattern') for record in (part, saved))
    if (source_pattern['Name'], source_pattern['Type']) != (saved_pattern['Name'], saved_pattern['Type']):
        return None
    frame = asc_placement_frame(wire, saved, saved_pattern)
    angle = part['Angle']
    if frame is None or not _stored_number(saved['Angle'], angle):
        return None
    pivot, origin = frame
    dx, dy = shift
    rotation = _pcb_rotation(saved['Angle'])
    cosine, sine = rotation
    projection = math.fsum((part['X'], cosine*dx, sine*dy)), math.fsum((part['Y'], -sine*dx, cosine*dy))
    if (not all(_stored_number(value, expected) for value, expected in zip(pivot, projection, strict=True))
            or not all(_stored_number(value, source_pattern['Origin'+axis]-offset)
                       for value, axis, offset in zip(origin, 'XY', shift, strict=True))):
        return None
    saved_pivot = saved['X'], saved['Y']
    saved_origin = saved_pattern['OriginX'], saved_pattern['OriginY']
    return (pivot, saved_pivot, rotation) if _same_pcb_world_anchor(pivot, saved_pivot, origin, saved_origin, rotation) else None


def _asc_caption_matches(row, drawn, raw, shift):
    points = asc_drawing_points(raw, row)
    if not _marking_text_matches(row, drawn) or points is None or len(points) != 1:
        return None
    header, fields = raw
    scalars = {'TextHorz': drawn['TextHorz'], 'TextVert': drawn['TextVert'], 'TextAlign': -1,
               'LineSpacing': 1., 'AllLayers': 'N', 'Group': -1, 'Marking_Generated': 'Y'}
    fields = asc_fields(fields)
    if (header.values[3:9] != (0,)*6 or header.values[9] != drawn['Text'] or header.values[17] != row['TextShow']
            or set(fields) != scalars.keys() | {'TextLines', 'Points'} or any(len(items) != 1 for items in fields.values())
            or any(fields[name][0].values != (value,) or fields[name][0].children() for name, value in scalars.items())):
        return None
    lines = fields['TextLines'][0]
    text = lines.children()
    if (lines.arguments or len(text) != 1 or text[0].kind != 'TextLine' or text[0].children()
            or text[0].values != (drawn['Text'],)):
        return None
    if not all(_stored_number(value, drawn[axis]-offset)
               for value, axis, offset in zip(points[0], 'XY', shift, strict=True)):
        return None
    return points[0]


def _existing_drawings_agree(earlier, written):
    for a, b in zip(earlier, written):
        if _label_key(a) != _label_key(b):
            return False
        if {(use.source.path, use.name) for use in a.incoming()} != {(use.source.path, use.name) for use in b.incoming()}:
            return False
    return True


def pcb_materialized_markings(before, after, left, right, owners, *, destination, version=None, frame_owners=(), font_layout=None,
                              load_asc=None):
    if not owners or not hasattr(before, '_comparison_pcb_markings') or not hasattr(after, 'select'):
        return {}
    dip = destination == 'dip'
    if not dip and load_asc is None:
        return {}
    try:
        report_owners = sorted(owner for owner in owners if _OWNER.fullmatch(owner))
        preview = before._comparison_pcb_markings(report_owners, font_layout, Format.dip if dip else Format.asc,
                                                  version if dip and version is not None else 0)
    except (*PROCESSING_ERRORS, OverflowError):
        return {}
    if not preview:
        return {}
    wire = load_asc() if not dip else None
    verified = set()
    for owner in report_owners:
        if any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in _PLACEMENT):
            continue
        if any(left.get(owner+'/'+key, _PCB_DISABLED) != right.get(owner+'/'+key, _PCB_DISABLED) for key in _SIDE_FLAGS):
            continue
        old, saved = before.select(owner), after.select(owner)
        if len(old) != 1 or len(saved) != 1:
            continue
        part = old[0]
        frame = _dip_caption_frame(part, saved[0], owner in frame_owners) if dip else None
        if dip and frame is None:
            continue
        earlier, written = (record.select('Pattern/Shapes/Shape') for record in (part, saved[0]))
        if len(written) <= len(earlier):
            continue
        if not _existing_drawings_agree(earlier, written):
            continue
        if wire is not None:
            placement = wire.select(owner)
            if len(placement) != 1:
                continue
            drawing_rows = asc_live_placed_drawings(placement[0])
            if len(drawing_rows) != len(written) or any(
                    (head.values[0], head.values[2], head.values[17]) != _label_key(row)
                    for (head, _), row in zip(drawing_rows, written, strict=True)):
                continue
        old_modes = {_label_key(shape) for shape in earlier}
        new_modes = Counter(map(_label_key, written[len(earlier):]))
        for row in written[len(earlier):]:
            tag = _label_key(row)
            if tag[1] not in _SIDES or tag in old_modes or new_modes[tag] != 1:
                continue
            expected = preview.get((owner, tag[1], tag[2]))
            if (expected is None or not _calculated_shape(row) or row.get('Index') != row.ordinal
                    or not can_compact_caption(row)):
                continue
            if dip:
                if _marking_matches_preview(row, expected, *frame):
                    verified.add(row.path)
            else:
                # ASC can keep the original frame after planning the caption.
                # The written pivot and origin must verify the selected shift.
                shift = expected['Shift'] if owner in frame_owners else (0., 0.)
                asc_frame = _asc_caption_placement(part, saved[0], placement[0], shift)
                anchor = _asc_caption_matches(row, expected, drawing_rows[row.ordinal], shift)
                if asc_frame is not None and anchor is not None:
                    pivot, saved_pivot, rotation = asc_frame
                    point = row.one('Points_New/pt')
                    if _same_pcb_world_anchor(pivot, saved_pivot, anchor, (point['X'], point['Y']), rotation):
                        verified.add(row.path)

    if not verified:
        return {}
    rules = {}
    for path in right.keys() - left.keys():
        owner, separator, field = path.partition('/Shapes[1]/')
        if separator:
            slot, _, field = field.partition('/')
            if owner+separator+slot in verified and field in _PROPERTIES:
                rules[path] = RULE
    return rules


def _asc_rebuilt_refdes_anchor(part, saved, wire, drawing, prefix, anchor, rebased):
    raw = asc_live_placed_drawings(wire)
    if len(raw) != saved.one('Pattern/Shapes').child_count('Shape') or drawing.ordinal >= len(raw):
        return False
    entry = raw[drawing.ordinal]
    positions = asc_drawing_points(entry, drawing)
    if not positions or len(positions) != 1 or not asc_saved_caption(entry, drawing, generated=True):
        return False
    placement = asc_placement_frame(wire, saved, saved.one('Pattern'))
    if placement is None:
        return False
    shift = (0., 0.)
    if rebased:
        pattern = part.one('Pattern')
        shift = tuple(pattern['Origin'+axis]-value for axis, value in zip('XY', placement[1], strict=True))
    frame = _asc_caption_placement(part, saved, wire, shift)
    if frame is None:
        return False
    for axis, expected, offset, position in zip('XY', anchor, shift, positions[0], strict=True):
        token = asc_scalar(wire, prefix+axis)
        if (token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
                or not _number_equals(token.values[0], position) or not _stored_number(position, expected-offset)):
            return False
    pivot, saved_pivot, rotation = frame
    point = drawing.one('Points_New/pt')
    return _same_pcb_world_anchor(pivot, saved_pivot, positions[0], (point['X'], point['Y']), rotation)


def pcb_rebuilt_refdes_positions(before, after, left, right, owners, *, destination, frame_owners, load_asc):
    """Verify a generated point rebuilt from the same explicit designator position."""
    if not owners or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    if destination == 'asc' and load_asc is None:
        return {}
    tree = load_asc() if destination == 'asc' else None
    old_board = before.one('/Board')
    new_board = after.one('/Board')
    rules = {}
    for path in owners:
        match = _PLACED_MARKING.fullmatch(path)
        if match is None:
            continue
        owner = match['placement']
        if any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in _PLACEMENT):
            continue
        old, new = (doc.select(path) for doc in (before, after))
        if len(old) != 1 or len(new) != 1:
            continue
        original, drawing = old[0], new[0]
        part, saved = (row.parent.parent.parent for row in (original, drawing))
        if any(part.get(flag, False) != saved.get(flag, False) for flag in _SIDE_FLAGS):
            continue
        role = _label_key(drawing)
        if (role[0] != 7 or role[1] not in _SIDES or role[2] != 2 or _label_key(original) != role
                or any(not row.get('MarkingGenerated', False) for row in (original, drawing))):
            continue
        side = _SIDES[role[1]]
        prefix = 'RefDes_'+side
        if any(row.get(prefix+'Align') != 8 or not all(row.has(prefix+axis) for axis in 'XY') for row in (part, saved)):
            continue
        a, b = _anchor(part, old_board, side), _anchor(saved, new_board, side)
        if a is None or b is None:
            continue
        points = []
        for item, placement in ((original, part), (drawing, saved)):
            related = [row for row in placement.select('Pattern/Shapes/Shape') if _label_key(row) == role]
            vertices, text = item.select('Points_New/pt'), item.select('TextLine/pt')
            if len(related) != 1 or len(vertices) != 1 or len(text) != 1 or text[0]['Text'] != part['RefDes']:
                break
            points.append(vertices[0])
        if len(points) != 2:
            continue
        old_point, new_point = (tuple(point[axis] for axis in 'XY') for point in points)
        if old_point == a[:2] or new_point != b[:2]:
            continue
        if tree is None:
            frame = _dip_caption_frame(part, saved, owner in frame_owners)
            if frame is None or not all(_stored_number(value, math.fsum((expected, first, -last)))
                                        for value, expected, first, last in zip(b[:2], a[:2], *frame, strict=True)):
                continue
        else:
            wire = tree.select(owner)
            if len(wire) != 1 or not _asc_rebuilt_refdes_anchor(
                    part, saved, wire[0], drawing, prefix, a[:2], owner in frame_owners):
                continue
        for axis in 'XY':
            field = points[1].path+'/'+axis
            if field in left and field in right and left[field] != right[field]:
                rules[field] = REFDES_POSITION
    return rules


def pcb_vector_profile_positions(before, after, left, right, owners, *, version, frame_owners, font_layout):
    if not owners or not hasattr(before, '_comparison_pcb_dip_marking_positions') or not hasattr(after, 'select'):
        return {}
    candidates = {path: match['placement'] for path in owners if (match := _PLACED_MARKING.fullmatch(path))}
    if not candidates or version is None:
        return {}
    try:
        preview = before._comparison_pcb_dip_marking_positions(sorted(set(candidates.values())), font_layout, version)
    except (*PROCESSING_ERRORS, OverflowError):
        return {}
    rules = {}
    for path in candidates.keys() & preview.keys():
        owner = candidates[path]
        if any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in _PLACEMENT):
            continue
        old, new = (doc.select(path) for doc in (before, after))
        if len(old) != 1 or len(new) != 1:
            continue
        first, last = old[0], new[0]
        if (_label_key(first) != _label_key(last) or _label_key(last)[0] != 7
                or not (first.get('MarkingGenerated', False) and last.get('MarkingGenerated', False))
                or {(use.source.path, use.name) for use in first.incoming()}
                != {(use.source.path, use.name) for use in last.incoming()}):
            continue
        part, saved = (row.parent.parent.parent for row in (first, last))
        if any(part.get(flag, False) != saved.get(flag, False) for flag in _SIDE_FLAGS):
            continue
        if _dip_caption_frame(part, saved, owner in frame_owners) is None:
            continue
        points = last.select('Points_New/pt')
        if len(points) != 1 or tuple(points[0][axis] for axis in 'XY') != preview[path]:
            continue
        for axis in 'XY':
            field = points[0].path+'/'+axis
            if field in left and field in right and left[field] != right[field]:
                rules[field] = VECTOR_PROFILE_POSITION
    return rules


def asc_saved_caption(raw, drawing, *, generated=False):
    head, fields = raw
    fields = asc_fields(fields)
    if (head.values[0], head.values[2], head.values[17]) != _label_key(drawing):
        return False
    flags = fields.get('Marking_Generated', ())
    lines = fields.get('TextLines', ())
    if (len(flags) != 1 or flags[0].values != ('Y' if generated else 'N',) or flags[0].children()
            or len(lines) != 1 or lines[0].arguments or 'TextAngle' in fields):
        return False
    text = tuple(row['Text'] for row in drawing.select('TextLine/pt'))
    rows = lines[0].children()
    angle = head.arguments[15]
    return (head.values[9] == (text[0] if text else '') and head.values[10] == drawing['FontName']
            and angle.kind == 'number' and not angle.unit and _number_equals(angle.value, drawing['TextAngle'])
            and len(rows) == len(text) and all(row.kind == 'TextLine' and not row.children() and row.values == (value,)
                                              for row, value in zip(rows, text, strict=True)))


def pcb_explicit_marking_defaults(before, after, left, right, accepted, *, load_asc=None):
    """Verify a retained caption and the ASC fields saved together with its flag."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = {}
    for path in right.keys() - left.keys():
        if right[path] == _PCB_DISABLED and (match := _EXPLICIT_MARKING_FLAG.fullmatch(path)):
            candidates[path.removesuffix('/MarkingGenerated')] = match['placement']
    if not candidates:
        return {}
    blocked = set()
    projected = defaultdict(dict)
    for path in (left.keys() | right.keys()) - accepted.keys():
        original, saved = left.get(path), right.get(path)
        if path.endswith('/MarkingGenerated') or original == saved:
            continue
        prefix, marker, suffix = path.partition('/Shapes[1]/')
        drawing, _, field = suffix.partition('/')
        if not marker or (shape := prefix+marker+drawing) not in candidates:
            continue
        if load_asc is not None and field == 'FontMono' and original == _PCB_DISABLED and saved is None:
            projected[shape][path] = ASC_PLACED_DRAWING_PROPORTIONAL_FONT
            continue
        if (field == 'TextAngle' and original and saved and original[:2] == saved[:2] == ('number', 'radians')
                and _stored_number(saved[2], original[2])):
            projected[shape][path] = _EXPLICIT_ANGLE_GRID if load_asc is not None else _DIP_EXPLICIT_ANGLE_GRID
            continue
        blocked.add(shape)
    rules = {}
    drawing_tables = {}
    for shape in candidates.keys() - blocked:
        owner = candidates[shape]
        if any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in (*_PLACEMENT, 'Pattern[1]/Name')):
            continue
        old, new = before.select(shape), after.select(shape)
        if (len(old) != 1 or len(new) != 1 or old[0]['Type'] != 7 or not old[0].get('Enabled', True)
                or _label_key(old[0]) != _label_key(new[0])):
            continue
        if load_asc is not None:
            if owner not in drawing_tables:
                scope = load_asc().select(owner)
                pattern = new[0].parent.parent
                component = pattern.parent
                matches = len(scope) == 1 and asc_placement_frame(scope[0], component, pattern) is not None
                drawing_tables[owner] = asc_live_placed_drawings(scope[0]) if matches else ()
            table = drawing_tables[owner]
            if new[0].ordinal >= len(table):
                continue
            raw = table[new[0].ordinal]
            if not asc_saved_caption(raw, new[0]):
                continue
            if shape+'/FontMono' in projected[shape] and any(field.kind == 'FontMono' for field in raw[1]):
                continue
        rules.update(projected[shape])
        rules[shape+'/MarkingGenerated'] = _EXPLICIT_DEFAULT_RULE
    return rules


def omitted_pcb_marking_paths(left, right):
    """Find generated flags removed or replaced at placed drawing positions."""
    owners = set()
    for path, fact in left.items():
        if fact == ('boolean', '', True) and path.endswith(']/MarkingGenerated') and right.get(path) != fact:
            placement, marker, drawing = path.partition('/Pattern[1]/Shapes[1]/Shape[')
            if marker and '/' not in drawing.removesuffix('/MarkingGenerated') and _OWNER.fullmatch(placement):
                owners.add(placement)
    return owners


def _marking_font_matches(row, drawn):
    return (all(row.get(field, False if field == 'FontMono' else None) == drawn[field]
                for field in ('FontName', 'VectorFont', 'FontMono'))
            and all(_stored_number(row.get(field), drawn[field]) for field in ('FontSize', 'FontScale', 'FontWidth')))


def _marking_text_matches(row, drawn):
    lines, points = row.select('TextLine/pt'), row.select('Points_New/pt')
    return (len(points) == 1 and len(lines) == 1 and lines[0]['Text'] == drawn['Text']
            and _marking_font_matches(row, drawn)
            and all(row.get(field) == drawn[field] for field in ('TextHorz', 'TextVert'))
            and _stored_number(row.get('TextAngle'), drawn['TextAngle']))


def _empty_generated_marking_matches(row, drawn):
    lines = row.select('TextLine/pt')
    return (row['Group'] == -1 and len(lines) == 1 and lines[0]['Text'] == drawn['Text'] == ''
            and len(row.select('Points_New/pt')) == 1 and _marking_font_matches(row, drawn)
            and can_compact_caption(row))


def _marking_matches_preview(row, drawn, target_origin, preview_origin):
    if not _marking_text_matches(row, drawn):
        return False
    # Compare the four-place stored anchor in the target row's local frame.
    point = row.one('Points_New/pt')
    return all(_stored_number(point[axis], math.fsum((drawn[axis], first, -last)))
               for axis, first, last in zip('XY', target_origin, preview_origin, strict=True))


def pcb_xml_reconstructed_markings(after, placements, font_layout, *, version=None):
    """Verify removed rows against the native calculation on the reopened PCB."""
    if not placements or not hasattr(after, '_comparison_pcb_markings'):
        return {}
    try:
        preview = after._comparison_pcb_markings(list(placements), font_layout, Format.dip, version or 0)
    except (*PROCESSING_ERRORS, OverflowError):
        # A board can be writable in XML even when its geometry cannot be
        # projected into DIP. Keep its missing captions in review.
        return {}
    verified = {}
    for owner, (old_origin, new_origin, originals, omitted, groups) in placements.items():
        roles = Counter(_label_key(row) for row in originals if row['Type'] == 7)
        verified_group_members = set()
        for row in omitted:
            role = _label_key(row)
            if roles[role] != 1 or not _calculated_shape(row, compare_group=False) or row.get('Index') != row.ordinal:
                continue
            measured = preview.get((owner, role[1], role[2]))
            if measured is None:
                continue
            if _empty_generated_marking_matches(row, measured):
                verified[row.path] = EMPTY_GENERATED_MARKING
            elif _marking_matches_preview(row, measured, old_origin, new_origin):
                group = row['Group']
                verified[row.path] = OMITTED if group == -1 else None
                if group in groups and can_compact_caption(row):
                    verified_group_members.add(row.path)
        for members in groups.values():
            if members <= verified_group_members:
                rule = 'placement-group-normalization' if len(members) == 1 else GENERATED_MARKING_GROUPS
                verified.update(dict.fromkeys(members, rule))
    return verified


def pcb_xml_reconstructed_marking_facts(left, right, verified, *, rule=OMITTED):
    rules = {}
    for path in left.keys() - right.keys():
        owner, marker, relative = path.partition('/Shapes[1]/')
        if marker:
            slot, _, field = relative.partition('/')
            drawing = owner+marker+slot
            if field in _PROPERTIES and drawing in verified:
                reason = verified[drawing]
                accepted = reason if field == 'Group' or reason == EMPTY_GENERATED_MARKING else rule
                if accepted is not None:
                    rules[path] = accepted
    return rules


def pcb_xml_retained_reference_markings(source, reference, actual, left, right, font_layout):
    """Prove that a reference-only text row is a reconstructed source caption."""
    owners = set()
    for path in left.keys() - right.keys():
        if left[path] == ('integer', '', 7) and path.endswith(']/Type'):
            owner, _, suffix = path.partition('/Pattern[1]/Shapes[1]/Shape[')
            if suffix and _OWNER.fullmatch(owner):
                owners.add(owner)
    candidates = {}
    for owner in sorted(owners):
        matches = [doc.select(owner) for doc in (source, reference, actual)]
        if any(len(rows) != 1 for rows in matches):
            continue
        original, earlier, written = (rows[0] for rows in matches)
        if (not original['RefDes'] or any(original.get(field) != earlier.get(field) or original.get(field) != written.get(field)
                for field in ('RefDes', 'HiddenId', *_SIDE_FLAGS))):
            continue
        footprints = [row.one('Pattern') for row in (original, earlier, written)]
        if any(pat['Name'] != footprints[0]['Name'] or pat['Type'] != footprints[0]['Type'] for pat in footprints[1:]):
            continue
        source_rows, old_rows, saved_rows = (pat.select('Shapes/Shape') for pat in footprints)
        retained = [row for row in source_rows if row['Type'] != 7 or not row.get('MarkingGenerated', False)]
        if not (len(retained) == len(saved_rows) < len(old_rows)
                and list(map(_label_key, retained)) == list(map(_label_key, saved_rows))
                == list(map(_label_key, old_rows[:len(saved_rows)]))):
            continue
        roles = Counter(_label_key(row) for row in old_rows if row['Type'] == 7)
        generated = defaultdict(list)
        for row in source_rows:
            if row['Type'] == 7:
                generated[_label_key(row)].append(row)
        pairs = []
        for row in old_rows[len(saved_rows):]:
            role = _label_key(row)
            originals = generated[role]
            if (roles[role] == len(originals) == 1 and not row.has('MarkingGenerated')
                    and row.get('Index') == row.ordinal and _calculated_shape(row, serialized=True)
                    and can_compact_caption(row)):
                first, = originals
                if _calculated_shape(first, compare_group=False) and can_compact_caption(first):
                    pairs.append((first, row))
        if pairs:
            origins = [tuple(pat['Origin'+axis] for axis in 'XY') for pat in footprints]
            candidates[owner] = pairs, origins
    if not candidates or not hasattr(actual, '_comparison_pcb_markings'):
        return {}
    try:
        preview = actual._comparison_pcb_markings(list(candidates), font_layout)
    except (*PROCESSING_ERRORS, OverflowError):
        return {}
    verified = {}
    for owner, (pairs, (source_origin, reference_origin, actual_origin)) in candidates.items():
        for first, row in pairs:
            measured = preview.get((owner, row['Layer'], row['TextShow']))
            if (measured is not None and _marking_matches_preview(first, measured, source_origin, actual_origin)
                    and _marking_matches_preview(row, measured, reference_origin, actual_origin)):
                verified[row.path] = row.one('TextLine/pt')['Text']
    return verified


def can_compact_caption(row):
    """Check every stored field and link before removing a caption from a comparison copy."""
    owner = row.path
    for record in row.walk(include_self=True):
        relative = record.path.removeprefix(owner).lstrip('/')
        prefix = relative + '/' if relative else ''
        if (record.incoming() or prefix+'@record' not in _PROPERTIES
                or any(prefix+name not in _PROPERTIES for name in record.field_names())):
            return False
    return True
