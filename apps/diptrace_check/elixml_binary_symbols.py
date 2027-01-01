"""Verify symbol coordinates on the first ELIXML save after reopening ELI."""

from dataclasses import dataclass
from math import nextafter

from diptracelib import Record, _diptrace_native, symbol_bounds
from diptracelib.common.measurements import LengthUnits

from .acceptance import (
    ELIXML_UNASSIGNED_PAD_RULE, _BINARY_COORDINATE_LIMIT, _number_equals, _wire_grid, _xml_attribute, _xml_contents,
    _xml_key, _xml_measurement_prints_as, _xml_records, _xml_same_length, elixml_unassigned_pad_spelling,
)
from .asc_frames import shared_decode_shift
from .component_symbol_geometry import (
    ELIXML_PIN_DISPLAY_UNITS, _ELI_COORDINATE, _ELI_EXTENT, _ELI_PIN_LENGTH, _ELI_STROKE, _ELIXML_COORDINATE,
    _ELIXML_STROKE, _PIN_FIELDS, _PIN_LENGTH_FIELDS, _TEXT_FIELDS, _distinct_symbol_points, _same_pin_target,
    _xml_symbol_axis_sign,
    elixml_positional_member_id, paired_elixml_parts,
)
from .elixml_pins import (
    _FONT_FIELDS, _profile, _same_pad, _same_unattached_pad,
    elixml_drawing_font_defaults, elixml_pin_pad_tables, matched_native_symbol_parts,
)
from .xml_binary_grid import matching_xml_vertex_tables, xml_vertex_aliases


_LEGACY_BINARY_EXTENT = 'component-elixml-legacy-measured-binary-symbol-extent'
ELIXML_BINARY_VERTEX_ELEMENTS = 'component-elixml-binary-symbol-vertex-elements'


@dataclass(frozen=True, slots=True)
class _Position:
    wire: tuple
    native: tuple
    prefix: str = ''


def _member_matches(old, new, first, saved, versions, index):
    if (old.path != new.path or first.path != saved.path or not first['Enabled'] or not saved['Enabled']
            or first.get('Type') != saved.get('Type') or first.get('Locked') != saved.get('Locked')):
        return False
    if any(_xml_key(old, key) != _xml_key(new, key) for key in ('Type', 'Group')):
        return False
    locks = tuple(_xml_key(row, 'Locked') for row in (old, new))
    if locks[0] != locks[1] and not (all(lock is None or lock is False for lock in locks)
                                      and first.get('Locked') is False):
        return False
    a, b = (member.get('Group') for member in (first, saved))
    if ((a.path if isinstance(a, Record) else a) != (b.path if isinstance(b, Record) else b)):
        return False
    return (_xml_key(old, 'Id') == _xml_key(new, 'Id')
            or all(elixml_positional_member_id(row, version, index)
                   for row, version in zip((old, new), versions, strict=True)))


def _symbol_positions(old, new, original, reopened, versions, pad_tables):
    positions = [_Position((old.child('Origin'), new.child('Origin')), (original, reopened), prefix='Origin_')]
    drawings = []
    labels = []
    aliases = {}
    unassigned = {}
    vertex_aliases = xml_vertex_aliases(versions)
    unattached = (all(not part.parent.select('Part/Pattern') for part in (old, new))
                  and all(not part.parent.parent.select('Pattern') for part in (original, reopened)))
    for collection, name in (('Pins', 'Pin'), ('Shapes', 'Shape')):
        earlier, later = (_xml_records(part, collection, name) for part in (old, new))
        first, saved = (part.select(f'{collection}/{name}') for part in (original, reopened))
        if not len(earlier) == len(later) == len(first) == len(saved):
            continue
        for i, (a, b, p, q) in enumerate(zip(earlier, later, first, saved, strict=True)):
            if not _member_matches(a, b, p, q, versions, i):
                continue
            if name == 'Pin':
                same_pad = _same_pad(a, b, pad_tables) or (unattached and _same_unattached_pad(a, b, (p, q)))
                if (any(p.get(field) != q.get(field) for field in _PIN_FIELDS) or not _same_pin_target(p, q)
                        or any(a.scalar(field, '') != b.scalar(field, '') for field in ('Name', 'PadNumber'))
                        or any(_xml_key(a, field) != _xml_key(b, field) for field in ('Orientation', 'ElectricType'))
                        or not same_pad):
                    continue
                positions.append(_Position((a, b), (p, q)))
                if elixml_unassigned_pad_spelling(a, b):
                    unassigned[a.path] = _xml_attribute(a, 'PadId').path+'/@0'
                continue
            if p['Type'] not in range(11):
                continue
            old_points, new_points = (shape.child('Points') for shape in (a, b))
            if old_points is None or new_points is None:
                continue
            first_points, last_points = old_points.children(), new_points.children()
            first_native, last_native = (shape.select('Points_New/pt') for shape in (p, q))
            if (not len(first_points) == len(last_points) == len(first_native) == len(last_native)
                    or not _distinct_symbol_points(first_native, last_native)):
                continue
            vertices = [_Position((u, v), (vertex, other)) for u, v, vertex, other in
                        zip(first_points, last_points, first_native, last_native, strict=True)
                        if vertex.path == other.path and u.kind in ('Item', 'Point')
                        and (u.path == v.path or (u.kind, v.kind) == vertex_aliases)]
            complete = bool(vertices) and len(vertices) == len(first_points)
            alias = complete and vertex_aliases and matching_xml_vertex_tables(old_points, new_points, vertex_aliases)
            if p['Type'] == 10:
                # Keep label anchors out of the measured symbol body. Their
                # location can be checked against the established origin.
                omitted = ('Id', 'Locked')
                if elixml_drawing_font_defaults(a, b, versions, omit=omitted):
                    omitted += _FONT_FIELDS
                if (complete and all(p.get(field) == q.get(field) for field in (*_TEXT_FIELDS, 'FontMono', 'FontColor'))
                        and _xml_contents(a, omit=omitted, omit_elements=('Points',))
                        == _xml_contents(b, omit=omitted, omit_elements=('Points',))):
                    labels.append((vertices, old_points.path if alias else None))
                continue
            if alias:
                aliases[old_points.path] = {point.path for point in first_points}
            fields = ('Id', 'Locked', 'LineWidth')
            if first_points and (_xml_contents(a, omit=fields, omit_elements=('Points',))
                                 == _xml_contents(b, omit=fields, omit_elements=('Points',))):
                drawings.append(_Position((a, b), (p, q)))
            positions.extend(vertices)
    return positions, drawings, labels, aliases, unassigned


def _frame_axis(positions, axis, units, centers, expected_origin, *, verified_changes=None):
    """Check both decoder shifts with measured source, binary and output values."""
    index = axis == 'Y'
    sign = -1 if index else 1
    written = ({}, {})
    decoded = ({}, {})
    rules, checked = {}, set()
    # A full-precision XML print can match the model exactly in the write
    # direction even when multiplying back adds a binary64 rounding step.
    original_printed_from_model = True
    for row in positions:
        old, new = row.wire
        a, b = (_xml_attribute(part, axis) if part is not None else None for part in row.wire)
        if a is None or b is None or any(field.arguments[0].kind != 'number' or field.arguments[0].unit for field in (a, b)):
            continue
        before, after = (member[row.prefix+axis] for member in row.native)
        relative = before-centers[0][index]
        if (row.prefix and after != expected_origin or abs(relative) > _BINARY_COORDINATE_LIMIT
                or not _number_equals(b.values[0], sign*units[1].from_shared(after-centers[1][index]))):
            continue
        key = old.path
        written[0][key], written[1][key] = sign*units[0].to_shared(a.values[0]), _wire_grid(relative)
        decoded[0][key], decoded[1][key] = before, after
        checked.add(key)
        original_printed_from_model &= _number_equals(a.values[0], sign*units[0].from_shared(relative))
        # A renamed vertex can establish the body frame without accepting its raw record changes.
        if (a.values != b.values and old.path == new.path and (verified_changes is None
                or row.native[0].path+'/'+row.prefix+axis in verified_changes)):
            same = before == after and _xml_same_length(old, new, axis, units)
            rules[b.path+'/@0'] = _ELIXML_COORDINATE if same else _ELI_COORDINATE
    origin = positions[0].wire[0]
    if (origin is None or origin.path not in checked
            or not (original_printed_from_model or written[0] == decoded[0]
                    or shared_decode_shift(written[0], decoded[0]))
            or (written[1] != decoded[1] and not shared_decode_shift(written[1], decoded[1]))):
        return {}, set()
    return rules, checked


def _length_rule(row, field, wire, units, model_rules, *, grid_rule, unit_rule):
    original, reopened = row.native
    earlier, saved = original[field], reopened[field]
    if earlier == saved:
        if units[0].units == units[1].units:
            return {}
        rule = unit_rule
    elif model_rules.get(original.path+'/'+field) == grid_rule:
        rule = grid_rule
    else:
        return {}
    old, new = (_xml_attribute(member, wire) for member in row.wire)
    if (old is None or new is None or old.values == new.values
            or any(token.arguments[0].kind != 'number' or token.arguments[0].unit for token in (old, new))):
        return {}
    sign = _xml_symbol_axis_sign(wire)
    if sign*units[0].to_shared(old.values[0]) == earlier and _number_equals(new.values[0], sign*units[1].from_shared(saved)):
        return {new.path+'/@0': rule}
    return {}


def _symbol_body_count(part):
    pins = sum(1 for pin in part.select('Pins/Pin') if pin['Enabled'])
    vertices = sum(len(shape.select('Points_New/pt')) for shape in part.select('Shapes/Shape')
                   if shape['Enabled'] and shape['Type'] != 10)
    return 1+pins+vertices  # Include the origin used to prove the frame.


def _symbol_size_rules(old, new, models, bounds, units, model_rules, checked_x, checked_y, *, legacy_reopened=None):
    sizes = {field: tuple(getattr(body, field.lower()) for body in bounds) for field in ('Width', 'Height')}
    fields = [field for field, (earlier, saved) in sizes.items()
              if model_rules.get(models[0].path+'/'+field) == _ELI_EXTENT
              or (legacy_reopened is not None and earlier == saved)]
    if not fields or checked_x != checked_y or any(_symbol_body_count(part) != len(checked_x) for part in models):
        return {}
    parts = matched_native_symbol_parts(old, new, (models[0], legacy_reopened)) if legacy_reopened is not None else ()
    reopened = symbol_bounds(parts[1]) if parts else None
    rules = {}
    for field in fields:
        earlier, saved = sizes[field]
        measured_return = reopened is not None and nextafter(getattr(reopened, field.lower()), saved) == saved
        if model_rules.get(models[0].path+'/'+field) != _ELI_EXTENT and not measured_return:
            continue
        a, b = (_xml_attribute(part, field) for part in (old, new))
        if (a is None or b is None or a.values == b.values
                or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (a, b))):
            continue
        if not _number_equals(b.values[0], units[1].from_shared(saved)):
            continue
        original_size = units[0].from_shared(earlier)
        if _number_equals(a.values[0], original_size):
            rules[b.path+'/@0'] = _ELI_EXTENT
        elif (measured_return and any(_xml_measurement_prints_as(a.values[0], size, 6)
                        for size in (original_size, units[0].from_shared(saved)))):
            # The older export may have measured the ELI grid before printing
            # coordinates to inches. Decoding the proved return coordinates can
            # move the resulting span to the adjacent double.
            rules[b.path+'/@0'] = _LEGACY_BINARY_EXTENT
    return rules


def elixml_after_binary_symbol_geometry(before, after, *, models, model_rules, reopened_xml=None, repeated_only=False):
    """Project symbols through ELI, restricting repeated saves to verified model paths."""
    first, last = map(_profile, (before, after))
    if first is None or last is None:
        return {}
    versions, displays = zip(first, last, strict=True)
    units = tuple(LengthUnits(unit) for unit in displays)
    legacy_reopened = reopened_xml if first == ('4.3.0.5', 'inch') else None
    verified_changes = model_rules.keys() if repeated_only else None
    pad_keys = elixml_pin_pad_tables(before, after, compact=versions[1] != '5.3.5.1')
    rules = {}
    for old, new in paired_elixml_parts(before, after):
        if not (parts := matched_native_symbol_parts(old, new, models)):
            continue
        original, reopened = parts
        bounds = tuple(symbol_bounds(part) for part in (original, reopened))
        if None in bounds:
            continue
        centers = tuple(body.center for body in bounds)
        projected = _diptrace_native._standalone_binary_symbol_origin(original)
        positions, drawings, labels, aliases, unassigned = _symbol_positions(
            old, new, original, reopened, versions, pad_keys(old.parent.path))
        if len(positions) == 1:
            continue
        x, checked_x = _frame_axis(positions, 'X', units, centers, projected[0], verified_changes=verified_changes)
        y, checked_y = _frame_axis(positions, 'Y', units, centers, projected[1], verified_changes=verified_changes)
        rules.update(x)
        rules.update(y)
        checked = checked_x & checked_y
        rules.update((path, ELIXML_BINARY_VERTEX_ELEMENTS) for path, vertices in aliases.items() if vertices <= checked)
        for row in positions:
            if row.native[0].kind == 'Pin':
                if row.wire[0].path in checked:
                    rules[row.wire[0].path] = _ELI_COORDINATE
                for field, wire in _PIN_LENGTH_FIELDS.items():
                    if verified_changes is None or row.native[0].path+'/'+field in verified_changes:
                        rules.update(_length_rule(row, field, wire, units, model_rules, grid_rule=_ELI_PIN_LENGTH,
                                                  unit_rule=ELIXML_PIN_DISPLAY_UNITS))
        for row in drawings:
            if verified_changes is None or row.native[0].path+'/PenWidth' in verified_changes:
                rules.update(_length_rule(row, 'PenWidth', 'LineWidth', units, model_rules, grid_rule=_ELI_STROKE,
                                          unit_rule=_ELIXML_STROKE))
        rules.update(_symbol_size_rules(old, new, (original, reopened), bounds, units, model_rules, checked_x, checked_y,
                                        legacy_reopened=legacy_reopened))
        origin = positions[0]
        for vertices, alias in labels:
            verified_axes = 0
            for axis, body, expected in zip('XY', (checked_x, checked_y), projected, strict=True):
                if not body:
                    continue
                measured, matched = _frame_axis((origin, *vertices), axis, units, centers, expected,
                                                verified_changes=verified_changes)
                if len(matched) == 1+len(vertices):
                    rules.update(measured)
                    verified_axes += 1
            if alias is not None and verified_axes == 2:
                rules[alias] = ELIXML_BINARY_VERTEX_ELEMENTS
        if not repeated_only:
            rules.update((path, ELIXML_UNASSIGNED_PAD_RULE) for pin, path in unassigned.items()
                         if pin in checked_x and pin in checked_y)
    return rules
