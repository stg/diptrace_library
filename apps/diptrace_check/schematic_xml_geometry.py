"""Verify legacy DCHXML geometry against the authored schematic and footprints."""

from collections import defaultdict
from functools import cache
import re

from diptracelib import Record
from diptracelib.common.measurements import LengthUnits

from .acceptance import (
    LEGACY_DCHXML_LENGTH_PLACES,
    _DCHXML_CACHED_OWNER, _DCHXML_PLACEMENT_OWNER, _dchxml_authored_footprint_frame, _dchxml_cached_patterns,
    _dchxml_cached_symbols, _dchxml_placed_patterns, _number_equals,
    _xml_attribute, _xml_contents, _xml_key, _xml_measured_rounding, _xml_records, _xml_unique_keys, _xml_wire_pair,
    dchxml_reference_mm_length, reference_dchxml_length_print, reference_xml_retained_length, retained_xml_recovery_switches,
)
from .project_xml_positions import project_xml_part_identity
from .schematic_marking_precision import reference_schematic_placement_frame
from .schematic_xml_styles import _placement_identity, _selected_part
from .xml_drawing_vertices import _vertex_tables


_SCHEMATIC_CACHE_DRAWING_RULE = 'schematic-xml-cached-drawing-precision'
_SCHEMATIC_CACHE_PIN_RULE = 'schematic-xml-cached-pin-precision'
_SCHEMATIC_CACHE_ORIGIN_RULE = 'schematic-xml-cached-origin-precision'
SCHEMATIC_SYMBOL_PRINT_UNITS = {'4.3.0.5': ('mm', 'mil', 'inch'), '4.9.5.0': ('mm', 'mil')}
_FOOTPRINT_DRAWING_SCALE = 'dchxml-footprint-drawing-scale'
_FOOTPRINT_VERTEX_PRECISION = 'dchxml-footprint-vertex-precision'
FOOTPRINT_TEXT_ANGLE_PRECISION = 'dchxml-footprint-text-angle-precision'
FOOTPRINT_SETTING_PRECISION = 'dchxml-footprint-setting-mm-precision'
FOOTPRINT_SETTING_DISPLAY_PRECISION = 'dchxml-footprint-setting-display-precision'
FOOTPRINT_HOLE_PRECISION = 'dchxml-footprint-hole-precision'
FOOTPRINT_STROKE_PRECISION = 'dchxml-footprint-stroke-precision'
FOOTPRINT_RECOVERY_SWITCHES = 'dchxml-preserved-recovery-switches'
_PLACED_SYMBOL_PRECISION = 'dchxml-placed-symbol-drawing-precision'
DCHXML_SYMBOL_GEOMETRY_GRID = 'schematic-dchxml-symbol-geometry-grid'
DCHXML_SHEET_DRAWING_GRID = 'schematic-dchxml-sheet-drawing-grid'
_PLACED_SYMBOL_FRAME_PRECISION = 'dchxml-placed-symbol-frame-precision'
_NET_PORT_STYLE_SELECTOR = 'schematic-xml-legacy-net-port-style-selector'
_PIN_AXES = (('X', 1), ('Y', -1), ('Length', 1))
_SYMBOL_BOXES = ('Rectangle', 'FillRect', 'Obround', 'FillObround')
_GEOMETRIC_DRAWINGS = ('Line', 'Arc', 'Arrow', *_SYMBOL_BOXES, 'Polyline', 'Polygon')
_PLACED_SYMBOL_DRAWING_FIELD = re.compile(
    rf'(?P<owner>{_DCHXML_PLACEMENT_OWNER})/Shapes\[1\]/Shape\[(?P<shape>[1-9]\d*)\]'
    r'/(?:Points_New\[1\]/pt\[[1-9]\d*\]/[XY]|PenWidth)'
)
_PLACED_SYMBOL_FRAME_FIELD = re.compile(
    rf'(?P<owner>{_DCHXML_PLACEMENT_OWNER})/(?:Width|Height|Origin_[XY])'
)
_SYMBOL_AXES = (
    (('X', 1), ('Y', -1)),
    (('Y', -1), ('X', -1)),
    (('X', -1), ('Y', 1)),
    (('Y', 1), ('X', 1)),
)
_PLACED_SYMBOL_IDENTITY = (
    '@record', 'RefDes', 'PartName', 'PartNumber', 'PartType', 'Type', 'Sheet', 'HiddenId', 'HorzFlip', 'VertFlip',
)
_FOOTPRINT_DRAWING_FIELD = re.compile(
    r'(?P<owner>/Schematic\[1\]/Components\[1\]/Part\[\d+\]|'+_DCHXML_CACHED_OWNER+r')'
    r'/Pattern\[1\]/Shapes\[1\]/Shape\[(?P<shape>[1-9]\d*)\]'
    r'/(?:Points_New\[1\]/pt\[(?P<vertex>[1-9]\d*)\]/(?P<axis>[XY])|Width|(?P<angle>TextAngle))'
)
_FOOTPRINT_SETTING = re.compile(
    rf'(?P<owner>{_DCHXML_PLACEMENT_OWNER}|{_DCHXML_CACHED_OWNER})/Pattern\[1\]'
    r'/(?:(?P<extent>Width|Height)|Spacing(?P<spacing>[123])|'
    r'Holes\[1\]/Hole\[[1-9]\d*\]/(?P<hole>X|Y|Diam|HoleDiam)|'
    r'Model3D\[1\]/(?:(?P<height>AutoHeight)|(?P<ipc>IPC_[XY]Off)|Offset\[1\]/(?P<axis>[XYZ])))'
)
_FOOTPRINT_RECOVERY_SWITCH = re.compile(
    rf'(?P<owner>{_DCHXML_PLACEMENT_OWNER}|{_DCHXML_CACHED_OWNER})/Pattern\[1\]/RecoveryCode_(?:Generator|Model)')


def _legacy_footprint_display(before, after):
    profile = before.metadata.get('source_version'), before.metadata.get('units')
    return (profile[1] if profile[0] == '4.3.0.5' and profile[1] in LEGACY_DCHXML_LENGTH_PLACES
            and profile == (after.metadata.get('source_version'), after.metadata.get('units')) else None)


def reference_schematic_recovery_switches(before, after, left, right, input_delta, *, cached_aligned=False):
    """Compare a preserved native setting with an older editor's omission."""
    if _legacy_footprint_display(before, after) is None:
        return {}, {}
    candidates = {match['owner'] for path in left.keys() & right.keys()
                  if (match := _FOOTPRINT_RECOVERY_SWITCH.fullmatch(path)) is not None}
    if not candidates:
        return {}, {}
    earlier, saved = (_dchxml_placed_patterns(tree, candidates) for tree in (before, after))
    if cached_aligned:
        earlier.update(_dchxml_cached_patterns(before, candidates))
        saved.update(_dchxml_cached_patterns(after, candidates))
    modeled, serialized = {}, {}
    for owner in earlier.keys() & saved.keys():
        (a, old), (b, new) = earlier[owner], saved[owner]
        if a != b or any(_xml_key(old, key) != _xml_key(new, key) for key in ('Type', 'Orientation')):
            continue
        if proof := retained_xml_recovery_switches(old, new, owner+'/Pattern[1]', left, right, input_delta,
                                                  FOOTPRINT_RECOVERY_SWITCHES):
            model, syntax = proof
            modeled.update(model)
            serialized.update(syntax)
    return modeled, serialized


def _reference_model_lengths(footprints, owner, candidates, units, places, left, right, input_delta):
    if not any(match['height'] or match['ipc'] or match['axis'] for _, match in candidates):
        return {}
    if any(len(pattern.children('Model3D')) != 1 for pattern in footprints):
        return {}
    first, last = models = tuple(pattern.child('Model3D') for pattern in footprints)
    model_type = _xml_key(first, 'Type')
    if model_type not in ('File', 'IPC-7351', 'Outline') or model_type != _xml_key(last, 'Type'):
        return {}
    offsets = None
    if model_type in ('File', 'IPC-7351') and all(len(model.children('Offset')) == 1 for model in models):
        if model_type == 'IPC-7351' or all(len(model.children('Filename')) == 1 for model in models):
            offsets = tuple(model.child('Offset') for model in models)
    ipc_frame = (model_type in ('File', 'IPC-7351') and any(match['ipc'] for _, match in candidates)
                 and _dchxml_authored_footprint_frame(*footprints, owner+'/Pattern[1]', units,
                                                     left, right, input_delta) is not None)
    groups = defaultdict(dict)
    for path, match in candidates:
        parent, field = path.rsplit('/', 1)
        if match['height']:
            pair, attribute, sign, group = models, 'AutoHeight', 1, 'height'
        elif match['ipc'] and ipc_frame:
            pair, attribute, sign, group = models, field, -1 if field == 'IPC_YOff' else 1, 'ipc'
        elif match['axis'] and offsets is not None:
            pair, attribute, sign, group = offsets, match['axis'], -1 if match['axis'] == 'Y' else 1, 'offset'
        else:
            continue
        proof = reference_xml_retained_length(*pair, attribute, sign, parent, units, places, left, right,
                                              input_delta, model_field=field)
        if proof is not None:
            groups[group][path] = tuple(_xml_attribute(row, attribute).path for row in pair)

    # More than one group can have harmless rounding in the same model.
    # Compare its structure with only the individually proved tokens removed.
    proved = {token for fields in groups.values() for pair in fields.values() for token in pair}
    rules = {}
    for group, fields in groups.items():
        attrs = ('AutoHeight',) if group == 'height' else ('IPC_XOff', 'IPC_YOff') if group == 'ipc' else ()
        elements = ('Offset',) if group == 'offset' and model_type == 'File' else ()
        if _xml_contents(first, attrs, omit_elements=elements, omit_paths=proved) == _xml_contents(
                last, attrs, omit_elements=elements, omit_paths=proved):
            rules.update(fields)
    return rules


def _reference_hole_lengths(footprints, owner, candidates, units, places, left, right, input_delta, models):
    fields = {path for path, match in candidates if match['hole']}
    if not fields or not all(hasattr(model, 'select') for model in models):
        return {}
    if _dchxml_authored_footprint_frame(*footprints, owner, units, left, right, input_delta) is None:
        return {}
    earlier, saved = (_xml_records(row, 'Holes', 'Hole') for row in footprints)
    original, reopened = ([hole for hole in model.select(owner+'/Holes/Hole') if hole['Enabled']] for model in models)
    if len({len(earlier), len(saved), len(original), len(reopened)}) != 1:
        return {}
    ids = tuple(_xml_key(row, 'Id') for row in earlier)
    if (any(type(key) is not int for key in ids) or len(ids) != len(set(ids))
            or ids != tuple(_xml_key(row, 'Id') for row in saved)):
        return {}
    source, output = input_delta
    matched = {}
    for a, b, first, last in zip(earlier, saved, original, reopened, strict=True):
        path = last.path
        if first.path != path or _xml_contents(a, ('X', 'Y', 'Diam', 'HoleDiam')) != _xml_contents(
                b, ('X', 'Y', 'Diam', 'HoleDiam')):
            continue
        if any(left.get(path+'/'+name) != right.get(path+'/'+name)
               or source.get(path+'/'+name) != output.get(path+'/'+name) for name in ('Enabled', 'Locked', 'GroupRef')):
            continue
        axes = (('X', 1), ('Y', -1))
        if not all(reference_xml_retained_length(a, b, axis, sign, path, units, places, left, right, input_delta,
                                                 allow_equal=True) for axis, sign in axes):
            continue
        for axis, _ in axes:
            key = path+'/'+axis
            if key in fields and left.get(key) != right.get(key):
                matched[key] = tuple(_xml_attribute(row, axis).path for row in (a, b))
        for field in ('Diam', 'HoleDiam'):
            key = path+'/'+field
            if key in fields and reference_xml_retained_length(
                    a, b, field, 1, path, units, places, left, right, input_delta, positive=True):
                matched[key] = tuple(_xml_attribute(row, field).path for row in (a, b))
    return matched


def reference_schematic_footprint_settings(before, after, left, right, input_delta, *, models=(None, None),
                                           cached_aligned=False):
    """Verify the legacy print of footprint dimensions, spacing and 3D model lengths."""
    display = _legacy_footprint_display(before, after)
    if display is None:
        return {}, {}
    candidates = defaultdict(list)
    for path in left.keys() & right.keys():
        match = _FOOTPRINT_SETTING.fullmatch(path)
        if match is not None and (match['slot'] is None or cached_aligned):
            candidates[match['owner']].append((path, match))
    if not candidates:
        return {}, {}

    patterns = []
    for tree in (before, after):
        found = _dchxml_placed_patterns(tree, candidates)
        if cached_aligned:
            found.update(_dchxml_cached_patterns(tree, candidates.keys() - found.keys()))
        patterns.append(found)
    modeled, serialized = {}, {}
    units = LengthUnits(display)
    places = LEGACY_DCHXML_LENGTH_PLACES[display]
    rule = FOOTPRINT_SETTING_PRECISION if display == 'mm' else FOOTPRINT_SETTING_DISPLAY_PRECISION
    for owner in patterns[0].keys() & patterns[1].keys():
        (a, first), (b, last) = (index[owner] for index in patterns)
        if (a != b or any(_xml_key(row.parent.parent, 'Units') != display for row in (first, last))
                or any(_xml_key(first, field) != _xml_key(last, field)
                       for field in ('Type', 'Orientation', 'Int1', 'Int2', 'LockTypeChange'))):
            continue
        lengths = _reference_model_lengths((first, last), owner, candidates[owner], units, places, left, right, input_delta)
        for path, (old, saved) in lengths.items():
            modeled[path] = rule
            serialized[_xml_wire_pair(old+'/@0', saved+'/@0')] = rule
        holes = _reference_hole_lengths((first, last), owner+'/Pattern[1]', candidates[owner], units, places,
                                        left, right, input_delta, models)
        for path, (old, saved) in holes.items():
            modeled[path] = FOOTPRINT_HOLE_PRECISION
            serialized[_xml_wire_pair(old+'/@0', saved+'/@0')] = FOOTPRINT_HOLE_PRECISION
        for path, match in candidates[owner]:
            if not (match['extent'] or match['spacing']):
                continue
            parent, field = path.rsplit('/', 1)
            attribute = match['extent'] or 'Float'+match['spacing']
            proof = reference_xml_retained_length(first, last, attribute, 1, parent, units, places,
                                                  left, right, input_delta, model_field=field)
            if proof is not None:
                modeled[path] = rule
                original = _xml_attribute(first, attribute).path+'/@0'
                serialized[_xml_wire_pair(original, proof[1])] = rule
    return modeled, serialized


def _footprint_text_angle(before, after, path, left, right, input_delta, display):
    first, last = (_xml_attribute(row, 'Angle') for row in (before, after))
    if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit for token in (first, last)):
        return None
    source, output = input_delta
    if first.values == last.values:
        return '' if left.get(path) == right.get(path) and source.get(path) == output.get(path) else None
    earlier, saved = (('number', 'radians', float(token.values[0])) for token in (first, last))
    authored = source.get(path, None if path in output else right.get(path))
    # The six-place inch grid has been verified for lengths.
    if (display == 'inch' or (authored, left.get(path), right.get(path)) != (saved, earlier, saved)
            or not _xml_measured_rounding(first, last, 4, include_zero=True)):
        return None
    return _xml_wire_pair(first.path+'/@0', last.path+'/@0')


def reference_schematic_footprint_drawing_lengths(before, after, left, right, input_delta, *, cached_aligned=False):
    """Check printed lengths and text angles against the authored footprint."""
    display = _legacy_footprint_display(before, after)
    if display is None:
        return {}, {}
    candidates = defaultdict(lambda: defaultdict(list))
    for path in left.keys() & right.keys():
        if (match := _FOOTPRINT_DRAWING_FIELD.fullmatch(path)) is not None:
            if match['slot'] is not None and not cached_aligned:
                continue
            candidates[match['owner']][int(match['shape'])].append((path, match))
    if not candidates:
        return {}, {}

    patterns = []
    for tree in (before, after):
        found = _dchxml_placed_patterns(tree, candidates)
        if cached_aligned:
            found.update(_dchxml_cached_patterns(tree, candidates.keys() - found.keys()))
        patterns.append(found)
    modeled, serialized = {}, {}
    source, output = input_delta
    units = LengthUnits(display)
    places = LEGACY_DCHXML_LENGTH_PLACES[display]
    for owner in patterns[0].keys() & patterns[1].keys():
        (a, first), (b, last) = (index[owner] for index in patterns)
        origins = tuple(pattern.child('Origin') for pattern in (first, last))
        if (a != b or any(_xml_key(row.parent.parent, 'Units') != display for row in (first, last))
                or None in origins or _xml_contents(origins[0], ('X', 'Y')) != _xml_contents(origins[1], ('X', 'Y'))
                or _dchxml_authored_footprint_frame(first, last, owner+'/Pattern[1]', units, left, right, input_delta) is None):
            continue
        old, new = (_xml_records(pattern, 'Shapes', 'Shape') for pattern in (first, last))
        if len(old) != len(new):
            continue
        for position, fields in candidates[owner].items():
            index = position - 2  # Skip the leading binary boundary slot.
            if not 0 <= index < len(old):
                continue
            a, b = old[index], new[index]
            shape = f'{owner}/Pattern[1]/Shapes[1]/Shape[{position}]'
            identity = (shape+'/'+field for field in ('@record', 'Type', 'GroupRef', 'Pad', 'Locked', 'Layer', 'AllLayers'))
            kind = _xml_key(a, 'Type')
            text = kind == 'Text'
            attrs = ('Angle',) if text else ('LineWidth',)
            if ((not text and kind not in _GEOMETRIC_DRAWINGS)
                    or _xml_contents(a, attrs, omit_elements=('Points',)) != _xml_contents(b, attrs, omit_elements=('Points',))
                    or any(left.get(p) != right.get(p) or source.get(p) != output.get(p) for p in identity)):
                continue
            if (vertices := _vertex_tables(a, b, ('Item', 'Item'))) is None:
                continue
            if text:
                path = shape+'/TextAngle'
                angle = _footprint_text_angle(a, b, path, left, right, input_delta, display)
                if angle is None:
                    continue
                if angle:
                    modeled[path] = FOOTPRINT_TEXT_ANGLE_PRECISION
                    serialized[angle] = FOOTPRINT_TEXT_ANGLE_PRECISION
            _, first_points, last_points = vertices
            for path, match in fields:
                if match['angle'] or (text and not match['vertex']):
                    continue
                first, last = a, b
                field, sign = 'LineWidth', 1
                if match['vertex']:
                    vertex = int(match['vertex']) - 1
                    if vertex >= len(first_points):
                        continue
                    first, last = first_points[vertex], last_points[vertex]
                    field = match['axis']
                    sign = -1 if field == 'Y' else 1
                authored = source.get(path, None if path in output else right[path])
                if display == 'mm' and (pair := dchxml_reference_mm_length(
                        first, last, field, left[path], right[path], authored, sign=sign)):
                    modeled[path] = _FOOTPRINT_DRAWING_SCALE
                    serialized[_xml_wire_pair(*(token.path+'/@0' for token in pair))] = _FOOTPRINT_DRAWING_SCALE
                    continue
                if match['vertex'] or display != 'mm':
                    parent, model_field = path.rsplit('/', 1)
                    proof = reference_xml_retained_length(first, last, field, sign, parent, units, places,
                                                          left, right, input_delta, model_field=model_field)
                    if proof is not None:
                        _, printed, _ = proof
                        reference = _xml_attribute(first, field).path+'/@0'
                        rule = _FOOTPRINT_VERTEX_PRECISION if match['vertex'] else FOOTPRINT_STROKE_PRECISION
                        modeled[path] = rule
                        serialized[_xml_wire_pair(reference, printed)] = rule
    return modeled, serialized


def _placed_symbol_rows(document, candidates, *, include_prefix=True, use_placed_name=False):
    styles = {key: row.children('Part') for key, row in
              _xml_unique_keys(document, '/Source/Library/Components/Component', 'ComponentStyle').items()}
    rows = {}
    for placement in document.select('/Source/Schematic/Components/Part'):
        path = placement.path.removeprefix('/Source[1]')
        if path not in candidates or not placement.scalar('RefDes'):
            continue
        part = _selected_part(placement, styles)
        if part is None:
            continue
        name, unit, prefix, kind, role = project_xml_part_identity(part)
        if _xml_key(placement, 'ComponentPart') > 0:
            primary = styles[_xml_key(placement, 'ComponentStyle')][0]
            name = name or primary.scalar('Name')
            prefix = prefix or _xml_key(primary, 'RefDes')
        if use_placed_name:
            names = placement.children('Name')
            if names:
                if len(names) != 1 or names[0].children() or len(names[0].values) > 1:
                    continue
                placed_name = placement.scalar('Name')
                if isinstance(placed_name, str) and placed_name:
                    name = placed_name
        if not name and (not use_placed_name or (kind, role) != ('Free', 'Normal')
                         or _xml_key(placement, 'ComponentPart') != 0
                         or len(part.parent.children('Part')) != 1
                         or type(_xml_key(placement, 'Id')) is not int):
            continue
        identity = (_placement_identity(placement, include_index=False), name or '', unit, kind, role)
        if include_prefix:
            identity += (prefix,)
        rows[path] = identity, placement, part
    return rows


def _xml_dch_grid_token(first, last, name, sign, proof, units):
    old, new = (_xml_attribute(row, name) for row in (first, last))
    if any(field is None or field.arguments[0].kind != 'number' or field.arguments[0].unit for field in (old, new)):
        return None
    original, binary, returned = proof
    if (sign*units.to_shared(old.values[0]) == original[2]
            and sign*units.to_shared(new.values[0]) == returned[2]
            and _number_equals(new.values[0], units.from_shared(sign*binary[2]))):
        return _xml_wire_pair(old.path+'/@0', new.path+'/@0')
    return None


_CACHE_GRID_FIELD = re.compile(
    rf'(?P<owner>{_DCHXML_CACHED_OWNER})/Part\[1\]/(?P<table>Pins|Shapes)\[1\]'
    r'/(?P<record>Pin|Shape)\[(?P<index>[1-9]\d*)\]/(?:(?:Points_New\[1\]/pt\[(?P<point>[1-9]\d*)\]/)?'
    r'(?P<axis>X|Y)|(?P<scalar>Length|PenWidth))'
)
_PLACEMENT_GRID_FIELD = re.compile(rf'(?P<owner>{_DCHXML_PLACEMENT_OWNER})/(?P<axis>X|Y)')
_PLACEMENT_PIN_GRID_FIELD = re.compile(
    rf'(?P<owner>{_DCHXML_PLACEMENT_OWNER})/Pins\[1\]/Pin\[(?P<index>[1-9]\d*)\]/(?P<field>X|Y|Length)'
)
_SHEET_DRAWING_GRID_FIELD = re.compile(
    r'/Schematic\[1\]/Shapes\[1\]/Shape\[(?P<shape>[1-9]\d*)\]'
    r'/(?:(?:Points_New\[1\]/pt\[(?P<point>[1-9]\d*)\]/(?P<axis>X|Y))|PenWidth)'
)


def dchxml_serialized_sheet_drawing_grid(before, after, proofs):
    """Match reprinted sheet drawing coordinates to their verified DCH values."""
    unit = before.metadata.get('units')
    if not proofs or unit is None or after.metadata.get('units') != unit:
        return {}
    drawings = defaultdict(list)
    for path, proof in proofs.items():
        if match := _SHEET_DRAWING_GRID_FIELD.fullmatch(path):
            drawings[int(match['shape'])-1].append((match, proof))
    old, new = (_xml_records(tree.one('/Source/Schematic'), 'Shapes', 'Shape') for tree in (before, after))
    if len(old) != len(new):
        return {}
    units = LengthUnits(unit)
    rules = {}
    for index, fields in drawings.items():
        if not 0 <= index < len(old):
            continue
        a, b = old[index], new[index]
        if (a.path != b.path or _xml_key(a, 'Id') != index
                or _xml_contents(a, ('LineWidth',), omit_elements=('Points',))
                != _xml_contents(b, ('LineWidth',), omit_elements=('Points',))):
            continue
        vertices = _vertex_tables(a, b, ('Point', 'Point'))
        for match, proof in fields:
            first, last = a, b
            if match['point']:
                point = int(match['point'])-1
                if vertices is None or point >= len(vertices[1]):
                    continue
                first, last = vertices[1][point], vertices[2][point]
            field = match['axis'] or 'LineWidth'
            if key := _xml_dch_grid_token(first, last, field, -1 if field == 'Y' else 1, proof, units):
                rules[key] = DCHXML_SHEET_DRAWING_GRID
    return rules


def _supplemental_symbol_users(tree):
    cache = tree.select('/Source/Schematic/DesignCache')
    scope = '/Source/Library/Components/Component'
    components = tree.select(scope)
    if len(cache) != 1 or type(count := _xml_key(cache[0], 'Count')) is not int or not 0 <= count <= len(components):
        return {}
    supplemental = {component.path for component in components[count:]}
    styles = {key: row.children('Part') for key, row in _xml_unique_keys(tree, scope, 'ComponentStyle').items()
              if row.path in supplemental}
    users = defaultdict(dict)
    for placement in tree.select('/Source/Schematic/Components/Part'):
        if (part := _selected_part(placement, styles)) is not None:
            users[part.path][placement.path.removeprefix('/Source[1]')] = placement, part
    return users


def _supplemental_pin_grid(before, after, proofs, units):
    """Verify that all placements of a supplemental style share each pin proof."""
    old, new = map(_supplemental_symbol_users, (before, after))
    rules = {}
    for path in old.keys() & new.keys():
        earlier, saved = old[path], new[path]
        if earlier.keys() != saved.keys() or not earlier.keys() <= proofs.keys():
            continue
        owner = next(iter(earlier))
        first, last = earlier[owner][1], saved[owner][1]
        origins = tuple(_xml_contents(origin) if (origin := part.child('Origin')) is not None else None
                        for part in (first, last))
        if (origins[0] != origins[1]
                or _xml_key(first.parent, 'ComponentStyle') != _xml_key(last.parent, 'ComponentStyle')
                or any(_xml_key(part.parent.parent.parent, 'Units') not in (units.units, None) for part in (first, last))):
            continue
        pairs = [(earlier[user][0], saved[user][0]) for user in earlier]
        if any(_placement_identity(a) != _placement_identity(b)
               or any(_xml_key(row, field) not in (None, 0)
                      for row in (a, b) for field in ('Angle', 'HorzFlip', 'VertFlip'))
               for a, b in pairs):
            continue
        left, right = (_xml_records(part, 'Pins', 'Pin') for part in (first, last))
        if len(left) != len(right):
            continue
        for (index, field), proof in proofs[owner].items():
            if not 0 <= index < len(left) or any(proofs[user].get((index, field)) != proof for user in earlier):
                continue
            a, b = left[index], right[index]
            if _xml_contents(a, ('X', 'Y', 'Length')) != _xml_contents(b, ('X', 'Y', 'Length')):
                continue
            if key := _xml_dch_grid_token(a, b, field, -1 if field == 'Y' else 1, proof, units):
                rules[key] = DCHXML_SYMBOL_GEOMETRY_GRID
    return rules


def dchxml_serialized_symbol_geometry_grid(before, after, proofs):
    """Follow verified DCH coordinates into the same selected XML records."""
    unit = before.metadata.get('units')
    if not proofs or unit is None or after.metadata.get('units') != unit:
        return {}
    cached, placed, placed_pins = defaultdict(list), defaultdict(list), defaultdict(dict)
    for path, proof in proofs.items():
        if match := _CACHE_GRID_FIELD.fullmatch(path):
            cached[match['owner']].append((match, proof))
        elif match := _PLACEMENT_GRID_FIELD.fullmatch(path):
            placed[match['owner']].append((match['axis'], proof))
        elif match := _PLACEMENT_PIN_GRID_FIELD.fullmatch(path):
            placed_pins[match['owner']][int(match['index'])-1, match['field']] = proof
    units = LengthUnits(unit)
    rules = {}
    if placed:
        earlier, saved = (_placed_symbol_rows(tree, placed) for tree in (before, after))
        for owner in earlier.keys() & saved.keys():
            (a, old, _), (b, new, _) = earlier[owner], saved[owner]
            if a != b:
                continue
            for axis, proof in placed[owner]:
                if key := _xml_dch_grid_token(old, new, axis, -1 if axis == 'Y' else 1, proof, units):
                    rules[key] = DCHXML_SYMBOL_GEOMETRY_GRID

    if placed_pins:
        rules.update(_supplemental_pin_grid(before, after, placed_pins, units))

    earlier, saved = (_dchxml_cached_symbols(tree, cached) for tree in (before, after))
    for owner in earlier.keys() & saved.keys():
        (a, old), (b, new) = earlier[owner], saved[owner]
        if (a != b or old.path != new.path or any(_xml_key(part.parent.parent.parent, 'Units') not in (unit, None)
                                                  for part in (old, new))):
            continue

        @cache
        def record_pair(table, kind, index):
            left, right = (_xml_records(part, table, kind) for part in (old, new))
            if len(left) != len(right) or not 1 <= index <= len(left):
                return None
            first, last = left[index-1], right[index-1]
            if kind == 'Pin':
                omit = ('X', 'Y', 'Length')
                return (first, last, None) if _xml_contents(first, omit) == _xml_contents(last, omit) else None
            if _xml_contents(first, ('LineWidth',), omit_elements=('Points',)) != _xml_contents(
                    last, ('LineWidth',), omit_elements=('Points',)):
                return None
            point_tag = 'Item' if before.metadata.get('source_version') == '4.3.0.5' else 'Point'
            return first, last, _vertex_tables(first, last, (point_tag, point_tag))

        for match, proof in cached[owner]:
            records = record_pair(match['table'], match['record'], int(match['index']))
            if records is None:
                continue
            first, last, vertices = records
            if match['point']:
                point = int(match['point'])
                if vertices is None or not 1 <= point <= len(vertices[1]):
                    continue
                first, last = vertices[1][point-1], vertices[2][point-1]
            field = match['axis'] or ('LineWidth' if match['scalar'] == 'PenWidth' else match['scalar'])
            if key := _xml_dch_grid_token(first, last, field, -1 if field == 'Y' else 1, proof, units):
                rules[key] = DCHXML_SYMBOL_GEOMETRY_GRID
        record_pair.cache_clear()
    return rules


def _placed_symbol_frame(owner, earlier, saved, source_model, actual, left, right, input_delta, units):
    a, old_place, old_part = earlier
    b, new_place, new_part = saved
    source, output = input_delta
    if (a != b or any(left.get(p) != right.get(p) or source.get(p) != output.get(p)
                      for p in (owner+'/'+name for name in _PLACED_SYMBOL_IDENTITY))):
        return None
    original, written = source_model.select(owner), actual.select(owner)
    if len(original) != 1 or len(written) != 1:
        return None
    authored, reopened = original[0], written[0]
    _, symbol_name, *_ = a
    if not symbol_name and (authored['Name'] or reopened['Name'] or left.get(owner+'/Name') != right.get(owner+'/Name')):
        return None
    verified = reference_schematic_placement_frame(old_place, new_place, owner, authored, reopened,
                                                   left, right, input_delta, units)
    if verified is None:
        return None
    turn, _ = verified
    axes = _SYMBOL_AXES[turn]
    old_origin, new_origin = (row.child('Origin') for row in (old_part, new_part))
    origin_proofs = None
    if (old_origin is not None and new_origin is not None
            and _xml_contents(old_origin, ('X', 'Y')) == _xml_contents(new_origin, ('X', 'Y'))):
        proofs = tuple(reference_dchxml_length_print(old_origin, new_origin, raw, sign, owner, 'Origin_'+axis,
                           authored['Origin_'+axis], reopened['Origin_'+axis], left, right, input_delta, units)
                       for axis, (raw, sign) in zip(('X', 'Y'), axes, strict=True))
        if None not in proofs:
            origin_proofs = proofs
    return authored, reopened, axes, origin_proofs


def _symbol_axis_order(points, attribute, sign, bounds, units):
    if not bounds:
        return points
    tokens = tuple(_xml_attribute(point, attribute) for point in points)
    if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit for token in tokens):
        return ()
    return tuple(point for _, point in sorted(zip(tokens, points, strict=True),
                                              key=lambda item: sign*units.to_shared(item[0].values[0])))


def _symbol_drawing_identity(row):
    values = (row.get(field) for field in ('Type', 'Enabled', 'MarkingGenerated', 'Locked', 'GroupRef', 'Pad', 'UserField'))
    return row.type, tuple(value.path if isinstance(value, Record) else value for value in values)


def _legacy_net_port_selector(earlier, saved, authored, reopened):
    _, first, old = earlier
    _, last, new = saved
    styles = tuple(_xml_attribute(row, 'ComponentStyle') for row in (first, last))
    if None in styles or styles[0].values == styles[1].values:
        return None
    name = first.scalar('Name')
    if (not name or name != last.scalar('Name') or name != authored['Name'] or name != reopened['Name']
            or first.scalar('Value', '') != last.scalar('Value', '') or authored['Value'] != reopened['Value']):
        return None
    placement = ('ComponentStyle', 'ShowOrigin', 'X', 'Y', 'Angle')
    markings = ('NameMarking', 'RefDesMarking', 'ValueMarking')
    if (authored['ShowOrigin'] or reopened['ShowOrigin']
            or any(_xml_key(row, 'ShowOrigin') not in (None, False) or _xml_key(row, 'ComponentPart') != 0
                   for row in (first, last))
            or _xml_contents(first, placement, omit_elements=markings)
            != _xml_contents(last, placement, omit_elements=markings)):
        return None
    for symbol in (old, new):
        if (_xml_key(symbol, 'PartType') != 'Net Port' or symbol.children('Pattern')
                or symbol.select('InternalConnections/IntCon') or len(symbol.parent.children('Part')) != 1):
            return None
        origins = symbol.children('Origin')
        if (len(origins) != 1 or _xml_contents(origins[0], ('X', 'Y'))[1:] != ((), ())
                or any((token := _xml_attribute(origins[0], axis)) is None or token.arguments[0].kind != 'number'
                       or token.arguments[0].unit for axis in 'XY')):
            return None
    if (_xml_contents(old.parent, ('Id', 'ComponentStyle'), omit_elements=('Part',))
            != _xml_contents(new.parent, ('Id', 'ComponentStyle'), omit_elements=('Part',))
            or _xml_contents(old, omit_elements=('Name', 'Origin', 'Shapes'))
            != _xml_contents(new, omit_elements=('Name', 'Origin', 'Shapes'))):
        return None
    shapes = old.child('Shapes'), new.child('Shapes')
    if None in shapes or _xml_contents(shapes[0], omit_elements=('Shape',)) != _xml_contents(shapes[1], omit_elements=('Shape',)):
        return None
    return _xml_wire_pair(*(row.path+'/@0' for row in styles))


def reference_placed_schematic_drawings(before, after, left, right, input_delta, *, source_model, actual, pin_matches=()):
    """Check printed symbol geometry in the local frame of its selected placed unit."""
    version, display = before.metadata.get('source_version'), before.metadata.get('units')
    if (source_model is None or display not in SCHEMATIC_SYMBOL_PRINT_UNITS.get(version, ())
            or (after.metadata.get('source_version'), after.metadata.get('units')) != (version, display)):
        return {}, {}
    vertex_tag = 'Item' if version == '4.3.0.5' else 'Point'
    if version != '4.3.0.5':
        pin_matches = ()
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if (match := _PLACED_SYMBOL_DRAWING_FIELD.fullmatch(path)) is not None:
            candidates[match['owner']].add(int(match['shape']))
        elif (match := _PLACED_SYMBOL_FRAME_FIELD.fullmatch(path)) is not None:
            candidates.setdefault(match['owner'], set())
    for owner in pin_matches:
        candidates.setdefault(owner, set())
    if not candidates:
        return {}, {}
    earlier, saved = (_placed_symbol_rows(doc, candidates, use_placed_name=True) for doc in (before, after))
    units = LengthUnits(display)
    model, syntax = {}, {}
    for owner in earlier.keys() & saved.keys():
        frame = _placed_symbol_frame(owner, earlier[owner], saved[owner], source_model, actual,
                                     left, right, input_delta, units)
        if frame is None:
            continue
        authored, reopened, axes, origin_proofs = frame
        old_part, new_part = earlier[owner][2], saved[owner][2]
        for field, (raw, _) in zip(('Width', 'Height'), axes, strict=True):
            path = owner+'/'+field
            if left.get(path) == right.get(path):
                continue
            source_field = 'Width' if raw == 'X' else 'Height'
            if proof := reference_dchxml_length_print(old_part, new_part, source_field, 1, owner, field,
                    authored[field], reopened[field], left, right, input_delta, units):
                model[path] = _PLACED_SYMBOL_FRAME_PRECISION
                syntax[proof] = _PLACED_SYMBOL_FRAME_PRECISION
        for axis, proof in zip(('X', 'Y'), origin_proofs or ('', ''), strict=True):
            path = owner+'/Origin_'+axis
            if proof and left.get(path) != right.get(path):
                model[path] = _PLACED_SYMBOL_FRAME_PRECISION
                syntax[proof] = _PLACED_SYMBOL_FRAME_PRECISION
        selector = (_legacy_net_port_selector(earlier[owner], saved[owner], authored, reopened)
                    if owner in pin_matches else None)
        if selector is None and not candidates[owner]:
            continue
        # The editor can reset the separately stored symbol origin.
        # The painted vertices still use the placed position and rotation.
        check_all_points = origin_proofs is None or selector is not None

        raw_old, raw_new = (_xml_records(row, 'Shapes', 'Shape') for row in (old_part, new_part))
        src_shapes = [row for row in authored.select('Shapes/Shape') if row['Enabled'] and not row['MarkingGenerated']]
        out_shapes = reopened.select('Shapes/Shape')
        if len({len(raw_old), len(raw_new), len(src_shapes), len(out_shapes)}) != 1:
            continue
        confirmed = 0
        ordinals = range(1, len(raw_old)+1) if selector is not None else candidates[owner]
        for ordinal in ordinals:
            if ordinal > len(raw_old):
                continue
            a, b, first, last = (rows[ordinal-1] for rows in (raw_old, raw_new, src_shapes, out_shapes))
            kind = _xml_key(a, 'Type')
            shape = last.path
            facts = (shape+'/'+name for name in
                     ('@record', 'Type', 'Enabled', 'MarkingGenerated', 'Locked', 'GroupRef', 'Pad', 'UserField'))
            if (kind not in _GEOMETRIC_DRAWINGS or _xml_contents(a, ('LineWidth',), omit_elements=('Points',))
                    != _xml_contents(b, ('LineWidth',), omit_elements=('Points',))
                    or _symbol_drawing_identity(first) != _symbol_drawing_identity(last)
                    or any(left.get(p) != right.get(p) for p in facts)):
                continue
            measurements = [(a, b, 'LineWidth', 1, shape, 'PenWidth', first['PenWidth'], last['PenWidth'])]
            vertices = _vertex_tables(a, b, (vertex_tag, vertex_tag))
            if vertices is None:
                continue
            _, old_points, new_points = vertices
            source_points, output_points = (row.select('Points_New/pt') for row in (first, last))
            if len({len(old_points), len(new_points), len(source_points), len(output_points)}) != 1:
                continue
            if check_all_points and not source_points:
                continue
            bounds = axes != _SYMBOL_AXES[0] and kind in _SYMBOL_BOXES and len(source_points) == 2
            for axis, (raw, sign) in zip(('X', 'Y'), axes):
                old_axis, new_axis = (_symbol_axis_order(points, raw, sign, bounds, units)
                                      for points in (old_points, new_points))
                src_axis = [point[axis] for point in source_points]
                if bounds:
                    src_axis.sort()
                for position, (x, y, authored_value, pt) in enumerate(zip(old_axis, new_axis, src_axis, output_points), 1):
                    measurements.append((x, y, raw, sign, f'{shape}/Points_New[1]/pt[{position}]', axis,
                                         authored_value, pt[axis]))
            verified = []
            complete = True
            for x, y, raw, sign, path, field, authored_value, reopened_value in measurements:
                proof = reference_dchxml_length_print(x, y, raw, sign, path, field, authored_value, reopened_value,
                                                      left, right, input_delta, units)
                if proof is None:
                    complete = False
                    if check_all_points and field != 'PenWidth':
                        break
                if proof:
                    verified.append((path+'/'+field, proof))
            else:
                confirmed += complete
                for path, proof in verified:
                    if path in left:
                        model[path] = _PLACED_SYMBOL_PRECISION
                    syntax[proof] = _PLACED_SYMBOL_PRECISION
        if selector is not None and confirmed and confirmed == len(raw_old):
            syntax[selector] = _NET_PORT_STYLE_SELECTOR
    return model, syntax


def reference_schematic_cached_geometry(before, after, left, right, input_delta, *, actual, cached_aligned=False):
    """Verify legacy printing on matched active symbols from a DCH input."""
    header = tuple((doc.metadata.get('source_version'), doc.metadata.get('units')) for doc in (before, after))
    version, display = header[0]
    if header[0] != header[1] or display not in SCHEMATIC_SYMBOL_PRINT_UNITS.get(version, ()):
        return {}, {}
    places = LEGACY_DCHXML_LENGTH_PLACES[display]
    vertex_tag = 'Item' if version == '4.3.0.5' else 'Point'
    cache = '/Schematic[1]/CacheLib[1]/Slots[1]'
    if not any(path.startswith(cache) and ('/Part[1]/Shapes[1]/' in path or '/Part[1]/Pins[1]/' in path
                                           or path.endswith(('/Part[1]/Origin_X', '/Part[1]/Origin_Y')))
               for path in left):
        return {}, {}

    tables = tuple(doc.select('/Source/Schematic/DesignCache') for doc in (before, after))
    if any(len(side) != 1 for side in tables):
        return {}, {}
    counts = tuple(_xml_key(side[0], 'Count') for side in tables)
    if type(counts[0]) is not int or counts[0] <= 0 or counts[0] != counts[1]:
        return {}, {}
    libraries = tuple(doc.select('/Source/Library') for doc in (before, after))
    if any(len(side) != 1 or _xml_key(side[0], 'Version') != version or _xml_key(side[0], 'Units') != display
           for side in libraries):
        return {}, {}
    slots = tuple(side[0].select('Components/Component')[:counts[0]] for side in libraries)
    if any(len(side) != counts[0] for side in slots):
        return {}, {}

    units = LengthUnits(display)
    source, output = input_delta
    modeled, serialized = {}, {}

    def unchanged(owner, names):
        return all(left.get(path) == right.get(path) and source.get(path) == output.get(path)
                   for path in (owner+'/'+name for name in names))

    def measure(first, last, field, sign, owner, *, model_field=None):
        a, b = (_xml_attribute(row, field) for row in (first, last))
        if a is None or b is None or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (a, b)):
            return None
        if a.values != b.values:
            evidence = reference_xml_retained_length(
                first, last, field, sign, owner, units, places, left, right, input_delta, model_field=model_field)
            return [evidence] if evidence is not None else None
        name = model_field or field
        path = owner+'/'+name
        if left.get(path) != right.get(path):
            return None
        if path in source or path in output:
            authored = source.get(path)
            if (authored is None or authored[:2] != ('number', 'shared length')
                    or units.from_shared(authored[2]) != sign*float(b.values[0])):
                return None
        return []

    def drawing_measurements(first, last, owner):
        kind = _xml_key(first, 'Type')
        text_anchor = version == '4.3.0.5' and kind == 'Text'
        omit = () if text_anchor else ('LineWidth',)
        if ((kind not in _GEOMETRIC_DRAWINGS and not text_anchor)
                or _xml_contents(first, omit, omit_elements=('Points',))
                != _xml_contents(last, omit, omit_elements=('Points',))
                or not unchanged(owner, ('@record', 'Type', 'GroupRef', 'Pad', 'Locked', 'Enabled'))):
            return None
        if text_anchor:
            if not unchanged(owner, ('TextAngle', 'FontName', 'FontSize', 'FontWidth', 'FontScale', 'TextAlign')):
                return None
            checked = []
        else:
            checked = measure(first, last, 'LineWidth', 1, owner, model_field='PenWidth')
        vertices = _vertex_tables(first, last, (vertex_tag, vertex_tag))
        if checked is None or vertices is None:
            return None
        _, old, new = vertices
        if not (len(old) == 1 if text_anchor else len(old) >= 2):
            return None
        for index, (a, b) in enumerate(zip(old, new, strict=True), 1):
            path = f'{owner}/Points_New[1]/pt[{index}]'
            for axis, sign in (('X', 1), ('Y', -1)):
                fields = measure(a, b, axis, sign, path)
                if fields is None:
                    return None
                checked.extend(fields)
        return checked

    def pin_measurements(first, last, owner):
        axes = tuple(field for field, _ in _PIN_AXES)
        if (_xml_contents(first, axes) != _xml_contents(last, axes)
                or not unchanged(owner, ('@record', 'Name', 'StringNumber', 'Orientation', 'ElectricType',
                                         'Type', 'GroupRef', 'Pad', 'Connector', 'Enabled'))):
            return None
        measurements = [measure(first, last, field, sign, owner) for field, sign in _PIN_AXES]
        if any(fields is None for fields in measurements) or not any(measurements):
            return None
        key = _xml_key(last, 'PadId')
        pins = actual.select(owner)
        if len(pins) != 1 or type(key) is not int:
            return None
        pin = pins[0]
        if key == -1:
            if pin.get('Pad') is not None:
                return None
        else:
            target = pin.get('Pad')
            if (key < 0 or not isinstance(target, Record)
                    or not unchanged(target.path, ('@record', 'StringNumber', 'Enabled'))
                    or not unchanged(target.parent.parent.path, ('@record', 'Name'))):
                return None
        return [evidence for fields in measurements for evidence in fields]

    def account(measurements, rule):
        for field, raw, changed in measurements or ():
            if changed:
                modeled[field] = rule
            serialized[raw] = rule

    for index, (first, last) in enumerate(zip(*slots, strict=True), 1):
        key = _xml_key(first, 'ComponentStyle')
        if not key or key != _xml_key(last, 'ComponentStyle'):
            continue
        earlier, saved = (row.children('Part') for row in (first, last))
        if len(earlier) != len(saved):
            continue
        for variant, (old, new) in enumerate(zip(earlier, saved, strict=True), 1):
            owner = f'{cache}/Slot[{index}]/Definition[{variant}]/Part[1]'
            identity = project_xml_part_identity(old)
            if (identity != project_xml_part_identity(new)
                    or not unchanged(owner, ('@record', 'Name', 'PartName', 'RefDes', 'PartType'))):
                continue
            unnamed = not identity[0]
            if unnamed:
                symbols = actual.select(owner)
                if (version != '4.3.0.5' or not cached_aligned
                        or identity[3:] != ('Free', 'Normal') or len(symbols) != 1 or symbols[0]['Name']):
                    continue
                if len(earlier) > 1:
                    parts = tuple(part.scalar('PartName') for part in earlier)
                    if (not all(parts) or len(parts) != len(set(parts))
                            or parts != tuple(part.scalar('PartName') for part in saved)):
                        continue
            first_origin, last_origin = (row.child('Origin') for row in (old, new))
            if (first_origin is None or last_origin is None
                    or _xml_contents(first_origin, ('X', 'Y')) != _xml_contents(last_origin, ('X', 'Y'))):
                continue
            anchors = [measure(first_origin, last_origin, axis, sign, owner, model_field='Origin_'+axis)
                       for axis, sign in (('X', 1), ('Y', -1))]
            if any(fields is None for fields in anchors):
                continue
            for fields in anchors:
                account(fields, _SCHEMATIC_CACHE_ORIGIN_RULE)
            for section, kind, measure_item, rule in (
                ('Shapes', 'Shape', drawing_measurements, _SCHEMATIC_CACHE_DRAWING_RULE),
                ('Pins', 'Pin', pin_measurements, _SCHEMATIC_CACHE_PIN_RULE),
            ):
                if unnamed and section == 'Pins':
                    continue
                first_items, last_items = (row.select(f'{section}/{kind}') for row in (old, new))
                if len(first_items) == len(last_items):
                    for position, (a, b) in enumerate(zip(first_items, last_items, strict=True), 1):
                        path = f'{owner}/{section}[1]/{kind}[{position}]'
                        account(measure_item(a, b, path), rule)
    return modeled, serialized
