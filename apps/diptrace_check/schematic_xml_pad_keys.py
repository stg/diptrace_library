"""Verify first-save schematic pad geometry and selectors in DCHXML."""

from collections import defaultdict
import math
import re

from diptracelib import Record
from diptracelib.common.measurements import LengthUnits

from .acceptance import (
    _DCHXML_CACHED_CONTOUR, _DCHXML_CACHED_OWNER, _DCHXML_FOOTPRINT_OWNER, _DCHXML_INACTIVE_CONTOUR,
    _DCHXML_PAD_DECIMAL_PLACES,
    _DCHXML_PAD_KEY, _SYMBOL_PAD, _added_contours, _dchxml_cached_patterns, _dchxml_placed_patterns, _pad_positions,
    _exact_xml_length, _retained_contour_syntax, _verified_inactive_contour,
    _xml_attribute, _xml_contents, _xml_footprint_pad_users, _xml_key, _xml_local_selector_changes, _xml_measured_rounding,
    _xml_numbered_pad_keys, _xml_pad_styles, _xml_records, _xml_symbol_pad_users, _xml_wire_pair,
    SCHEMATIC_INACTIVE_PAD_ASSIGNMENT, UNAVAILABLE_PAD_KEY, unavailable_pin_key,
)
from .schematic_drawing_defaults import _empty_boundary
from .comparison import compare_omitted_members, model_changes
from .schematic_xml_footprint_frames import footprint_wire_coordinate_matches
from .xml_style_keys import _style_users
from .project_xml_inactive_members import (
    NOTICE as INACTIVE_SYMBOL_NOTICE, SCHEMATIC_XML_CACHED_PIN_DELAY_DEFAULT,
    _ZERO_PIN_DELAY, _wire_cached_zero_delay, _wire_pins_match,
)


_FRAME_FIELDS = ('Name', 'Type', 'PatternOrientation')
_SYMBOL_FIELDS = ('Name', 'RefDes', 'PartName', 'Type', 'PartType')
_PAD_IDENTITY = ('StringNumber', 'Name', 'SurfacePad', 'Sided', 'PadShape_New', 'PadAngle')
_BOUNDARY_DEFAULTS = {'Number_New': (0, -1), 'Group': (0, -1), 'Standard': (False, True), 'PadAngle': (math.pi / 2, 0.),
                      'PadWidth_New': (0., -1.), 'PadHeight_New': (0., -1.), 'PadHole': (0., -1.), 'PadHoleH': (0., -1.),
                      'CustomSwell_New': (0., -1000.), 'CustomShrink_New': (0., -1000.),
                      'PadMask_Percent': (0., 50.), 'PadMask_EdgeGap': (0., .9),
                      'PadMask_SegmentGap': (0., .6), 'PadMask_SegmentSide': (0., 3.)}
_STYLE_LENGTHS = {'PadHole': ('Hole', 1), 'PadHoleH': ('HoleH', 1)}
_STACK_LENGTHS = {'PadWidth_New': ('Width', 1), 'PadHeight_New': ('Height', 1),
                  'PadShape_X': ('XOff', 1), 'PadShape_Y': ('YOff', -1)}
_CONTOUR = re.compile(r'PadPoints_New\[1\]/pt\[(\d+)\]/([XY])')
_LENGTH = ('number', 'shared length')
_BOUNDARY = 'dchxml-empty-pad-boundary-defaults'
_UNITS = 'dchxml-pad-display-units'
_FRAME = 'dchxml-pad-origin-frame'
_TERMINAL_UNITS = 'dchxml-pad-terminal-size-units'
_TERMINAL_OFFSET_UNITS = 'dchxml-pad-terminal-offset-units'
_TERMINAL_SHAPES = {0: 'Ellipse', 1: 'Obround', 2: 'Rectangle', 3: 'Polygon', 4: 'D-shape'}
_CACHED_PIN = re.compile(rf'(?P<definition>{_DCHXML_CACHED_OWNER})/Part\[1\]/Pins\[1\]/Pin\[\d+\]')
_REMOVED_CACHED_PAD = re.compile(rf'(?P<definition>{_DCHXML_CACHED_OWNER})/Pattern\[1\]/Pads\[1\]/Pad\[\d+\]/@record')
_CACHED_PAD_ID = re.compile(rf'(?P<definition>{_DCHXML_CACHED_OWNER})/Pattern\[1\]/Pads\[1\]/Pad\[\d+\]/Id')
_REFERENCE_PAD = re.compile(rf'{_DCHXML_FOOTPRINT_OWNER}/Pads\[1\]/Pad\[\d+\](?:/.*)?')
_COMPACTED_PAD_TARGET = 'dchxml-compacted-cache-pad-target'
_INTERNAL_PAD_SELECTORS = (('Pad1', 'X'), ('Pad2', 'Y'))
INACTIVE_CACHED_PAD_NOTICE = 'inactive-cached-pad'
PAD_STANDARD_STYLE_NOTICE = 'pad-standard-style'
_OMITTED_CACHED_PAD = 'dchxml-omitted-inactive-cache-pads'


def dchxml_unavailable_pin_keys(before, after, owners, *, load_wire, verified_labels=()):
    """Verify that reported cached pins still have no pad in the written footprint."""
    if not owners or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = {}
    for path in owners:
        if match := _CACHED_PIN.fullmatch(path):
            candidates[match['definition']] = (int(match['slot'])-1, int(match['variant'])-1)
    if not candidates:
        return {}
    tree = load_wire()
    components = tree.select('/Source/Library/Components/Component')
    rules = {}
    for definition, (_, pattern) in _dchxml_cached_patterns(tree, candidates).items():
        slot, variant = candidates[definition]
        path = definition+'/Part[1]'
        first, last = (doc.select(path) for doc in (before, after))
        if (len(first) != 1 or len(last) != 1 or first[0]['PartType'] != 0
                or any(first[0][field] != last[0][field] for field in _SYMBOL_FIELDS)):
            continue
        table = definition+'/Pattern[1]/Pads[1]'
        source, saved = (_pad_positions(doc, table) for doc in (before, after))
        live = tuple(_xml_key(pad, 'Id') for pad in pattern.select('Pads/Pad'))
        if (not live or source is None or len(source) != len(live)
                or saved != live or live != tuple(range(1, len(live)+1))):
            continue
        raw = components[slot].children('Part')[variant].select('Pins/Pin')
        pins, reopens = (part[0].select('Pins/Pin') for part in (first, last))
        if not _wire_pins_match(raw, pins, reopens, verified_labels=verified_labels):
            continue
        keys, original_keys = defaultdict(set), defaultdict(set)
        changed = []
        for wire, old, new in zip(raw, pins, reopens, strict=True):
            a, b = unavailable_pin_key(old), unavailable_pin_key(new)
            if a is not None:
                keys[a].add(b)
            if b is not None:
                original_keys[b].add(a)
            if (old.path in owners and a in live and a not in source
                    and b is not None and b > len(live) and _xml_key(wire, 'PadId') == b):
                changed.append((old.path, a, b))
        for owner, a, b in changed:
            if keys[a] == {b} and original_keys[b] == {a}:
                rules[owner+'/Pad'] = rules[owner+'/Number'] = UNAVAILABLE_PAD_KEY
    return rules


def _wire_number(row, field):
    token = _xml_attribute(row, field) if row is not None else None
    if token is not None and token.arguments[0].kind == 'number' and not token.arguments[0].unit:
        return float(token.values[0])
    return None


def _pad_geometry_rule(field, first, last, wire, style, original, saved, raw_origin, scale):
    if first is None or last is None or first[:2] != _LENGTH or last[:2] != _LENGTH:
        return None
    a, b = first[2], last[2]
    units = scale.from_shared(a)
    unit_projection = scale.to_shared(units) == b and scale.from_shared(b) == units

    if field in ('X', 'Y'):
        origin = 'Origin' + field
        if footprint_wire_coordinate_matches(a, b, original[origin], saved[origin], wire, raw_origin, scale, field):
            return _UNITS if unit_projection else _FRAME
        return None

    if not unit_projection:
        return None

    stack = style.child('MainStack') if style is not None else None
    if field in _STYLE_LENGTHS:
        attribute, sign = _STYLE_LENGTHS[field]
        return _UNITS if _wire_number(style, attribute) == sign*units else None
    if field in _STACK_LENGTHS:
        attribute, sign = _STACK_LENGTHS[field]
        return _UNITS if _wire_number(stack, attribute) == sign*units else None
    if stack is not None and (vertex := _CONTOUR.fullmatch(field)) is not None:
        points = stack.child('Points')
        vertices = points.children() if points is not None else ()
        index, axis = int(vertex[1])-1, vertex[2]
        if 0 <= index < len(vertices) and vertices[index].kind in ('Point', 'Item'):
            if _wire_number(vertices[index], axis) == (-units if axis == 'Y' else units):
                return _UNITS
    return None


def _same_pad(first, last, wire):
    return (all(first.get(field) == last.get(field) for field in _PAD_IDENTITY)
            and _xml_key(wire, 'Id') == last.get('Id')
            and wire.scalar('Number', '') == last['StringNumber']
            and wire.scalar('Note', '') == last['Name'])


def _saved_terminal_geometry(first, last, style, paths, units):
    candidates = {path for path, field in paths if field.startswith('PadTerminal[')
                  and field.endswith(('/X', '/Y', '/ShapeWidth', '/ShapeHeight'))}
    if style is None or not candidates:
        return {}
    old, saved = (pad.children('PadTerminal') for pad in (first, last))
    written = _xml_records(style, 'Terminals', 'Terminal')
    if not len(old) == len(saved) == len(written):
        return {}
    rules = {}
    for a, b, raw in zip(old, saved, written, strict=True):
        kind = a['Type']
        corner = 0. if raw.child('Corner') is None else _wire_number(raw, 'Corner')
        if (kind not in _TERMINAL_SHAPES or _xml_key(raw, 'Shape') != _TERMINAL_SHAPES[kind] or b['Type'] != kind
                or not a['Angle'] == b['Angle'] == _wire_number(raw, 'Angle')
                or not a['ShapeCorner'] == b['ShapeCorner'] == corner
                or not all(_exact_xml_length(_xml_attribute(raw, axis), a[axis], b[axis], units, sign)
                           for axis, sign in (('X', 1), ('Y', -1)))):
            continue
        for axis in ('X', 'Y'):
            path = b.path+'/'+axis
            if path in candidates:
                rules[path] = _TERMINAL_OFFSET_UNITS
        for field, attr in (('ShapeWidth', 'Width'), ('ShapeHeight', 'Height')):
            path = b.path+'/'+field
            if (path in candidates and a[field] > 0 and b[field] > 0
                    and _exact_xml_length(_xml_attribute(raw, attr), a[field], b[field], units)):
                rules[path] = _TERMINAL_UNITS
    return rules


def _compacted_pads(before, after, wire, scale):
    earlier, saved = (row.select('Pads/Pad') for row in (before, after))
    retained = [pad for pad in earlier[1:-1] if pad['Number_New'] >= 0]
    written = wire.select('Pads/Pad')
    if (len(saved) >= len(earlier) or len(saved) != len(retained)+2 or len(written) != len(retained)
            or not retained or any(before[field] != after[field] for field in _FRAME_FIELDS)
            or wire.scalar('Name') != after['Name']):
        return {}
    # A pad's number and position distinguish it from other retained pads in
    # the same footprint, even when some use the same terminal label.
    anchors = set()
    origin = wire.child('Origin')
    targets = {}
    for index, (first, last, raw) in enumerate(zip(retained, saved[1:-1], written, strict=True), 1):
        anchor = (first['StringNumber'], first['Name'], _wire_number(raw, 'X'), _wire_number(raw, 'Y'))
        if (anchor in anchors or not _same_pad(first, last, raw) or last.get('Id') != index
                or not all(footprint_wire_coordinate_matches(first[axis], last[axis], before['Origin'+axis],
                           after['Origin'+axis], raw, origin, scale, axis) for axis in 'XY')):
            return {}
        anchors.add(anchor)
        targets[first.path] = last
    return targets


def _compacted_pad_drill_units(before, targets, wire, styles, scale):
    rules = {}
    drill_types = ('Round', 'Obround')
    for (path, saved), raw in zip(targets.items(), wire.select('Pads/Pad'), strict=True):
        original = before.one(path)
        style = styles.get(_xml_key(raw, 'Style'))
        drill = original['PadHoleType']
        if (style is None or original['SurfacePad'] or saved['PadHoleType'] != drill
                or not 0 <= drill < len(drill_types) or _xml_key(style, 'Type') != 'Through'
                or _xml_key(style, 'HoleType') != drill_types[drill]):
            continue
        for field, (attribute, sign) in _STYLE_LENGTHS.items():
            a, b = original[field], saved[field]
            if a != b and a > 0 and b > 0 and _exact_xml_length(_xml_attribute(style, attribute), a, b, scale, sign):
                rules[saved.path+'/'+field] = _UNITS
    return rules


def compacted_pad_source_path(path, origins):
    """Translate a reported pad field or reference target to its input path."""
    at = path.find('/Pads[1]/Pad[')
    if at < 0:
        return path
    end = path.find(']', at + len('/Pads[1]/Pad[')) + 1
    if end == 0:
        return path
    pad = path[:end]
    return origins.get(pad, pad) + path[end:]


def reference_compacted_pad_sources(written, left, right, input_delta, *, authored, actual, cached_aligned):
    """Compare the reference to the original live pad after a verified omission."""
    native, saved = input_delta
    shorter = {match['placement'] for path in native.keys() - saved.keys()
               if path.endswith('/@record') and (match := _REFERENCE_PAD.fullmatch(path)) is not None}
    if not shorter:
        return input_delta, {}
    candidates = {match['placement'] for path in left.keys() | right.keys()
                  if (match := _REFERENCE_PAD.fullmatch(path)) is not None and match['placement'] in shorter}
    display = written.metadata.get('units')
    if not candidates or display not in ('mm', 'mil', 'inch'):
        return input_delta, {}
    scale = LengthUnits(display)
    footprints = _dchxml_placed_patterns(written, candidates)
    if cached_aligned:
        footprints.update(_dchxml_cached_patterns(written, candidates - footprints.keys()))
    origins, omitted = {}, []
    for owner, (_, wire) in footprints.items():
        path = owner+'/Pattern[1]'
        old, new = (doc.select(path) for doc in (authored, actual))
        if len(old) != 1 or len(new) != 1 or _xml_key(wire.parent.parent, 'Units') != display:
            continue
        parts = tuple(row.parent if row.parent.type == 'Part' else row.parent.one('Part')
                      for row in (old[0], new[0]))
        if any(parts[0][field] != parts[1][field] for field in _SYMBOL_FIELDS):
            continue
        targets = _compacted_pads(old[0], new[0], wire, scale)
        if not targets:
            continue
        removed = [pad for pad in old[0].select('Pads/Pad')[1:-1] if pad.path not in targets]
        if any(pad.incoming() for pad in removed):
            continue
        moved = {pad.path: source for source, pad in targets.items() if source != pad.path}
        if moved:
            origins.update(moved)
            omitted.extend(pad.path for pad in removed)
    if not origins:
        return input_delta, {}

    projected = authored.clone()
    for pad in [projected.one(path) for path in omitted]:
        pad.erase()
    true_native, true_saved = model_changes(projected, actual)
    source, output = native.copy(), saved.copy()
    for path in left.keys() | right.keys():
        if compacted_pad_source_path(path, origins) == path:
            continue
        source.pop(path, None)
        output.pop(path, None)
        if path in true_native:
            source[path] = true_native[path]
        if path in true_saved:
            output[path] = true_saved[path]
    return (source, output), origins


def _legacy_pad_coordinate(before, after, axis, places=4):
    first, last = (_xml_attribute(row, axis) for row in (before, after))
    if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit for token in (first, last)):
        return False
    return first.values == last.values or _xml_measured_rounding(first, last, places, include_zero=True)


def _reference_pad_roster(first, last, scale, *, unchanged=False):
    places = _DCHXML_PAD_DECIMAL_PLACES.get(scale.units, 4)

    def rounded_axis(a, b, old_origin, new_origin, axis):
        return (_legacy_pad_coordinate(a, b, axis, places)
                and _legacy_pad_coordinate(old_origin, new_origin, axis, places))

    if any(_xml_key(first, field) != _xml_key(last, field) for field in ('Type', 'Orientation')):
        return None
    old_origin, new_origin = (row.child('Origin') for row in (first, last))
    if None in (old_origin, new_origin) or not all(_legacy_pad_coordinate(old_origin, new_origin, a, places) for a in 'XY'):
        return None
    pads = tuple(_xml_records(row, 'Pads', 'Pad') for row in (first, last))
    keys = _xml_numbered_pad_keys(*pads, compact=True, match_unchanged=unchanged,
                                 anchor_units=(scale, scale), grid_axis=rounded_axis)
    attrs = ('Id', 'Style', 'X', 'Y')
    if keys is None or any(_xml_contents(a, attrs) != _xml_contents(b, attrs)
                           or not all(_legacy_pad_coordinate(a, b, axis, places) for axis in 'XY')
                           for a, b in zip(*pads, strict=True)):
        return None
    return pads, keys


def _legacy_cached_pad_selectors(before, after, old_keys, new_keys):
    if before.keys() != after.keys():
        return None
    for path, (old, selectors) in before.items():
        new, _ = after[path]
        if old.kind != new.kind:
            return None
        if old.kind == 'Pin':
            fields = ('Id', 'Type', 'ElectricType', 'Orientation')
            if old.scalar('Name') != new.scalar('Name') or any(_xml_key(old, f) != _xml_key(new, f) for f in fields):
                return None
        elif any(_xml_key(old, f) not in (None, -1, 0) for f in selectors):
            if _xml_contents(old, selectors) != _xml_contents(new, selectors):
                return None
    return _xml_local_selector_changes(before, after, old_keys, new_keys, pair_paths=True)


def _reference_internal_link_keys(before, after, original, saved, targets, positions):
    earlier, written = map(_wire_internal_links, (before, after))
    connections = saved.select('InternalConnections/IntCon')
    if earlier is None or written is None or not len(earlier) == len(written) == len(connections):
        return {}
    verified = {}
    _compacted_internal_links(original, saved, after, targets, verified, {})
    fields = tuple(field for _, field in _INTERNAL_PAD_SELECTORS)
    rules = {}
    for a, b, connection in zip(earlier, written, connections, strict=True):
        if all(connection.path+'/'+field in verified for field in fields):
            proof = _xml_local_selector_changes({a.path: (a, fields)}, {a.path: (b, fields)}, *positions,
                                               rule=_COMPACTED_PAD_TARGET, pair_paths=True)
            if proof is not None:
                rules.update(proof)
    return rules


def reference_compacted_cached_pad_keys(before, after, left, right, *, authored, actual):
    """Verify sparse cached XML pad keys against the compacted native footprint."""
    display = before.metadata.get('units')
    if display not in ('mm', 'mil') or any(
            (tree.metadata.get('source_version'), tree.metadata.get('units')) != ('4.3.0.5', display)
            for tree in (before, after)):
        return {}, {}
    candidates = {match['definition'] for path in left.keys() & right.keys()
                  if (match := _CACHED_PAD_ID.fullmatch(path)) is not None}
    if not candidates:
        return {}, {}
    old, new = (_dchxml_cached_patterns(tree, candidates) for tree in (before, after))
    pairs = [(owner, old[owner][1], new[owner][1]) for owner in old.keys() & new.keys()
             if old[owner][0] == new[owner][0]]
    if not pairs:
        return {}, {}
    components = tuple(tree.select('/Source/Library/Components/Component') for tree in (before, after))
    users = (tuple(_xml_symbol_pad_users(tree, {_xml_key(pair[index], 'PatternStyle') for pair in pairs})
                   for index, tree in enumerate((before, after), 1)) if display == 'mm' else ())
    scale = LengthUnits(display)
    model, syntax = {}, {}

    for owner, first, last in pairs:
        pattern = owner+'/Pattern[1]'
        native, saved = (doc.select(pattern) for doc in (authored, actual))
        if len(native) != 1 or len(saved) != 1:
            continue
        targets = _compacted_pads(native[0], saved[0], last, scale)
        if not targets:
            continue
        if (roster := _reference_pad_roster(first, last, scale)) is None:
            continue
        (old_pads, new_pads), keys = roster
        positions = tuple({key: index for index, key in enumerate(side)} for side in keys)
        match = re.fullmatch(_DCHXML_CACHED_OWNER, owner)
        slot, unit = int(match['slot'])-1, int(match['variant'])-1
        parts = (rows[slot].children('Part')[unit] for rows in components)
        syntax.update(_reference_internal_link_keys(*parts, native[0], saved[0], targets, positions))
        if not users:
            continue
        symbols = tuple(group[_xml_key(row, 'PatternStyle')] for group, row in zip(users, (first, last), strict=True))
        footprint = tuple(_xml_footprint_pad_users(row, relative=True, terminal_owner_keys=True) for row in (first, last))
        symbol_rules = _legacy_cached_pad_selectors(*symbols, *positions)
        footprint_rules = _legacy_cached_pad_selectors(*footprint, *positions)
        if symbol_rules is None or footprint_rules is None:
            continue
        syntax.update(symbol_rules | footprint_rules)
        for index, (a, b) in enumerate(zip(old_pads, new_pads, strict=True), 2):
            old_id, new_id = (_xml_attribute(row, 'Id') for row in (a, b))
            if old_id.values == new_id.values:
                continue
            syntax[_xml_wire_pair(old_id.path+'/@0', new_id.path+'/@0')] = _DCHXML_PAD_KEY
            path = f'{pattern}/Pads[1]/Pad[{index}]/Id'
            if left.get(path) == ('integer', '', old_id.values[0]) and right.get(path) == ('integer', '', new_id.values[0]):
                model[path] = _DCHXML_PAD_KEY
    return model, syntax


def reference_compacted_cached_contours(before, after, left, right, *, authored, actual):
    """Follow a retained pad outline across compacted native and XML rosters."""
    scope = '/Source/Library/Library'
    profile = before.metadata.get('source_version'), before.metadata.get('units')
    if profile[0] != '4.3.0.5' or profile[1] is None or (
            after.metadata.get('source_version'), after.metadata.get('units')) != profile:
        return {}, {}, {}
    contours = _added_contours(_DCHXML_CACHED_CONTOUR, left, right, ({}, {}))
    tables = defaultdict(dict)
    for path, (match, facts) in contours.items():
        if match['pad'] is not None:
            tables[match['placement']][match['owner']] = path, facts
    if not tables:
        return {}, {}, {}
    scale = LengthUnits(profile[1])
    old, new = (_dchxml_cached_patterns(tree, tables) for tree in (before, after))
    styles = tuple(_xml_pad_styles(tree, scope) for tree in (before, after))
    model, origins, wire_proofs = {}, {}, {}
    for owner in tables.keys() & old.keys() & new.keys():
        first_id, first = old[owner]
        last_id, last = new[owner]
        if first_id != last_id or any(_xml_key(p.parent.parent, 'Units') != scale.units for p in (first, last)):
            continue
        native, saved = (doc.select(owner+'/Pattern[1]') for doc in (authored, actual))
        if len(native) != 1 or len(saved) != 1 or not (targets := _compacted_pads(native[0], saved[0], last, scale)):
            continue
        if (roster := _reference_pad_roster(first, last, scale, unchanged=True)) is None:
            continue
        pads, _ = roster
        for (original, retained), a, b in zip(targets.items(), *pads, strict=True):
            if retained.path not in tables[owner]:
                continue
            table, facts = tables[owner][retained.path]
            pad = authored.one(original)
            source = {}
            if (points := pad.child('PadPoints_New')) is not None:
                source[table+'/@record'] = ('record', '', 'Points')
                for index, point in enumerate(points.children('pt'), 1):
                    path = f'{table}/pt[{index}]'
                    source[path+'/@record'] = ('record', '', 'Point')
                    source.update((path+'/'+axis, (*_LENGTH, point[axis])) for axis in 'XY')
            for path in facts:
                origins[path] = original + path[len(retained.path):], source.get(path)

            keys = tuple(_xml_key(row, 'Style') for row in (a, b))
            first_style, last_style = (catalogue.get(key) for catalogue, key in zip(styles, keys, strict=True))
            if (first_style is None or last_style is None or any(
                    _xml_key(first_style, field) != _xml_key(last_style, field) for field in ('Type', 'Side'))):
                continue
            old_stack, new_stack = (style.child('MainStack') for style in (first_style, last_style))
            if (old_stack is None or new_stack is None or
                    _xml_contents(old_stack) != _xml_contents(new_stack, omit_elements=('Points',))
                    or source.keys() != facts.keys()):
                continue
            points = _verified_inactive_contour(first_style, last_style, table, facts, (source, facts), scale,
                                                shapes=('Ellipse', 'Obround', 'Rectangle'))
            if points is None:
                continue
            model.update(dict.fromkeys(facts, _DCHXML_INACTIVE_CONTOUR))
            entry = wire_proofs.setdefault(keys, (first_style, last_style, points, set(), set()))
            entry[3].add(a.one('Style').path)
            entry[4].add(b.one('Style').path)
    syntax = {}
    if wire_proofs:
        users = tuple(_style_users(tree, scope) for tree in (before, after))
        for (a, b), (first, last, points, old_uses, new_uses) in wire_proofs.items():
            if (old_uses, new_uses) == (users[0][a], users[1][b]):
                syntax.update(_retained_contour_syntax(first, last, points, _DCHXML_INACTIVE_CONTOUR, paired=True))
    return model, syntax, origins


def _pad_target_fact(pad):
    footprint = pad.parent.parent
    position = tuple(pad[axis]-footprint['Origin'+axis] for axis in 'XY')
    return ('reference-target', 'shared length', {'number': pad['StringNumber'], 'name': pad['Name'],
                                                  'position': position})


def _wire_internal_links(part):
    tables = part.children('InternalConnections')
    if not tables:
        return ()
    if len(tables) != 1 or tables[0].arguments:
        return None
    rows = tables[0].children()
    if any(row.kind != 'IntCon' or any(type(_xml_key(row, field)) is not int
                                      for _, field in _INTERNAL_PAD_SELECTORS) for row in rows):
        return None
    return rows


def _compacted_internal_links(before, after, wire, targets, rules, changes):
    """Verify both ends of each retained internal connection."""
    earlier, saved = (pattern.select('InternalConnections/IntCon') for pattern in (before, after))
    written = _wire_internal_links(wire)
    if written is None or not len(earlier) == len(saved) == len(written):
        return
    for first, last, row in zip(earlier, saved, written, strict=True):
        endpoints = []
        for role, key in _INTERNAL_PAD_SELECTORS:
            original, reopened = (connection.target(role) for connection in (first, last))
            expected = targets.get(original.path) if original is not None else None
            path = last.path+'/'+role
            if (original is not None and reopened is not None and reopened.path == original.path
                    and reopened != expected):
                changes[path+'/@target'] = _pad_target_fact(original), _pad_target_fact(reopened)
            if expected is None:
                continue
            selector = _xml_key(row, key)
            if selector != expected['Id']:
                changes[path+'/@saved-key'] = ('pad-key', '', expected['Id']), ('pad-key', '', selector)
            if reopened == expected and selector == expected['Id']:
                endpoints.extend((path, last.path+'/'+key))
        if len(endpoints) == 2*len(_INTERNAL_PAD_SELECTORS):
            rules.update(dict.fromkeys(endpoints, _COMPACTED_PAD_TARGET))


def _warned_cached_pad_omissions(before, after, left, right, tables, geometry):
    if not tables:
        return {}, {}, {}

    projected = before.clone()
    omitted = [projected.one(path) for original, retained in tables.values()
               for path in original if path not in retained]
    for pad in omitted:
        pad.erase()

    def pad_facts(delta):
        return tuple({path: fact for path, fact in side.items()
                      if path.partition('/Pads[1]/')[0]+'/Pads[1]' in tables} for side in delta)

    alignment = pad_facts(model_changes(projected, after))
    rules, changes = compare_omitted_members(left, right, pad_facts(model_changes(before, projected)), alignment, geometry,
                                             omission_rule=_OMITTED_CACHED_PAD, compound_rule=_OMITTED_CACHED_PAD)
    earlier, saved = alignment
    origins = {f'{table}/Pad[{index}]': origin for table, (_, retained) in tables.items()
               for index, origin in enumerate(retained, 1)}
    paths = {}
    for path in earlier.keys() | saved.keys():
        owner, field = path.split('/Pads[1]/', 1)
        row, _, suffix = field.partition('/')
        current = owner+'/Pads[1]/'+row
        if (origin := origins.get(current)) is not None and origin != current and earlier.get(path) != saved.get(path):
            changes[path] = earlier.get(path), saved.get(path)
            paths[path] = origin+'/'+suffix
            if path in geometry:
                rules[path] = geometry[path]
            else:
                rules.pop(path, None)
    for path, (original, retained) in tables.items():
        order = path+'/@order'
        changes[order] = ('order', '', original), ('order', '', retained)
        rules[order] = _OMITTED_CACHED_PAD
    return rules, changes, paths


def _compacted_inactive_pin_bindings(pins, reopened, written, live_count, omitted, warned_pins, scale):
    """Follow an omitted pad's pin bindings to one reserved XML key."""
    if not warned_pins or not omitted:
        return
    bindings, users = defaultdict(list), defaultdict(set)
    for pin, saved, wire in zip(pins, reopened, written, strict=True):
        pad, key = pin.get('Pad'), _xml_key(wire, 'PadId')
        users[key].add(pin.path)
        if (isinstance(pad, Record) and pad.path in omitted
                and all(_exact_xml_length(_xml_attribute(wire, axis), pin[axis], saved[axis], scale, sign)
                        for axis, sign in (('X', 1), ('Y', -1), ('Length', 1)))):
            bindings[pad.path].append((pin, saved, pad, key))
    for selected in bindings.values():
        _, _, pad, key = selected[0]
        if (type(key) is not int or key <= live_count or any(
                pin.path not in warned_pins or raw_key != key or unavailable_pin_key(saved) != key
                for pin, saved, _, raw_key in selected)):
            continue
        links = pad.incoming()
        if (users[key] == {pin.path for pin, _, _, _ in selected} == {link.source.path for link in links}
                and all(link.name == 'Pad' for link in links)):
            yield from selected


def dchxml_compacted_cache_pads(before, after, left, right, notices, *, load_wire, verified_labels=()):
    """Verify omissions and follow the same physical pads through compaction."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}, {}, {}
    candidates = {}
    for path in left:
        if path.endswith('/@record') and path not in right and (match := _REMOVED_CACHED_PAD.fullmatch(path)):
            candidates[match['definition']] = (int(match['slot'])-1, int(match['variant'])-1)
    if not candidates:
        return {}, {}, {}
    tree = load_wire()
    if (display := tree.metadata.get('units')) is None:
        return {}, {}, {}
    scale = LengthUnits(display)
    components = tree.select('/Source/Library/Components/Component')
    rules, changes, paths = {}, {}, {}
    inactive_pins = notices.get(INACTIVE_SYMBOL_NOTICE, ())
    warned_pins = notices.get(SCHEMATIC_INACTIVE_PAD_ASSIGNMENT, ())
    warned_pads = notices.get(INACTIVE_CACHED_PAD_NOTICE, ())
    tables, geometry = {}, {}
    styles = None
    for definition, (_, wire) in _dchxml_cached_patterns(tree, candidates).items():
        if _xml_key(wire.parent.parent, 'Units') != display:
            continue
        first, last = (doc.select(definition) for doc in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        old, saved = (rows[0].one('Part') for rows in (first, last))
        if old['PartType'] != 0 or any(old[field] != saved[field] for field in _SYMBOL_FIELDS):
            continue
        original_pattern, saved_pattern = (rows[0].one('Pattern') for rows in (first, last))
        targets = _compacted_pads(original_pattern, saved_pattern, wire, scale)
        if not targets:
            continue
        slot, unit = candidates[definition]
        raw = components[slot].children('Part')[unit]
        if ((raw.scalar('Name', '') or '', raw.scalar('PartName', '') or '', _xml_key(raw, 'RefDes') or '')
                != (old['Name'], old['PartName'], old['RefDes'])):
            continue
        _compacted_internal_links(original_pattern, saved_pattern, raw, targets, rules, changes)
        omitted = set()
        if warned_pads:
            pads = first[0].select('Pattern/Pads/Pad')
            removed = [pad for pad in pads[1:-1] if pad.path not in targets]
            omitted = {pad.path for pad in removed if pad.path in warned_pads}
            if removed and len(omitted) == len(removed) and not any(pad.incoming() for pad in removed):
                original_order = tuple(pad.path for pad in pads)
                retained_order = (original_order[0], *targets, original_order[-1])
                tables[pads[0].parent.path] = original_order, retained_order
                if styles is None:
                    styles = _xml_pad_styles(tree, '/Source/Library/Library')
                geometry.update(_compacted_pad_drill_units(before, targets, wire, styles, scale))
                keys = {pad.path: pad.get('Id') for pad in pads if pad.path in targets}
                unique_keys = set(keys.values())
                if (unique_keys == {None} or (len(unique_keys) == len(keys)
                        and all(type(key) is int and key >= 0 for key in unique_keys))):
                    rules.update((target.path+'/Id', _DCHXML_PAD_KEY) for path, target in targets.items()
                                 if keys[path] != target['Id'])
        earlier, reopened = (row.select('Pins/Pin') for row in (old, saved))
        if any(pin.path not in inactive_pins or pin.incoming() for pin in earlier if not pin['Enabled']):
            continue
        retained = [pin for pin in earlier if pin['Enabled']]
        written = raw.select('Pins/Pin')
        pins_match = _wire_pins_match(written, retained, reopened)
        if omitted and warned_pins and (pins_match or verified_labels and _wire_pins_match(
                written, retained, reopened, verified_labels=verified_labels)):
            for pin, imported, pad, key in _compacted_inactive_pin_bindings(
                    retained, reopened, written, len(targets), omitted, warned_pins, scale):
                binding = imported.path+'/Pad'
                changes[binding] = ('reference', '', pad.path), ('unresolved', '', {'Index': ('integer', '', key)})
                paths[binding] = pin.path+'/Pad'
                rules[binding] = SCHEMATIC_INACTIVE_PAD_ASSIGNMENT
                old_number = pin['Number']
                if old_number != key and old_number in (pad.ordinal, pad.get('Id')):
                    number = imported.path+'/Number'
                    changes[number] = ('integer', '', old_number), ('integer', '', key)
                    paths[number] = pin.path+'/Number'
                    rules[number] = SCHEMATIC_INACTIVE_PAD_ASSIGNMENT
        if not pins_match:
            continue
        for pin, imported, row in zip(retained, reopened, written, strict=True):
            old_pad, new_pad = pin.get('Pad'), imported.get('Pad')
            if not isinstance(old_pad, Record) or (target := targets.get(old_pad.path)) is None:
                continue
            binding = imported.path+'/Pad'
            key = _xml_key(row, 'PadId')
            if key != target['Id']:
                changes[binding+'/@saved-key'] = ('pad-key', '', target['Id']), ('pad-key', '', key)
            if not isinstance(new_pad, Record):
                continue
            same_target = new_pad == target and key == target['Id']
            if old_pad.path != new_pad.path:
                changes[binding] = ('reference', '', old_pad.path), ('reference', '', new_pad.path)
                paths[binding] = pin.path+'/Pad'
                if same_target:
                    rules[binding] = _COMPACTED_PAD_TARGET
            elif new_pad != target:
                path = binding+'/@target'
                changes[path] = _pad_target_fact(old_pad), _pad_target_fact(new_pad)
                paths[path] = pin.path+'/Pad'
            if (same_target and pin['Number'] != key and pin['Number'] in (old_pad.ordinal, old_pad.get('Id'))
                    and imported['Number'] == key):
                number = imported.path+'/Number'
                changes[number] = ('integer', '', pin['Number']), ('integer', '', key)
                paths[number] = pin.path+'/Number'
                rules[number] = _COMPACTED_PAD_TARGET
            if same_target and _wire_cached_zero_delay(row, pin, imported, scale, explicit=True):
                path = imported.path+'/SignalDelay'
                changes[path] = None, _ZERO_PIN_DELAY
                paths[path] = pin.path+'/SignalDelay'
                rules[path] = SCHEMATIC_XML_CACHED_PIN_DELAY_DEFAULT
    removed_rules, removed_changes, removed_paths = _warned_cached_pad_omissions(before, after, left, right, tables, geometry)
    rules.update(removed_rules)
    changes.update(removed_changes)
    paths.update(removed_paths)
    return rules, changes, paths


def initial_dchxml_pad_geometry(before, after, left, right, *, load_wire, notices):
    """Check the saved pad declarations and isolate proved numeric and empty-row changes."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}, set()
    tables = set()
    for path in right.keys() - left.keys():
        if path.endswith('/Id') and (match := _SYMBOL_PAD.fullmatch(path)) is not None:
            tables.add(match['table'])
    if not tables:
        return {}, set()
    fields = defaultdict(lambda: defaultdict(list))
    for path in left.keys() | right.keys():
        if ((match := _SYMBOL_PAD.fullmatch(path)) is not None and match['table'] in tables
                and match['field'] not in (None, '/Id')):
            pad = path.removesuffix(match['field'])
            fields[match['table']][pad].append((path, match['field'][1:]))
    tree = load_wire()
    if (display := tree.metadata.get('units')) is None:
        return {}, set()
    scale = LengthUnits(display)
    candidates = {table.removesuffix('/Pattern[1]/Pads[1]'): table for table in fields}
    patterns = _dchxml_placed_patterns(tree, candidates)
    patterns.update(_dchxml_cached_patterns(tree, candidates.keys() - patterns.keys()))
    styles = _xml_pad_styles(tree, '/Source/Library/Library')
    rules, independent = {}, set()
    boundary_warnings = notices.get(INACTIVE_CACHED_PAD_NOTICE, ())
    style_warnings = notices.get(PAD_STANDARD_STYLE_NOTICE, ())
    for owner, (_, pattern) in patterns.items():
        table = candidates[owner]
        older, newer = (doc.select(table+'/Pad') for doc in (before, after))
        written = pattern.select('Pads/Pad')
        if len(older) != len(newer) or len(older) != len(written)+2:
            continue
        original, saved = (rows[0].parent.parent for rows in (older, newer))
        symbols = tuple(row.parent if row.parent.type == 'Part' else row.parent.one('Part') for row in (original, saved))
        if (any(original.get(field) != saved.get(field) for field in _FRAME_FIELDS)
                or any(symbols[0].get(field) != symbols[1].get(field) for field in _SYMBOL_FIELDS)
                or saved['Name'] != pattern.scalar('Name') or _xml_key(pattern.parent.parent, 'Units') != display
                or not all(_same_pad(a, b, raw) for a, b, raw in zip(older[1:-1], newer[1:-1], written, strict=True))):
            continue
        origin = pattern.child('Origin')
        default = pattern.child('DefPad')
        default_key = _xml_key(default, 'Style') if default is not None else None
        for a, b, wire in zip(older[1:-1], newer[1:-1], written, strict=True):
            key = _xml_key(wire, 'Style')
            style = styles.get(key)
            changes = fields[table].get(a.path, ())
            for path, field in changes:
                if rule := _pad_geometry_rule(field, left.get(path), right.get(path), wire,
                                              style, original, saved, origin, scale):
                    rules[path] = rule
            rules.update(_saved_terminal_geometry(a, b, style, changes, scale))
            if (a.path in style_warnings and a['Standard'] and not b['Standard'] and wire.child('DefStyle') is None
                    and key != default_key and style is not None and default_key in styles):
                independent.add(a.path+'/Standard')
        for a, b in ((older[0], newer[0]), (older[-1], newer[-1])):
            if (a.has('Id') or b.has('Id') or not _empty_boundary(b)
                    or a.get('GroupRef') is not None or b.get('GroupRef') is not None or a.incoming() or b.incoming()):
                continue
            changes = fields[table].get(a.path, ())
            if not _empty_boundary(a):
                if a.path in boundary_warnings:
                    independent.update(path for path, _ in changes)
                continue
            for path, field in changes:
                if field in _BOUNDARY_DEFAULTS and (a[field], b[field]) == _BOUNDARY_DEFAULTS[field]:
                    rules[path] = _BOUNDARY
    return rules, independent
