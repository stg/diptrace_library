"""Verify schematic footprint values in canonical conversions."""

import math
import re
from collections import defaultdict
from decimal import Decimal
from fractions import Fraction

from diptracelib import Record, _diptrace_native, pattern_bounds, symbol_bounds
from diptracelib.common.asc import load_indexed_source
from diptracelib.common.measurements import LengthUnits, SHARED_PER_UNIT
from diptracelib.source_syntax import load_text_source

from .acceptance import (
    DCHXML_DRILL_DISPLAY_PRECISION, LEGACY_DCHXML_LENGTH_PLACES, SCHEMATIC_FOOTPRINT_VERTEX, _SYMBOL_PAD,
    _dchxml_cached_patterns, _dchxml_cached_symbols, _dchxml_placed_patterns,
    _inherited_pad_selectors, _number_equals, _pad_positions, _wire_grid, _xml_attribute, _xml_key, _xml_measured_rounding,
    _xml_pad_styles, _xml_records, _xml_unique_keys, _xml_wire_pair,
    schematic_placement_angle_grid,
)
from .asc_frames import asc_flat_shapes
from .schematic_drawing_defaults import _empty_boundary
from .schematic_marking_precision import is_printed_quarter_turn
from .schematic_xml_footprint_frames import LEGACY_FOOTPRINT_FRAME
from .schematic_xml_geometry import FOOTPRINT_HOLE_PRECISION, _placed_symbol_rows


RULE = 'schematic-dch-measured-extent'
VERTEX_GRID_RULE = 'schematic-dch-footprint-vertex-grid'
EXTENT_GRID_RULE = 'schematic-dch-footprint-selection-grid'
XML_BINARY_EXTENT_RULE = 'schematic-dchxml-measured-binary-extent'
XML_REMEASURED_EXTENT_RULE = 'schematic-dchxml-remeasured-footprint-extent'
XML_SYMBOL_SIZE_RULE = 'schematic-dchxml-symbol-size-grid'
LENGTH_GRID_RULE = 'schematic-dch-footprint-length-grid'
HOLE_GRID_RULE = 'schematic-dch-footprint-hole-grid'
PLACED_SYMBOL_GRID_RULE = 'schematic-dch-placed-symbol-grid'
CACHED_SYMBOL_GRID_RULE = 'schematic-dch-cached-symbol-grid'
PAD_KEY_RULE = 'schematic-dch-positional-pad-key'
RETAINED_INHERITED_PAD_RULE = 'schematic-dch-preserved-inherited-pad-target'
PAD_LENGTH_RULE = 'schematic-dch-pad-length-grid'
PAD_ANGLE_RULE = 'schematic-dch-pad-quarter-turn'
ASC_PAD_STANDARD_ORIENTATION = 'pad-standard-orientation'
_ASC_PAD_ANGLE_GRID = 'schematic-asc-pad-angle-grid'
_ASC_PLACED_PAD_BOUNDARY = 'schematic-asc-empty-placed-pad-boundary'
_ASC_MEASURED_EXTENT = 'schematic-asc-measured-footprint-extent'
_DCHXML_PLACED_PAD_BOUNDARY = 'dchxml-unattached-placed-pad-boundary'
_DCHXML_CACHED_PAD_BOUNDARY = 'dchxml-unattached-cached-pad-boundary'
_DCHXML_PADLESS_CACHE_BOUNDARY = 'dchxml-padless-cached-footprint-boundaries'
_DCHXML_PADLESS_PLACED_BOUNDARY = 'dchxml-padless-placed-footprint-boundaries'
_DCHXML_UNATTACHED_NET_PORT = 'dchxml-unattached-net-port-footprint-defaults'
DEFAULT_PAD_SIDE = 'default-pad-side'
DEFAULT_TOP_PAD_SIDE = 'schematic-implicit-default-top-pad-side'
_OWNER = re.compile(
    r'(?P<owner>/Schematic\[1\]/(?:Components\[1\]/Part\[(?P<placed>\d+)\]'
    r'|CacheLib\[1\]/Slots\[1\]/Slot\[(?P<slot>\d+)\]/Definition\[(?P<variant>\d+)\]))/(?P<field>.+)')
_GEOMETRY = re.compile(
    r'(?:Pads\[1\]/Pad\[\d+\]/(?:X|Y|PadWidth_New|PadHeight_New|PadCorner|PadShape_X|PadShape_Y|PadHole|PadAngle'
    r'|PadPoints_New\[1\]/pt\[\d+\]/[XY])|Shapes\[1\]/Shape\[\d+\]/Points_New\[1\]/pt\[\d+\]/[XY]'
    r'|Holes\[1\]/Hole\[\d+\]/(?:X|Y|Diam))')
_SIZE_FIELDS = ('Width', 'Height')
_OWNER_FIELDS = frozenset(('RefDes', 'Sheet', 'PartNumber', 'Name', 'Enabled', '@record'))
_CACHE_FIELDS = frozenset('Part[1]/'+field for field in ('RefDes', 'Name', 'PartName', 'Enabled', 'PartType', 'Number2', '@record'))
_INPUT_FIELDS = frozenset(('PadShape_New', 'Number_New', 'SurfacePad', 'StringNumber', 'Name', 'Type', 'Enabled', '@record'))
_PATTERN = 'Pattern[1]/'
_BODY_COLLECTIONS = tuple(_PATTERN+name+'[1]/' for name in ('Pads', 'Shapes', 'Holes'))
_DRAWINGS = _PATTERN+'Shapes[1]'
_FRAME_FIELDS = frozenset(_PATTERN+field for field in ('Name', 'OriginX', 'OriginY', 'PatternOrientation', '@record'))
_FRAME_ORIGINS = frozenset(_PATTERN+field for field in ('OriginX', 'OriginY'))
_PATTERN_LENGTHS = frozenset(_PATTERN+field for field in (
    'Width', 'Height', 'PadWidth', 'PadHeight', 'PadHole', 'PadHoleH', 'Spacing1', 'Spacing2', 'Spacing3',
))
_FIRST_SAVE_IDENTITY = _OWNER_FIELDS | _CACHE_FIELDS | _FRAME_FIELDS | {_PATTERN+'Name_Unique'}
_PAD_FRAME_LENGTHS = _FRAME_ORIGINS | {'X', 'Y'}
_ASC_BOUNDARY_FIELDS = {
    'Number_New': (-1, 0), 'Standard': (True, False), 'PadAngle': (math.pi / 2, 0.),
    'PadWidth_New': (-1., 0.), 'PadHeight_New': (-1., 0.), 'PadHole': (-1., 0.), 'PadHoleH': (-1., 0.),
    'CustomSwell_New': (-1000., 0.), 'CustomShrink_New': (-1000., 0.), 'PadMask_Percent': (50., 0.),
    'PadMask_EdgeGap': (.9, 0.), 'PadMask_SegmentGap': (.6, 0.), 'PadMask_SegmentSide': (3., 0.),
}
_EMPTY_PAD_FIELDS = {
    **dict.fromkeys(('DisableBottomMask', 'DisableBottomPaste', 'DisableTopMask', 'DisableTopPaste',
                     'PadCorner', 'PadHoleType', 'PadShape_New', 'PadShape_X', 'PadShape_Y',
                     'PadTerminalCount', 'X', 'Y'), 0),
    **dict.fromkeys(('Locked', 'Sided', 'SurfacePad'), False),
    'Group': -1, 'GroupRef': None, 'Name': '', 'StringNumber': '',
}
_ASC_EMPTY_PAD_FIELDS = {**_EMPTY_PAD_FIELDS, **{field: saved for field, (_, saved) in _ASC_BOUNDARY_FIELDS.items()}}
_DCHXML_EMPTY_PAD_FIELDS = {**_EMPTY_PAD_FIELDS, **{field: old for field, (old, _) in _ASC_BOUNDARY_FIELDS.items()},
                           'PadAngle': 0.}
_EMPTY_PAD_CHILDREN = (('PadMask_TopSegments', 'PasteSegments'), ('PadMask_BotSegments', 'PasteSegments'))
_PLACED_PADS = re.compile(r'(?P<part>/Schematic\[1\]/Components\[1\]/Part\[\d+\])/Pattern\[1\]/Pads\[1\]'
                          r'/Pad\[(?P<index>\d+)\]/(?P<field>.+)')
_CACHED_PADS = re.compile(r'(?P<definition>/Schematic\[1\]/CacheLib\[1\]/Slots\[1\]/Slot\[\d+\]/Definition\[\d+\])'
                          r'/Pattern\[1\]/Pads\[1\]/Pad\[\d+\]/.+')
_PLACED_SYMBOL_LENGTHS = frozenset(('X', 'Y', 'Width', 'Height'))
_CACHED_SYMBOL_LENGTHS = frozenset('Part[1]/'+field for field in _SIZE_FIELDS)
_PLACED_SYMBOL_IDENTITY = _OWNER_FIELDS | {
    'HiddenId', 'PageHiddenId', 'GroupRef', 'HorzFlip', 'VertFlip', 'Type', 'PartType', 'PartName', 'Number2',
}
_PAD_FRAME_IDENTITY = _FIRST_SAVE_IDENTITY | _PAD_FRAME_LENGTHS | {
    'Angle', 'HorzFlip', 'VertFlip', 'HiddenId', 'PageHiddenId', 'Type', 'PartType', 'PartName', _PATTERN+'Type',
}
_DRAWING_FIELD = re.compile(r'(Pattern\[1\]/Shapes\[1\]/Shape\[\d+\])/(.+)')
_HOLE_FIELD = re.compile(r'(Pattern\[1\]/Holes\[1\]/Hole\[\d+\])/(Diam|HoleDiam)')
_HOLES = _PATTERN+'Holes[1]'
_DRAWING_FONT_FIELDS = frozenset(('FontName', 'VectorFont', 'FontSize', 'FontScale', 'FontWidth', 'FontMono',
                                  'TextHorz', 'TextVert', 'TextAlign', 'LineSpacing'))
_ASC_TIE_RULE = 'schematic-asc-legacy-drawing-grid-tie'
_DCH_TIE_RULE = 'schematic-dch-xml-drawing-grid-tie'
_DCH_LEGACY_TIE_RULE = 'schematic-dch-legacy-drawing-grid-tie'
_DCH_RECOVERY_DEFAULT_RULE = 'schematic-legacy-dch-recovery-defaults'
_DCH_RECOVERY_PROFILES = {46: ('4.3.0.5',), 48: ('4.3.0.5', '4.9.5.0')}
_RECOVERY_SWITCHES = ('RecoveryCode_Generator', 'RecoveryCode_Model')
_LENGTH = ('number', 'shared length')
_COORDINATE_TICK = Fraction(1, 10_000)
_DCHXML_MEASURED_EXTENT = 'dchxml-measured-footprint-extent'
_DCHXML_BODY_PROOFS = frozenset((
    DCHXML_DRILL_DISPLAY_PRECISION, FOOTPRINT_HOLE_PRECISION, LEGACY_FOOTPRINT_FRAME,
    'dchxml-cached-pad-angle-precision', 'dchxml-cached-pad-position-scale', 'dchxml-cached-pad-position-precision',
    'dchxml-footprint-drawing-scale', 'dchxml-footprint-vertex-precision',
    'dchxml-pad-copper-size-scale', 'dchxml-pad-position-mm-precision',
    'dchxml-placed-pad-angle-precision', 'dchxml-placed-pad-position-scale', 'dchxml-placed-pad-position-precision',
    'dchxml-preserved-inactive-contour', 'dchxml-preserved-inactive-drill',
))


def has_legacy_schematic_drawing_coordinates(identity):
    # Pre-40 DCH footprints expand drawing coordinates from the saved size.
    return (identity is not None and identity.format == 'dch' and isinstance(identity.version, int)
            and identity.version < 40 and getattr(identity, 'family', None) == 'schematic')


def _asc_footprint_rows(document, owner, placed, slot):
    if placed:
        parts = document.select(owner)
        parts = (parts[0],) if len(parts) == 1 else ()
        patterns = parts[0].children('Pattern') if parts else ()
        prefix = ''
    else:
        entries = document.select(f'/Schematic/CacheLib/cl_Components/cl_Component[{slot}]')
        if len(entries) != 1:
            return None
        parts = entries[0].children('cl_Part')[:1]
        patterns = entries[0].children('cl_Pattern')
        prefix = 'cl_'
    if len(parts) != 1 or len(patterns) != 1:
        return None
    return parts[0], patterns[0], prefix


def _asc_drawing_rows(document, owner, placed, slot):
    rows = _asc_footprint_rows(document, owner, placed, slot)
    if rows is None:
        return None
    part, pattern, prefix = rows
    tables = pattern.children(prefix+'Shapes')
    if len(tables) != 1:
        return None
    return part.values, pattern.values, asc_flat_shapes(tables[0], prefix+'Shape'), prefix


def schematic_asc_extent_evidence(before, after, left, right, *, placement_angles=(), pad_angles=(),
                                  legacy_drawing_ties=None):
    """Verify saved bounds against the same body or the legacy source body.

    With verified drawing ties, ``before`` is the original binary model and
    ``left`` contains the editor's ASC facts. Compare its declaration with
    the measured source span before checking the span of the written body.
    """
    measure = getattr(_diptrace_native, '_schematic_footprint_wire_extent', None)
    if measure is None or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(dict)
    changed = set()
    tied = set()
    for path in left.keys() | right.keys():
        first, last = left.get(path), right.get(path)
        if first == last or (match := _OWNER.fullmatch(path)) is None:
            continue
        field = match['field']
        if field in ('Pattern[1]/Width', 'Pattern[1]/Height'):
            if match['variant'] in (None, '1') and first and last and first[:2] == last[:2] == _LENGTH:
                sizes = Decimal(str(first[2])), Decimal(str(last[2]))
                if all(value.is_finite() and value > 0 for value in sizes) and abs(sizes[0]-sizes[1]) == _COORDINATE_TICK:
                    candidates[match['owner'], match['placed'], match['slot']][field.rsplit('/', 1)[1]] = sizes
        elif field in _CACHE_FIELDS or '/' not in field or field.startswith((_PATTERN, 'Pins[1]/', 'Part[1]/Pins[1]/')):
            if legacy_drawing_ties and path in legacy_drawing_ties:
                tied.add(match['owner'])
                continue
            if field == 'Angle' and path in placement_angles:
                continue
            if (pad_angles and pad_angles.get(path) == _ASC_PAD_ANGLE_GRID
                    and is_printed_quarter_turn(Decimal(str(last[2])), Decimal(str(first[2])))):
                continue
            changed.add(match['owner'])

    evidence = {}
    for (owner, placed, slot), sizes in candidates.items():
        if owner in changed or (legacy_drawing_ties is not None and owner not in tied):
            continue
        path = owner+'/Pattern[1]'
        patterns = before.select(path), after.select(path)
        if any(len(side) != 1 for side in patterns):
            continue
        first, last = (measure(side[0]) for side in patterns)
        if first is None or last is None:
            continue
        if legacy_drawing_ties is None:
            if first != last:
                continue
            measured = {axis: sizes[axis] for axis, value in zip(_SIZE_FIELDS, last, strict=True)
                        if axis in sizes and sizes[axis][1] == Decimal(str(value))}
        else:
            source = patterns[0][0]
            measured = {axis: sizes[axis] for axis, old, saved in zip(_SIZE_FIELDS, first, last, strict=True)
                        if axis in sizes and sizes[axis] == (Decimal(str(old)), Decimal(str(saved)))
                        and source[axis] == old}
        if measured:
            evidence[owner, placed, slot] = measured
    return evidence


def schematic_asc_extent_declarations(before, after, evidence, *, version):
    """Link both declarations to the model measurements before accepting a change."""
    if not evidence or any(tuple(row.values for row in doc.root.children('Source')) != (('DipTrace-Schematic', version),)
                           for doc in (before, after)):
        return {}, {}
    units = [tuple(row.values for row in doc.root.children('Units')) for doc in (before, after)]
    if units[0] != units[1] or len(units[0]) != 1:
        return {}, {}
    model_rules, wire_rules = {}, {}
    for (owner, placed, slot), axes in evidence.items():
        first = _asc_footprint_rows(before, owner, placed, slot)
        last = _asc_footprint_rows(after, owner, placed, slot)
        if first is None or last is None or any(a.values != b.values for a, b in zip(first[:2], last[:2], strict=True)):
            continue
        for axis, sizes in axes.items():
            fields = [pattern.children(prefix+axis) for _, pattern, prefix in (first, last)]
            if any(len(rows) != 1 for rows in fields):
                continue
            old, saved = (rows[0] for rows in fields)
            if any(row.children() or row.values != (size,) for row, size in zip((old, saved), sizes, strict=True)):
                continue
            model_rules[owner+'/Pattern[1]/'+axis] = _ASC_MEASURED_EXTENT
            wire_rules[saved.path+'/@0'] = _ASC_MEASURED_EXTENT
    return model_rules, wire_rules


def schematic_asc_saved_extents(source, output, before, after, left, right, *, version, placement_angles=(), pad_angles=()):
    evidence = schematic_asc_extent_evidence(before, after, left, right, placement_angles=placement_angles,
                                              pad_angles=pad_angles)
    if not evidence:
        return {}, {}
    return schematic_asc_extent_declarations(load_indexed_source(source), load_indexed_source(output), evidence,
                                             version=version)


def _legacy_asc_tie_pair(a, b, source):
    old, new = Fraction(a), Fraction(b)
    if abs(old-new) != _COORDINATE_TICK or (old/_COORDINATE_TICK).denominator != 1:
        return False
    middle = float((old+new)/2)
    # Each source coordinate is the product of two four-place wire numbers.
    # The adjacent floats cover rounding in their decode and multiplication,
    # while the original decimal product grid still has a unique candidate.
    return math.ulp(middle) < .000000005 and source in (
        middle, math.nextafter(middle, -math.inf), math.nextafter(middle, math.inf))


def reference_legacy_asc_drawing_ties(before, after, left, right, input_delta, source):
    """Account for opposite rounding of a matched, unchanged legacy drawing midpoint."""
    original, written = input_delta
    candidates = {}
    for path in left.keys() & right.keys():
        if left[path] == right[path] or not (match := _OWNER.fullmatch(path)):
            continue
        if not match['field'].startswith(_PATTERN):
            continue
        shape = SCHEMATIC_FOOTPRINT_VERTEX.fullmatch(match['field'][len(_PATTERN):])
        if shape and match['variant'] in (None, '1'):
            candidates.setdefault(match['owner'], (match, set()))[1].add(int(shape['shape']))

    model_rules, wire_rules = {}, {}

    def unchanged(owner, fields):
        return all(left.get(path) == right.get(path) and original.get(path) == written.get(path)
                   for path in (owner+'/'+field for field in fields))

    for owner, (match, indices) in candidates.items():
        if not unchanged(owner, _OWNER_FIELDS | _CACHE_FIELDS | _FRAME_FIELDS):
            continue
        pattern = source.select(owner+'/'+_PATTERN[:-1])
        if len(pattern) != 1:
            continue
        old, new = (_asc_drawing_rows(doc, owner, match['placed'], match['slot']) for doc in (before, after))
        if old is None or new is None or old[:2] != new[:2] or len(old[2]) != len(new[2]):
            continue
        drawings = pattern[0].select('Shapes/Shape')
        prefix = old[3]
        for index in indices:
            if not 1 <= index <= min(len(drawings), len(old[2])):
                continue
            drawing = drawings[index-1]
            fields = ('@record', 'Type', 'Layer', 'Locked', 'GroupRef', 'Pad', 'Width', 'AllLayers')
            if not 1 <= drawing['Type'] <= 6 or not unchanged(drawing.path, fields):
                continue
            a, b = old[2][index-1], new[2][index-1]
            if a[0].values[:3] != b[0].values[:3] or a[0].values[0] != drawing['Type']:
                continue
            first, last = (fields.get(prefix+'Points_New', ()) for _, fields in (a, b))
            if len(first) != 1 or len(last) != 1:
                continue
            pairs = first[0].children(prefix+'pt'), last[0].children(prefix+'pt')
            points = drawing.select('Points_New/pt')
            if not len(pairs[0]) == len(pairs[1]) == len(points):
                continue
            accepted = []
            for first_row, last_row, point in zip(*pairs, points, strict=True):
                if len(first_row.arguments) != 2 or len(last_row.arguments) != 2:
                    break
                for axis, (one, two) in enumerate(zip(first_row.arguments, last_row.arguments, strict=True)):
                    field = 'XY'[axis]
                    path = point.path+'/'+field
                    if any(arg.kind != 'number' or arg.unit for arg in (one, two)):
                        break
                    if one.value == two.value and left.get(path) == right.get(path):
                        continue
                    if ((left.get(path), right.get(path)) != ((*_LENGTH, float(one.value)), (*_LENGTH, float(two.value)))
                            or not _legacy_asc_tie_pair(one.value, two.value, point[field])):
                        break
                    accepted.append((path, last_row.path+f'/@{axis}'))
                else:
                    continue
                break
            else:
                model_rules.update((path, _ASC_TIE_RULE) for path, _ in accepted)
                wire_rules.update((path, _ASC_TIE_RULE) for _, path in accepted)
    return model_rules, wire_rules


def _wire_coordinate(value, path):
    number = _wire_grid(value)
    if path.endswith('/PadAngle'):
        degrees = number * 180. / math.pi
        if abs(degrees - math.trunc(degrees)) < .001:
            return round(degrees) * math.pi / 180.
    return number


def _body_differences(left, right):
    for path in left.keys() | right.keys():
        first, last = left.get(path), right.get(path)
        if first == last or not (match := _OWNER.fullmatch(path)):
            continue
        field = match['field']
        pattern = match['owner']+'/'+_PATTERN[:-1]
        if field in _OWNER_FIELDS or field in _CACHE_FIELDS or field in (_PATTERN+'Name', _PATTERN+'@record'):
            yield pattern, '', first, last
        elif field.startswith(_BODY_COLLECTIONS):
            geometry = field[len(_PATTERN):]
            if _GEOMETRY.fullmatch(geometry):
                yield pattern, geometry, first, last
            elif geometry.rsplit('/', 1)[-1] in _INPUT_FIELDS:
                yield pattern, '', first, last


def reference_dchxml_measured_extents(source, reference, actual, left, right):
    """Measure the three footprint bodies while both XML readbacks are available."""
    measure = getattr(_diptrace_native, '_schematic_footprint_wire_extent', None)
    if measure is None or not hasattr(source, 'select'):
        return {}
    owners = defaultdict(set)
    for path in left.keys() & right.keys():
        match = _OWNER.fullmatch(path)
        if match and match['field'] in (_PATTERN+'Width', _PATTERN+'Height'):
            owners[(match['owner'], match['slot'], match['variant'])].add(path.rsplit('/', 1)[1])
    if not owners:
        return {}

    links = source.select('/Schematic/DesignCache_Links/Link')
    evidence = {}
    for (owner, slot, variant), fields in owners.items():
        path = owner+'/'+_PATTERN[:-1]
        if slot is None:
            authored = source.select(path)
        else:
            index = int(slot) - 1
            if not 0 <= index < len(links) or (cache := links[index].target('Slot')) is None:
                continue
            authored = cache.select(f'Definition[{variant}]/Pattern')
        records = authored, reference.select(path), actual.select(path)
        if any(len(side) != 1 for side in records):
            continue
        initial, old, saved = (side[0] for side in records)
        if not initial['Name'] or any(len({row.get(key) for row in (initial, old, saved)}) != 1
                                     for key in ('Name', 'Name_Unique', 'Type', 'PatternOrientation')):
            continue
        bounds = tuple(measure(row) for row in (initial, old, saved))
        if None in bounds:
            continue
        for axis, field in enumerate(_SIZE_FIELDS):
            if field not in fields:
                continue
            recorded = tuple(row[field] for row in (initial, old, saved))
            measured = tuple(size[axis] for size in bounds)
            if (measured[0] == measured[2] and all(math.isfinite(value) and value > 0 for value in recorded)
                    and tuple(map(_wire_grid, recorded)) == measured):
                evidence.setdefault(owner, {})[field] = recorded[0]
    return evidence


def reference_dchxml_recomputed_extents(before, after, left, right, evidence, model_rules, *, cached_aligned):
    """Accept generated sizes only after verifying the projected body and its XML print."""
    display = before.metadata.get('units')
    places = LEGACY_DCHXML_LENGTH_PLACES.get(display)
    if (not evidence or places is None
            or any((tree.metadata.get('source_version'), tree.metadata.get('units')) != ('4.3.0.5', display)
                   for tree in (before, after))):
        return {}, {}
    candidates = {owner for owner in evidence if cached_aligned or '/Components[1]/Part[' in owner}
    changed = {path.rsplit('/', 1)[0] for path, field, _, _ in _body_differences(left, right)
               if model_rules.get(path+'/'+field) not in _DCHXML_BODY_PROOFS}
    candidates.difference_update(changed)
    if not candidates:
        return {}, {}
    patterns = []
    for tree in (before, after):
        found = _dchxml_placed_patterns(tree, candidates)
        if cached_aligned:
            found.update(_dchxml_cached_patterns(tree, candidates - found.keys()))
        patterns.append(found)
    units = LengthUnits(display)
    modeled, serialized = {}, {}
    for owner in patterns[0].keys() & patterns[1].keys():
        (a, first), (b, last) = (index[owner] for index in patterns)
        if a != b or any(_xml_key(row.parent.parent, 'Units') != display for row in (first, last)):
            continue
        for field, authored in evidence[owner].items():
            path = owner+'/'+_PATTERN+field
            if path in model_rules:
                continue
            old, saved = (_xml_attribute(row, field) for row in (first, last))
            if any(attr is None or attr.arguments[0].kind != 'number' or attr.arguments[0].unit for attr in (old, saved)):
                continue
            if units.from_shared(authored) != float(saved.values[0]):
                continue
            if old.values != saved.values:
                if not _xml_measured_rounding(old, saved, places):
                    continue
                serialized[_xml_wire_pair(old.path+'/@0', saved.path+'/@0')] = _DCHXML_MEASURED_EXTENT
            modeled[path] = _DCHXML_MEASURED_EXTENT
    return modeled, serialized


def footprint_vertex_grid(left, right, *, expected=None, returned_origins=()):
    """Keep projected vertices only in the same footprint and drawing frame."""
    rounded = {}
    changed = set()
    for path in left.keys() | right.keys():
        first, last = left.get(path), right.get(path)
        if first == last or not (match := _OWNER.fullmatch(path)):
            continue
        owner, field = match['owner'], match['field']
        if field in _OWNER_FIELDS or field in _CACHE_FIELDS or field in _FRAME_FIELDS:
            if path not in returned_origins:
                changed.add(owner)
        elif field.startswith(_DRAWINGS):
            axis = field.removeprefix(_PATTERN)
            if SCHEMATIC_FOOTPRINT_VERTEX.fullmatch(axis) and (
                    _length_on_grid(first, last) if expected is None else expected.get(path) == (first, last)):
                rounded[path] = owner, first, last
            else:
                changed.add(owner)
    return {path: (first, last) for path, (owner, first, last) in rounded.items() if owner not in changed}


def _length_on_grid(first, last):
    return first and last and first[:2] == last[:2] == _LENGTH and _wire_grid(first[2]) == last[2]


def same_dch_placement_frame(owner, left, right, angles, *, length_projection=_length_on_grid):
    """Check that a placed symbol kept its frame through DCH encoding."""
    prefix = owner+'/'
    if any(left.get(prefix+field) != right.get(prefix+field) for field in _PLACED_SYMBOL_IDENTITY):
        return False
    angle = prefix+'Angle'
    if left.get(angle) != right.get(angle) and angle not in angles:
        return False
    for axis in ('X', 'Y'):
        path = prefix+axis
        first, last = left.get(path), right.get(path)
        if first != last and not length_projection(first, last):
            return False
    return True


def initial_dch_placed_symbol_grid(left, right, angles, *, length_projection=_length_on_grid):
    """Verify stored position and selection sizes in the same placement frame."""
    owners = set()
    for path in left.keys() & right.keys():
        if (match := _OWNER.fullmatch(path)) and match['placed'] and match['field'] in _PLACED_SYMBOL_LENGTHS:
            owners.add(match['owner'])
    rules = {}
    for owner in owners:
        if not same_dch_placement_frame(owner, left, right, angles, length_projection=length_projection):
            continue
        prefix = owner+'/'
        fields = []
        for field in _PLACED_SYMBOL_LENGTHS:
            path = prefix+field
            first, last = left.get(path), right.get(path)
            if first == last:
                continue
            if not length_projection(first, last) or (field in _SIZE_FIELDS and first[2] != 0 and last[2] == 0):
                break
            fields.append(path)
        else:
            rules.update(dict.fromkeys(fields, PLACED_SYMBOL_GRID_RULE))
    return rules


def initial_dch_footprint_grid(left, right, *, documents=None):
    """Verify saved lengths and drawing coordinates in the same footprint frame."""
    candidates = {}
    changed_footprints, changed_drawings, changed_holes = set(), set(), set()
    for path in left.keys() | right.keys():
        first, last = left.get(path), right.get(path)
        if first == last or not (match := _OWNER.fullmatch(path)):
            continue
        owner, field = match['owner'], match['field']
        if (field in _FRAME_ORIGINS or field in _PATTERN_LENGTHS) and _length_on_grid(first, last):
            candidates[path] = owner, None, LENGTH_GRID_RULE
        elif match['slot'] and field in _CACHED_SYMBOL_LENGTHS and _length_on_grid(first, last) and last[2] != 0:
            candidates[path] = owner, None, CACHED_SYMBOL_GRID_RULE
        elif field in _FIRST_SAVE_IDENTITY:
            changed_footprints.add(owner)
        elif field.startswith(_HOLES):
            if (hole := _HOLE_FIELD.fullmatch(field)) and _length_on_grid(first, last) and first[2] > 0 and last[2] > 0:
                candidates[path] = owner, owner+'/'+hole[1], HOLE_GRID_RULE
            else:
                changed_holes.add(owner)
        elif field.startswith(_DRAWINGS):
            member = _DRAWING_FIELD.fullmatch(field)
            if member is None or member[2] == '@record':
                changed_footprints.add(owner)
                continue
            drawing = owner+'/'+member[1]
            if _length_on_grid(first, last):
                if SCHEMATIC_FOOTPRINT_VERTEX.fullmatch(field.removeprefix(_PATTERN)):
                    candidates[path] = owner, drawing, VERTEX_GRID_RULE
                    continue
                if member[2] == 'Width' and first[2] >= 0:
                    candidates[path] = owner, drawing, LENGTH_GRID_RULE
                    continue
            changed_drawings.add(drawing)
    verified_holes = set()
    if documents is not None and all(hasattr(doc, 'select') for doc in documents):
        drawings = {drawing for owner, drawing, rule in candidates.values()
                    if rule == VERTEX_GRID_RULE and owner not in changed_footprints and drawing not in changed_drawings}
        for drawing in drawings:
            rows = [doc.select(drawing+'/Points_New/pt') for doc in documents]
            positions = [{(point['X'], point['Y']) for point in side} for side in rows]
            if len(rows[0]) != len(rows[1]) or len(positions[0]) != len(positions[1]):
                changed_drawings.add(drawing)
        hole_paths = {member for owner, member, rule in candidates.values()
                      if rule == HOLE_GRID_RULE and owner not in changed_footprints and owner not in changed_holes}
        for path in hole_paths:
            rows = [doc.select(path) for doc in documents]
            if all(len(side) == 1 and side[0]['Enabled'] and 0 < side[0].ordinal < side[0].parent.child_count()-1
                   for side in rows):
                verified_holes.add(path)
    return {path: rule for path, (owner, member, rule) in candidates.items()
            if owner not in changed_footprints and member not in changed_drawings
            and (rule != HOLE_GRID_RULE or member in verified_holes)}


def schematic_default_pad_side_omissions(left, right, warned):
    """Account for the default style separately from each physical pad's side."""
    rules = {}
    fields = (_FIRST_SAVE_IDENTITY - _FRAME_ORIGINS) | {_PATTERN+'Type'}
    for path in left.keys() - right.keys():
        if not path.endswith('/Pattern[1]/Sided') or not (match := _OWNER.fullmatch(path)):
            continue
        owner = match['owner']
        if any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in fields):
            continue
        if left[path] == ('boolean', '', False):
            rules[path] = DEFAULT_TOP_PAD_SIDE
        elif left[path] == ('boolean', '', True) and path.removesuffix('/Sided') in warned:
            rules[path] = DEFAULT_PAD_SIDE
    return rules


def dchxml_default_pad_side(before, after, left, right, *, load_wire):
    """Verify XML's explicit top default for a footprint whose source omits it."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    owners = {match['owner']: path for path in right.keys() - left.keys()
              if path.endswith('/Pattern[1]/Sided') and right[path] == ('boolean', '', False)
              and (match := _OWNER.fullmatch(path)) is not None}
    if not owners:
        return {}
    tree = load_wire()
    patterns = _dchxml_placed_patterns(tree, owners) | _dchxml_cached_patterns(tree, owners, include_unnamed=True)
    styles = _xml_pad_styles(tree, '/Source/Library/Library')
    rules = {}
    for owner, (identity, pattern) in patterns.items():
        path = owner+'/Pattern[1]'
        first, last = (doc.select(path) for doc in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        a, b = first[0], last[0]
        default = pattern.child('DefPad')
        style = styles.get(_xml_key(default, 'Style')) if default is not None else None
        if (style is None or a.has('Sided') or b.get('Sided') is not False
                or a['Name'] != b['Name'] or b['Name'] != identity[-1]
                or a['Name_Unique'] != b['Name_Unique'] or a['SurfacePad'] != b['SurfacePad']
                or _xml_key(style, 'Type') != ('Surface' if b['SurfacePad'] else 'Through')):
            continue
        if not b['Name']:
            # The cache selector identifies an unnamed footprint through its symbol.
            fields = ('Name', 'PartName', 'RefDes')
            previous, saved = (tuple(row.parent.child('Part').get(field, '') for field in fields) for row in (a, b))
            if previous != saved or saved != tuple(value or '' for value in identity[2][:3]):
                continue
        if style.child('Side') is None or _xml_key(style, 'Side') == 'Top':
            rules[owners[owner]] = DEFAULT_TOP_PAD_SIDE
    return rules


def schematic_pad_grid_projection(before, after, left, right, destination, owners=()):
    """Verify pad angle encoding and ASC rotated default styles."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    changes = defaultdict(set)
    for path in left.keys() | right.keys():
        if left.get(path) == right.get(path) or not (row := _SYMBOL_PAD.fullmatch(path)):
            continue
        field = row['field']
        if field:
            changes[path.removesuffix(field)].add(field)
    rules = {}
    asc = destination == 'asc'
    allowed = {'/PadAngle', '/X', '/Y'}
    if asc:
        allowed.add('/Standard')
    for owner, fields in changes.items():
        if not fields.intersection(('/Standard', '/PadAngle')) or not fields <= allowed:
            continue
        standard = owner+'/Standard'
        drops_default_style = '/Standard' in fields
        if drops_default_style and (owner not in owners or left.get(standard) != ('boolean', '', True)
                                    or right.get(standard) != ('boolean', '', False)):
            continue
        first, last = (doc.select(owner) for doc in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        old, saved = first[0], last[0]
        angle, rounded = old['PadAngle'], saved['PadAngle']
        if asc:
            if (drops_default_style and abs(angle) < .001) or rounded not in (angle, _wire_grid(angle)):
                continue
        elif not (angle == _wire_grid(rounded)
                  and is_printed_quarter_turn(Decimal(str(angle)), Decimal(str(rounded)))):
            continue
        original, output = (pad.parent.parent for pad in (old, saved))
        if any(original.get(field) != output.get(field) for field in ('Name', 'Type', 'PatternOrientation')):
            continue
        for axis in ('X', 'Y'):
            a, b = old[axis], saved[axis]
            origin, saved_origin = (row['Origin'+axis] for row in (original, output))
            if origin == saved_origin and b in (a, _wire_grid(a)):
                continue
            start, end, first_origin, last_origin = (Fraction(str(v)) for v in (a, b, origin, saved_origin))
            if start - first_origin != end - last_origin:
                break
        else:
            if drops_default_style:
                rules[standard] = ASC_PAD_STANDARD_ORIENTATION
            if angle != rounded:
                rules[owner+'/PadAngle'] = _ASC_PAD_ANGLE_GRID if asc else PAD_ANGLE_RULE
    return rules


def schematic_asc_placed_pad_boundaries(before, after, left, right, *, load_wire):
    """Verify the initialized empty edges of an ASC placed footprint's pad table."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(set)
    added = right.keys() - left.keys()
    for path in added:
        if right[path] == ('record', '', 'Pad') and (match := _PLACED_PADS.fullmatch(path)):
            candidates[match['part']].add(int(match['index']))
    for path in left.keys() & right.keys():
        field = path.rsplit('/', 1)[-1]
        if ((reset := _ASC_BOUNDARY_FIELDS.get(field)) is not None
                and (left[path][2], right[path][2]) == reset and (match := _PLACED_PADS.fullmatch(path))):
            candidates[match['part']].add(int(match['index']))
    rules, empty_tables = {}, set()
    for owner, slots in candidates.items():
        earlier, written = (doc.select(owner) for doc in (before, after))
        if len(earlier) != 1 or len(written) != 1:
            continue
        first, = earlier
        saved, = written
        if (not saved['RefDes'] or any(first.get(key) != saved.get(key)
               for key in ('Name', 'RefDes', 'PartName', 'PartType', 'Number2', 'HiddenId'))):
            continue
        patterns = [part.select('Pattern') for part in (first, saved)]
        if any(len(side) != 1 for side in patterns):
            continue
        old, new = (side[0] for side in patterns)
        pads, reopened = (footprint.select('Pads/Pad') for footprint in (old, new))
        boundaries = slots & {1, len(pads)}
        materialized = not pads and len(reopened) == 2 and old.child_count('Pads') == 1
        if not materialized and (len(pads) != len(reopened) or len(pads) < 2 or not boundaries):
            continue
        if any(old[key] != new[key] for key in ('Name', 'Type', 'PatternOrientation')):
            continue
        retained, written_pads = pads[1:-1], reopened[1:-1]
        identity = ('StringNumber', 'Name', 'PadShape_New', 'Number_New')
        if any(any(a.get(field) != b.get(field) for field in identity)
               for a, b in zip(retained, written_pads, strict=True)):
            continue
        parts = load_wire().select(owner)
        if len(parts) != 1:
            continue
        part, = parts
        if part.values != (saved['Name'], saved['RefDes']):
            continue
        tables = part.select('Pattern/Pads')
        if len(tables) != 1:
            continue
        table, = tables
        raw = table.children('Pad')
        if ([row.values[:3] for row in raw] !=
                [(pad.ordinal, pad['StringNumber'], pad['Name']) for pad in written_pads]):
            continue
        if materialized:
            if not table.children() and all(_empty_boundary_pad(pad, _ASC_EMPTY_PAD_FIELDS) for pad in reopened):
                empty_tables.add(new.path)
            continue
        for index in boundaries:
            first, last = pads[index-1], reopened[index-1]
            if any(pad.has('Id') or pad.get('GroupRef') is not None or pad.incoming() or not _empty_boundary(pad)
                   for pad in (first, last)):
                continue
            fields = {key: (first.get(key), last.get(key)) for key in set(first.field_names()) | set(last.field_names())
                      if first.get(key) != last.get(key)}
            if any(pair != _ASC_BOUNDARY_FIELDS.get(key) for key, pair in fields.items()):
                continue
            rules.update((last.path+'/'+key, _ASC_PLACED_PAD_BOUNDARY) for key in fields)
    rules.update((path, _ASC_PLACED_PAD_BOUNDARY) for path in added
                 if (scope := path.partition('/Pads[1]/'))[1] and scope[0] in empty_tables)
    return rules


def _empty_boundary_pad(pad, defaults):
    observed = {field: pad[field] for field in pad.field_names() if pad.has(field)}
    children = pad.children()
    return (not pad.incoming() and observed == {**defaults, 'Index': pad.ordinal}
            and tuple((child.kind, child.type) for child in children) == _EMPTY_PAD_CHILDREN
            and all(not child.child_count() and not child.field_names() for child in children))


def _dchxml_blank_pad_slots(before, after, *, name):
    old, new = (owner.select('Pattern') for owner in (before, after))
    if len(old) != 1 or len(new) != 1:
        return None
    first, last = old[0], new[0]
    if first['Name'] != name or last['Name'] != name:
        return None
    table, saved = (pattern.select('Pads') for pattern in (first, last))
    if len(table) != 1 or len(saved) != 1:
        return None
    previous = table[0].children()
    if previous and (len(previous) != 2 or not all(pad.kind == 'Pad' and _empty_boundary_pad(pad, _ASC_EMPTY_PAD_FIELDS)
                                                   for pad in previous)):
        return None
    pads = saved[0].children()
    if len(pads) == 2 and all(pad.kind == 'Pad' and _empty_boundary_pad(pad, _DCHXML_EMPTY_PAD_FIELDS) for pad in pads):
        return first, last
    return None


def _cached_blank_pad_boundaries(before, after, tree, definitions, candidates, verify):
    cache = tree.select('/Source/Schematic/DesignCache')
    if len(cache) != 1:
        return
    count = _xml_key(cache[0], 'Count')
    if (type(count) is not int or count < 0
            or any(doc.one('/Schematic')['DesignCache_Count'] != count - 1 for doc in (before, after))):
        return
    links = [doc.select('/Schematic/DesignCache_Links/Link')[:count] for doc in (before, after)]
    if any(len(rows) != count for rows in links):
        return
    for index, (previous_link, saved_link) in enumerate(zip(*links, strict=True)):
        old, saved = (link.target('Slot') for link in (previous_link, saved_link))
        style = definitions.get(f'CompType{index}')
        if old is None or saved is None or old.path != saved.path or saved.ordinal != index or style is None:
            continue
        old_defs, saved_defs = (slot.children('Definition') for slot in (old, saved))
        parts = style.children('Part')
        if not len(old_defs) == len(saved_defs) == len(parts):
            continue
        for first, last, wire in zip(old_defs, saved_defs, parts, strict=True):
            if last.path not in candidates:
                continue
            a, b = (definition.one('Part') for definition in (first, last))
            if (first.path != last.path or any(a.get(field) != b.get(field)
                    for field in ('Name', 'PartName', 'RefDes', 'PartType', 'Type'))
                    or (wire.scalar('Name') or '', wire.scalar('PartName') or '', _xml_key(wire, 'RefDes') or '')
                    != (b['Name'], b['PartName'], b['RefDes'])):
                continue
            verify(first, last, a, b, (wire,), candidates[last.path], cached=True)


def dchxml_blank_pad_boundaries(before, after, left, right, *, load_wire):
    """Verify blank pad slots and legacy net-port defaults initialized on reopen."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(list)
    cached = defaultdict(list)
    new_pads = right.keys() - left.keys()
    default_fields = {path for path in left.keys() & right.keys()
                      if '/Pads[1]/Pad[' in path and (field := path.rsplit('/', 1)[1]) in _ASC_BOUNDARY_FIELDS
                      and (right[path][2], left[path][2]) == _ASC_BOUNDARY_FIELDS[field]}
    for path in new_pads | default_fields:
        if (match := _PLACED_PADS.fullmatch(path)) is not None:
            candidates[match['part']].append(path)
        elif (match := _CACHED_PADS.fullmatch(path)) is not None:
            cached[match['definition']].append(path)
    if not candidates and not cached:
        return {}

    tree = load_wire()
    source_version = tree.metadata.get('source_version')
    changed_defaults = defaultdict(list)
    if source_version in ('4.3.0.5', '4.9.5.0'):
        for path in left.keys() & right.keys():
            owner, _, field = path.partition('/Pattern[1]/')
            if ((owner in candidates or owner in cached) and field and not field.rsplit('/', 1)[-1].startswith('@')
                    and left[path] != right[path]):
                changed_defaults[owner].append(path)

    rules = {}

    patterns = _xml_unique_keys(tree, '/Source/Library/Library/Patterns/Pattern', 'PatternStyle')

    def verify(first, last, first_part, last_part, written_parts, pad_paths, *, cached):
        attachment = written_parts[0].child('Pattern')
        if attachment is None:
            name, pad_rule = '', _DCHXML_CACHED_PAD_BOUNDARY if cached else _DCHXML_PLACED_PAD_BOUNDARY
        else:
            pattern = patterns.get(_xml_key(attachment, 'Style'))
            if pattern is None or pattern.select('Pads/Pad'):
                return
            name = pattern.scalar('Name') or ''
            pad_rule = _DCHXML_PADLESS_CACHE_BOUNDARY if cached else _DCHXML_PADLESS_PLACED_BOUNDARY
        footprints = _dchxml_blank_pad_slots(first, last, name=name)
        if footprints is None:
            return
        rules.update(dict.fromkeys(pad_paths, pad_rule))
        defaults = changed_defaults.get(last.path)
        if (defaults and attachment is None and first_part['PartType'] == last_part['PartType'] == 2
                and _xml_key(written_parts[0], 'PartType') == 'Net Port'
                and all(_xml_key(pin, 'PadId') in (None, -1) for part in written_parts for pin in part.select('Pins/Pin'))
                and all(pin.get('Pad') is None for part in (first_part, last_part) for pin in part.select('Pins/Pin'))
                and _diptrace_native._is_legacy_unattached_net_port_projection(*footprints)):
            for path in defaults:
                rules.setdefault(path, _DCHXML_UNATTACHED_NET_PORT)

    definitions = _xml_unique_keys(tree, '/Source/Library/Components/Component', 'ComponentStyle')
    if cached:
        _cached_blank_pad_boundaries(before, after, tree, definitions, cached, verify)
    for placement in tree.select('/Source/Schematic/Components/Part'):
        owner = placement.path.removeprefix('/Source[1]')
        if owner not in candidates or placement.child('Pattern') is not None:
            continue
        style = definitions.get(_xml_key(placement, 'ComponentStyle'))
        if style is None:
            continue
        parts = style.children('Part')
        variant = _xml_key(placement, 'ComponentPart')
        variant = 0 if variant is None else variant
        if type(variant) is not int or not 0 <= variant < len(parts):
            continue
        selected = parts[variant]
        if selected.child('Pattern') is None and any(part.child('Pattern') is not None for part in parts):
            continue

        first, last = (model.select(owner) for model in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        a, b = first[0], last[0]
        fields = ('Name', 'RefDes', 'PartName', 'PartNumber', 'Type', 'PartType', 'HiddenId')
        sheets = tuple(part.get('Sheet') for part in (a, b))
        if (not a['RefDes'] or any(a.get(field) != b.get(field) for field in fields)
                or not all(isinstance(sheet, Record) for sheet in sheets) or sheets[0].path != sheets[1].path
                or placement.scalar('RefDes') != a['RefDes'] or (placement.scalar('PartName') or '') != a['PartName']):
            continue
        verify(a, b, a, b, (selected, placement), candidates[owner], cached=False)
    return rules


def initial_dch_pad_projection(before, after, left, right):
    """Verify local key omission and geometry in physically unchanged pad tables."""
    tables = defaultdict(dict)
    key_tables, changed_frames, blocked = set(), set(), set()
    angles = schematic_placement_angle_grid(left, right)
    for path in left.keys() | right.keys():
        old, new = left.get(path), right.get(path)
        if old == new:
            continue
        if (owner := _OWNER.fullmatch(path)) and owner['field'] in _PAD_FRAME_IDENTITY:
            if path not in angles and not (owner['field'] in _PAD_FRAME_LENGTHS and _length_on_grid(old, new)):
                changed_frames.add(owner['owner'])
        if match := _SYMBOL_PAD.fullmatch(path):
            table, field = match['table'], match['field']
            if field == '/Id' and old and old[:2] == ('integer', '') and new is None:
                tables[table][path] = PAD_KEY_RULE
                key_tables.add(table)
            elif _length_on_grid(old, new):
                tables[table][path] = PAD_LENGTH_RULE
            elif (field == '/PadAngle' and old and new and old[:2] == new[:2] == ('number', 'radians')
                  and is_printed_quarter_turn(Decimal(str(old[2])), Decimal(str(new[2])))):
                tables[table][path] = PAD_ANGLE_RULE
            else:
                blocked.add(table)
        for fact in (old, new):
            if fact and fact[0] == 'reference' and (target := _SYMBOL_PAD.fullmatch(fact[2])):
                blocked.add(target['table'])
    rules = {}
    for table in key_tables - blocked:
        owner = _OWNER.fullmatch(table)
        if owner is None or owner['owner'] in changed_frames:
            continue
        old, new = (_pad_positions(doc, table) for doc in (before, after))
        if (old is None or new is None or len(old) != len(new) or any(key is not None for key in new)
                or any(type(key) is not int or key < 0 for key in old) or len(set(old)) != len(old)):
            continue
        inherited = _inherited_pad_selectors(before, after, table,
            {key: position for position, key in enumerate(old)}, {position+1: position for position in range(len(new))})
        if inherited is not None and all(_same_inherited_pin(path, left, right) for path in inherited):
            rules.update(tables[table])
            rules.update(dict.fromkeys(inherited, PAD_KEY_RULE))
    return rules


def _same_inherited_pin(selector, left, right):
    pin = selector.removesuffix('/Number')
    fields = ('@record', 'Name', 'StringNumber', 'Orientation', 'Type', 'Enabled', 'Pad')
    if any(left.get(pin+'/'+field) != right.get(pin+'/'+field) for field in fields):
        return False
    for field in ('X', 'Y', 'Length'):
        old, new = (facts.get(pin+'/'+field) for facts in (left, right))
        if old != new and not _length_on_grid(old, new):
            return False
    return True


def reference_dch_retained_inherited_pad(source, before, after, left, right, input_delta):
    """Verify the source target when the editor copied an old XML key into DCH."""
    if source is None or input_delta is None:
        return {}
    authored, output = input_delta
    candidates = {}
    for path in left.keys() & right.keys():
        if (left[path] == right[path] or left[path] != authored.get(path) or right[path] != output.get(path)
                or not path.endswith('/Number')):
            continue
        match = _OWNER.fullmatch(path)
        if (match is not None and match['variant'] not in (None, '1')
                and re.fullmatch(r'Part\[1\]/Pins\[1\]/Pin\[\d+\]/Number', match['field'])):
            candidates[path] = match['owner']
    if not candidates:
        return {}

    source_keys = initial_dch_pad_projection(source, after, authored, output)
    compared = {path for path in left.keys() | right.keys() if left.get(path) != right.get(path)}
    changed_pad_tables = {match['table'] for path in compared if (match := _SYMBOL_PAD.fullmatch(path)) is not None}
    rules = {}
    for path, secondary in candidates.items():
        if source_keys.get(path) != PAD_KEY_RULE or not _same_inherited_pin(path, left, right):
            continue
        primary = secondary.rsplit('/Definition[', 1)[0]+'/Definition[1]'
        footprint = primary+'/Pattern[1]'
        table = footprint+'/Pads[1]'
        positions = _pad_positions(before, table)
        if (table in changed_pad_tables or positions is None or positions != _pad_positions(after, table)
                or any(footprint+'/'+field in compared for field in ('Name', 'OriginX', 'OriginY', 'PatternOrientation'))):
            continue
        pads = before.select(table+'/Pad')
        pin = before.one(path.removesuffix('/Number'))
        if (len(pads) < 3 or pin['Number'] < pads[-1].ordinal or pads[-1]['StringNumber']
                or pads[-1].get('Number_New') != -1 or not pin['Enabled'] or pin.get('Pad') is not None
                or before.one(secondary+'/Pattern').select('Pads/Pad')):
            continue
        identity = ('Name', 'RefDes', 'PartName', 'PartType')
        owners = (primary, secondary)
        if any(before.one(owner+'/Part').get(field) != after.one(owner+'/Part').get(field)
               for owner in owners for field in identity):
            continue
        selected = after.one(path.removesuffix('/Number'))['Number']
        if 0 < selected < len(pads)-1 and pin['StringNumber'] and pads[selected]['StringNumber'] == pin['StringNumber']:
            rules[path] = RETAINED_INHERITED_PAD_RULE
    return rules


def _xml_footprint_axis(pattern, axis, units):
    library = pattern.parent.parent
    unit = _xml_key(library, 'Units') or _xml_key(library.parent, 'Units') or units
    scale = SHARED_PER_UNIT.get(unit)
    drawings = _xml_records(pattern, 'Shapes', 'Shape')
    # The first modeled drawing is the binary boundary row.
    ordinal, index = int(axis['shape'])-2, int(axis['point'])-1
    if scale is None or not 0 <= ordinal < len(drawings):
        return None
    points = drawings[ordinal].child('Points')
    vertices = points.children() if points is not None else ()
    if not 0 <= index < len(vertices) or vertices[index].kind not in ('Item', 'Point'):
        return None
    attribute = _xml_attribute(vertices[index], axis['axis'])
    if attribute is None or attribute.arguments[0].kind != 'number' or attribute.arguments[0].unit:
        return None
    sign = 1 if axis['axis'] == 'X' else -1
    return sign*Fraction(attribute.values[0])*Fraction(str(scale))


def reference_dch_footprint_grid_ties(actual, left, right, input_delta, input_data, *, legacy_source=None):
    """Verify adjacent DCH encodings of the same authored midpoint."""
    if input_delta is None or (input_data is None and legacy_source is None):
        return {}
    authored, written = input_delta
    candidates = {}
    for path in authored.keys() & left.keys() & right.keys():
        old, new = left[path], right[path]
        if (old[:2] != _LENGTH or new[:2] != _LENGTH or old == new or new != written.get(path)
                or not (match := _OWNER.fullmatch(path))):
            continue
        axis = SCHEMATIC_FOOTPRINT_VERTEX.fullmatch(match['field'].removeprefix(_PATTERN))
        if axis is None:
            continue
        a, b = (Fraction(str(fact[2])) for fact in (old, new))
        if abs(a-b) == _COORDINATE_TICK and (a/_COORDINATE_TICK).denominator == 1:
            candidates[path] = (match['owner'], axis, (a+b)/2)
    if not candidates:
        return {}
    documents = (legacy_source, actual) if legacy_source is not None else None
    source_grid = initial_dch_footprint_grid(authored, written, documents=documents)
    candidates = {path: info for path, info in candidates.items() if source_grid.get(path) == VERTEX_GRID_RULE}
    if not candidates:
        return {}
    if legacy_source is None:
        try:
            syntax = load_text_source(input_data, format='dchxml', family='schematic', retain_source=False)
        except ValueError:
            return {}
        owners = {owner for owner, _, _ in candidates.values()}
        patterns = _dchxml_placed_patterns(syntax, owners) | _dchxml_cached_patterns(syntax, owners)
    accepted = {}
    for path, (owner, axis, midpoint) in candidates.items():
        if any(left.get(owner+'/'+name) != right.get(owner+'/'+name) for name in _FIRST_SAVE_IDENTITY):
            continue
        shape = actual.one(path.split('/Points_New[1]/', 1)[0])
        if not (1 <= shape['Type'] <= 9 and shape['Type'] != 7
                and not any(row['Text'] for row in shape.select('TextLine/pt'))):
            continue
        if legacy_source is not None:
            first = authored[path]
            if first[:2] == _LENGTH and Fraction(str(first[2])) == midpoint:
                accepted[path] = _DCH_LEGACY_TIE_RULE
        elif owner in patterns:
            _, pattern = patterns[owner]
            footprint = actual.one(owner+'/Pattern')
            if (footprint['Name'] == pattern.scalar('Name')
                    and footprint['Name_Unique'] == pattern.scalar('Name_Unique', '')
                    and midpoint == _xml_footprint_axis(pattern, axis, syntax.metadata.get('units'))):
                accepted[path] = _DCH_TIE_RULE
    changed_drawings, changed_tables = set(), set()
    for path in left.keys() | right.keys():
        if path in accepted or left.get(path) == right.get(path) or not (match := _OWNER.fullmatch(path)):
            continue
        drawing = _DRAWING_FIELD.fullmatch(match['field'])
        if match['field'] == _DRAWINGS+'/@record' or (drawing is not None and drawing[2] == '@record'):
            changed_tables.add(match['owner'])
        elif drawing is not None and drawing[2] not in _DRAWING_FONT_FIELDS:
            changed_drawings.add(match['owner']+'/'+drawing[1])
    return {path: rule for path, rule in accepted.items() if candidates[path][0] not in changed_tables
            and path.split('/Points_New[1]/', 1)[0] not in changed_drawings}


def reference_dch_recovery_defaults(reference, actual, left, right, input_delta, input_data, version):
    """Verify the older editor's initialized switches for an absent XML recovery declaration."""
    declarations = _DCH_RECOVERY_PROFILES.get(version)
    if declarations is None or input_delta is None or input_data is None:
        return {}
    candidates = set()
    for path in left.keys() & right.keys():
        if not path.endswith('/Pattern[1]/'+_RECOVERY_SWITCHES[0]) or not (match := _OWNER.fullmatch(path)):
            continue
        owner = match['owner']
        fields = [owner+'/'+_PATTERN+field for field in _RECOVERY_SWITCHES]
        if all(left.get(field) == ('boolean', '', False) and right.get(field) == ('boolean', '', True)
               and field not in input_delta[0] and field not in input_delta[1] for field in fields):
            candidates.add(owner)
    if not candidates:
        return {}
    try:
        syntax = load_text_source(input_data, format='dchxml', family='schematic', retain_source=False)
    except ValueError:
        return {}
    if syntax.metadata.get('source_version') not in declarations:
        return {}
    patterns = _dchxml_placed_patterns(syntax, candidates) | _dchxml_cached_patterns(syntax, candidates)
    accepted = {}
    for owner, (_, pattern) in patterns.items():
        if pattern.children('RecoveryCode') or any(left.get(owner+'/'+field) != right.get(owner+'/'+field)
                                                   for field in _FIRST_SAVE_IDENTITY):
            continue
        footprint_path = owner+'/'+_PATTERN.rstrip('/')
        records = reference.select(footprint_path), actual.select(footprint_path)
        if any(len(rows) != 1 for rows in records):
            continue
        name, unique = pattern.scalar('Name'), pattern.scalar('Name_Unique', '')
        if all(rows[0]['Name'] == name and rows[0]['Name_Unique'] == unique and rows[0]['RecoveryCode'] == ''
               for rows in records):
            accepted.update((footprint_path+'/'+field, _DCH_RECOVERY_DEFAULT_RULE) for field in _RECOVERY_SWITCHES)
    return accepted


def _vertex_grid_bodies(left, right, vertices, pads, *, reopen=None):
    shapes = {path.split('/Shapes[1]/', 1)[0] for path in vertices}
    for pattern, field, first, last in _body_differences(left, right):
        if pattern not in shapes:
            continue
        path = pattern+'/'+field
        if vertices.get(path) == (first, last):
            continue
        if field.startswith('Pads[1]/'):
            if reopen is None and pads.get(path) == (first, last):
                continue
            if reopen is not None and _length_on_grid(first, last):
                returned = (*_LENGTH, reopen(last[2]))
                if returned == first or pads.get(path) == (first, returned):
                    continue
        shapes.discard(pattern)
    return shapes


def _retains_footprint_vertices(before, after, path, reopen):
    try:
        original, stored = ([(point['X'], point['Y']) for point in model.one(path).children('pt')]
                            for model in (before, after))
    except (ValueError, LookupError):
        return False
    return _same_projected_positions(original, stored, reopen)


def _same_projected_positions(original, stored, reopen):
    if len(original) != len(stored):
        return False
    returned = [(reopen(x), reopen(y)) for x, y in stored]
    return len(set(original)) == len(set(stored)) == len(set(returned)) == len(set(zip(original, stored, returned)))


def initial_xml_footprint_origins(left, right, reopen):
    """Record both XML endpoints of an origin on the verified DCH grid."""
    origins = {path for path in left.keys() & right.keys()
               if left[path] != right[path] and (match := _OWNER.fullmatch(path)) is not None
               and match['field'] in _FRAME_ORIGINS and _length_on_grid(left[path], right[path])}
    if not origins:
        return {}
    verified = initial_dch_footprint_grid(left, right)
    return {path: (left[path], (*_LENGTH, reopen(right[path][2]))) for path in origins if path in verified}


def repeated_xml_footprint_origins(left, right, origins):
    projected = {path for path, pair in origins.items()
                 if pair[0] != pair[1] and (left.get(path), right.get(path)) == pair}
    identity = _FIRST_SAVE_IDENTITY | {_PATTERN+'Type'}
    rules = {}
    for path in projected:
        owner = _OWNER.fullmatch(path)['owner']+'/'
        if all(left.get(owner+field) == right.get(owner+field) or owner+field in projected for field in identity):
            rules[path] = LENGTH_GRID_RULE
    return rules


def initial_xml_footprint_grid(before, after, left, right, reopen, *, pads, origins):
    """Prove the binary coordinates and sizes that can appear in the next XML save."""
    if isinstance(before, dict) or isinstance(after, dict):
        return {}, {}, {}
    vertices = footprint_vertex_grid(left, right, returned_origins=origins)
    tables = {path: path.split('/Points_New[1]/', 1)[0]+'/Points_New[1]' for path in vertices}
    retained = {table for table in set(tables.values()) if _retains_footprint_vertices(before, after, table, reopen)}
    vertices = {path: values for path, values in vertices.items() if tables[path] in retained}
    reopened = {path: (first, (*_LENGTH, reopen(saved[2]))) for path, (first, saved) in vertices.items()}
    measure = getattr(_diptrace_native, '_schematic_footprint_wire_extent', None)
    extents, measured_sizes = {}, {}
    if measure is None:
        return reopened, extents, measured_sizes
    # A changed pad must either reopen at its earlier coordinate or have its
    # own verified position and binding through the same format transition.
    for path in _vertex_grid_bodies(left, right, vertices, pads, reopen=reopen):
        try:
            source, saved = before.one(path), after.one(path)
            initial, projected = measure(source), measure(saved)
        except ValueError:
            continue
        if initial is None or projected is None:
            continue
        sizes = None
        for field, earlier, measured in zip(_SIZE_FIELDS, initial, projected, strict=True):
            name = path+'/'+field
            first, last = left.get(name), right.get(name)
            declared = source[field]
            stored_measurement = earlier == saved[field] == _wire_grid(declared)
            if earlier == measured and _length_on_grid(first, last) and last[2] == measured:
                extents[name] = EXTENT_GRID_RULE, first, (*_LENGTH, reopen(measured))
            elif earlier != measured and stored_measurement and declared == reopen(earlier):
                extents[name] = XML_BINARY_EXTENT_RULE, (*_LENGTH, declared), (*_LENGTH, reopen(measured))
            if stored_measurement:
                # Use the unrounded selection measurement for XML. A general
                # footprint bound can differ when its pad extrema are combined.
                if sizes is None:
                    sizes = measure(source, rounded=False), measure(saved, rounded=False)
                if None in sizes:
                    continue
                axis = _SIZE_FIELDS.index(field)
                original_size, saved_size = (size[axis] for size in sizes)
                if declared in (original_size, reopen(original_size)) and _wire_grid(saved_size) == measured:
                    measured_sizes[name] = XML_REMEASURED_EXTENT_RULE, (*_LENGTH, declared), (*_LENGTH, saved_size)
    return reopened, extents, measured_sizes


def initial_xml_pad_grid(before, after, left, right, reopen):
    """Record exact DCH pad coordinates with verified positional keys and bindings."""
    candidates = {path: pad['table'] for path in left.keys() & right.keys()
                  if path.endswith(('/X', '/Y')) and left[path] != right[path]
                  and (pad := _SYMBOL_PAD.fullmatch(path)) is not None and _length_on_grid(left[path], right[path])}
    if not candidates:
        return {}
    verified = initial_dch_pad_projection(before, after, left, right)
    candidates = {path: table for path, table in candidates.items() if verified.get(path) == PAD_LENGTH_RULE}
    retained = set()
    for table in set(candidates.values()):
        positions = [[(pad['X'], pad['Y']) for pad in doc.one(table).children('Pad')[1:-1]]
                     for doc in (before, after)]
        if _same_projected_positions(*positions, reopen):
            retained.add(table)
    return {path: (left[path], (*_LENGTH, reopen(right[path][2]))) for path, table in candidates.items() if table in retained}


def repeated_xml_pad_grid(before, after, left, right, evidence, *, origins=()):
    """Check the repeated coordinate on the same pad in the same footprint frame."""
    if not evidence:
        return {}
    candidates, changed_frames, blocked = {}, set(), set()
    for path in left.keys() | right.keys():
        old, new = left.get(path), right.get(path)
        if old == new:
            continue
        if (owner := _OWNER.fullmatch(path)) and owner['field'] in _PAD_FRAME_IDENTITY and path not in origins:
            changed_frames.add(owner['owner'])
        if pad := _SYMBOL_PAD.fullmatch(path):
            table = pad['table']
            if evidence.get(path) == (old, new):
                candidates[path] = table
            else:
                blocked.add(table)
        for fact in (old, new):
            if fact and fact[0] == 'reference' and (target := _SYMBOL_PAD.fullmatch(fact[2])):
                blocked.add(target['table'])

    def binding(pad):
        return {(use.name, use.source.path, use.source.get('Name'), use.source.get('StringNumber'))
                for use in pad.incoming()}

    retained = set()
    for table in set(candidates.values()) - blocked:
        if _OWNER.fullmatch(table)['owner'] in changed_frames:
            continue
        earlier, saved = (doc.one(table).children('Pad') for doc in (before, after))
        if len(earlier) == len(saved) and all(binding(a) == binding(b) for a, b in zip(earlier, saved)):
            retained.add(table)
    return {path: PAD_LENGTH_RULE for path, table in candidates.items() if table in retained}


def repeated_xml_footprint_grid(evidence, left, right, *, pads, origins, reopen):
    saved_vertices, extents, measured_sizes = evidence
    vertices = footprint_vertex_grid(left, right, expected=saved_vertices, returned_origins=origins)
    positions = {path: (left[path], right[path]) for path in pads}
    bodies = _vertex_grid_bodies(left, right, vertices, positions)
    rules = dict.fromkeys(vertices, VERTEX_GRID_RULE)
    for path, (rule, first, last) in extents.items():
        if path.rsplit('/', 1)[0] in bodies and (left.get(path), right.get(path)) == (first, last):
            rules[path] = rule
    for path, (rule, first, measured) in measured_sizes.items():
        if path.rsplit('/', 1)[0] not in bodies:
            continue
        old, new = left.get(path), right.get(path)
        if ((old == first and new in (measured, (*_LENGTH, reopen(measured[2]))))
                or (first == measured and old is None and new is None)):
            rules.setdefault(path, rule)
    return rules


def initial_xml_symbol_sizes(before, after, left, right, placement_grid, reopen):
    """Verify a DCH size declaration against the same measured symbol body."""
    if isinstance(before, dict):
        return {}
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if (not path.endswith(('/Width', '/Height')) or left[path] == right[path]
                or (match := _OWNER.fullmatch(path)) is None):
            continue
        owner, field = match['owner'], match['field']
        if match['placed'] and path in placement_grid and field in _SIZE_FIELDS:
            candidates[owner].add(field)
        elif match['slot'] and field in _CACHED_SYMBOL_LENGTHS and _length_on_grid(left[path], right[path]) and all(
                left.get(owner+'/'+name) == right.get(owner+'/'+name) for name in _OWNER_FIELDS | _CACHE_FIELDS):
            candidates[owner+'/Part[1]'].add(field.rsplit('/', 1)[1])
    sizes = {}
    boundaries = ('left', 'top', 'right', 'bottom')
    for owner, fields in candidates.items():
        try:
            source, saved = (symbol_bounds(doc.one(owner)) for doc in (before, after))
        except ValueError:
            continue
        if source is None or saved is None:
            continue
        same_bounds = all(getattr(source, side) == getattr(saved, side) for side in boundaries)
        for field in fields:
            path = owner+'/'+field
            axis = field.lower()
            measured, saved_size = (getattr(body, axis) for body in (source, saved))
            stored = right[path][2]
            printed = reopen(stored)
            old_size = left[path][2]
            if not (measured > 0 and saved_size > 0 and stored > 0 and stored == _wire_grid(measured)):
                continue
            if same_bounds and old_size == reopen(measured) and old_size != printed:
                sizes[path] = left[path], (*_LENGTH, printed), measured, stored, False
            elif (stored == _wire_grid(saved_size) and old_size != printed
                  and (old_size == reopen(measured) or math.nextafter(measured, old_size) == old_size)):
                sizes[path] = left[path], (*_LENGTH, printed), old_size, stored, True
    return sizes


def repeated_xml_symbol_sizes(reopened, left, right, sizes, *, verified_geometry):
    if not sizes:
        return {}
    candidates = {path.rsplit('/', 1)[0] for path in sizes}
    changed = defaultdict(set)
    for path in left.keys() | right.keys():
        if left.get(path) == right.get(path) or (match := _OWNER.fullmatch(path)) is None:
            continue
        owner, field = match['owner'], match['field']
        if match['slot']:
            symbol = owner+'/Part[1]'
            if symbol in candidates and (field in _OWNER_FIELDS or field in _CACHE_FIELDS
                                         or field.startswith(('Part[1]/Pins[', 'Part[1]/Shapes['))):
                changed[symbol].add(path)
        elif owner in candidates and (field in _PLACED_SYMBOL_IDENTITY | {'X', 'Y', 'Angle'}
                                      or field.startswith(('Pins[', 'Shapes['))):
            changed[owner].add(path)
    rules = {}
    for path, (first, printed, _, stored, projected) in sizes.items():
        owner, field = path.rsplit('/', 1)
        if left.get(path) != first or not (last := right.get(path)) or last[:2] != _LENGTH:
            continue
        members = changed.get(owner, set())
        if not projected:
            if not members and last == printed:
                rules[path] = XML_SYMBOL_SIZE_RULE
            continue
        if not members <= verified_geometry.keys():
            continue
        try:
            bounds = symbol_bounds(reopened.one(owner))
        except ValueError:
            continue
        if bounds is None or _wire_grid(measured := getattr(bounds, field.lower())) != stored:
            continue
        if last == printed or ('/CacheLib[1]/' in owner and last[2] == measured):
            rules[path] = XML_SYMBOL_SIZE_RULE
    return rules


def dchxml_serialized_symbol_sizes(before, after, sizes):
    unit = before.metadata.get('units')
    if not sizes or unit is None or after.metadata.get('units') != unit:
        return {}
    candidates = {path.rsplit('/', 1)[0] for path in sizes}
    cached = {owner.removesuffix('/Part[1]') for owner in candidates if '/CacheLib[1]/' in owner}

    def selected_parts(tree):
        rows = {owner: (identity, symbol) for owner, (identity, _, symbol) in _placed_symbol_rows(tree, candidates).items()}
        rows.update((owner+'/Part[1]', pair) for owner, pair in _dchxml_cached_symbols(tree, cached).items())
        return rows

    earlier, later = selected_parts(before), selected_parts(after)
    units = LengthUnits(unit)
    rules = {}
    for path, (_, _, measured, stored, _) in sizes.items():
        owner, field = path.rsplit('/', 1)
        if owner not in earlier or owner not in later:
            continue
        (a, old), (b, saved) = earlier[owner], later[owner]
        if a != b or old.path != saved.path or any(_xml_key(part.parent.parent.parent, 'Units') not in (unit, None)
                                                   for part in (old, saved)):
            continue
        first, last = (_xml_attribute(part, field) for part in (old, saved))
        if (all(token is not None and token.arguments[0].kind == 'number' and not token.arguments[0].unit
                for token in (first, last))
                and _number_equals(first.values[0], units.from_shared(measured))
                and _number_equals(last.values[0], units.from_shared(stored))):
            rules[last.path+'/@0'] = XML_SYMBOL_SIZE_RULE
    return rules


def initial_wire_extents(before, after, left, right):
    """Keep dimensions independently measured before and after the first DCH quantization."""
    measure = getattr(_diptrace_native, '_schematic_footprint_wire_extent', None)
    if measure is None or isinstance(before, dict):
        return {}
    rounded, changed = set(), set()
    for pattern, field, first, last in _body_differences(left, right):
        if (field and first and last and first[:2] == last[:2] and first[0] == 'number'
                and _wire_coordinate(first[2], field) == last[2]):
            rounded.add(pattern)
        else:
            changed.add(pattern)
    evidence = {}
    for path in rounded - changed:
        source, saved = before.one(path), after.one(path)
        try:
            initial, projected = measure(source), measure(saved)
        except ValueError:
            continue
        if initial is None or projected is None:
            continue
        for field, a, b in zip(_SIZE_FIELDS, initial, projected):
            if a != b and a == saved[field] == _wire_grid(source[field]):
                evidence[path+'/'+field] = a, b
    return evidence


def repeated_wire_extents(evidence, left, right):
    """Accept only the measured dimensions of bodies whose geometry stayed fixed."""
    changed = {path for path, *_ in _body_differences(left, right)}
    return {path: RULE for path, (a, b) in evidence.items()
            if path.rsplit('/', 1)[0] not in changed and left.get(path) == ('number', 'shared length', a)
            and right.get(path) == ('number', 'shared length', b)}


def footprint_wire_fields(evidence, rules):
    fields = []
    for path in rules:
        match = _OWNER.fullmatch(path)
        owner = int(match['placed'] or match['slot'])
        variant = int(match['variant']) if match['variant'] else 0
        fields.append((owner, variant, match['field'].endswith('/Height'), *evidence[path]))
    return fields
