"""Verify PCB placement coordinates, including compensated DIP frames."""

from collections import Counter, defaultdict
from decimal import Decimal
from fractions import Fraction
import math
import re

from diptracelib import _diptrace_native, pattern_bounds
from diptracelib.common.measurements import LengthUnits, UNIT_NAMES
from diptracelib.common.source_tree import SourceElement

from .acceptance import (
    PCB_PLACEMENT_ANGLE_GRID, _BINARY_COORDINATE_LIMIT, _PAD_ORDINAL, _PCB_ASC_LENGTH_STEP, _PCB_ASC_PAD_CORNER_PRECISION,
    _PCB_ASC_PLACEMENT_ANGLE_PRECISION,
    _PCB_MARKING_SELECTOR, _PCB_OBJECT_MONO, _PCB_PLACED_EXTENT, _PCB_PLACED_OWNER, _PCB_UNASSIGNED_SHIELD,
    _PCB_PLACED_PATH, _PCB_XML_CACHED_PAD_NOTE, _PCB_XML_PATTERN_OWNER, _asc_scalar, _exact_xml_length, _number_equals,
    _pcb_asc_printed_length, _pcb_markings_rotate,
    _order_with_insertions, _pcb_asc_pad_owner_pairs, _pcb_owner_unchanged, _pcb_rotation,
    _pcb_xml_pad_pair, _pcb_xml_pattern_pair, _pcb_xml_patterns, _pcb_xml_placed_anchor_fields,
    _pcb_xml_placed_pattern_pairs, _pcb_xml_placement_rows,
    _same_pcb_pad, _same_pcb_placement, _same_pcb_world_anchor,
    _same_pcb_xml_placement_units, _wire_grid, _within_extent_roundoff, _xml_attribute, _xml_contents, _xml_key, _xml_pad_label,
    _xml_records, _xml_subtree_rules, _xml_unique_keys, _xml_wire_pair,
    reference_xml_retained_length,
)
from .asc_frames import asc_placement_frame
from .cache_order import PCB_CACHE_PART_IDENTITY
from .comparison import model_changes
from .pcb_generated_markings import RULE as _CALCULATED_MARKING
from .pcb_trace_precision import _paired_rows


_ASC_RULE = 'pcb-asc-placement-position-precision'
_XML_RULE = 'pcb-xml-placement-position-precision'
_XML_RETURN_GRID = 'pcb-xml-placement-return-grid'
_HOLE_RULE = 'pcb-asc-mounting-hole-diameter-precision'
_XML_RETAINED_HOLE = 'pcb-xml-retained-footprint-hole'
ASC_FRAME_NOTICE = 'asc-footprint-frame'
DIP_FRAME_NOTICE = 'binary-footprint-frame'
_DIP_FRAME = 'pcb-dip-compensated-placement-frame'
_DIP_FRAME_GRID = 'pcb-dip-compensated-anchor-grid'
_DIP_PIVOT_GRID = 'pcb-dip-compensated-pivot-grid'
_DIP_PLACEMENT_GRID = 'pcb-dip-placement-coordinate-grid'
_DIP_PLACED_TEXT_ANGLE_GRID = 'pcb-dip-placed-text-angle-grid'
_DIP_HALF_TICK = Decimal('.00005')
DIP_PLACEMENT_EXTENT = 'pcb-dip-measured-placement-grid'
_DIP_CACHED_SELECTION = 'pcb-dip-remeasured-cached-selection'
_XML_DIP_EXTENT = 'pcb-xml-repeated-dip-placement-extent'
_ASC_EXTENT = 'pcb-asc-measured-placement-grid'
_ASC_REPEAT_EXTENT = 'pcb-asc-recomputed-save-extent'
_DIP_PAD_GRID = 'pcb-dip-pad-local-grid'
_POSITIONAL_PAD_GRID = 'pcb-positional-placed-pad-grid'
_MODEL_OFFSET_GRID = 'pcb-positional-model-offset-grid'
_MODEL_OFFSET = re.compile(rf'(?P<pattern>{_PCB_XML_PATTERN_OWNER})/Model3D\[1\]/Offset\[1\]/[XYZ]')
_IPC_ANCHOR = re.compile(rf'(?P<pattern>{_PCB_XML_PATTERN_OWNER})/Model3D\[1\]/IPC_[XY]Off')
_IPC_AXES = ('IPC_XOff', 'IPC_YOff')
_MODEL_FILE_FIELDS = ('Model3DFile', 'Model3DFile_Variable')
_MODEL_FIELDS = (*_MODEL_FILE_FIELDS, 'Type', 'Units', 'Mirror', 'NoSearch')
_MODEL_VECTORS = ('Rotate', 'Offset', 'Zoom')
_CACHED_SIZE_RULE = 'pcb-positional-cached-selection-size-grid'
_CACHED_SPACING_RULE = 'pcb-positional-cached-generator-spacing-grid'
_CACHED_LAND_RULE = 'pcb-positional-cached-pad-template-grid'
_CACHED_DRILL_RULE = 'pcb-positional-cached-drill-template-grid'
_PLACED_SPACING_RULE = 'pcb-positional-placed-generator-spacing-grid'
_PLACEMENT_ORIGIN_RULE = 'pcb-positional-placement-origin-grid'
_PLACEMENT_ORIGIN = re.compile(rf'(?P<placement>{_PCB_PLACED_PATH})/Pattern\[1\]/Origin[XY]')
_PAD_TEMPLATE = ('PadShape', 'PadHoleType', 'SurfacePad')
_GENERATOR = ('Number1', 'Number2', 'LockProperties', *(f'VariableParameter{i}' for i in range(1, 6)))
_SPACING = ('Spacing1', 'Spacing2', 'Spacing3')
_XML_FOOTPRINT_SIZES = ('Width', 'Height')
_XML_FOOTPRINT_ORIGIN = ('OriginX', 'OriginY')
_XML_MODEL_LENGTHS = {'Model3D[1]/AutoHeight', *(f'Model3D[1]/Offset[1]/{axis}' for axis in 'XYZ')}
_XML_PLACED_LENGTH_FIELDS = {*_XML_FOOTPRINT_SIZES, *_SPACING, *_XML_MODEL_LENGTHS}
_XML_CACHED_LENGTH_FIELDS = _XML_PLACED_LENGTH_FIELDS.union(_XML_FOOTPRINT_ORIGIN)
_XML_FOOTPRINT_LENGTH_RULE = 'pcb-xml-declared-footprint-length-units'
_XML_MODEL_LENGTH_RULE = 'pcb-xml-model-transform-length-units'
_XML_REMEASURED_EXTENT_RULE = 'pcb-xml-remeasured-placement-extent'
_CACHED_LENGTH_GROUPS = (
    (('Width', 'Height'), (), _CACHED_SIZE_RULE),
    (_SPACING, _GENERATOR, _CACHED_SPACING_RULE),
    (('PadWidth', 'PadHeight'), _PAD_TEMPLATE, _CACHED_LAND_RULE),
    (('PadHole', 'PadHoleH'), _PAD_TEMPLATE, _CACHED_DRILL_RULE),
)
_CACHED_LENGTH_FIELDS = {field for fields, _, _ in _CACHED_LENGTH_GROUPS for field in fields}
_PLACED_LENGTH_GROUPS = ((_SPACING, _GENERATOR, _PLACED_SPACING_RULE),)
_FOOTPRINT_LENGTH = re.compile(rf'(?P<pattern>{_PCB_XML_PATTERN_OWNER})/(?P<field>\w+)')
_FIXED_MARKING_GRID = 'pcb-positional-fixed-marking-grid'
_FIXED_MARKING_AXIS = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})/{_PCB_MARKING_SELECTOR}[XY]')
_OWNERS = '/Board[1]/Components[1]/'
_IDENTITY = ('@record', 'RefDes', 'HiddenId', 'BottomSide', 'Flipped', 'HorizontalFlip', 'Angle', 'Group',
             'Pattern[1]/Type', 'Pattern[1]/OriginX', 'Pattern[1]/OriginY')
_ASC_POSITION_IDENTITY = tuple(field for field in _IDENTITY if field != 'Angle')
_FRAME_IDENTITY = (*(field for field in _IDENTITY[:-2] if field != 'Angle'), 'Name', 'UpdateId', 'Pattern[1]/Name')
_EXTENT_IDENTITY = (*_FRAME_IDENTITY, 'ShowFiducial')
_POSE = ('X', 'Y', 'Angle', 'Pattern[1]/OriginX', 'Pattern[1]/OriginY')
_BODY_COLLECTIONS = ('/Pattern[1]/Pads[1]', '/Pattern[1]/Shapes[1]', '/Pattern[1]/Holes[1]')
_LENGTH = ('number', 'shared length')
_PAD_LOCAL = re.compile(rf'(?P<pad>{_PCB_PLACED_PATH}/Pattern\[1\]/Pads\[1\]/Pad\[\d+\])/(?P<field>.+)')
_PAD_CONTOUR = re.compile(r'PadPoints_New\[1\]/pt\[\d+\]/[XY]')
_ASC_PAD_CONTOUR = re.compile(
    rf'(?P<owner>(?P<pattern>{_PCB_XML_PATTERN_OWNER}){_PAD_ORDINAL})/PadPoints_New\[1\]/pt\[\d+\]/[XY]'
)
_ASC_INACTIVE_CONTOUR_RULE = 'pcb-asc-inactive-pad-contour-precision'
_ASC_ACTIVE_CONTOUR_RULE = 'pcb-asc-active-pad-contour-precision'
_PAD_POSITION = re.compile(rf'(?P<pattern>{_PCB_XML_PATTERN_OWNER}){_PAD_ORDINAL}/[XY]')
_ASC_PLACED_PAD_RULE = 'pcb-asc-placed-pad-position-precision'
_ASC_CACHED_PAD_RULE = 'pcb-asc-cached-pad-position-precision'
_ASC_CACHED_EXTENT_RULE = 'pcb-asc-cached-footprint-extent-precision'
_ASC_PLACED_EXTENT_RULE = 'pcb-asc-placed-footprint-extent-precision'
_XML_PAD_POSITION_RULE = 'pcb-xml-pad-position-precision'
_PAD_SIZES = frozenset(('PadWidth_New', 'PadHeight_New', 'PadHole', 'PadHoleH'))
_PAD_OFFSETS = frozenset(('PadShape_X', 'PadShape_Y'))
_PLACED_HOLE = re.compile(rf'(?P<placement>{_PCB_PLACED_PATH})/Pattern\[1\]/Holes\[1\]/Hole\[\d+\]/(?:X|Y|Diam|HoleDiam)')
_HOLE_FIELDS = ('X', 'Y', 'Diam', 'HoleDiam')
_HOLE_GRID = 'pcb-positional-placed-hole-grid'
_COORDINATE_ENDINGS = ('/X', '/Y', '/X1', '/Y1', '/X2', '/Y2', '/XD', '/YD',
                       'OriginX', 'OriginY', 'SilkX', 'SilkY', 'AssyX', 'AssyY')


def _wire_number(value):
    return type(value) in (int, float) and math.isfinite(value) and abs(value) <= _BINARY_COORDINATE_LIMIT


def _asc_print(row, value, step):
    if row.kind != 'number' or row.unit:
        return False
    printed = Fraction(row.value)
    return (printed/step).denominator == 1 and 2*abs(printed-value) <= step


def _same_relative_position(vertex, origin, coordinate, modeled_origin):
    values = (vertex, -origin, -coordinate, modeled_origin)
    return (all(math.isfinite(value) for value in values)
            and abs(math.fsum(values)) <= math.fsum(map(math.ulp, values)))


def xml_length_after_dip(old, new, source, binary, reopened, units, sign):
    """Prove both displayed tokens and the intermediate binary length."""
    return (old is not None and old.arguments[0].kind == 'number' and not old.arguments[0].unit
            and math.isfinite(float(old.values[0])) and _wire_number(source)
            and sign*units.to_shared(old.values[0]) == source and _wire_grid(source) == binary
            and _exact_xml_length(new, binary, reopened, units, sign))


def _placement_identity(row):
    return tuple(row.get(field) for field in ('RefDes', 'Name', 'HiddenId'))


def _nearest_dip_tick(expected, value):
    return (abs(expected) <= _BINARY_COORDINATE_LIMIT and _wire_number(value) and value == _wire_grid(value)
            and abs(Decimal(str(value))-expected) <= _DIP_HALF_TICK)


def _nearest_translated_dip_tick(coordinate, shift, expected, saved):
    if _nearest_dip_tick(expected, saved):
        return True
    # Translation takes place in binary floating point before DIP rounds it.
    translated = Decimal(str(coordinate + float(shift)))
    return (abs(translated - Decimal(str(saved))) == _DIP_HALF_TICK
            and _nearest_dip_tick(translated, saved))


def _asc_model_transform(owner, model, vectors, *, cached):
    prefix = 'cl_' if cached else ''
    sections = owner.children(prefix+'Model3D')
    if len(sections) != 1 or sections[0].arguments:
        return False
    fields = {name: _asc_scalar(sections[0], prefix+name) for name in (*_MODEL_FILE_FIELDS, 'ModelType')}
    if (any(field is None for field in fields.values())
            or any(fields[name].values != (model[name],) for name in _MODEL_FILE_FIELDS)
            or fields['ModelType'].values != (model['Type'],)):
        return False
    rows = sections[0].children(prefix+'pt')
    if len(rows) != 1 or rows[0].children() or len(rows[0].arguments) != 12:
        return False
    rotation, offset, zoom = vectors
    arguments = rows[0].arguments
    flags = tuple('Y' if model[name] else 'N' for name in ('Mirror', 'NoSearch'))
    return (all(token.kind == 'number' and not token.unit for token in (*arguments[:9], arguments[11]))
            and tuple(map(float, rows[0].values[:9])) == (*rotation, *offset, *zoom)
            and rows[0].values[9:] == (*flags, model['Units']))


def _same_footprint_owner(first, last, *, cached, multipart=False):
    if any(first.get(key) != last.get(key) for key in ('Name', 'Type', 'PatternOrientation')):
        return False
    earlier, saved = first.parent, last.parent
    if not cached:
        return (_placement_identity(earlier) == _placement_identity(saved)
                and all(earlier.get(key) == saved.get(key)
                        for key in ('BottomSide', 'Flipped', 'HorizontalFlip')))
    definitions = [owner.parent.children('Definition') for owner in (earlier, saved)]
    if all(len(rows) == 1 for rows in definitions):
        parts = [owner.select('Part') for owner in (earlier, saved)]
        return (all(len(table) == 1 for table in parts)
                and all(parts[0][0].get(key) == parts[1][0].get(key)
                        for key in ('Name', 'PartName', 'PartType', 'RefDes')))
    if not multipart or any(row.child_count('Part') != 1 for slot in definitions for row in slot):
        return False
    parts = [[row.one('Part') for row in slot] for slot in definitions]
    old, new = (tuple(tuple(part.get(field) for field in PCB_CACHE_PART_IDENTITY) for part in roster) for roster in parts)
    return bool(old) and old == new and len(set(old)) == len(old)


def _asc_cached_footprint(tree, pattern):
    ordinal = pattern.parent.parent.ordinal
    slots = tree.select(f'/Board/CacheLib/cl_Components/cl_Component[{ordinal+1}]')
    if len(slots) != 1:
        return None
    footprints = slots[0].children('cl_Pattern')
    parts = slots[0].children('cl_Part')
    part = pattern.parent.one('Part')
    if (len(footprints) == len(parts) == 1 and footprints[0].values == (pattern['Name'],)
            and parts[0].values == (part['Name'], part['RefDes'])):
        return footprints[0]
    return None


def _asc_positional_footprint(tree, pattern, *, cached):
    if cached:
        return _asc_cached_footprint(tree, pattern)
    placements = tree.select(f'/Board/Components/Component[{pattern.parent.ordinal+1}]')
    return next((row for row in placements if asc_placement_frame(row, pattern.parent, pattern)), None)


def pcb_positional_model_offset_grid(before, after, left, right, *, load_asc=None):
    """Verify the saved local 3D translation of the same model and footprint."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = {}
    for path in left.keys() & right.keys():
        if (path.endswith(('/Offset[1]/X', '/Offset[1]/Y', '/Offset[1]/Z'))
                and (match := _MODEL_OFFSET.fullmatch(path)) is not None
                and match['definition'] in (None, '1')):
            candidates[match['pattern']] = match
    rules = {}
    for path, match in candidates.items():
        footprints = [doc.select(path) for doc in (before, after)]
        if any(len(rows) != 1 for rows in footprints):
            continue
        first, last = (rows[0] for rows in footprints)
        cached = match['slot'] is not None
        if not _same_footprint_owner(first, last, cached=cached):
            continue
        old, new = (row.child('Model3D') for row in (first, last))
        if (old is None or new is None or not old['Model3DFile']
                or any(old.get(field) != new.get(field) for field in _MODEL_FIELDS)
                or any(row.child_count(tag) != 1 for row in (old, new) for tag in _MODEL_VECTORS)):
            continue
        vectors = [tuple(tuple(row.one(tag)[axis] for axis in 'XYZ') for tag in _MODEL_VECTORS)
                   for row in (old, new)]
        (old_rotate, old_offset, old_zoom), (rotate, offset, zoom) = vectors
        if (old_rotate != rotate or old_zoom != zoom
                or any(not _wire_number(a) or not _wire_number(b) or _wire_grid(a) != b
                       for a, b in zip(old_offset, offset, strict=True))):
            continue
        if load_asc is not None:
            owner = _asc_positional_footprint(load_asc(), last, cached=cached)
            if owner is None or not _asc_model_transform(owner, new, vectors[1], cached=cached):
                continue
        for axis, a, b in zip('XYZ', old_offset, offset, strict=True):
            entry = new.path+'/Offset[1]/'+axis
            if a != b and left.get(entry) == (*_LENGTH, a) and right.get(entry) == (*_LENGTH, b):
                rules[entry] = _MODEL_OFFSET_GRID
    return rules


def pcb_dip_ipc_anchor_grid(before, after, left, right, *, rebased):
    """Verify rounding of the 3D anchor in the same footprint and placement frame."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = {}
    for path in left.keys() & right.keys():
        if (path.endswith(_IPC_AXES) and left[path] != right[path] and (match := _IPC_ANCHOR.fullmatch(path))):
            candidates[match['pattern']] = match['slot'] is not None

    def on_grid(earlier, saved, fields):
        values = ((earlier.get(field), saved.get(field)) for field in fields)
        return all(_wire_number(a) and _wire_number(b) and _wire_grid(a) == b for a, b in values)

    rules = {}
    for owner, cached in candidates.items():
        old, new = (doc.select(owner) for doc in (before, after))
        if len(old) != 1 or len(new) != 1:
            continue
        first, last = old[0], new[0]
        if (first.get('Name_Unique') != last.get('Name_Unique')
                or not _same_footprint_owner(first, last, cached=cached, multipart=True)
                or not on_grid(first, last, ('OriginX', 'OriginY'))):
            continue
        if not cached:
            a, b = first.parent, last.parent
            if a.path in rebased or a.get('Angle') != b.get('Angle') or not on_grid(a, b, ('X', 'Y')):
                continue
        a, b = (pattern.child('Model3D') for pattern in (first, last))
        if (a is None or b is None or any(a.get(field) != b.get(field) for field in _MODEL_FIELDS)
                or any(row.child_count(group) != 1 for row in (a, b) for group in _MODEL_VECTORS)
                or any(a.one(group)[axis] != b.one(group)[axis] for group in ('Rotate', 'Zoom') for axis in 'XYZ')
                or not on_grid(a.one('Offset'), b.one('Offset'), 'XYZ')
                or not on_grid(a, b, _IPC_AXES)):
            continue
        for field in _IPC_AXES:
            path = b.path+'/'+field
            if (a[field] != b[field] and left.get(path) == (*_LENGTH, a[field])
                    and right.get(path) == (*_LENGTH, b[field])):
                rules[path] = 'pcb-dip-model-ipc-anchor-grid'
    return rules


def _footprint_length_group(first, last, raw, lengths, selectors, *, prefix):
    if any(first.get(field) != last.get(field) for field in selectors):
        return False
    for field in lengths:
        old, new = first.get(field), last.get(field)
        if (not _wire_number(old) or not _wire_number(new) or _wire_grid(old) != new
                or (old > 0) != (new > 0) or (old < 0) != (new < 0)):
            return False
        if raw is not None:
            declaration = _asc_scalar(raw, prefix+field)
            if (declaration is None or declaration.arguments[0].kind != 'number' or declaration.arguments[0].unit
                    or float(declaration.values[0]) != new):
                return False
    if raw is not None:
        for field in selectors:
            value = last.get(field)
            if isinstance(value, bool):
                value = 'Y' if value else 'N'
            declaration = _asc_scalar(raw, prefix+field)
            if declaration is None or declaration.values != (value,):
                return False
    return True


def pcb_positional_footprint_lengths_grid(before, after, left, right, *, load_asc=None, multipart=False):
    """Verify explicitly stored footprint lengths on the four-place positional grid."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if (path.rpartition('/')[2] in _CACHED_LENGTH_FIELDS and (match := _FOOTPRINT_LENGTH.fullmatch(path)) is not None
                and (match['slot'] is not None or match['field'] in _SPACING)
                and left[path] != right[path] and left[path][:2] == right[path][:2] == _LENGTH):
            candidates[match['pattern'], match['slot'] is not None].add(match['field'])
    rules = {}
    for (path, cached), fields in candidates.items():
        earlier, saved = (doc.select(path) for doc in (before, after))
        if len(earlier) != 1 or len(saved) != 1:
            continue
        first, last = earlier[0], saved[0]
        if not _same_footprint_owner(first, last, cached=cached, multipart=multipart):
            continue
        raw = _asc_positional_footprint(load_asc(), last, cached=cached) if load_asc is not None else None
        if load_asc is not None and raw is None:
            continue
        groups = _CACHED_LENGTH_GROUPS if cached else _PLACED_LENGTH_GROUPS
        prefix = 'cl_' if cached else ''
        for lengths, selectors, rule in groups:
            relevant = fields.intersection(lengths)
            if relevant and _footprint_length_group(first, last, raw, lengths, selectors, prefix=prefix):
                rules.update((path+'/'+field, rule) for field in relevant)
    return rules


def _xml_model_lengths(first, last, template, units, fields):
    a, b = (pattern.child('Model3D') for pattern in (first, last))
    wire = template.child('Model3D')
    if (a is None or b is None or wire is None or len(template.children('Model3D')) != 1
            or any(a.get(field) != b.get(field) for field in (*_MODEL_FIELDS, 'KeepPins'))):
        return {}
    model_type = {0: 'File', 1: 'IPC-7351', 2: 'Outline'}.get(a['Type'])
    model_units = {-1: 'Wings', 0: 'mm', 1: 'mil', 2: 'inch', 3: 'Wings'}.get(a['Units'])
    if (model_type is None or model_units is None
            or _xml_key(wire, 'Type') != model_type or _xml_key(wire, 'Units') != model_units
            or any(_xml_key(wire, flag) is not a[flag] for flag in ('KeepPins', 'Mirror', 'NoSearch'))):
        return {}
    filename = wire.child('Filename')
    written_file = tuple(filename.scalar(key, '') or '' for key in ('Path', 'Var')) if filename else ('', '')
    if written_file != tuple(a[key] for key in _MODEL_FILE_FIELDS):
        return {}
    if any(len(row.children(tag)) != 1 for row in (a, b, wire) for tag in _MODEL_VECTORS):
        return {}
    for tag in ('Rotate', 'Zoom'):
        start, saved, written = (row.one(tag) for row in (a, b, wire))
        if any(start[axis] != saved[axis] or not _number_equals(_xml_key(written, axis), start[axis])
               for axis in 'XYZ'):
            return {}
    start, saved, written = (row.one('Offset') for row in (a, b, wire))
    if not all(_exact_xml_length(_xml_attribute(written, axis), start[axis], saved[axis], units, sign)
               for axis, sign in zip('XYZ', (1, -1, 1), strict=True)):
        return {}
    verified = {f'Model3D[1]/Offset[1]/{axis}' for axis in 'XYZ'}
    if _exact_xml_length(_xml_attribute(wire, 'AutoHeight'), a['AutoHeight'], b['AutoHeight'], units):
        verified.add('Model3D[1]/AutoHeight')
    return {last.path+'/'+field: _XML_MODEL_LENGTH_RULE for field in fields & verified}


def _xml_footprint_header_matches(first, last, wire, *, cached):
    if (not _same_footprint_owner(first, last, cached=cached, multipart=True)
            or (wire.scalar('Name', '') or '') != last['Name']):
        return False
    angle = first['PatternOrientation']
    return _number_equals(_xml_key(wire, 'Orientation'), angle*90 if angle in (0, 1, 2, 3) else angle)


def pcb_xml_declared_footprint_lengths(first, last, wire, units, fields, *, cached):
    """Verify lengths on the selected template, independently of calculated dimensions."""
    if not _xml_footprint_header_matches(first, last, wire, cached=cached):
        return {}
    verified = {field for field in fields.intersection(_XML_FOOTPRINT_SIZES)
                if _exact_xml_length(_xml_attribute(wire, field), first[field], last[field], units)}
    if fields.intersection(_SPACING) and all(first[key] == last[key] for key in _GENERATOR):
        selectors = (('Number1', 'Int1'), ('Number2', 'Int2'), ('LockProperties', 'LockTypeChange'))
        if all(_xml_key(wire, name) == last[key] for key, name in selectors):
            verified.update(field for field in fields.intersection(_SPACING)
                            if _exact_xml_length(_xml_attribute(wire, 'Float'+field[-1]), first[field], last[field], units))
    if cached and fields.intersection(_XML_FOOTPRINT_ORIGIN) and len(wire.children('Origin')) == 1:
        origin = wire.one('Origin')
        verified.update(field for field, sign in zip(_XML_FOOTPRINT_ORIGIN, (1, -1), strict=True) if field in fields
                        and _exact_xml_length(_xml_attribute(origin, field[-1]), first[field], last[field], units, sign))
    rules = {last.path+'/'+field: _XML_FOOTPRINT_LENGTH_RULE for field in verified}
    if model_fields := fields.intersection(_XML_MODEL_LENGTHS):
        rules.update(_xml_model_lengths(first, last, wire, units, model_fields))
    return rules


def pcb_xml_remeasured_placement_extents(before, after, left, right, candidates, units, *, verified, rules):
    """Verify DIP grid dimensions which XML rebuilds from the retained placed body."""
    blocked = set()
    for path in left.keys() | right.keys():
        if (path not in verified and path not in rules and left.get(path) != right.get(path)
                and (owner := _PCB_PLACED_OWNER.match(path)) is not None and owner[0] in candidates
                and path[owner.end():].startswith(_BODY_COLLECTIONS)):
            blocked.add(owner[0])
    found = {}
    for owner in candidates.keys() - blocked:
        first, last, wire, axes = candidates[owner]
        if (not _xml_footprint_header_matches(first, last, wire, cached=False)
                or any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in _EXTENT_IDENTITY)
                or any((path := owner+'/'+field) not in verified and path not in rules
                       and left.get(path) != right.get(path) for field in _POSE)
                or any(_hides_fiducials(doc, pattern.parent, pattern)
                       for doc, pattern in ((before, first), (after, last)))):
            continue
        try:
            a, b = map(pattern_bounds, (first, last))
        except ValueError:
            continue
        if a is None or b is None:
            continue
        for axis in axes:
            path = last.path+'/'+axis
            old, new = first[axis], last[axis]
            start, end = (getattr(bounds, axis.lower()) for bounds in (a, b))
            if (not _wire_number(start) or not _within_extent_roundoff(start, end) or not _within_extent_roundoff(new, end)
                    or old != _wire_grid(start) or left.get(path) != (*_LENGTH, old)
                    or right.get(path) != (*_LENGTH, new)):
                continue
            declared = units.to_shared(units.from_shared(old))
            if _exact_xml_length(_xml_attribute(wire, axis), old, declared, units):
                found[path] = _XML_REMEASURED_EXTENT_RULE
    return found


def _cross(a, b, c):
    return (b[0]-a[0])*(c[1]-a[1]) - (b[1]-a[1])*(c[0]-a[0])


def same_drawing_vertex_topology(kind, first, last):
    if not first or len(first) != len(last) or not len(set(zip(first, last))) == len(set(first)) == len(set(last)):
        return False
    # Opposite corners of a box control the extent independently along each axis.
    return kind not in (2, 3, 4, 5) or all(len(set(a)) == len(set(b)) for a, b in zip(zip(*first), zip(*last), strict=True))


def _simple_winding(vertices):
    """Return the winding of an ordered, nondegenerate simple copper polygon."""
    if len(vertices) > 1 and vertices[0] == vertices[-1]:
        vertices = vertices[:-1]
    size = len(vertices)
    if size < 3 or len(set(vertices)) != size:
        return 0
    edges = list(zip(vertices, vertices[1:]+vertices[:1], strict=True))
    intervals = sorted((min(a[0], b[0]), max(a[0], b[0]), min(a[1], b[1]), max(a[1], b[1]), i)
                       for i, (a, b) in enumerate(edges))
    active = []
    for low_x, high_x, low_y, high_y, i in intervals:
        a, b = edges[i]
        active = [item for item in active if item[0] >= low_x]
        for _, other_low_y, other_high_y, j in active:
            if high_y < other_low_y or other_high_y < low_y or (i-j) % size in (1, size-1):
                continue
            c, d = edges[j]
            if _cross(a, b, c)*_cross(a, b, d) <= 0 and _cross(c, d, a)*_cross(c, d, b) <= 0:
                return 0
        active.append((high_x, low_y, high_y, i))
    # Reject adjacent edges folding back over one another as well.
    for first, last in zip(edges, edges[1:]+edges[:1], strict=True):
        a, b = first
        c = last[1]
        if _cross(a, b, c) == 0 and sum((x-y)*(z-y) for x, y, z in zip(a, b, c, strict=True)) > 0:
            return 0
    area = sum(a[0]*b[1] - a[1]*b[0] for a, b in edges)
    return (area > 0) - (area < 0)


def preserves_polygon_winding(before, after, points_path, *, retained_coincidences=False):
    contours = []
    for document in (before, after):
        points = tuple(tuple(row[axis] for axis in 'XY') for row in document.select(points_path))
        if any(not _wire_number(value) for point in points for value in point):
            return False
        contours.append(tuple(tuple(Fraction(str(value)) for value in point) for point in points))
    old, new = contours
    if len(old) != len(new) or len(set(old)) != len(set(new)):
        return False
    if retained_coincidences:
        # Compare the entire sequence before omitting zero-length edges from the area test.
        original_repeats, saved_repeats = (
            tuple(i for i, (a, b) in enumerate(zip(points, points[1:]+points[:1], strict=True)) if a == b)
            for points in contours
        )
        if original_repeats != saved_repeats:
            return False
        repeats = set(original_repeats)
        old, new = (tuple(point for i, point in enumerate(points) if i not in repeats) for points in contours)
    winding = _simple_winding(old)
    return bool(winding and _simple_winding(new) == winding)


def reference_pcb_asc_board_outline(before, after, left, right, input_delta):
    """Verify the exact print of the same straight-edged board outline."""
    if not any(path.startswith('/Board[1]/Points[1]/pt[') for path in left):
        return {}, {}
    tables = [tree.select('/Board/Points') for tree in (before, after)]
    if any(len(rows) != 1 or rows[0].arguments for rows in tables):
        return {}, {}
    rows = [table[0].children() for table in tables]
    if len(rows[0]) != len(rows[1]) or len(rows[0]) < 3:
        return {}, {}
    contours = [[], []]
    modeled, serialized = {}, {}
    rule = 'pcb-asc-board-outline-precision'
    for old, new in zip(*rows, strict=True):
        if (old.path != new.path or any(row.kind != 'pt' or row.children() or len(row.arguments) != 3
                                       or row.values[2] != 'N' for row in (old, new))
                or not _pcb_owner_unchanged(left, right, input_delta, new.path, ('@record', 'Arc'))):
            return {}, {}
        for column, axis in enumerate('XY'):
            a, b = (row.arguments[column] for row in (old, new))
            if any(atom.kind != 'number' or atom.unit for atom in (a, b)):
                return {}, {}
            path = new.path+'/'+axis
            if a.value == b.value:
                if not _pcb_owner_unchanged(left, right, input_delta, new.path, (axis,)):
                    return {}, {}
            elif _pcb_asc_printed_length(path, a, b, left, right, input_delta):
                modeled[path] = serialized[new.path+f'/@{column}'] = rule
            else:
                return {}, {}
        for contour, row in zip(contours, (old, new), strict=True):
            contour.append(tuple(Fraction(atom.value) for atom in row.arguments[:2]))
    if not modeled:
        return {}, {}
    # Some closed outlines repeat their first point explicitly.
    old, new = (tuple(points[:-1] if points[0] == points[-1] else points) for points in contours)
    winding = _simple_winding(old)
    if len(old) != len(new) or not winding or _simple_winding(new) != winding:
        return {}, {}
    return modeled, serialized


def pcb_asc_contour_evidence(original, reference, actual, left, right):
    """Capture the matched geometry before the canonical ASC model is released."""
    models = original, reference, actual
    if any(not hasattr(doc, 'select') for doc in models):
        return ()
    candidates = {}
    for path in left.keys() & right.keys():
        if left[path] != right[path] and (match := _ASC_PAD_CONTOUR.fullmatch(path)) is not None:
            candidates[match['owner']] = match

    def incoming(row):
        return {(use.source.path, use.name) for use in row.incoming()}

    contour = 'PadPoints_New/pt'
    evidence = []
    for owner, match in candidates.items():
        pads = [doc.select(owner) for doc in models]
        if any(len(rows) != 1 for rows in pads):
            continue
        authored, canonical, saved = (rows[0] for rows in pads)
        shape = authored['PadShape_New']
        if shape not in (0, 1, 2, 3) or not shape == canonical['PadShape_New'] == saved['PadShape_New']:
            continue
        active = shape == 3
        first, printed, last = (pad.select(contour) for pad in (authored, canonical, saved))
        if not len(first) == len(printed) == len(last) or not preserves_polygon_winding(
                canonical, saved, contour, retained_coincidences=not active):
            continue
        if active and (not incoming(authored) == incoming(canonical) == incoming(saved)
                       or any(not preserves_polygon_winding(authored, pad, contour) for pad in (canonical, saved))):
            continue
        for a, b, c in zip(first, printed, last, strict=True):
            if not incoming(a) == incoming(b) == incoming(c):
                break
            old, new = (a['X'], a['Y']), (c['X'], c['Y'])
            if not all(x == y or (active and _wire_number(x) and y == _wire_grid(x)) for x, y in zip(old, new, strict=True)):
                break
        else:
            vertices = tuple((b.path, (a['X'], a['Y']), (b['X'], b['Y'])) for a, b in zip(printed, last, strict=True))
            evidence.append((owner, match, active, vertices))
    return evidence


def _asc_contour_fields(raw, vertices, cached, left, right, input_delta, *, active):
    table, kind = ('cl_Point', 'cl_pt') if cached else ('PadPoints', 'pt')
    a, b = (row.children(table) for row in raw)
    if any(len(rows) != 1 or rows[0].arguments for rows in (a, b)):
        return ()
    first, last = a[0].children(), b[0].children()
    if not len(first) == len(last) == len(vertices):
        return ()

    fields = []
    for old, new, (point, printed, saved) in zip(first, last, vertices, strict=True):
        if (old.path != new.path or old.kind != kind or new.kind != kind
                or any(row.children() or len(row.arguments) != 2 for row in (old, new))):
            return ()
        for column, axis in enumerate('XY'):
            a, b = old.arguments[column], new.arguments[column]
            if (any(atom.kind != 'number' or atom.unit for atom in (a, b))
                    or not _number_equals(a.value, printed[column]) or not _number_equals(b.value, saved[column])):
                return ()
            if a.value == b.value:
                continue
            path = point+'/'+axis
            if not _pcb_asc_printed_length(path, a, b, left, right, input_delta, generated_grid=active):
                return ()
            fields.append((path, new.path+f'/@{column}'))
    return fields


def reference_pcb_asc_pad_contours(before, after, left, right, input_delta, *, evidence, verified):
    """Check both print grids while retaining pad identity, winding and vertex order."""
    vertices = {owner: (active, points) for owner, _, active, points in evidence}
    matches = (match for _, match, _, _ in evidence)
    modeled, serialized = {}, {}
    for owner, pair, cached, _ in _pcb_asc_pad_owner_pairs(
            before, after, matches, left, right, input_delta, verified=verified, measure_sizes=True):
        if (verified.get(owner+'/PadCorner') != _PCB_ASC_PAD_CORNER_PRECISION
                and not _pcb_owner_unchanged(left, right, input_delta, owner, ('PadCorner',))):
            continue
        active, points = vertices[owner]
        rule = _ASC_ACTIVE_CONTOUR_RULE if active else _ASC_INACTIVE_CONTOUR_RULE
        for model_path, wire_path in _asc_contour_fields(pair, points, cached, left, right, input_delta, active=active):
            modeled[model_path] = serialized[wire_path] = rule
    return modeled, serialized


def pcb_pad_position_evidence(original, reference, actual, left, right):
    """Match pad centres and their incoming references before releasing the reference model."""
    models = original, reference, actual
    if any(not hasattr(doc, 'select') for doc in models):
        return {}
    candidates = defaultdict(dict)
    for path in left.keys() & right.keys():
        match = _PAD_POSITION.fullmatch(path)
        if match is not None and match['definition'] in (None, '1') and left[path] != right[path]:
            candidates[match['pattern']][int(match['pad']) - 1] = match

    evidence = {}
    for owner, matches in candidates.items():
        pads = tuple(doc.select(owner+'/Pads/Pad') for doc in models)
        if len({len(side) for side in pads}) != 1:
            continue
        points = tuple(tuple((pad['X'], pad['Y']) for pad in side) for side in pads)
        # A legacy grid must preserve which terminals share a centre.
        if len({_coincident_pads(side) for side in points}) != 1:
            continue
        for index, match in matches.items():
            if not 0 <= index < len(pads[0]):
                continue
            old, printed, saved = (side[index] for side in pads)
            incoming = [{(use.source.path, use.name) for use in row.incoming()} for row in (old, printed, saved)]
            if incoming[0] == incoming[1] == incoming[2]:
                evidence[saved.path] = match, tuple(side[index] for side in points)
    return evidence


def pcb_xml_pad_position_evidence(original, reference, actual, left, right):
    """Keep matched owners and pad IDs before releasing the reference model."""
    evidence = pcb_pad_position_evidence(original, reference, actual, left, right)
    if not evidence:
        return {}
    models = original, reference, actual
    owners = {}
    pads = {}
    for path, (match, _) in evidence.items():
        pattern = match['pattern']
        cached = match['slot'] is not None
        if pattern not in owners:
            authored, earlier, written = (doc.one(pattern) for doc in models)
            owners[pattern] = (
                _same_footprint_owner(authored, earlier, cached=cached, multipart=True)
                and _same_footprint_owner(authored, written, cached=cached, multipart=True))
        if not owners[pattern]:
            continue
        previous, current = reference.one(path), actual.one(path)
        key = current.get('Id')
        if type(key) is int and key >= 0 and previous.get('Id') == key:
            pads[path] = match, key
    return pads


def _xml_pad_frame_matches(match, templates, placements, units, left, right, input_delta):
    first, last, bottom = templates
    owner = match['pattern']
    if match['placed'] is not None:
        parent = owner.removesuffix('/Pattern[1]')
        index = int(match['placed']) - 1
        if any(index >= len(rows) for rows in placements):
            return False
        previous, written = (rows[index] for rows in placements)
        if (not previous.scalar('RefDes') or previous.scalar('RefDes') != written.scalar('RefDes')
                or any(_xml_key(row, 'Id') != index for row in (previous, written))
                or not _pcb_owner_unchanged(left, right, input_delta, parent, ('Angle',))
                or any(reference_xml_retained_length(
                    previous, written, axis, sign, parent, units, 4, left, right, input_delta, allow_equal=True) is None
                    for axis, sign in zip('XY', (1, -1), strict=True))):
            return False
    old, new = first.child('Origin'), last.child('Origin')
    signs = (-1 if bottom else 1, -1)
    return (old is not None and new is not None and all(reference_xml_retained_length(
        old, new, axis, sign, owner, units, 4, left, right, input_delta,
        model_field='Origin'+axis, allow_equal=True) is not None for axis, sign in zip('XY', signs, strict=True)))


def reference_pcb_xml_pad_positions(before, after, left, right, input_delta, *, evidence, verified):
    """Check legacy mil or mm printing on the same assigned PCB pads."""
    profile, display = _same_pcb_xml_placement_units(before, after)
    if profile != '4.3.0.5' or display not in ('mm', 'mil'):
        return {}, {}
    units = LengthUnits(display)
    patterns = _pcb_xml_patterns(before), _pcb_xml_patterns(after)
    placements = tuple(tree.select('/Source/Board/Components/Component') for tree in (before, after))
    frames = {}
    modeled, serialized = {}, {}
    for path, (match, key) in evidence.items():
        pattern = match['pattern']
        if pattern not in frames:
            frames[pattern] = ((templates := _pcb_xml_pattern_pair(match, patterns)) is not None
                               and _xml_pad_frame_matches(match, templates, placements, units, left, right, input_delta))
        if not frames[pattern]:
            continue
        omit = ('Name',) if verified.get(path+'/Name') == _PCB_XML_CACHED_PAD_NOTE else ()
        if (not _same_pcb_pad(path+'/X', left, right, ignore=omit)
                or not _same_pcb_pad(path+'/X', *input_delta)
                or not _pcb_owner_unchanged(left, right, input_delta, path, ('DirectNet', 'Sided'))):
            continue
        pair = _pcb_xml_pad_pair(match, patterns)
        if pair is None:
            continue
        old, new, bottom = pair
        earlier_label, saved_label = (_xml_pad_label(row, 'Number') for row in (old, new))
        if (any(_xml_key(row, 'Id') != key for row in (old, new))
                or earlier_label is None or saved_label is None or earlier_label[1] != saved_label[1]
                or any(_xml_key(old, field) != _xml_key(new, field) for field in ('Group', 'Side'))):
            continue
        coordinates = [
            reference_xml_retained_length(
                old, new, axis, sign, path, units, 4, left, right, input_delta, allow_equal=True)
            for axis, sign in zip('XY', (-1 if bottom else 1, -1), strict=True)]
        if None in coordinates:
            continue
        for field, printed, changed in coordinates:
            if not changed:
                continue
            modeled[field] = _XML_PAD_POSITION_RULE
            previous = old.path+printed.removeprefix(new.path)
            serialized[printed if previous == printed else (previous, printed)] = _XML_PAD_POSITION_RULE
    return modeled, serialized


def _coincident_pads(points):
    groups = defaultdict(list)
    for index, point in enumerate(points):
        groups[point].append(index)
    return frozenset(tuple(indices) for indices in groups.values() if len(indices) > 1)


def _asc_cached_pad_frame(old, new, original, actual, path, left, right):
    source, reopened = (doc.one(path) for doc in (original, actual))
    if not _same_footprint_owner(source, reopened, cached=True, multipart=True):
        return None
    first, last = (row.parent.parent for row in (old, new))
    printed = _asc_footprint_origins(first, last, source, prefix='cl_')
    if printed is None:
        return None
    canonical = tuple(_reference_length(reopened, 'Origin'+axis, left, right) for axis in 'XY')
    if None in canonical:
        return None
    origins = tuple((raw, earlier, reopened['Origin'+axis], source['Origin'+axis])
                    for axis, raw, earlier in zip('XY', printed, canonical, strict=True))
    if any((float(a), float(b)) != (first_origin, last_origin) for (a, b), first_origin, last_origin, _ in origins):
        return None
    return origins


def reference_pcb_asc_pad_positions(before, after, left, right, input_delta, *, original, actual, evidence, verified):
    """Prove both saved pad positions against the same source DIP terminal."""
    owners = {match['pattern'].removesuffix('/Pattern[1]') for match, _ in evidence.values() if match['placed'] is not None}
    frames = {new.path: (origins, frame) for _, new, _, _, origins, frame in _asc_reference_placement_frames(
        before, after, left, right, input_delta, original, actual, owners, allow_compensated=True)} if owners else {}
    cached_frames = {}
    modeled, serialized = {}, {}
    matches = (match for match, _ in evidence.values())
    for owner, (old, new), cached, _ in _pcb_asc_pad_owner_pairs(
            before, after, matches, left, right, input_delta, verified=verified):
        match, (source, canonical, saved) = evidence[owner]
        pattern = match['pattern']
        if cached:
            if pattern not in cached_frames:
                cached_frames[pattern] = _asc_cached_pad_frame(old, new, original, actual, pattern, left, right)
            origins, frame, rule = cached_frames[pattern], None, _ASC_CACHED_PAD_RULE
        else:
            origins, frame = frames.get(pattern.removesuffix('/Pattern[1]'), (None, None))
            rule = _ASC_PLACED_PAD_RULE
        if origins is None or old.path != new.path or len(old.arguments) != len(new.arguments) or len(old.arguments) < 5:
            continue
        for column in range(2):
            (reference_origin, generated_origin), first_origin, last_origin, authored_origin = origins[column]
            a, b = old.arguments[3+column], new.arguments[3+column]
            value = Fraction(str(source[column])) - Fraction(str(authored_origin)) + generated_origin
            legacy = Fraction(str(source[column])) if frame is not None else value
            if (not _asc_print(a, legacy, _PCB_ASC_LENGTH_STEP) or not _asc_print(b, value, _PCB_ASC_LENGTH_STEP/10)
                    or not _same_relative_position(float(a.value), float(reference_origin), canonical[column], first_origin)
                    or not _same_relative_position(float(b.value), float(generated_origin), saved[column], last_origin)):
                break
        else:
            if frame is not None and not positional_placement_point(
                    frame, source, tuple(float(token.value) for token in new.arguments[3:5]), saved):
                continue
            for column, axis in enumerate('XY'):
                path = owner+'/'+axis
                if path in left and path in right and left[path] != right[path]:
                    modeled[path] = serialized[new.path+f'/@{3+column}'] = rule
    return modeled, serialized


def pcb_asc_cached_extent_evidence(original, reference, actual, left, right):
    """Measure cached footprint extents independently of the stored fields."""
    models = original, reference, actual
    if any(not hasattr(doc, 'select') for doc in models):
        return {}
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if not path.endswith(('/Width', '/Height')) or left[path] == right[path]:
            continue
        match = _FOOTPRINT_LENGTH.fullmatch(path)
        if match is not None and match['definition'] == '1':
            candidates[match['pattern']].add(match['field'])

    evidence = {}
    for owner, fields in candidates.items():
        patterns = tuple(doc.select(owner) for doc in models)
        if any(len(side) != 1 for side in patterns):
            continue
        source, canonical, saved = (side[0] for side in patterns)
        if any(not _same_footprint_owner(source, pattern, cached=True, multipart=True) for pattern in (canonical, saved)):
            continue
        children = ('Pads/Pad', 'Shapes/Shape', 'Holes/Hole')
        bounds = tuple(pattern_bounds(pattern) for pattern in (source, canonical, saved))
        limits = {}
        for field in fields:
            if all(bound is not None for bound in bounds):
                a, b, c = (getattr(bound, field.lower()) for bound in bounds)
                if (_wire_number(a) and _wire_number(b) and _wire_number(c) and b > 0
                        and source[field] == _wire_grid(a) and saved[field] == _wire_grid(c)):
                    limits[field] = Fraction(str(b))
            elif (all(bound is None for bound in bounds) and canonical[field] == 0
                    and source[field] == saved[field] == float(_DIP_HALF_TICK*2)
                    and not any(pattern.select(path) for pattern in (source, canonical, saved) for path in children)):
                # The binary minimum extent of an empty body prints as zero.
                limits[field] = Fraction(0)
        if limits:
            evidence[owner] = limits
    return evidence


def reference_pcb_asc_cached_footprint_extents(before, after, left, right, input_delta, *, original, actual, evidence):
    modeled, serialized = {}, {}
    for owner, limits in evidence.items():
        source, saved = (doc.one(owner) for doc in (original, actual))
        first, last = _asc_cached_footprint(before, source), _asc_cached_footprint(after, saved)
        if first is None or last is None or first.path != last.path or _asc_footprint_origins(first, last, source, prefix='cl_') is None:
            continue
        for field, measured in limits.items():
            a, b = (_asc_scalar(row, 'cl_'+field) for row in (first, last))
            path = owner+'/'+field
            if (a is not None and b is not None and a.path == b.path
                    and _asc_print(a.arguments[0], measured, _PCB_ASC_LENGTH_STEP)
                    and _pcb_asc_printed_length(path, a.arguments[0], b.arguments[0], left, right, input_delta)):
                modeled[path] = serialized[b.path+'/@0'] = _ASC_CACHED_EXTENT_RULE
    return modeled, serialized


def pcb_asc_placed_extent_evidence(original, reference, actual, left, right):
    """Measure the placed bodies before comparing their saved declarations."""
    documents = original, reference, actual
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if left[path] != right[path] and (match := _PCB_PLACED_EXTENT.fullmatch(path)) is not None:
            candidates[match['owner']].add(match['axis'])

    evidence = {}
    for owner, axes in candidates.items():
        placements = tuple(doc.select(owner) for doc in documents)
        if any(len(side) != 1 for side in placements):
            continue
        components = tuple(side[0] for side in placements)
        patterns = tuple(component.one('Pattern') for component in components)
        if (any(not _same_footprint_owner(patterns[0], row, cached=False) for row in patterns[1:])
                or any(_hides_fiducials(doc, component, pattern)
                       for doc, component, pattern in zip(documents, components, patterns, strict=True))):
            continue
        try:
            bounds = tuple(pattern_bounds(pattern) for pattern in patterns)
        except ValueError:
            # Keep comparing the stored fields when a body cannot be measured.
            continue
        if any(box is None for box in bounds):
            continue
        for axis in axes:
            sizes = tuple(getattr(box, axis.lower()) for box in bounds)
            if (not all(_wire_number(size) and size > 0 for size in sizes)
                    or any(not _within_extent_roundoff(row[axis], size)
                           for row, size in zip(patterns, sizes, strict=True))):
                continue
            evidence.setdefault(owner, {})[axis] = Fraction(str(sizes[0]))
    return evidence


def unverified_pcb_placement_bodies(left, right, verified_paths):
    blocked = set()
    identity = {'/'+field for field in (*_EXTENT_IDENTITY, *_POSE, 'Enabled')}
    for path in (left.keys() | right.keys()) - verified_paths:
        if left.get(path) == right.get(path) or (owner := _PCB_PLACED_OWNER.match(path)) is None:
            continue
        member = path[owner.end():]
        if member.startswith(_BODY_COLLECTIONS) or member in identity:
            blocked.add(owner[0])
    return blocked


def reference_pcb_asc_placed_footprint_extents(before, after, left, right, _input_delta, *, evidence, verified):
    """Account for exact extent prints once the compared body is verified."""
    # Each reopen measures its own rounded geometry. Require proof for the
    # placement and each changed body field before accepting the derived span.
    blocked = unverified_pcb_placement_bodies(left, right, verified.keys())
    model, serialized = {}, {}
    for first, last in _asc_placements(before, after):
        if last.path in blocked or last.path not in evidence:
            continue
        for axis, source in evidence[last.path].items():
            path = last.path+'/Pattern[1]/'+axis
            if path in verified:
                continue
            a, b = (_asc_scalar(row, axis) for row in (first, last))
            if (a is None or b is None or not _asc_print(a.arguments[0], source, _PCB_ASC_LENGTH_STEP)
                    or b.arguments[0].kind != 'number' or b.arguments[0].unit
                    or b.values[0] != Decimal(str(_wire_grid(float(source))))):
                continue
            model[path] = _ASC_PLACED_EXTENT_RULE
            if a.values != b.values:
                serialized[b.path+'/@0'] = _ASC_PLACED_EXTENT_RULE
    return model, serialized


def positional_pad_contour_grid(old, new, wire=None, *, cached=False, measure_size=False):
    """Verify polygon vertices and measured sizes after confirming the pad's identity."""
    if (old.path != new.path or old['PadShape_New'] != 3 or new['PadShape_New'] != 3
            or any(old.get(field) != new.get(field) for field in ('PadAngle', 'PadHoleType', 'Standard'))):
        return {}
    contour = 'PadPoints_New/pt'
    source, saved = (pad.select(contour) for pad in (old, new))
    if len(source) != len(saved):
        return {}
    changed = {}
    for a, b in zip(source, saved, strict=True):
        for axis in 'XY':
            first, final = a[axis], b[axis]
            if first == final:
                continue
            if not _wire_number(first) or final != _wire_grid(first):
                return {}
            changed[b.path+'/'+axis] = 'pcb-positional-pad-contour-grid'
    if measure_size and wire is not None:
        for field in ('PadWidth', 'PadHeight'):
            name = field+'_New'
            first, final = old[name], new[name]
            raw = _asc_scalar(wire, 'cl_'+field if cached else field)
            if first == final:
                continue
            if (not _wire_number(first) or not first > 0 or final != _wire_grid(first) or not final > 0
                    or raw is None or raw.arguments[0].kind != 'number' or raw.arguments[0].unit
                    or not _number_equals(raw.values[0], final)):
                return {}
            changed[new.path+'/'+name] = _POSITIONAL_PAD_GRID
    if not changed:
        return {}
    if wire is not None:
        table_kind, point_kind = ('cl_Point', 'cl_pt') if cached else ('PadPoints', 'pt')
        tables = wire.children(table_kind)
        if len(tables) != 1 or tables[0].arguments:
            return {}
        vertices = tables[0].children()
        if len(vertices) != len(saved):
            return {}
        for row, point in zip(vertices, saved, strict=True):
            if (row.kind != point_kind or len(row.arguments) != 2 or row.children()
                    or any(atom.kind != 'number' or atom.unit for atom in row.arguments)
                    or tuple(map(float, row.values)) != (point['X'], point['Y'])):
                return {}
    if not preserves_polygon_winding(old, new, contour):
        return {}
    for a, b in zip(source, saved, strict=True):
        incoming = [{(use.source.path, use.name) for use in row.incoming()} for row in (a, b)]
        if incoming[0] != incoming[1]:
            return {}
    return changed


def pcb_dip_pad_local_grid(before, after, left, right, accepted):
    """Verify local pad sizes and ordered polygon coordinates on the DIP grid."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(dict)
    blocked = set()
    for path in (left.keys() | right.keys()) - accepted.keys():
        a, b = left.get(path), right.get(path)
        if a == b or (match := _PAD_LOCAL.fullmatch(path)) is None:
            continue
        pad, field = match['pad'], match['field']
        vertex = _PAD_CONTOUR.fullmatch(field) is not None
        if field not in _PAD_SIZES and field not in _PAD_OFFSETS and field != 'PadCorner' and not vertex:
            if field.startswith('PadPoints_New[1]/') or field in ('PadAngle', 'PadHoleType', 'Sided', 'Standard'):
                blocked.add(pad)
            continue
        unit = ('number', 'percent') if field == 'PadCorner' else _LENGTH
        if (a is None or b is None or a[:2] != unit or b[:2] != unit or not _wire_number(a[2])
                or b[2] != _wire_grid(a[2]) or (field in _PAD_SIZES and a[2] > 0 and b[2] <= 0)):
            blocked.add(pad)
            continue
        candidates[pad][path] = vertex
    rules = {}
    for pad in candidates.keys() - blocked:
        placement = pad.split('/Pattern[1]/', 1)[0]
        if (not _same_pcb_pad(pad+'/PadAngle', left, right)
                or any(left.get(placement+'/'+field) != right.get(placement+'/'+field) for field in _FRAME_IDENTITY)):
            continue
        fields = candidates[pad]
        if any(fields.values()):
            old = before.select(pad)
            if (len(old) != 1 or old[0]['PadShape_New'] != 3
                    or not preserves_polygon_winding(before, after, pad+'/PadPoints_New/pt')):
                continue
        rules.update(dict.fromkeys(fields, _DIP_PAD_GRID))
    return rules


def _placement_anchors(component, *, include_generated=True):
    def anchor(row, x='X', y='Y'):
        return (row.path+'/'+x, row.path+'/'+y), (row.get(x, 0), row.get(y, 0))

    pattern = component.one('Pattern')
    yield anchor(pattern, 'OriginX', 'OriginY')
    for path in ('Pads/Pad', 'Shapes/Shape/Points_New/pt', 'Holes/Hole'):
        for row in pattern.select(path):
            if not include_generated and path.startswith('Shapes/'):
                drawing = row.parent.parent
                if drawing['Type'] == 7 and drawing.get('MarkingGenerated', False):
                    continue
            if row.get('Enabled', True):
                yield anchor(row)
    for row in pattern.select('Dimensions/Dimension'):
        if row.get('Enabled', True):
            for suffix in ('1', '2', 'D'):
                yield anchor(row, 'X'+suffix, 'Y'+suffix)
    for field in ('RefDes', 'Name', 'Value', 'Pattern', 'Manufacturer', 'Datasheet'):
        for side in ('Silk', 'Assy'):
            prefix = field+'_'+side
            if component.get(prefix+'Align') == 8:
                yield anchor(component, prefix+'X', prefix+'Y')
    for row in component.select('UserFields/UserField'):
        for prefix in ('Silk', 'Assy'):
            if row.get(prefix+'Align') == 8:
                yield anchor(row, prefix+'X', prefix+'Y')


def _projected_placement_anchors(first, last, original, saved, rotation, origin, *, rebased, exact,
                                 board_aligned_marks=False):
    # An unrounded pivot determines the shift. A rounded pivot needs an
    # independent witness from an authored anchor that reopens at zero.
    if not rebased:
        shifts = [(Decimal(0), Decimal(0))]
    elif exact:
        shifts = [tuple(Decimal(str(b))-Decimal(str(a)) for a, b in zip(first[origin], last[origin], strict=True))]
    else:
        shifts = sorted({tuple(-Decimal(str(value)) for value in first[pair]) for pair in first
                         if last[pair] == (0., 0.) and first[pair] != (0., 0.)
                         and not (board_aligned_marks and pair[0].endswith(('SilkX', 'AssyX')))})
    for displacement in shifts:
        rounded = set()
        dx, dy = map(float, displacement)
        cosine, sine = rotation
        if not exact:
            pivot = (math.fsum((original[0], -cosine*dx, -sine*dy)),
                     math.fsum((original[1], sine*dx, -cosine*dy)))
            if not all(_nearest_dip_tick(Decimal(str(expected)), value)
                       for expected, value in zip(pivot, saved, strict=True)):
                continue
        board_displacement = (Decimal(str(math.fsum((cosine*dx, sine*dy)))),
                              Decimal(str(math.fsum((-sine*dx, cosine*dy))))) if board_aligned_marks else displacement
        for pair in first:
            steps = board_displacement if pair[0].endswith(('SilkX', 'AssyX')) else displacement
            expected = tuple(Decimal(str(value))+step for value, step in zip(first[pair], steps, strict=True))
            actual = last[pair]
            if not all(_nearest_translated_dip_tick(coordinate, shift, point, foot)
                       for coordinate, shift, point, foot in zip(first[pair], steps, expected, actual, strict=True)):
                break
            rounded.update(path for path, target, value in zip(pair, expected, actual, strict=True)
                           if target != Decimal(str(value)))
        else:
            return rounded
    return None


def _placed_text_angle_grid(placement, left, right, candidates):
    radians = ('number', 'radians')
    verified = set()
    for shape in placement.select('Pattern/Shapes/Shape'):
        path = shape.path+'/TextAngle'
        if (path not in candidates or shape['Type'] != 7 or shape.get('MarkingGenerated', False)
                or len(shape.select('Points_New/pt')) != 1 or not any(line['Text'] for line in shape.select('TextLine/pt'))):
            continue
        old, new = left.get(path), right.get(path)
        if (old is not None and new is not None and old[:2] == new[:2] == radians
                and _wire_number(old[2]) and new[2] == _wire_grid(old[2])):
            verified.add(path)
    return verified


def pcb_dip_placement_frames(before, after, left, right, owners, accepted, *, version):
    """Verify the pivot and every retained anchor on the placement's wire grid."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    changed = defaultdict(set)
    for path in left.keys() | right.keys():
        if (match := _PCB_PLACED_OWNER.match(path)) is not None and left.get(path) != right.get(path):
            changed[match[0]].add(path)
    rules = {}
    for owner, differences in changed.items():
        rebased = owner in owners
        review = differences - accepted.keys()
        text_angles = {path for path in review if path.endswith('/TextAngle')} if version >= 47 else set()
        if not rebased and not text_angles and not any(path.endswith(_COORDINATE_ENDINGS) for path in review):
            continue
        if any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in _FRAME_IDENTITY):
            continue
        earlier, written = (doc.select(owner) for doc in (before, after))
        if len(earlier) != 1 or len(written) != 1:
            continue
        a, b = earlier[0], written[0]
        angle = a.get('Angle')
        same_angle = angle == b.get('Angle')
        if not _wire_number(angle) or (not same_angle and accepted.get(owner+'/Angle') != PCB_PLACEMENT_ANGLE_GRID):
            continue
        positions = [tuple(row.get(axis) for axis in 'XY') for row in (a, b)]
        first, last = (dict(_placement_anchors(row)) for row in (a, b))
        origin = tuple(owner+'/Pattern[1]/Origin'+axis for axis in 'XY')
        for pair in last.keys() - first.keys():
            if all(accepted.get(path) == _CALCULATED_MARKING for path in pair):
                del last[pair]
        if (len(first) < 2 or first.keys() != last.keys() or (rebased and first[origin] == last[origin])
                or not all(_wire_number(value) for point in (*positions, *first.values(), *last.values()) for value in point)):
            continue
        pivot = {owner+'/X', owner+'/Y'}
        paths = pivot | {path for pair in first for path in pair}
        # Modern DIP stores full drawing coordinates. Its separate size
        # fields remain subject to the body-envelope comparison.
        extents = {owner+'/Pattern[1]/'+axis for axis in ('Width', 'Height')}
        angle_grid = _placed_text_angle_grid(a, left, right, text_angles) if text_angles else set()
        if review - paths - extents - angle_grid:
            continue
        rotation = _pcb_rotation(angle)
        exact = rebased and same_angle and _same_pcb_world_anchor(*positions, first[origin], last[origin], rotation)
        if _pcb_markings_rotate(a) != _pcb_markings_rotate(b):
            continue
        rounded = _projected_placement_anchors(first, last, *positions, rotation, origin, rebased=rebased, exact=exact,
                                               board_aligned_marks=not _pcb_markings_rotate(a))
        if rounded is not None:
            rules.update(dict.fromkeys(angle_grid, _DIP_PLACED_TEXT_ANGLE_GRID))
            for path in differences & paths:
                if not rebased:
                    rules.setdefault(path, _DIP_PLACEMENT_GRID)
                elif path in pivot and not exact:
                    rules[path] = _DIP_PIVOT_GRID
                else:
                    rules[path] = _DIP_FRAME_GRID if path in rounded else _DIP_FRAME
    return rules


def positional_placement_frame(first, last, wire, rebased):
    """Verify the written pivot and origin and the reopened origin's board position."""
    a, b = (row.one('Pattern') for row in (first, last))
    origin, saved_origin = (tuple(row['Origin'+axis] for axis in 'XY') for row in (a, b))
    pivot, saved_pivot = (tuple(row[axis] for axis in 'XY') for row in (first, last))
    frame = (saved_pivot, saved_origin) if wire is None else asc_placement_frame(wire, last, b)
    if frame is None:
        return None
    written_pivot, written_origin = frame
    if not all(_wire_number(value) for point in (origin, saved_origin, pivot, saved_pivot, *frame) for value in point):
        return None
    written_rotation = _pcb_rotation(last['Angle'])
    rotation = written_rotation if wire is not None else _pcb_rotation(first['Angle'])
    cosine, sine = rotation
    if not _same_pcb_world_anchor(written_pivot, saved_pivot, written_origin, saved_origin, written_rotation):
        return None
    if rebased:
        if written_origin == origin or (written_origin != (0., 0.) and
                not _same_pcb_world_anchor(pivot, written_pivot, origin, written_origin, rotation)):
            return None
        shift = tuple(x-y for x, y in zip(origin, written_origin, strict=True))
    else:
        shift = (0., 0.)
    dx, dy = shift
    projected_pivot = math.fsum((pivot[0], cosine*dx, sine*dy)), math.fsum((pivot[1], -sine*dx, cosine*dy))
    if (any(_wire_grid(old-step) != new for old, step, new in zip(origin, shift, written_origin, strict=True))
            or any(_wire_grid(old) != new for old, new in zip(projected_pivot, written_pivot, strict=True))):
        return None
    return shift, written_pivot, saved_pivot, written_rotation


def positional_placement_point(frame, original, written, reopened):
    shift, written_pivot, saved_pivot, rotation = frame
    return (all(_wire_number(value) for point in (original, written, reopened) for value in point)
            and all(_wire_grid(old-step) == new for old, step, new in zip(original, shift, written, strict=True))
            and _same_pcb_world_anchor(written_pivot, saved_pivot, written, reopened, rotation))


def pcb_positional_placement_origins(before, after, left, right, accepted, *, frame_owners, load_asc=None):
    """Verify the position of the same authored footprint origin on the board."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(set)
    for path in (left.keys() & right.keys()) - accepted.keys():
        if (path.endswith(('/OriginX', '/OriginY')) and left[path] != right[path] and
                left[path][:2] == right[path][:2] == _LENGTH and (match := _PLACEMENT_ORIGIN.fullmatch(path)) is not None):
            candidates[match['placement']].add(path)
    rules = {}
    for path, fields in candidates.items():
        earlier, saved = (doc.select(path) for doc in (before, after))
        if len(earlier) != 1 or len(saved) != 1:
            continue
        first, last = earlier[0], saved[0]
        a, b = (row.one('Pattern') for row in (first, last))
        if (b['Type'] in (15, 16) or not _same_footprint_owner(a, b, cached=False)
                or not _wire_number(first['Angle']) or not _wire_number(last['Angle'])
                or (first['Angle'] != last['Angle'] and accepted.get(path+'/Angle') != PCB_PLACEMENT_ANGLE_GRID)):
            continue
        wire = None
        if load_asc is not None:
            rows = load_asc().select(path)
            if len(rows) != 1:
                continue
            wire = rows[0]
        if positional_placement_frame(first, last, wire, path in frame_owners) is not None:
            rules.update(dict.fromkeys(fields, _PLACEMENT_ORIGIN_RULE))
    return rules


def _asc_fixed_marking_point(wire, row, prefix, *, user):
    if user:
        fields = wire.select(f'UserFields/UserField[{row.ordinal+1}]')
        identity = tuple(row[name] for name in ('Name', 'Value', 'Type'))
        if len(fields) != 1 or fields[0].values != identity:
            return None
        wire = fields[0]
    declarations = {suffix: _asc_scalar(wire, prefix+suffix)
                    for suffix in ('X', 'Y', 'Show', 'Align', 'Horz', 'Vert', 'Angle')}
    if any(declarations[axis] is None for axis in 'XY') or any(
            field.arguments[0].kind != 'number' or field.arguments[0].unit for field in declarations.values()
            if field is not None):
        return None
    for suffix in ('Show', 'Align', 'Horz', 'Vert', 'Angle'):
        field = declarations[suffix]
        if field is None and wire.children(prefix+suffix):
            return None
        if (float(field.values[0]) if field is not None else 0) != row.get(prefix+suffix, 0):
            return None
    return tuple(float(declarations[axis].values[0]) for axis in 'XY')


def pcb_positional_fixed_marking_grid(before, after, left, right, accepted, *, frame_owners, load_asc=None):
    """Verify authored marking points on the placement's serialized frame."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(dict)
    for path in (left.keys() & right.keys()) - accepted.keys():
        if not path.startswith(_OWNERS) or not path.endswith(('SilkX', 'SilkY', 'AssyX', 'AssyY')):
            continue
        if (match := _FIXED_MARKING_AXIS.fullmatch(path)) is not None:
            candidates[match['owner']][path[:-1]] = match
    rules = {}
    for owner, markings in candidates.items():
        earlier, saved = (doc.select(owner) for doc in (before, after))
        if len(earlier) != 1 or len(saved) != 1:
            continue
        first, last = earlier[0], saved[0]
        if (any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in (*_FRAME_IDENTITY, 'Enabled'))
                or not _wire_number(first['Angle']) or not _wire_number(last['Angle'])
                or (first['Angle'] != last['Angle'] and accepted.get(owner+'/Angle') != PCB_PLACEMENT_ANGLE_GRID)):
            continue
        wire = None
        if load_asc is not None:
            rows = load_asc().select(f'/Board/Components/Component[{last.ordinal+1}]')
            if len(rows) != 1:
                continue
            wire = rows[0]
        frame = positional_placement_frame(first, last, wire, owner in frame_owners)
        if frame is None:
            continue
        if _pcb_markings_rotate(first) != _pcb_markings_rotate(last):
            continue
        if not _pcb_markings_rotate(first):
            (x, y), written_pivot, saved_pivot, _ = frame
            cosine, sine = _pcb_rotation(last['Angle'] if wire is not None else first['Angle'])
            board_shift = math.fsum((cosine*x, sine*y)), math.fsum((-sine*x, cosine*y))
            frame = board_shift, written_pivot, saved_pivot, (1., 0.)
        for path, match in markings.items():
            if (not _same_pcb_placement(match, left, right) or
                    (left.get(path+'Angle') != right.get(path+'Angle')
                     and accepted.get(path+'Angle') != PCB_PLACEMENT_ANGLE_GRID)):
                continue
            row_path, prefix = path.rsplit('/', 1)
            rows = [doc.select(row_path) for doc in (before, after)] if match['custom'] else ([first], [last])
            if any(len(table) != 1 or table[0].get(prefix+'Align') != 8 for table in rows):
                continue
            a, b = (table[0] for table in rows)
            original, reopened = (tuple(row.get(prefix+axis, 0.) for axis in 'XY') for row in (a, b))
            written = reopened if wire is None else _asc_fixed_marking_point(wire, b, prefix, user=bool(match['custom']))
            if written is None or not positional_placement_point(frame, original, written, reopened):
                continue
            for axis, old, new in zip('XY', original, reopened, strict=True):
                key = path+axis
                if key not in accepted and old != new and left.get(key) == (*_LENGTH, old) and right.get(key) == (*_LENGTH, new):
                    rules[key] = _FIXED_MARKING_GRID
    return rules


def _asc_placed_holes(placement):
    tables = placement.children('Holes')
    if len(tables) != 1:
        return ()
    rows = tables[0].children('Hole')
    if len(rows) != len(tables[0].children()):
        return ()
    return tuple(row for row in rows if row.values[:1] == ('Y',))


def _hole_grid_values(old, new, frame, raw):
    original, reopened = (tuple(row[field] for field in _HOLE_FIELDS) for row in (old, new))
    if raw is None:
        written = reopened
    else:
        tokens = raw.arguments
        if (len(tokens) != 7 or raw.children() or raw.values[:2] != ('Y', 'Y' if new['Locked'] else 'N')
                or raw.values[6] != new['Group']
                or any(token.kind != 'number' or token.unit for token in tokens[2:6])):
            return False
        written = tuple(map(float, raw.values[2:6]))
    return (positional_placement_point(frame, original[:2], written[:2], reopened[:2])
            and all(_wire_number(first) and _wire_number(wire) and first >= 0
                    and (first > 0) == (wire > 0) and _wire_grid(first) == wire == saved
                    for first, wire, saved in zip(original[2:], written[2:], reopened[2:], strict=True)))


def pcb_positional_placed_holes(before, after, left, right, accepted, *, frame_owners, load_asc=None):
    """Verify both diameters and the local center on the same ordered footprint hole."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = {match['placement'] for path in left.keys() & right.keys()
                  if '/Holes[1]/' in path and path not in accepted and left[path] != right[path]
                  and (match := _PLACED_HOLE.fullmatch(path))}
    rules = {}
    for owner in candidates:
        earlier, saved = (doc.select(owner) for doc in (before, after))
        if len(earlier) != 1 or len(saved) != 1:
            continue
        first, last = earlier[0], saved[0]
        a, b = (placement.one('Pattern') for placement in (first, last))
        if (not _same_footprint_owner(a, b, cached=False)
                or (first['Angle'] != last['Angle'] and accepted.get(owner+'/Angle') != PCB_PLACEMENT_ANGLE_GRID)):
            continue
        source, reopened = (tuple(row for row in pattern.select('Holes/Hole') if row['Enabled'])
                            for pattern in (a, b))
        if len(source) != len(reopened):
            continue
        raw = None
        wire = (None,) * len(reopened)
        if load_asc is not None:
            placements = load_asc().select(f'/Board/Components/Component[{last.ordinal+1}]')
            if len(placements) != 1:
                continue
            raw = placements[0]
            wire = _asc_placed_holes(raw)
            if len(wire) != len(reopened):
                continue
        frame = positional_placement_frame(first, last, raw, owner in frame_owners)
        if frame is None:
            continue
        for old, new, seen in zip(source, reopened, wire, strict=True):
            if (old.path != new.path or old['Locked'] != new['Locked'] or old['Group'] != new['Group']
                    or left.get(old.path+'/GroupRef') != right.get(new.path+'/GroupRef')
                    or not _hole_grid_values(old, new, frame, seen)):
                continue
            for name in _HOLE_FIELDS:
                path = old.path+'/'+name
                if path not in accepted and left.get(path) == (*_LENGTH, old[name]) and right.get(path) == (*_LENGTH, new[name]):
                    rules[path] = _HOLE_GRID
    return rules


def _hides_fiducials(document, placement, pattern):
    visibility = placement.get('ShowFiducial', 0)
    if pattern['Type'] == 20 or visibility == 1:
        return False
    if visibility == 0:
        settings = document.select('/Board/Settings')
        if not settings or settings[0].get('ShowCompFiducials', True):
            return False
    return any(pad['PadShape_New'] == 20 for pad in pattern.select('Pads/Pad'))


def _dip_cardinal_extents(patterns, first_bounds, saved_bounds):
    edges = ('left', 'top', 'right', 'bottom')
    if any(getattr(first_bounds, edge) != getattr(saved_bounds, edge) for edge in edges):
        return {}
    first, last = [_diptrace_native._pcb_cardinal_footprint_bounds(pattern, binary_grid=True) for pattern in patterns]
    if first is None or last is None or any(getattr(first, edge) != getattr(last, edge) for edge in edges):
        return {}
    return {axis: _wire_grid(getattr(first, axis.lower())) for axis in ('Width', 'Height')}


def _cached_selection_templates(document):
    templates = defaultdict(list)
    for pattern in document.select('/Board/CacheLib/Slots/Slot/Definition/Pattern'):
        parts = pattern.parent.select('Part')
        if len(parts) == 1:
            key = parts[0]['Name'], parts[0]['RefDes'], pattern['Name']
            if all(key):
                templates[key].append(pattern)
    return templates


def _matches_cached_selection(placed, saved, template, placed_bounds):
    if any(placed[field] != template[field] for field in ('Name_Unique', 'Type', 'OriginX', 'OriginY')):
        return False
    # Pad dimensions can have been edited in the placed copy. Match the pad
    # roster and local positions before measuring the two bodies separately.
    pad_fields = ('StringNumber', 'X', 'Y', 'PadShape_New', 'PadAngle', 'SurfacePad', 'Sided')
    first, cached = (tuple(tuple(pad[field] for field in pad_fields) for pad in row.select('Pads/Pad'))
                     for row in (placed, template))
    if not first or first != cached or len({pad[0] for pad in first if pad[0]}) != len(first):
        return False
    try:
        cached_bounds = pattern_bounds(template)
    except ValueError:
        return False
    if cached_bounds is None:
        return False
    return all(placed[axis] == template[axis] == _wire_grid(getattr(cached_bounds, axis.lower())) > 0
               and saved[axis] == _wire_grid(getattr(placed_bounds, axis.lower())) > 0 for axis in ('Width', 'Height'))


def pcb_measured_placement_extents(before, after, left, right, accepted, *, load_asc=None, match_cached_selection=False):
    """Verify saved dimensions of a retained body after checked grid projection."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(dict)
    for path in left.keys() & right.keys():
        if (path not in accepted and left[path] != right[path] and left[path][:2] == right[path][:2] == _LENGTH
                and (match := _PCB_PLACED_EXTENT.fullmatch(path)) is not None):
            candidates[match['owner']][match['axis']] = path
    if not candidates:
        return {}
    syntax = load_asc() if load_asc is not None else None
    blocked, projected_bodies = set(), set()
    for path in left.keys() | right.keys():
        rule = accepted.get(path)
        if rule is not None and (not match_cached_selection or rule in (_PCB_OBJECT_MONO, _PCB_UNASSIGNED_SHIELD)):
            continue
        if ((match := _PCB_PLACED_OWNER.match(path)) is not None and match[0] in candidates
                and path[match.end():].startswith(_BODY_COLLECTIONS) and left.get(path) != right.get(path)):
            owners = blocked if rule is None else projected_bodies
            owners.add(match[0])
    rules = {}
    cached_templates = None
    for owner in candidates.keys() - blocked:
        if any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in _EXTENT_IDENTITY):
            continue
        pose = (owner+'/'+field for field in _POSE)
        changed_pose = {path for path in pose if left.get(path) != right.get(path)}
        if changed_pose - accepted.keys():
            continue
        first, last = (doc.select(owner) for doc in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        placements = first[0], last[0]
        patterns = [row.one('Pattern') for row in placements]
        if patterns[1]['Type'] == 15 or any(_hides_fiducials(doc, row, pattern)
                for doc, row, pattern in zip((before, after), placements, patterns, strict=True)):
            continue
        if syntax is not None:
            raw = syntax.select(owner)
            if len(raw) != 1 or (frame := asc_placement_frame(raw[0], placements[1], patterns[1])) is None:
                continue
        try:
            a, b = map(pattern_bounds, patterns)
        except ValueError:
            continue
        if a is None or b is None:
            continue
        cardinal_extents = None
        cached_selection = None
        for axis, path in candidates[owner].items():
            start, end = (a.left, a.right) if axis == 'Width' else (a.top, a.bottom)
            span = end - start
            measured = getattr(b, axis.lower())
            rounded_edges = _wire_grid(_wire_grid(end) - _wire_grid(start))
            old, new = left[path][2], right[path][2]
            neighbors = math.nextafter(span, -math.inf), math.nextafter(span, math.inf)
            if new <= 0:
                continue
            measured_before = old in (span, *neighbors, _wire_grid(span), rounded_edges)
            if syntax is None:
                if new != _wire_grid(measured):
                    continue
                # The editor's selection box can retain the exact quarter-turn
                # span while the unchanged copper carries a rounded radian value.
                if not measured_before and abs(Decimal(str(new)) - Decimal(str(old))) == 2 * _DIP_HALF_TICK:
                    if cardinal_extents is None:
                        cardinal_extents = _dip_cardinal_extents(patterns, a, b)
                    measured_before = old == cardinal_extents.get(axis)
                if measured_before:
                    rules[path] = DIP_PLACEMENT_EXTENT
                elif match_cached_selection and owner not in projected_bodies and not changed_pose:
                    if cached_selection is None:
                        if cached_templates is None:
                            cached_templates = _cached_selection_templates(before)
                        key = placements[0]['Name'], placements[0]['RefDes'], patterns[0]['Name']
                        templates = cached_templates.get(key, ())
                        edges = ('left', 'top', 'right', 'bottom')
                        cached_selection = (len(templates) == 1 and patterns[0]['Name_Unique'] == patterns[1]['Name_Unique']
                                            and all(getattr(a, edge) == getattr(b, edge) for edge in edges)
                                            and _matches_cached_selection(*patterns, templates[0], b))
                    if cached_selection:
                        rules[path] = _DIP_CACHED_SELECTION
            elif measured_before:
                declared = _asc_scalar(raw[0], axis)
                # ASC measures before it recenters the body. A translation
                # can change the stored span by one floating-point step.
                direction = 0 if axis == 'Width' else 1
                origin = patterns[1]['Origin'+'XY'[direction]]
                recentered = frame[1][direction] != origin
                measured_before_centering = new == span or old == span == measured
                same_extent = new == measured or (recentered and measured_before_centering
                                                   and math.nextafter(measured, new) == new)
                if (same_extent and declared is not None and declared.arguments[0].kind == 'number'
                        and not declared.arguments[0].unit
                        and _nearest_dip_tick(Decimal(str(old)), float(declared.values[0]))):
                    rules[path] = _ASC_EXTENT
    return rules


def pcb_xml_saved_placement_extents(before, after, *, writers, readers, changes, candidates, verified):
    """Verify XML extents rebuilt from a placed body already checked on the DIP grid."""
    _, display = _same_pcb_xml_placement_units(before, after)
    if display not in UNIT_NAMES:
        return {}, {}
    units = LengthUnits(display)
    left, right = changes
    blocked = set()
    identity = {*_EXTENT_IDENTITY, *_POSE}
    for path in (left.keys() | right.keys()) - verified.keys():
        if (owner := _PCB_PLACED_OWNER.match(path)) is not None and left.get(path) != right.get(path):
            member = path[owner.end():]
            if member.startswith(_BODY_COLLECTIONS) or member.removeprefix('/') in identity:
                blocked.add(owner[0])

    eligible = defaultdict(set)
    for path in candidates & left.keys() & right.keys():
        if (left[path] != right[path] and (match := _PCB_PLACED_EXTENT.fullmatch(path)) is not None
                and match['owner'] not in blocked):
            eligible[match['owner']].add(match['axis'])
    if not eligible:
        return {}, {}

    model, wire = {}, {}
    for first, last, pairs in _pcb_xml_placed_pattern_pairs(before, after):
        owners = [b.path.removeprefix('/Source[1]') for _, b in pairs]
        if not any(owner in eligible for owner in owners):
            continue
        axis_tokens = {axis: tuple(_xml_attribute(row, axis) for row in (first, last)) for axis in ('Width', 'Height')}
        axis_tokens = {axis: pair for axis, pair in axis_tokens.items()
                       if all(field is not None and field.arguments[0].kind == 'number' and not field.arguments[0].unit
                              for field in pair)}
        proved = defaultdict(set)
        for owner in owners:
            axes = axis_tokens.keys() & eligible.get(owner, ())
            if not axes:
                continue
            try:
                patterns = [doc.one(owner).one('Pattern') for doc in (*writers, *readers)]
                if any(not _same_footprint_owner(patterns[0], row, cached=False) for row in patterns[1:]):
                    continue
                original, dip, old, new = patterns
                bounds = [pattern_bounds(row) for row in (dip, old, new)]
            except (LookupError, ValueError):
                continue
            if any(body is None for body in bounds):
                continue
            for axis in axes:
                old_token, new_token = axis_tokens[axis]
                field = new.path + '/' + axis
                dip_body, old_body, new_body = (getattr(body, axis.lower()) for body in bounds)
                if (old_token.values[0] <= 0 or new_token.values[0] <= 0
                        or units.from_shared(original[axis]) != float(old_token.values[0])
                        or units.from_shared(dip[axis]) != float(new_token.values[0])
                        or dip[axis] != _wire_grid(dip_body)
                        or not _within_extent_roundoff(old[axis], old_body)
                        or not _within_extent_roundoff(new[axis], new_body)
                        or not _within_extent_roundoff(dip_body, new_body)):
                    continue
                model[field] = _XML_DIP_EXTENT
                if old_token.values != new_token.values:
                    proved[new_token.path+'/@0'].add(field)
        wire.update((path, frozenset(fields)) for path, fields in proved.items() if len(fields) == len(owners))
    return model, wire


def _placement_candidates(left, right):
    return {path.rsplit('/', 1)[0] for path in left.keys() & right.keys()
            if path.startswith(_OWNERS) and path.count('/') == 4 and path.endswith(('/X', '/Y'))}


def _asc_placements(before, after):
    scope = '/Board/Components/Component'
    old, new = (tree.select(scope) for tree in (before, after))
    earlier, saved = (tuple(row.scalar('Number') for row in rows) for rows in (old, new))
    if earlier == saved and len(set(earlier)) == len(earlier) and all(type(key) is int and key >= 0 for key in earlier):
        for first, last in zip(old, new, strict=True):
            if first.path == last.path and first.values == last.values and len(last.values) == 2 and last.values[1]:
                yield first, last


def _asc_footprint_origins(first, last, pattern, *, prefix=''):
    origins = tuple((_asc_scalar(first, prefix+'Origin'+axis), _asc_scalar(last, prefix+'Origin'+axis)) for axis in 'XY')
    if any(a is None or b is None or a.arguments[0].kind != 'number'
           or b.arguments[0].kind != 'number' or a.arguments[0].unit or b.arguments[0].unit for a, b in origins):
        return None
    # The cache has no independent placement or recentering step. Its
    # generated origin must be retained directly, as for distinct placed prints.
    if prefix or any(a.values != b.values for a, b in origins):
        for axis, (a, b) in zip('XY', origins, strict=True):
            value = Fraction(str(pattern['Origin'+axis]))
            if Fraction(b.values[0]) != value or not _asc_print(a.arguments[0], value, _PCB_ASC_LENGTH_STEP):
                return None
    return tuple((Fraction(a.values[0]), Fraction(b.values[0])) for a, b in origins)


def _asc_placement_origins(first, last, source, pattern):
    origins = _asc_footprint_origins(first, last, pattern)
    if origins is None:
        return None
    for field in ('X', 'Y', 'Angle'):
        a, b = (_asc_scalar(row, field) for row in (first, last))
        value = Fraction(str(source[field]))
        if (a is None or b is None or not _asc_print(a.arguments[0], value, _PCB_ASC_LENGTH_STEP)
                or not _asc_print(b.arguments[0], value, _PCB_ASC_LENGTH_STEP/10)):
            return None
    return origins


def _asc_compensated_placement_frame(first, last, authored, saved, pattern):
    """Verify the legacy authored frame and the generated zero-origin projection."""
    if last.scalar('Type') in (15, 16) or any(last.scalar('Origin'+axis) != 0 for axis in 'XY'):
        return None, None
    origins = tuple(_asc_scalar(first, 'Origin'+axis) for axis in 'XY')
    legacy = (*zip(origins, (pattern['OriginX'], pattern['OriginY']), strict=True),
              *((_asc_scalar(first, field), authored[field]) for field in ('X', 'Y', 'Angle')))
    if any(token is None or not _asc_print(token.arguments[0], Fraction(str(value)), _PCB_ASC_LENGTH_STEP)
           for token, value in legacy):
        return None, None
    angle = _asc_scalar(last, 'Angle')
    if angle is None or not _asc_print(angle.arguments[0], Fraction(str(authored['Angle'])), _PCB_ASC_LENGTH_STEP/10):
        return None, None
    frame = positional_placement_frame(authored, saved, last, rebased=True)
    if frame is None:
        return None, None
    return tuple((Fraction(token.values[0]), Fraction(0)) for token in origins), frame


def _reference_length(saved, name, left, right):
    path = saved.path+'/'+name
    fact = left.get(path, None if path in right else (*_LENGTH, saved[name]))
    return fact[2] if fact is not None and fact[:2] == _LENGTH else None


def _asc_reference_placement_frames(before, after, left, right, input_delta, original, actual, owners, *,
                                    allow_compensated=False):
    identifiers = ('Name', 'RefDes', 'HiddenId', 'BottomSide', 'Flipped', 'HorizontalFlip')
    for first, last in _asc_placements(before, after):
        owner = last.path
        if owner not in owners or any(first.scalar(k) != last.scalar(k) for k in ('Type', 'Pattern', 'BottomSide')):
            continue
        components = tuple(doc.select(owner) for doc in (original, actual))
        if any(len(side) != 1 for side in components):
            continue
        authored, saved = (side[0] for side in components)
        if (any(authored.get(k) != saved.get(k) for k in identifiers)
                or not _pcb_owner_unchanged(left, right, input_delta, owner, identifiers)):
            continue
        source, reopened = (row.one('Pattern') for row in (authored, saved))
        if source['Name'] != last.scalar('Pattern') or reopened['Name'] != last.scalar('Pattern'):
            continue
        printed = _asc_placement_origins(first, last, authored, source)
        frame = None
        if printed is None and allow_compensated:
            printed, frame = _asc_compensated_placement_frame(first, last, authored, saved, source)
        if printed is None:
            continue
        canonical = tuple(_reference_length(reopened, 'Origin'+axis, left, right) for axis in 'XY')
        if None not in canonical:
            origins = tuple((raw, earlier, reopened['Origin'+axis], source['Origin'+axis])
                            for axis, raw, earlier in zip('XY', printed, canonical, strict=True))
            yield first, last, source, reopened, origins, frame


def _asc_record_contents(row):
    return row.kind, tuple(_asc_record_contents(item) if isinstance(item, SourceElement)
                           else (item.kind, item.unit, item.value) for item in row.items)


def pcb_asc_measured_save_extents(before, after, *, original, current, first_reopened, reopened):
    """Prove redundant text extents from each save's measured footprint."""
    header = ('Source', 'Units')
    if any(before.root.scalar(name) != after.root.scalar(name) for name in header):
        return {}
    candidates = {}
    for first, last in _asc_placements(before, after):
        fields = {}
        for axis in ('Width', 'Height'):
            a, b = (_asc_scalar(row, axis) for row in (first, last))
            if (a is not None and b is not None
                    and all(node.arguments[0].kind == 'number' and not node.arguments[0].unit for node in (a, b))
                    and a.values[0] > 0 and b.values[0] > 0 and abs(a.values[0] - b.values[0]) == Decimal('.0001')):
                fields[axis] = a, b
        if fields:
            candidates[last.path] = first, last, fields
    if not candidates:
        return {}

    left, right = model_changes(first_reopened, reopened)
    identity = {'/'+name for name in (*_EXTENT_IDENTITY, *_POSE, 'Enabled')}
    footprint_sections = (*_BODY_COLLECTIONS, '/Pattern[1]/Dimensions[1]')
    for path in left.keys() | right.keys():
        if left.get(path) == right.get(path) or (owner := _PCB_PLACED_OWNER.match(path)) is None:
            continue
        member = path[owner.end():]
        if member in identity or member.startswith(footprint_sections):
            candidates.pop(owner[0], None)

    rules = {}
    wire_fields = ('X', 'Y', 'Angle', 'OriginX', 'OriginY', 'Type', 'Pads', 'Shapes', 'Holes', 'Dimensions',
                   'InternalConnections', 'InternalConnection_Records')
    for owner, (first, last, fields) in candidates.items():
        if any(tuple(map(_asc_record_contents, first.children(name))) != tuple(map(_asc_record_contents, last.children(name)))
               for name in wire_fields):
            continue
        try:
            placements = [doc.one(owner) for doc in (original, current)]
            patterns = [row.one('Pattern') for row in placements]
            if (not _same_footprint_owner(*patterns, cached=False) or patterns[0]['Type'] in (15, 16)
                    or any(_hides_fiducials(doc, row, pattern)
                           for doc, row, pattern in zip((original, current), placements, patterns, strict=True))):
                continue
            bounds = [pattern_bounds(pattern) for pattern in patterns]
        except (LookupError, ValueError):
            continue
        if any(box is None for box in bounds):
            continue
        for axis, pair in fields.items():
            measured = (getattr(box, axis.lower()) for box in bounds)
            if all(node.values[0] == Decimal(str(_wire_grid(size))) for node, size in zip(pair, measured, strict=True)):
                rules[pair[1].path+'/@0'] = _ASC_REPEAT_EXTENT
    return rules


def reference_pcb_asc_placement_precision(before, after, left, right, input_delta, *, verified):
    candidates = _placement_candidates(left, right)
    if not candidates:
        return {}, {}
    modeled, serialized = {}, {}
    for first, last in _asc_placements(before, after):
        owner = last.path
        if owner not in candidates:
            continue
        identity = (_ASC_POSITION_IDENTITY if verified.get(owner+'/Angle') == _PCB_ASC_PLACEMENT_ANGLE_PRECISION
                    else _IDENTITY)
        if not _pcb_owner_unchanged(left, right, input_delta, owner, identity):
            continue
        for axis in 'XY':
            a, b = (_asc_scalar(row, axis) for row in (first, last))
            path = owner+'/'+axis
            if a is not None and b is not None and _pcb_asc_printed_length(
                    path, a.arguments[0], b.arguments[0], left, right, input_delta):
                modeled[path] = serialized[b.path+'/@0'] = _ASC_RULE
    return modeled, serialized


def _asc_mounting_hole(placement):
    holes = placement.child('Holes')
    if holes is None or placement.scalar('Type') != 15:
        return None
    active = [row for row in holes.children('Hole') if row.values[:1] == ('Y',)]
    if len(active) == 1 and len(active[0].arguments) == 7 and not active[0].children():
        return active[0]
    return None


def reference_pcb_asc_mounting_hole_precision(before, after, left, right, input_delta):
    candidates = {path.split('/Pattern[1]/', 1)[0] for path in left.keys() & right.keys()
                  if path.startswith(_OWNERS) and path.endswith(('/Holes[1]/Hole[1]/Diam', '/Holes[1]/Hole[1]/HoleDiam'))}
    if not candidates:
        return {}, {}
    modeled, serialized = {}, {}
    for first, last in _asc_placements(before, after):
        owner = last.path
        if owner not in candidates or not _pcb_owner_unchanged(left, right, input_delta, owner, _IDENTITY):
            continue
        old, new = (_asc_mounting_hole(row) for row in (first, last))
        hole = owner+'/Pattern[1]/Holes[1]/Hole[1]'
        if (old is None or new is None or old.path != new.path
                or old.values[:4]+old.values[6:] != new.values[:4]+new.values[6:]
                or not _pcb_owner_unchanged(left, right, input_delta, hole, ('@record', 'Enabled', 'Locked', 'X', 'Y', 'Group'))):
            continue
        for index, field in ((4, 'Diam'), (5, 'HoleDiam')):
            path = hole+'/'+field
            if _pcb_asc_printed_length(path, old.arguments[index], new.arguments[index], left, right,
                                       input_delta, positive=True):
                modeled[path] = serialized[new.path+f'/@{index}'] = _HOLE_RULE

        outer = hole+'/Diam'
        if outer in modeled:
            for axis in ('Width', 'Height'):
                a, b = (_asc_scalar(row, axis) for row in (first, last))
                path = owner+'/Pattern[1]/'+axis
                if (a is not None and b is not None
                        and all(field.kind == 'number' and not field.unit for field in (a.arguments[0], b.arguments[0]))
                        and (a.values[0], b.values[0]) == (old.values[4], new.values[4])
                        and left.get(path) == left[outer] and right.get(path) == right[outer]):
                    modeled[path] = serialized[b.path+'/@0'] = _HOLE_RULE
    return modeled, serialized


def reference_pcb_xml_placement_precision(before, after, left, right, input_delta):
    candidates = _placement_candidates(left, right)
    unit = before.metadata.get('units')
    if (not candidates or unit not in ('mm', 'mil')
            or any((tree.metadata.get('source_version'), tree.metadata.get('units')) != ('4.3.0.5', unit)
                   for tree in (before, after))):
        return {}, {}
    units = LengthUnits(unit)
    modeled, serialized = {}, {}
    for first, last in _paired_rows(before, after, '/Source/Board/Components/Component'):
        owner = last.path.removeprefix('/Source[1]')
        refdes = first.scalar('RefDes')
        if (owner not in candidates or first.path != last.path or not refdes or refdes != last.scalar('RefDes')
                or _xml_key(first, 'UpdateId') != _xml_key(last, 'UpdateId')
                or not _pcb_owner_unchanged(left, right, input_delta, owner, _IDENTITY)):
            continue
        for axis, sign in (('X', 1), ('Y', -1)):
            checked = reference_xml_retained_length(first, last, axis, sign, owner, units, 4, left, right, input_delta)
            if checked is not None:
                path, raw, changed = checked
                if changed:
                    modeled[path] = _XML_RULE
                serialized[raw] = _XML_RULE
    return modeled, serialized


def reference_pcb_xml_mounting_hole_precision(before, after, left, right, input_delta):
    """Match the old editor's four-place mil print to the saved hole."""
    if _same_pcb_xml_placement_units(before, after) != ('4.3.0.5', 'mil'):
        return {}, {}
    candidates = {match['placement'] for path in left
                  if path.endswith(('/Diam', '/HoleDiam')) and path in right and (match := _PLACED_HOLE.fullmatch(path))}
    if not candidates:
        return {}, {}

    scope = '/Source/Board/Components/Component'

    def placement_styles(tree):
        library = '/Source/Library'
        patterns = _xml_unique_keys(tree, library+'/Library/Patterns/Pattern', 'PatternStyle')
        uses = Counter(_xml_key(row, 'PatternStyle') for row in tree.select(scope))
        uses.update(_xml_key(row, 'Style') for row in tree.select(library+'/Components/Component/Part/Pattern'))
        return patterns, uses

    (old_styles, old_uses), (new_styles, new_uses) = map(placement_styles, (before, after))
    units = LengthUnits('mil')
    rule = 'pcb-xml-reference-mounting-hole-diameter-precision'
    identity = tuple(field for field in _IDENTITY if field != 'Angle')
    modeled, checked = {}, Counter()
    for first, last in _paired_rows(before, after, scope):
        owner = last.path.removeprefix('/Source[1]')
        if (owner not in candidates or not _pcb_owner_unchanged(left, right, input_delta, owner, identity)
                or any(first.scalar(field) != last.scalar(field) for field in ('RefDes', 'Name'))
                or _xml_key(first, 'UpdateId') != _xml_key(last, 'UpdateId')
                or any(_xml_key(row, 'Type') != 'MtHole' for row in (first, last))):
            continue
        old_key, new_key = (_xml_key(row, 'PatternStyle') for row in (first, last))
        if old_key not in old_styles or new_key not in new_styles:
            continue
        earlier, saved = (_xml_records(row, 'Holes', 'Hole') for row in (old_styles[old_key], new_styles[new_key]))
        if len(earlier) != 1 or len(saved) != 1:
            continue
        old, new = earlier[0], saved[0]
        fields = ('Diam', 'HoleDiam')
        hole = owner+'/Pattern[1]/Holes[1]/Hole[1]'
        if (_xml_contents(old, omit=fields) != _xml_contents(new, omit=fields)
                or not _pcb_owner_unchanged(left, right, input_delta, hole,
                                            ('@record', 'Enabled', 'Locked', 'X', 'Y', 'Group'))):
            continue
        if not _pcb_owner_unchanged(left, right, input_delta, owner, ('Angle',)):
            angle = owner+'/Angle'
            source, output = input_delta
            # Rotation cannot change a circle centered on the same saved pivot.
            if (source.get(angle) != output.get(angle) or any(not _number_equals(_xml_key(old, axis), 0) for axis in 'XY')
                    or any(reference_xml_retained_length(first, last, axis, sign, owner, units, 4,
                                                         left, right, input_delta, allow_equal=True) is None
                           for axis, sign in (('X', 1), ('Y', -1)))):
                continue
        for field in fields:
            result = reference_xml_retained_length(old, new, field, 1, hole, units, 4,
                                                   left, right, input_delta, positive=True)
            if result is None:
                continue
            path, raw, changed = result
            if changed:
                modeled[path] = rule
            former = _xml_attribute(old, field).path+'/@0'
            checked[old_key, new_key, _xml_wire_pair(former, raw)] += 1
    # A serialized diameter belongs to a declaration shared by all its users.
    serialized = {path: rule for (old, new, path), count in checked.items()
                  if count == old_uses[old] == new_uses[new]}
    return modeled, serialized


def reference_pcb_xml_retained_footprint_holes(before, after, left, right, _input_delta, *, original, actual):
    """Verify native placement holes that the older XML reference omitted."""
    profile, unit = _same_pcb_xml_placement_units(before, after)
    if profile != '4.3.0.5' or unit not in UNIT_NAMES or original is None:
        return {}, {}
    candidates = defaultdict(set)
    for path in right.keys() - left.keys():
        owner, marker, _ = path.partition('/Holes[1]/')
        if marker and owner.startswith(_OWNERS) and owner.endswith('/Pattern[1]'):
            candidates[owner].add(path)
    if not candidates:
        return {}, {}
    units = LengthUnits(unit)
    (old, old_labels, _), (new, new_labels, _) = map(_pcb_xml_placement_rows, (before, after))
    (_, old_patterns), (cached, new_patterns) = map(_pcb_xml_patterns, (before, after))
    owners = defaultdict(set)
    for ordinal, (pattern, _) in new_patterns.items():
        owners[pattern.path].add(ordinal)
    checked = defaultdict(dict)
    modeled, serialized = {}, {}
    for path, facts in candidates.items():
        placement = path.removesuffix('/Pattern[1]')
        index = int(placement.rsplit('[', 1)[1][:-1])
        if index not in old_patterns or index not in new_patterns:
            continue
        first, name = old[index]
        last, current = new[index]
        if (not name or name != current or old_labels[name.casefold()] != 1 or new_labels[name.casefold()] != 1
                or any(_xml_key(first, field) != _xml_key(last, field) for field in ('Id', 'UpdateId', 'Side'))):
            continue
        old_pattern, _ = old_patterns[index]
        new_pattern, _ = new_patterns[index]
        # A legacy placement can take its type from the footprint declaration.
        if (left.get(path+'/Type') != right.get(path+'/Type') or _xml_key(old_pattern, 'Type') != _xml_key(new_pattern, 'Type')
                or _xml_records(old_pattern, 'Holes', 'Hole')):
            continue
        pads = [tuple((_xml_key(pad, 'Id'), pad.scalar('Number', ''), _xml_key(pad, 'Side'))
                      for pad in _xml_records(pattern, 'Pads', 'Pad')) for pattern in (old_pattern, new_pattern)]
        if pads[0] != pads[1]:
            continue
        records = [doc.select(placement) for doc in (original, actual)]
        if any(len(rows) != 1 for rows in records):
            continue
        a, b = (rows[0] for rows in records)
        if (a['RefDes'] != name or b['RefDes'] != name or a['Angle'] != b['Angle']
                or a.one('Pattern')['Type'] != b.one('Pattern')['Type']
                or any(a.get(field) != b.get(field) for field in ('BottomSide', 'Flipped', 'HorizontalFlip'))):
            continue
        source, saved = (row.select('Pattern/Holes/Hole') for row in (a, b))
        holes = _xml_records(new_pattern, 'Holes', 'Hole')
        if (not len(source) == len(saved) == len(holes) or not holes
                or not all(row.path+'/@record' in facts for row in saved)):
            continue
        position = [tuple(row[axis] for axis in 'XY') for row in (a, b)]
        rotation = _pcb_rotation(a['Angle'])
        for earlier, reopened, token in zip(source, saved, holes, strict=True):
            if (not earlier['Enabled'] or not reopened['Enabled'] or earlier['Locked'] != reopened['Locked']
                    or reopened['Locked'] != _xml_key(token, 'Locked') or _xml_key(token, 'Group') is not None
                    or earlier.get('Group') != reopened.get('Group') or earlier.get('GroupId') != reopened.get('GroupId')
                    or {(use.source.path, use.name) for use in earlier.incoming()} != {
                        (use.source.path, use.name) for use in reopened.incoming()}):
                break
            points = [tuple(row[axis] for axis in 'XY') for row in (earlier, reopened)]
            if (not _same_pcb_world_anchor(*position, *points, rotation)
                    or any(not _exact_xml_length(_xml_attribute(token, field), earlier[field], reopened[field], units)
                           for field in ('Diam', 'HoleDiam'))):
                break
        else:
            modeled.update(dict.fromkeys(facts, _XML_RETAINED_HOLE))
            checked[new_pattern.path][index] = old_pattern, new_pattern

    cached_paths = {row.path for row in cached.values()}
    for path, pairs in checked.items():
        if path in cached_paths or pairs.keys() != owners[path] or len({old.path for old, _ in pairs.values()}) != 1:
            continue
        old_pattern, new_pattern = next(iter(pairs.values()))
        table = new_pattern.child('Holes')
        wire = _xml_subtree_rules(table, _XML_RETAINED_HOLE)
        if _order_with_insertions(old_pattern, new_pattern, wire):
            wire[new_pattern.path+'/@content'] = _XML_RETAINED_HOLE
        serialized.update((_xml_wire_pair(old_pattern.path+path[len(new_pattern.path):], path), rule)
                          for path, rule in wire.items())
    return modeled, serialized


def _same_xml_placement_identity(old, new):
    return (old.path == new.path
            and all(old.scalar(key) == new.scalar(key) for key in ('RefDes', 'Name'))
            and all(_xml_key(old, key) == _xml_key(new, key) for key in
                    ('Id', 'Type', 'PatternStyle', 'UpdateId', 'Angle', 'Side', 'Flip', 'HorzFlip', 'Group')))


def pcb_xml_placement_return(before, after, *, original, binary, reopened):
    """Check the printed placement pivot through a DIP save and reopen."""
    display = before.metadata.get('units')
    if display not in UNIT_NAMES or after.metadata.get('units') != display:
        return {}
    units = LengthUnits(display)
    scope = '/Board/Components/Component'
    raw = [tree.select('/Source'+scope) for tree in (before, after)]
    models = [doc.select(scope) for doc in (original, binary, reopened)]
    if any(len(rows) != len(raw[0]) for rows in (*raw[1:], *models)):
        return {}

    def pose(component, footprint):
        group = component.get('Group')
        return (component.path, _placement_identity(component), component.get('UpdateId'),
                *(component.get(field) for field in ('BottomSide', 'Flipped', 'HorizontalFlip', 'Angle')),
                getattr(group, 'path', group),
                *(footprint.get(field) for field in ('Type', 'Name', 'PatternOrientation', 'OriginX', 'OriginY')),
                {(use.source.path, use.name) for use in component.incoming()})

    rules = {}
    for old, new, first, saved, last in zip(*raw, *models, strict=True):
        if _xml_key(old, 'Id') != first.ordinal or not _same_xml_placement_identity(old, new):
            continue
        components = first, saved, last
        footprints = [row.select('Pattern') for row in components]
        if any(len(rows) != 1 for rows in footprints):
            continue
        a, b, c = (pose(component, rows[0]) for component, rows in zip(components, footprints, strict=True))
        if not a == b == c:
            continue
        fields = []
        for axis, sign in (('X', 1), ('Y', -1)):
            start, end = (_xml_attribute(row, axis) for row in (old, new))
            if not xml_length_after_dip(start, end, first[axis], saved[axis], last[axis], units, sign):
                break
            if start.values != end.values:
                fields.append(end.path+'/@0')
        else:
            rules.update(dict.fromkeys(fields, _XML_RETURN_GRID))
    return rules


def pcb_xml_verified_placement_coordinates(before, after, facts, rule):
    """Match XML pivot and fixed marking tokens to both proven model endpoints."""
    _, display = _same_pcb_xml_placement_units(before, after)
    if display not in UNIT_NAMES:
        return {}
    units = LengthUnits(display)
    placements = defaultdict(dict)
    for path, pair in facts.items():
        if owner := _PCB_PLACED_OWNER.match(path):
            placements[owner[0]][path[len(owner[0]):]] = pair

    def matches(token, fact, sign):
        return (token is not None and fact[:2] == _LENGTH and _wire_number(fact[2])
                and token.arguments[0].kind == 'number' and not token.arguments[0].unit
                and _number_equals(token.values[0], sign*units.from_shared(fact[2]))
                and sign*units.to_shared(token.values[0]) == fact[2])

    verified = {}
    for owner, fields in placements.items():
        rows = [tree.select('/Source[1]'+owner) for tree in (before, after)]
        if any(len(side) != 1 for side in rows):
            continue
        old, new = (side[0] for side in rows)
        if not _same_xml_placement_identity(old, new):
            continue
        first, last = map(_pcb_xml_placed_anchor_fields, (old, new))
        for field in first.keys() & last.keys() & fields.keys():
            a, b = first[field], last[field]
            earlier, later = fields[field]
            sign = -1 if field.endswith('Y') else 1
            if not (matches(a, earlier, sign) and matches(b, later, sign) and a.path == b.path):
                continue
            if a.parent is not old:
                if _xml_contents(a.parent, omit=('X', 'Y')) != _xml_contents(b.parent, omit=('X', 'Y')):
                    continue
                left_label, right_label = (token.parent.parent for token in (a, b))
                if (left_label.kind == 'AddField' and
                        (_xml_key(left_label, 'Type') != _xml_key(right_label, 'Type')
                         or any(left_label.scalar(key) != right_label.scalar(key) for key in ('Name', 'Text')))):
                    continue
            verified[b.path+'/@0'] = rule
    return verified
