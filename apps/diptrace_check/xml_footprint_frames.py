"""Verify standalone XML footprint lengths and changes of coordinate frame."""

from bisect import bisect_left
from collections import Counter
from fractions import Fraction
import math
import re

from diptracelib import Record, UnresolvedReference
from diptracelib.common.measurements import SHARED_PER_UNIT

from .acceptance import (
    LIBXML_DETACHED_DIMENSION_SELECTORS,
    _footprint_xml_positions, _libxml_pad_selector_rules, _library_xml_drawing_key_projection,
    _library_xml_hole_key_projection, _same_xml_id,
    _standalone_pattern_identity, _standalone_pattern_identity_matches, _standalone_xml_consumers, _standalone_xml_patterns,
    _xml_attribute, _xml_contents,
    _xml_display_units, _xml_key, _xml_numbered_pad_keys,
    _xml_records, _xml_same_length, _xml_same_position, _xml_wire_pair, libxml_detached_dimension_selectors,
    paired_standalone_xml_patterns,
)
from .asc_frames import _rounding_cell
from .comparison import model_changes
from .elixml_pins import _font_size_defaults_match


_FRAME_FIELDS = (
    ('Pads', 'Pad', ('Id', 'Angle', 'Locked', 'Side', 'Group')),
    ('Holes', 'Hole', ('Id', 'Locked', 'Group')),
    ('Shapes', 'Shape', ('Id', 'Type', 'Layer', 'AllLayers', 'Locked', 'Group', 'PadId')),
    ('Dimensions', 'Dimension', ('Id', 'Type', 'Layer', 'Locked', 'Group', 'Connected1', 'Connected2',
                                 'Object1', 'Object2', 'SubObject1', 'SubObject2', 'Point1', 'Point2')),
    ('Groups', 'Group', ('Id',)),
)
_MODEL_LENGTH_FIELDS = ('AutoHeight', 'IPC_XOff', 'IPC_YOff')
_HOLE_DIAMETERS = ('Diam', 'HoleDiam')
_HOLE_LENGTH_FIELDS = ('X', 'Y', *_HOLE_DIAMETERS)
_DIMENSION_LENGTHS = ('X1', 'Y1', 'X2', 'Y2', 'XD', 'YD', 'ArrowSize')
_DIMENSION_TARGETS = ('Attachment1', 'Attachment2', 'AttachmentContainer1', 'AttachmentContainer2', 'GroupRef')
_DIMENSION_FONTS = ('FontMono', 'FontSizeFloat')
_DIMENSION_LENGTH_RULE = 'standalone-xml-dimension-units'
_DIMENSION_FONT_RULE = 'standalone-xml-dimension-font-defaults'
_DIMENSION_POSITION = re.compile(r'/Dimensions\[1\]/Dimension\[\d+\]/(?:'+'|'.join(_DIMENSION_LENGTHS)+r')$')
_DIMENSION_PAD_POSITION = re.compile(r'/Pads\[1\]/Pad\[\d+\]/[XY]$')


def _record_lengths(rules, before, after, fields, units, rule):
    for field in fields:
        if _xml_same_length(before, after, field, units) and _xml_key(before, field) != _xml_key(after, field):
            rules[_xml_attribute(before, field).path+'/@0'] = rule


def _mounting_hole_lengths(rules, before, after, units, same_frame):
    earlier, saved = (_xml_records(row, 'Holes', 'Hole') for row in (before, after))
    if len(earlier) != len(saved):
        return
    compacted = tuple(_xml_key(row, 'Id') for row in saved) == tuple(range(1, len(saved)+1))
    key_rules = _library_xml_hole_key_projection(before, after, earlier, saved) if same_frame and compacted else {}
    if key_rules:
        attributes = (*_HOLE_LENGTH_FIELDS, 'Id')
        if all(_xml_key(a, 'Group') in (None, -1)
               and _xml_contents(a, attributes) == _xml_contents(b, attributes)
               and all(_xml_same_length(a, b, field, units) for field in ('X', 'Y', 'Diam'))
               and (_xml_same_length(a, b, 'HoleDiam', units)
                    or all(_xml_attribute(row, 'HoleDiam') is None for row in (a, b)))
               for a, b in zip(earlier, saved, strict=True)):
            # The aligned catalogue comparison uses the original row's path.
            rules.update((path if isinstance(path, str) else path[0], rule) for path, rule in key_rules.items())
        else:
            key_rules = {}
    keys = tuple(Counter(_xml_key(row, 'Id') for row in rows) for rows in (earlier, saved))
    for a, b in zip(earlier, saved, strict=True):
        same_id = _same_xml_id(a, b) and all(table[_xml_key(a, 'Id')] == 1 for table in keys)
        if (not (same_id or key_rules)
                or _xml_key(a, 'Group') not in (None, -1)
                or (not key_rules and _xml_contents(a, _HOLE_LENGTH_FIELDS) != _xml_contents(b, _HOLE_LENGTH_FIELDS))):
            continue
        _record_lengths(rules, a, b, _HOLE_DIAMETERS, units, 'standalone-xml-mounting-hole-units')
        if same_frame:
            _record_lengths(rules, a, b, 'XY', units, 'standalone-xml-mounting-hole-position-units')


def standalone_xml_footprint_length_rules(before, after, format, *, footprint_matches=None):
    """Account for exact saved length conversions on matched footprint declarations."""
    profiles = tuple(doc.metadata.get('source_version') for doc in (before, after))
    units = _xml_display_units(before, after)
    if (units is None or units[0].units == units[1].units
            or any(version not in ('4.3.0.5', '4.9.5.0', '5.3.5.1') for version in profiles)):
        return {}
    pairs = (paired_standalone_xml_patterns(before, after, format, include_unnamed=True)
             if footprint_matches is None else footprint_matches)
    allow_unnamed = format == 'libxml' and footprint_matches is None
    rules = {}
    for old, new in pairs:
        identity = _standalone_pattern_identity(old)
        if ((footprint_matches is None and old.path != new.path)
                or not _standalone_pattern_identity_matches(identity, _standalone_pattern_identity(new), allow_unnamed=allow_unnamed)
                or _xml_key(old, 'Type') != _xml_key(new, 'Type')
                or any(_xml_key(row.parent.parent, 'Units') != unit.units
                       for row, unit in zip((old, new), units, strict=True))):
            continue
        _record_lengths(rules, old, new, ('Width', 'Height'), units, 'standalone-xml-footprint-extent-units')
        _record_lengths(rules, old, new, ('Float1', 'Float2', 'Float3'), units, 'standalone-xml-pattern-spacing-units')
        first, last = (row.child('Origin') for row in (old, new))
        same_frame = first is not None and last is not None and _xml_same_position(first, last, units)
        if first is not None and last is not None:
            _record_lengths(rules, first, last, 'XY', units, 'standalone-xml-footprint-position-units')
        _mounting_hole_lengths(rules, old, new, units, same_frame)

        a, b = (row.child('Model3D') for row in (old, new))
        if (a is None or b is None or _xml_contents(a, _MODEL_LENGTH_FIELDS, omit_elements=('Offset',))
                != _xml_contents(b, _MODEL_LENGTH_FIELDS, omit_elements=('Offset',))):
            continue
        _record_lengths(rules, a, b, ('AutoHeight',), units, 'standalone-xml-model-height-units')
        if same_frame:
            _record_lengths(rules, a, b, ('IPC_XOff', 'IPC_YOff'), units, 'standalone-xml-model-offset-units')
        first_offset, last_offset = (row.child('Offset') for row in (a, b))
        if first_offset is not None and last_offset is not None:
            _record_lengths(rules, first_offset, last_offset, 'XYZ', units, 'standalone-xml-model-offset-units')
    return rules


def _unchanged_subtree(path, changes):
    prefix = path+'/'
    index = bisect_left(changes, prefix)
    return index == len(changes) or not changes[index].startswith(prefix)


def _stable_dimension(row, changes):
    if not _unchanged_subtree(row.path, changes):
        return False
    for field in _DIMENSION_TARGETS:
        target = row.get(field)
        if isinstance(target, UnresolvedReference) or (isinstance(target, Record) and not _unchanged_subtree(target.path, changes)):
            return False
    return True


def _dimension_unit_change(path, before, after, destination):
    length = ('number', 'shared length')
    if (before is None or after is None or before[:2] != length or after[:2] != length
            or not (_DIMENSION_POSITION.search(path) or _DIMENSION_PAD_POSITION.search(path))):
        return False
    written = destination.from_shared(before[2])
    return after[2] == destination.to_shared(written) and destination.from_shared(after[2]) == written


def standalone_xml_dimension_rules(before, after, format, *, models, footprint_matches=None):
    """Verify display fields and detached selectors against both dimension readbacks."""
    versions = tuple(row.metadata.get('source_version') for row in (before, after))
    units = _xml_display_units(before, after)
    if (units is None or any(v not in ('4.3.0.5', '4.9.5.0', '5.3.5.1') for v in versions)
            or (units[0].units == units[1].units and versions[0] == versions[1])):
        return {}
    pairs = (paired_standalone_xml_patterns(before, after, format, include_unnamed=True)
             if footprint_matches is None else footprint_matches)
    matched = [(a, b) for a, b in pairs if a.child('Dimensions') is not None and b.child('Dimensions') is not None]
    if not matched:
        return {}

    owners = tuple(_standalone_xml_consumers(_standalone_xml_patterns(doc)) for doc in (before, after))
    left, right = model_changes(*models)
    changes = sorted(path for path in left.keys() | right.keys() if left.get(path) != right.get(path)
                     and not _dimension_unit_change(path, left.get(path), right.get(path), units[1]))
    rules = {}
    legacy_selectors = format == 'libxml' and versions[0] == '4.3.0.5'
    for first, last in matched:
        earlier, saved = (table.get(row.path) for table, row in zip(owners, (first, last), strict=True))
        origins = tuple(row.child('Origin') for row in (first, last))
        if (not earlier or earlier != saved or None in origins or _xml_key(first, 'Type') != _xml_key(last, 'Type')
                or any(_xml_key(row.parent.parent, 'Units') != unit.units for row, unit in zip((first, last), units, strict=True))):
            continue
        lengths = _DIMENSION_LENGTHS if _xml_same_position(*origins, units) else ('ArrowSize',)
        old, new = (_xml_records(row, 'Dimensions', 'Dimension') for row in (first, last))
        if len(old) != len(new):
            continue
        paths = sorted(earlier)
        dimensions = tuple([doc.select(path+'/Dimensions/Dimension') for path in paths] for doc in models)
        if any(len(side) != len(old) for model in dimensions for side in model):
            continue
        ids = tuple(Counter(_xml_key(row, 'Id') for row in side) for side in (old, new))
        for index, (a, b) in enumerate(zip(old, new, strict=True)):
            key = _xml_key(a, 'Id')
            positional = a.child('Id') is None and b.child('Id') is None
            if not positional and (not _same_xml_id(a, b) or any(row[key] != 1 for row in ids)):
                continue
            readbacks = tuple(tuple(rows[index] for rows in side) for side in dimensions)
            records = tuple(row for side in readbacks for row in side)
            if any(not _stable_dimension(row, changes) for row in records):
                continue
            selector_paths = set()
            if legacy_selectors:
                for endpoint in ('1', '2'):
                    for old_selector, new_selector in libxml_detached_dimension_selectors(a, b, records, endpoint):
                        pair = _xml_wire_pair(old_selector.path+'/@0', new_selector.path+'/@0')
                        rules[pair] = LIBXML_DETACHED_DIMENSION_SELECTORS
                        selector_paths.update((old_selector.path, new_selector.path))
            font = versions[0] != versions[1] and '5.3.5.1' in versions
            older, modern = (b, a) if versions[0] == '5.3.5.1' else (a, b)
            font = font and _font_size_defaults_match(older, modern, 'FontSize')
            omit = _DIMENSION_LENGTHS + (_DIMENSION_FONTS if font else ())
            if _xml_contents(a, omit, omit_paths=selector_paths) != _xml_contents(b, omit, omit_paths=selector_paths):
                continue
            for field in lengths:
                first_print, last_print = (_xml_attribute(row, field) for row in (a, b))
                if not _xml_same_length(a, b, field, units) or first_print.values == last_print.values:
                    continue
                sign = -1 if field.startswith('Y') else 1
                if all(all(row[field] == sign * unit.to_shared(token.values[0]) for row in side)
                       for side, unit, token in zip(readbacks, units, (first_print, last_print), strict=True)):
                    rules[first_print.path+'/@0'] = _DIMENSION_LENGTH_RULE
            if font and all(row['FontSize'] == _xml_key(older, 'FontSize') and row['FontMono'] is False for row in records):
                for field in _DIMENSION_FONTS:
                    path = a.path+f'/{field}[1]'
                    rules.update(dict.fromkeys((path, path+'/@0', path+'/@content'), _DIMENSION_FONT_RULE))
    return rules


def _frame_members_agree(before, after, key_rules=(), checked=None):
    for collection, kind, fields in _FRAME_FIELDS:
        earlier, saved = (_xml_records(row, collection, kind) for row in (before, after))
        if len(earlier) != len(saved):
            return False
        for a, b in zip(earlier, saved, strict=True):
            for name in (field for field in fields if _xml_key(a, field) != _xml_key(b, field)):
                old_key, new_key = (_xml_attribute(row, name) for row in (a, b))
                if old_key is None or new_key is None:
                    return False
                address = _xml_wire_pair(old_key.path+'/@0', new_key.path+'/@0')
                if address not in key_rules and (checked is None or checked.get(address) != LIBXML_DETACHED_DIMENSION_SELECTORS):
                    return False
            if kind == 'Pad' and a.scalar('Number') != b.scalar('Number'):
                return False
            if kind == 'Group' and a.scalar('Enabled', True) != b.scalar('Enabled', True):
                return False
    return True


def _libxml_frame_pad_keys(before, after, units):
    old_pads, new_pads = (_xml_records(row, 'Pads', 'Pad') for row in (before, after))
    # Both axes have already verified every pad anchor. Repeated numbers
    # still need distinct anchors before a pad key can follow its position.
    pad_keys = _xml_numbered_pad_keys(old_pads, new_pads, compact=True, anchor_units=units,
                                      grid_axis=lambda *_: True)
    return _libxml_pad_selector_rules(before, after, new_pads, pad_keys) if pad_keys is not None else {}


def _same_drawing_content(before, after, units):
    # The frame checks the vertices and any remapped pad selector separately.
    keys = ('Id', 'PadId', 'LineWidth')
    if _xml_contents(before, keys, omit_elements=('Points',)) != _xml_contents(after, keys, omit_elements=('Points',)):
        return False
    return (all(_xml_attribute(row, 'LineWidth') is None for row in (before, after))
            or _xml_same_length(before, after, 'LineWidth', units))


def _frame_positions(pattern):
    geometry = _footprint_xml_positions(pattern, '')
    if geometry is None:
        return None
    axes, _ = geometry
    for group in _xml_records(pattern, 'Groups', 'Group'):
        role = group.path.removeprefix(pattern.path)
        for axis in 'XY':
            axes[axis][role+'/'+axis] = _xml_attribute(group, axis)
    return axes


def _plain_coordinate(field):
    return field.arguments[0].kind == 'number' and not field.arguments[0].unit


def _inward_float(bound, direction):
    value = float(bound)
    outside = value < bound if direction == math.inf else value > bound
    return math.nextafter(value, direction) if outside else value


def _shared_values_printing(saved, units, scale):
    cell = _rounding_cell(saved)
    if cell is None:
        return None
    low, high = (_inward_float(edge*scale, direction)
                 for edge, direction in zip(cell, (math.inf, -math.inf), strict=True))
    # A display rounding cell includes tie endpoints in the interval.
    # Test the endpoints to determine whether round-to-even includes them.
    if units.from_shared(low) != saved:
        low = math.nextafter(low, math.inf)
    if units.from_shared(high) != saved:
        high = math.nextafter(high, -math.inf)
    if low <= high and units.from_shared(low) == units.from_shared(high) == saved:
        return low, high
    return None


def _has_exact_translation(coordinates, units, guess):
    def reproduces(shift):
        return all(units.from_shared(old - shift) == saved for old, saved in coordinates.items())

    # Inverting the saved origin can lose bits. Find the intersection of shifts
    # that could round to the observed result for every member.
    try:
        if reproduces(guess):
            return True
        scale = Fraction(SHARED_PER_UNIT[units.units])
        lower, upper = None, None
        for old, saved in coordinates.items():
            window = _shared_values_printing(saved, units, scale)
            if window is None:
                return False
            first, last = map(_rounding_cell, window)
            if first is None or last is None:
                return False
            origin = Fraction(old)
            low, high = origin - last[1], origin - first[0]
            lower = low if lower is None else max(lower, low)
            upper = high if upper is None else min(upper, high)
            if lower > upper:
                return False
        shift = _inward_float(lower, math.inf)
        return any(candidate <= upper and reproduces(candidate)
                   for candidate in (shift, math.nextafter(shift, math.inf)))
    except (OverflowError, ValueError):
        return False


def _translated_axis(before, after, origin, units):
    originals = before.get(origin), after.get(origin)
    if before.keys() != after.keys() or any(field is None or not _plain_coordinate(field) for field in originals):
        return None
    old_unit, new_unit = units
    old_origin = old_unit.to_shared(originals[0].values[0])
    new_origin = new_unit.to_shared(originals[1].values[0])
    shift = math.fsum((old_origin, -new_origin))
    # Undoing a division to obtain the target origin may itself round.
    if new_unit.from_shared(old_origin) == float(originals[1].values[0]):
        shift = 0.

    positions, coordinates, saved_values = set(), {}, set()
    for role, first in before.items():
        last = after[role]
        if first is None and last is None and role.startswith(('/Groups', '/Model3D')):
            continue
        if first is None or last is None or not _plain_coordinate(first) or not _plain_coordinate(last):
            return None
        old = old_unit.to_shared(first.values[0])
        saved = float(last.values[0])
        if coordinates.setdefault(old, saved) != saved:
            return None
        reopened = new_unit.to_shared(saved)
        residual = math.fsum((reopened, -new_origin, -old, old_origin))
        resolution = math.fsum(map(math.ulp, (old, old_origin, old-old_origin)))
        if abs(residual) > resolution:
            return None
        saved_values.add(reopened)
        if first.values != last.values:
            positions.add(first.path+'/@0')
    if len(coordinates) != len(saved_values) or not _has_exact_translation(coordinates, new_unit, shift):
        return None
    return positions


def standalone_xml_frame_changes(before, after, units, *, format, allow_attached, elixml_pad_keys=None, checked=None,
                                 verified_pad_keys=frozenset()):
    """Require every anchored member to reproduce the same forward translation."""
    first, last = (row.child('Origin') for row in (before, after))
    if first is None or last is None:
        return None
    same_members = _frame_members_agree(before, after, verified_pad_keys, checked=checked)
    earlier, saved = map(_frame_positions, (before, after))
    if earlier is None or saved is None:
        return None
    if not any(field is not None and not role.startswith(('/Origin', '/Groups', '/Model3D'))
               for role, field in earlier['X'].items()):
        return None
    axes = tuple(_translated_axis(earlier[axis], saved[axis], '/Origin'+axis, units) for axis in 'XY')
    if None in axes:
        return None
    key_rules = {}
    if not same_members:
        if format == 'libxml':
            key_rules = _libxml_frame_pad_keys(before, after, units)
        elif elixml_pad_keys is not None:
            key_rules = elixml_pad_keys(before, after, units)
        old_drawings, new_drawings = (_xml_records(row, 'Shapes', 'Shape') for row in (before, after))
        if len(old_drawings) == len(new_drawings):
            drawing_rules, attached = _library_xml_drawing_key_projection(
                before, after, old_drawings, new_drawings, allow_attached=allow_attached)
            if not attached or all(_same_drawing_content(a, b, units)
                                   for a, b in zip(old_drawings, new_drawings, strict=True)):
                key_rules.update(drawing_rules)
        if not key_rules or not _frame_members_agree(before, after, key_rules.keys() | verified_pad_keys, checked=checked):
            return None
    return axes[0] | axes[1], key_rules
