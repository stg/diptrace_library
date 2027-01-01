"""Verify XML footprint geometry through a binary save."""

from collections import ChainMap
from dataclasses import dataclass

from diptracelib import Record, _diptrace_native

from .acceptance import (
    _ELIXML_PAD_KEYS, _STANDALONE_BINARY_GRID, _elixml_pad_projections, _library_xml_drawing_key_projection,
    _library_xml_hole_key_projection,
    _number_equals, _same_xml_grid_pad,
    _standalone_pattern_identity, _standalone_pattern_identity_matches, _standalone_xml_model_pair,
    _standalone_xml_consumers, _standalone_xml_pad_pairs, _standalone_xml_patterns, _wire_position_matches,
    _xml_attribute, _xml_contents, _xml_display_units, _xml_key, _xml_pad_styles, _xml_records, _xml_same_length,
    _xml_wire_pair, paired_standalone_xml_patterns,
)
from .asc_frames import shared_decode_shift
from .xml_binary_grid import (
    STANDALONE_BINARY_FOOTPRINT_VERTICES, XML_VERTEX_TAGS, matching_xml_vertex_tables, printed_footprint_body,
    xml_number, xml_vertex_aliases,
)
from .xml_drawing_vertices import verified_xml_drawing_keys


@dataclass(frozen=True, slots=True)
class _FootprintFrame:
    source: Record
    saved: Record
    center: tuple[float, float]


def _frames(owners, models, attached, units):
    frames = []
    for owner in sorted(owners):
        a, b = (model.select(owner) for model in models)
        if len(a) != 1 or len(b) != 1:
            return ()
        original, saved = a[0], b[0]
        if any(original.get(key) != saved.get(key) for key in ('Name', 'Name_Unique', 'Type')):
            return ()
        center = _diptrace_native._standalone_xml_footprint_center(saved, attached=attached, units=units)
        if center is None:
            return ()
        frames.append(_FootprintFrame(original, saved, center))
    return frames


def _same_link(a, b):
    if isinstance(a, Record) and isinstance(b, Record):
        return a.path == b.path and a.get('StringNumber') == b.get('StringNumber')
    return not isinstance(a, Record) and not isinstance(b, Record) and a == b


def _native_members(a, b, frames, *, pad):
    collection = '/Pads[1]/' if pad else '/Shapes[1]/'
    paths = tuple(row.path[row.path.index(collection)+1:] for row in (a, b))
    members = []
    for frame in frames:
        old, new = (row.select(path) for row, path in zip((frame.source, frame.saved), paths, strict=True))
        if len(old) != 1 or len(new) != 1:
            return ()
        original, saved = old[0], new[0]
        fields = ('StringNumber', 'Name', 'Sided', 'Locked') if pad else ('Enabled', 'Type', 'Layer', 'Locked', 'AllLayers')
        if (any(original.get(key) != saved.get(key) for key in fields)
                or not _same_link(original.get('Group'), saved.get('Group'))
                or not pad and not _same_link(original.get('Pad'), saved.get('Pad'))):
            return ()
        members.append((frame, original, saved))
    return members


def _same_source_frame(sample, origin, modeled, model_origin):
    return ((sample, origin) == (modeled, model_origin)
            or shared_decode_shift({0: origin, 1: sample}, {0: model_origin, 1: modeled}))


def _origin_after_binary(before, origins, units, frames, grid, checked):
    """Use the decoded body to verify the source origin before comparing its saved print."""
    pending = {}
    for index, axis in enumerate('XY'):
        old, new = (_xml_attribute(row, axis) for row in origins)
        if None in (xml_number(old), xml_number(new)) or old.values == new.values:
            continue
        path = _xml_wire_pair(old.path+'/@0', new.path+'/@0')
        field = 'Origin'+axis
        sign = -1 if index else 1
        if (path not in checked
                and any(grid.get(frame.source.path+'/'+field) == _STANDALONE_BINARY_GRID for frame in frames)
                and all((frame.source[field] == frame.saved[field]
                         or grid.get(frame.source.path+'/'+field) == _STANDALONE_BINARY_GRID)
                        and _number_equals(new.values[0], sign*units[1].from_shared(frame.saved[field]-frame.center[index]))
                        for frame in frames)):
            pending[axis] = path, sign
    for frame in frames:
        if not pending or (body := printed_footprint_body(before, frame.source)) is None:
            return {}
        raw, modeled = body
        for axis, (_, sign) in tuple(pending.items()):
            tokens = {path: xml_number(token) for path, token in raw[axis].items()}
            if tokens.keys() != modeled[axis].keys() or None in tokens.values():
                del pending[axis]
                continue
            decoded = {path: sign*units[0].to_shared(float(number)) for path, number in tokens.items()}
            if (len(set(decoded.values())) < 2
                    or decoded != modeled[axis] and not shared_decode_shift(decoded, modeled[axis])):
                del pending[axis]
    return {path: _STANDALONE_BINARY_GRID for path, _ in pending.values()}


def _ipc_after_binary(before, after, origins, units, frames, grid, checked):
    pair = _standalone_xml_model_pair(before, after)
    if pair is None:
        return {}
    members = [(frame, frame.source.child('Model3D'), frame.saved.child('Model3D')) for frame in frames]
    identity = ('Type', 'Units', 'Mirror', 'Model3DFile', 'Model3DFile_Variable')
    if any(a is None or b is None or any(a.get(key) != b.get(key) for key in identity) for _, a, b in members):
        return {}
    rules = {}
    for index, axis in enumerate('XY'):
        origin = 'Origin'+axis
        field = 'IPC_'+axis+'Off'
        old, new, first_origin, last_origin = (_xml_attribute(row, key)
                                              for row, key in zip((*pair, *origins), (field, field, axis, axis), strict=True))
        if any(xml_number(token) is None for token in (old, new, first_origin, last_origin)) or old.values == new.values:
            continue
        path = _xml_wire_pair(old.path+'/@0', new.path+'/@0')
        origin_path = _xml_wire_pair(first_origin.path+'/@0', last_origin.path+'/@0')
        if path in checked or (origin_path not in checked and not _xml_same_length(*origins, axis, units)):
            continue
        sign = -1 if index else 1
        source_ipc = sign*units[0].to_shared(old.values[0])
        source_origin = sign*units[0].to_shared(first_origin.values[0])
        if (any(grid.get(a.path+'/'+field) == _STANDALONE_BINARY_GRID for _, a, _ in members)
                and all((a[field] == b[field] or grid.get(a.path+'/'+field) == _STANDALONE_BINARY_GRID)
                        and _same_source_frame(source_ipc, source_origin, a[field], frame.source[origin])
                        and _wire_position_matches(a[field], frame.source[origin], b[field], frame.saved[origin])
                        and _number_equals(last_origin.values[0], sign*units[1].from_shared(frame.saved[origin]-frame.center[index]))
                        and _number_equals(new.values[0], sign*units[1].from_shared(b[field]-frame.center[index]))
                        for frame, a, b in members)):
            rules[path] = _STANDALONE_BINARY_GRID
    return rules


def _needs_measurement(before, after, checked, fields=('X', 'Y')):
    for field in fields:
        a, b = (_xml_attribute(row, field) for row in (before, after))
        if (a is not None and b is not None and a.values != b.values
                and _xml_wire_pair(a.path+'/@0', b.path+'/@0') not in checked):
            return True
    return False


def _coordinate_rules(a, b, origins, units, members, grid, checked, *, unit_rule, complete=False):
    rules = {}
    for index, axis in enumerate('XY'):
        old, new, first_origin, last_origin = (_xml_attribute(row, axis) for row in (a, b, *origins))
        tokens = old, new, first_origin, last_origin
        if None in tokens or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in tokens):
            continue
        path = _xml_wire_pair(old.path+'/@0', new.path+'/@0')
        if not complete and (old.values == new.values or path in checked):
            continue
        sign = -1 if index else 1
        source_point = sign*units[0].to_shared(old.values[0])
        source_origin = sign*units[0].to_shared(first_origin.values[0])
        binary_grid = False
        for frame, original, saved in members:
            before, after = original[axis], saved[axis]
            origin_name = 'Origin'+axis
            oa, ob = frame.source[origin_name], frame.saved[origin_name]
            center = frame.center[index]
            if (not _same_source_frame(source_point, source_origin, before, oa)
                    or not _number_equals(new.values[0], sign*units[1].from_shared(after-center))
                    or not _number_equals(last_origin.values[0], sign*units[1].from_shared(ob-center))):
                break
            if before != after:
                if (grid.get(original.path+'/'+axis) != _STANDALONE_BINARY_GRID
                        or not _wire_position_matches(before, oa, after, ob)):
                    break
                binary_grid = True
            elif not _xml_same_length(a, b, axis, units):
                if not complete or (oa != ob and (grid.get(frame.source.path+'/'+origin_name) != _STANDALONE_BINARY_GRID
                                                  or not _wire_position_matches(before, oa, after, ob))):
                    break
        else:
            rules[path] = _STANDALONE_BINARY_GRID if binary_grid else unit_rule
    return rules


def _pad_angle_rule(a, b, members, grid):
    before, after = (_xml_attribute(row, 'Angle') for row in (a, b))
    if any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (before, after)):
        return {}
    if all(grid.get(first.path+'/PadAngle') == _STANDALONE_BINARY_GRID
           and _number_equals(before.values[0], first['PadAngle'])
           and _number_equals(after.values[0], saved['PadAngle']) for _, first, saved in members):
        return {_xml_wire_pair(before.path+'/@0', after.path+'/@0'): _STANDALONE_BINARY_GRID}
    return {}


def _hole_lengths(a, b, members, units, grid):
    rules = {}
    for field in ('Diam', 'HoleDiam'):
        old, new = (_xml_attribute(row, field) for row in (a, b))
        if None in (old, new) or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (old, new)):
            continue
        if all(units[0].to_shared(old.values[0]) == first[field]
               and _number_equals(new.values[0], units[1].from_shared(saved[field]))
               and (first[field] == saved[field] or grid.get(first.path+'/'+field) == _STANDALONE_BINARY_GRID)
               for _, first, saved in members):
            measured = any(first[field] != saved[field] for _, first, saved in members)
            path = _xml_wire_pair(old.path+'/@0', new.path+'/@0')
            rules[path] = _STANDALONE_BINARY_GRID if measured else 'standalone-xml-mounting-hole-units'
    return rules


def _hole_coordinates(old, new, origins, units, frames, grid, checked):
    earlier, saved = (_xml_records(row, 'Holes', 'Hole') for row in (old, new))
    if not earlier or len(earlier) != len(saved):
        return {}
    if tuple(_xml_key(row, 'Id') for row in saved) != tuple(range(1, len(saved)+1)):
        return {}
    keys = _library_xml_hole_key_projection(old, new, earlier, saved)
    if not keys and any(_xml_key(a, 'Id') != _xml_key(b, 'Id') for a, b in zip(earlier, saved, strict=True)):
        return {}
    native = [(frame, frame.source.select('Holes/Hole'), frame.saved.select('Holes/Hole')) for frame in frames]
    if any(len(a) != len(earlier) or len(b) != len(saved) for _, a, b in native):
        return {}
    rules = {}
    geometry = ('Id', 'X', 'Y', 'Diam', 'HoleDiam')
    for i, (a, b) in enumerate(zip(earlier, saved, strict=True)):
        members = [(frame, first[i], last[i]) for frame, first, last in native]
        if (_xml_contents(a, geometry) != _xml_contents(b, geometry)
                or any(first['Enabled'] != last['Enabled'] or first['Locked'] != last['Locked']
                       or not _same_link(first.get('Group'), last.get('Group'))
                       or {(u.source.path, u.name) for u in first.incoming()} != {(u.source.path, u.name) for u in last.incoming()}
                       for _, first, last in members)):
            return {}
        coords = _coordinate_rules(a, b, origins, units, members, grid, checked,
                                   unit_rule='standalone-xml-mounting-hole-position-units', complete=True)
        lengths = _hole_lengths(a, b, members, units, grid)
        if keys and (len(coords) != 2 or len(lengths) != 2):
            return {}
        rules.update(coords | lengths)
    return rules | keys


def _drawing_pairs(first, last, pad_keys, drawing_keys):
    for old, new in zip(first, last, strict=True):
        selectors = tuple(_xml_key(row, 'PadId') for row in (old, new))
        key = _xml_wire_pair(old.path+'/Id[1]/@0', new.path+'/Id[1]/@0')
        rekeyed = _xml_key(old, 'Id') != _xml_key(new, 'Id')
        if ((rekeyed and key not in drawing_keys)
                or any(_xml_key(old, field) != _xml_key(new, field)
                       for field in ('Layer', 'Type', 'Group', 'AllLayers', 'Locked'))
                or (selectors not in ((None, None), (0, 0), (-1, -1)) and selectors not in pad_keys)):
            continue
        a, b = (row.child('Points') for row in (old, new))
        if a is None or b is None:
            continue
        previous, current = a.children(), b.children()
        if previous and len(previous) == len(current):
            yield old, new, previous, current, key if rekeyed else None


def _drawing_stroke_projection(old, new, members, units, grid):
    a, b = (_xml_attribute(row, 'LineWidth') for row in (old, new))
    if (None in (a, b) or a.values == b.values
            or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (a, b))):
        return {}
    if all(grid.get(first.path+'/Width') == _STANDALONE_BINARY_GRID
           and _number_equals(a.values[0], units[0].from_shared(first['Width']))
           and _number_equals(b.values[0], units[1].from_shared(saved['Width'])) for _, first, saved in members):
        return {_xml_wire_pair(a.path+'/@0', b.path+'/@0'): _STANDALONE_BINARY_GRID}
    return {}


def _drawing_coordinates(before, after, pad_keys, origins, units, frames, grid, checked, *, vertex_aliases, versions,
                         allow_attached):
    earlier, saved = (_xml_records(row, 'Shapes', 'Shape') for row in (before, after))
    if len(earlier) != len(saved):
        return {}
    tags = tuple(XML_VERTEX_TAGS.get(version) for version in versions)
    keys, referenced = (_library_xml_drawing_key_projection(before, after, earlier, saved,
                        allow_attached=allow_attached, pair_paths=True) if all(tags) else ({}, False))
    measured, strokes = {}, {}
    rules = {}
    for old, new, previous, current, rekey in _drawing_pairs(earlier, saved, pad_keys, keys):
        first_table, last_table = (row.child('Points') for row in (old, new))
        complete = bool(vertex_aliases or keys) and matching_xml_vertex_tables(first_table, last_table, tags)
        alias = complete and bool(vertex_aliases)
        candidates = [(i, a, b) for i, (a, b) in enumerate(zip(previous, current, strict=True))
                      if complete or (a.kind == b.kind and a.kind in ('Item', 'Point')
                                   and len(a.children()) == len(b.children()) == 2 and _needs_measurement(a, b, checked))]
        retained_stroke = rekey is None and _needs_measurement(old, new, checked, ('LineWidth',))
        if not candidates and not retained_stroke:
            continue
        members = _native_members(old, new, frames, pad=False)
        if not members:
            continue
        vertices = [(frame, a.select('Points_New/pt'), b.select('Points_New/pt')) for frame, a, b in members]
        if any(len(a) != len(previous) or len(b) != len(current) for _, a, b in vertices):
            continue
        verified = {}
        for i, a, b in candidates:
            samples = [(frame, first[i], last[i]) for frame, first, last in vertices]
            verified.update(_coordinate_rules(a, b, origins, units, samples, grid, checked,
                                              unit_rule='standalone-xml-drawing-vertex-projection', complete=complete))
        if not alias and rekey is None:
            rules.update(verified)
            if retained_stroke:
                rules.update(_drawing_stroke_projection(old, new, members, units, grid))
        if complete and len(verified) == 2*len(previous):
            table = _xml_wire_pair(first_table.path, last_table.path)
            measured[table] = rekey, alias, verified
            if keys:
                strokes[table] = _drawing_stroke_projection(old, new, members, units, grid)
    if keys:
        projected = {path for stroke in strokes.values() for path in stroke}
        keys = verified_xml_drawing_keys(earlier, saved, versions, tags, units, keys, referenced,
                                         projected=projected, measured_tables=measured)
        rules.update(keys)
    for path, (key, alias, verified) in measured.items():
        if key is None or key in keys:
            if alias:
                rules[path] = STANDALONE_BINARY_FOOTPRINT_VERTICES
            elif key is not None:
                rules.update(verified)
            rules.update(strokes.get(path, ()))
    return rules


def standalone_binary_footprint_positions(before, after, *, models, grid, checked, attached, declarations):
    """Follow exact positions and pad angles at the same physical owner."""
    units = _xml_display_units(before, after)
    if units is None:
        return {}
    pad_angles = any(path.endswith('/PadAngle') for path in grid)
    versions = tuple(tree.metadata.get('source_version') for tree in (before, after))
    vertex_aliases = xml_vertex_aliases(versions)
    if units[0].units == units[1].units and not pad_angles and not vertex_aliases and not any(
            path.endswith(('/OriginX', '/OriginY', '/IPC_XOff', '/IPC_YOff'))
            or '/Holes[1]/Hole[' in path
            or path.endswith(('/X', '/Y')) and ('/Pads[1]/Pad[' in path or '/Points_New[1]/pt[' in path) for path in grid):
        return {}
    format = 'elixml' if attached else 'libxml'
    scope = '/Library/Library' if attached else '/Library'
    style_tables = tuple(_xml_pad_styles(doc, scope) for doc in (before, after))
    owners = tuple(_standalone_xml_consumers(_standalone_xml_patterns(doc)) for doc in (before, after))
    pairs = declarations.matches if declarations is not None else paired_standalone_xml_patterns(before, after, format)
    rekeys = None
    rules = {}
    for old, new in pairs:
        original_users, consumers = owners[0].get(old.path), owners[1].get(new.path)
        if not original_users or not consumers:
            continue
        # A matched coalescence already proves the original declarations and pad links.
        if original_users != consumers and (declarations is None or not original_users.issubset(consumers)):
            continue
        if old.path != new.path and (not attached
                or not _standalone_pattern_identity_matches(_standalone_pattern_identity(old),
                                                           _standalone_pattern_identity(new), allow_unnamed=False)
                or _xml_key(old, 'Type') != _xml_key(new, 'Type')):
            continue
        origins = old.child('Origin'), new.child('Origin')
        if None in origins or not (frames := _frames(consumers, models, attached, units[1].units)):
            continue
        rules.update(_origin_after_binary(old, origins, units, frames, grid, checked))
        rules.update(_ipc_after_binary(old, new, origins, units, frames, grid, ChainMap(rules, checked)))
        keys = set()
        for a, b in _standalone_xml_pad_pairs(old, new, anchor_units=units):
            first, final = (_xml_attribute(row, 'Id') for row in (a, b))
            if first.values != final.values and attached:
                key = _xml_wire_pair(first.path+'/@0', final.path+'/@0')
                if declarations is not None:
                    verified = key in declarations.verified_pad_keys
                else:
                    if rekeys is None:
                        _, rekeys = _elixml_pad_projections(before, after)
                    verified = rekeys.get(key) == _ELIXML_PAD_KEYS
                if not verified:
                    continue
            keys.add((first.values[0], final.values[0]))
            position = _needs_measurement(a, b, checked)
            angle = pad_angles and _needs_measurement(a, b, checked, ('Angle',))
            if not (position or angle) or not _same_xml_grid_pad(a, b) or _xml_key(a, 'Locked') != _xml_key(b, 'Locked'):
                continue
            if not all(_xml_key(pad, 'Style') in table for pad, table in zip((a, b), style_tables, strict=True)):
                continue
            if not (members := _native_members(a, b, frames, pad=True)):
                continue
            if position:
                rules.update(_coordinate_rules(a, b, origins, units, members, grid, checked,
                                               unit_rule='standalone-xml-pad-position-units'))
            if angle:
                rules.update(_pad_angle_rule(a, b, members, grid))
        rules.update(_drawing_coordinates(old, new, keys, origins, units, frames, grid, checked,
                                          vertex_aliases=vertex_aliases, versions=versions,
                                          allow_attached=not attached or '4.3.0.5' not in versions))
        hole_rules = _hole_coordinates(old, new, origins, units, frames, grid, checked)
        rules.update((path, rule) for path, rule in hole_rules.items() if path not in rules and path not in checked)
    return rules
