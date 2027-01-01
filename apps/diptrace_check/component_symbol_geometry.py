"""Verify precision changes on the same component symbol pins and drawings."""
from collections import defaultdict
from decimal import Decimal
from fractions import Fraction
from functools import cache
from io import BytesIO
from math import nextafter
import re
from xml.etree import ElementTree as ET

from diptracelib import Record, _diptrace_native, symbol_bounds
from diptracelib.common.measurements import LengthUnits

from .acceptance import (
    COMPONENT_ELIXML_GEOMETRIC_FONT, ELIXML_UNASSIGNED_PAD_RULE, NON_TEXT_DRAWING_CONTENT,
    _BINARY_COORDINATE_LIMIT, _COMPONENT_SYMBOL_PROJECTION,
    _STANDALONE_SYMBOL_MEMBER, UNAVAILABLE_PAD_KEY, _standalone_xml_patterns,
    _binary_degree_angle, _number_equals, _wire_grid, _xml_attribute, _xml_contents, _xml_display_units, _xml_key,
    _xml_measured_rounding, _xml_records, _xml_wire_pair, disabled_library_projection, elixml_unassigned_pad_spelling,
    standalone_xml_drawing_omissions, standalone_xml_measured_save_extents, unavailable_pin_key,
)
from .asc_frames import _named_number as _asc_named_number, _number as _asc_positional_number, shared_decode_shift
from .comparison import binary_return_rules, compare_omitted_members


_PART = (r'/Library\[1\]/Components\[1\]/Component\[(?P<component>[1-9]\d*)\]/Parts\[1\]/'
         r'Part\[(?P<part>[1-9]\d*)\]')
_SYMBOL_PART = re.compile(_PART)
_MEMBER = (r'(?P<owner>(?P<symbol>'+_PART+r')/(?:(?:Pins\[1\]/Pin\[(?P<pin>[1-9]\d*)\])|'
           r'(?:Shapes\[1\]/Shape\[(?P<shape>[1-9]\d*)\])))')
_FIELD = re.compile(_MEMBER+r'(?:/Points_New\[1\]/pt\[(?P<point>[1-9]\d*)\])?/'
                    r'(?P<field>TextAngle|PenWidth|Length|Pin(?:Num|Name)[XY]Shift|X|Y)')
_TEXT_ANGLE = re.compile(_MEMBER+r'/TextAngle')
_ORIGIN = re.compile(r'(?P<symbol>'+_PART+r')/Origin_(?P<axis>[XY])')
_EXTENT = re.compile(r'(?P<symbol>'+_PART+r')/(?P<field>Width|Height)')
_ELI_STROKE = 'component-eli-symbol-stroke-grid'
_ELIXML_STROKE = 'component-elixml-symbol-stroke-units'
_ELI_COORDINATE = 'component-eli-symbol-coordinate-grid'
COMPONENT_ASC_SYMBOL_COORDINATE_GRID = 'component-asc-symbol-coordinate-grid'
COMPONENT_ASC_SYMBOL_FRAME = 'component-asc-symbol-relative-frame'
_ASC_EXTENT = 'component-asc-measured-symbol-size'
_ELIXML_COORDINATE = 'component-elixml-symbol-coordinate-units'
_ELIXML_CENTERED_COORDINATE = 'component-elixml-centered-symbol-coordinates'
_ELIXML_COORDINATE_REPRINT = 'component-elixml-repeated-coordinate-print'
_ELIXML_COMPACTED_UNITS = 'component-elixml-compacted-symbol-units'
_ELI_COMPACTED_GRID = 'component-eli-compacted-symbol-grid'
_ELIXML_EXTENT = 'component-elixml-first-measured-symbol-size'
_ELI_EXTENT = 'component-eli-measured-symbol-size'
_ELI_PIN_LENGTH = 'component-eli-pin-relative-length-grid'
_TEXT_ANGLE_GRID = 'component-symbol-text-angle-grid'
_ELIXML_TEXT_ANGLE_PRINT = 'component-elixml-symbol-text-angle-print'
ELIXML_PIN_DISPLAY_UNITS = 'component-elixml-pin-display-units'
_ELIXML_REFERENCE_FRAME = 'component-elixml-reference-symbol-print-frame'
_AXES = ('X', 'Y')
_PIN_FIELDS = ('StringNumber', 'Orientation', 'ElectricType')
_PIN_PAD_FIELDS = ('Pad', 'Number', 'PadId', 'UnresolvedPadId')
PIN_NAME_TERMINATOR = 'pin-name-terminator'
PIN_NAME_XML_CHARACTERS = 'pin-name-xml-characters'
COMPONENT_XML_PIN_NAME_NOTICES = (PIN_NAME_TERMINATOR, PIN_NAME_XML_CHARACTERS)
_FORBIDDEN_XML_NAME_CHARACTERS = dict.fromkeys((set(range(32)) - {9, 10, 13}) | {0xfffe, 0xffff})
_PIN_LENGTH_FIELDS = {'Length': 'Length', 'PinNumXShift': 'NumXShift', 'PinNumYShift': 'NumYShift',
                      'PinNameXShift': 'NameXShift', 'PinNameYShift': 'NameYShift'}
_SHAPE_XML_FIELDS = {'PenWidth': 'LineWidth', 'TextAngle': 'Angle'}
_TEXT_FIELDS = ('FontName', 'FontSize', 'FontScale', 'FontWidth', 'VectorFont', 'TextAngle',
                'TextHorz', 'TextVert', 'TextAlign', 'LineSpacing', 'TextShow')


def paired_elixml_parts(before, after):
    """Match ordered symbol parts within the same named component."""
    scope = '/Library/Components/Component'
    for old, new in zip(before.select(scope), after.select(scope)):
        first, last = (row.children('Part') for row in (old, new))
        if not first or len(first) != len(last):
            continue
        name, refdes = first[0].scalar('Name'), _xml_key(first[0], 'RefDes')
        if not name or (name, refdes) != (last[0].scalar('Name'), _xml_key(last[0], 'RefDes')):
            continue
        for a, b in zip(first, last, strict=True):
            if (a.scalar('PartName') == b.scalar('PartName')
                    and all(_xml_key(a, key) == _xml_key(b, key) for key in ('PartType', 'Type'))):
                yield a, b


def matched_native_symbol_parts(old, new, models):
    if old.path != new.path:
        return ()
    path = old.path.replace('/Part[', '/Parts[1]/Part[', 1)
    a, b = (document.select(path) for document in models)
    if len(a) != 1 or len(b) != 1:
        return ()
    first, last = a[0], b[0]
    if (first.parent.parent['Name'] != last.parent.parent['Name']
            or any(first[field] != last[field] for field in ('PartName', 'PartType', 'Type'))):
        return ()
    return first, last


def elixml_symbol_frame_rows(old, new, first, last, *, active_only=False):
    anchors = tuple(part.children('Origin') for part in (old, new))
    if any(len(origins) != 1 for origins in anchors):
        return ()
    rows = [(anchors[0][0], anchors[1][0], first, last, 'Origin_')]
    for collection, kind in (('Pins', 'Pin'), ('Shapes', 'Shape')):
        a, b = (_xml_records(part, collection, kind) for part in (old, new))
        c, d = (part.select(f'{collection}/{kind}') for part in (first, last))
        if active_only:
            c, d = ([member for member in members if member['Enabled']] for members in (c, d))
        if not len(a) == len(b) == len(c) == len(d):
            return ()
        if kind == 'Pin':
            rows.extend((*group, '') for group in zip(a, b, c, d, strict=True))
            continue
        for u, v, p, q in zip(a, b, c, d, strict=True):
            if p['Type'] != q['Type'] or _xml_key(u, 'Type') != _xml_key(v, 'Type'):
                return ()
            parents = (u.child('Points'), v.child('Points'))
            raw = tuple(table.children() if table is not None else () for table in parents)
            modeled = tuple(row.select('Points_New/pt') for row in (p, q))
            if not len(raw[0]) == len(raw[1]) == len(modeled[0]) == len(modeled[1]):
                return ()
            rows.extend((*group, '') for group in zip(*raw, *modeled, strict=True))
    return rows if len(rows) > 1 else ()


def _elixml_symbol_reprinted_coordinates(old, new, parts, bounds, units):
    centers = tuple(dict(zip(_AXES, box.center, strict=True)) if box is not None else dict.fromkeys(_AXES, 0.)
                    for box in bounds)
    verified = set()
    for a, b, first, last, prefix in elixml_symbol_frame_rows(old, new, *parts, active_only=True):
        if a.path != b.path:
            continue
        for axis in _AXES:
            old_value, new_value = (_xml_attribute(row, axis) for row in (a, b))
            if old_value is None or new_value is None or old_value.values == new_value.values:
                continue
            sign = _xml_symbol_axis_sign(axis)
            if all(node.arguments[0].kind == 'number' and not node.arguments[0].unit
                   and _number_equals(node.values[0], sign*unit.from_shared(row[prefix+axis]-center[axis]))
                   for node, unit, row, center in zip((old_value, new_value), units, (first, last), centers, strict=True)):
                verified.add(new_value.path)
    return verified


def library_xml_measured_save_fields(before, after, *, original, current, blocked_symbol_paths=None,
                                     measure_footprints=True, catalogue_indices=()):
    rules = (standalone_xml_measured_save_extents(before, after, original=original, current=current)
             if measure_footprints else {})
    keys = ('source_format', 'source_version', 'units')
    profile = tuple(before.metadata.get(key) for key in keys)
    if (profile[0] != 'elixml' or profile != tuple(after.metadata.get(key) for key in keys)
            or (units := _xml_display_units(before, after)) is None):
        return rules

    verified_selectors = defaultdict(set)
    for path in catalogue_indices:
        part, separator, _ = path.partition('/Category[1]/')
        if separator:
            verified_selectors[part].add(path)
    dimensions = ('Width', 'Height')
    for old, new in paired_elixml_parts(before, after):
        if old.path != new.path:
            continue
        path = old.path.replace('/Part[', '/Parts[1]/Part[', 1)
        if blocked_symbol_paths is not None and path in blocked_symbol_paths:
            continue
        sizes = {}
        for field in dimensions:
            a, b = (_xml_attribute(part, field) for part in (old, new))
            if (a is not None and b is not None and a.values != b.values
                    and all(node.arguments[0].kind == 'number' and not node.arguments[0].unit for node in (a, b))):
                sizes[field] = a, b
        if blocked_symbol_paths is None and not sizes:
            continue
        if not (parts := matched_native_symbol_parts(old, new, (original, current))):
            continue
        bounds = tuple(symbol_bounds(part) for part in parts)
        reprints = (_elixml_symbol_reprinted_coordinates(old, new, parts, bounds, units)
                    if blocked_symbol_paths is not None else set())
        if not (reprints or sizes):
            continue
        selectors = verified_selectors.get(old.path)
        verified = reprints | selectors if selectors else reprints
        if _xml_contents(old, dimensions, omit_paths=verified) != _xml_contents(new, dimensions, omit_paths=verified):
            continue
        rules.update((path+'/@0', _ELIXML_COORDINATE_REPRINT) for path in reprints)
        if any(box is None for box in bounds):
            continue
        for field, (a, b) in sizes.items():
            if all(_number_equals(node.values[0], unit.from_shared(getattr(box, field.lower())))
                   for node, box, unit in zip((a, b), bounds, units, strict=True)):
                rules[b.path+'/@0'] = 'standalone-xml-measured-save-extent'
    return rules


def elixml_repeated_symbol_models(first, actual, changes, data):
    """Keep exact model projections and identify parts with unverified changes."""
    left, right = changes
    rules = component_symbol_geometry(first, actual, left, right, data, 'elixml')
    blocked = {part[0] for path in (left.keys() | right.keys()) - rules.keys()
               if left.get(path) != right.get(path) and (part := _SYMBOL_PART.match(path))}
    return rules, blocked


def elixml_positional_member_id(row, version, position):
    if version == '4.3.0.5':
        return row.child('Id') is None
    key = _xml_key(row, 'Id')
    return type(key) is int and key == position


def _xml_symbol_axis_sign(field):
    return -1 if field in ('Y', 'NumYShift', 'NameYShift') else 1


def _position(match):
    field = match['field']
    if match['pin']:
        if (field not in _AXES and field not in _PIN_LENGTH_FIELDS) or match['point']:
            return None
        return int(match['component']), int(match['part']), 'Pin', int(match['pin']), 0, _PIN_LENGTH_FIELDS.get(field, field)
    if field not in (*_AXES, 'PenWidth', 'TextAngle') or (field in _AXES) != bool(match['point']):
        return None
    return (int(match['component']), int(match['part']), 'Shape', int(match['shape']),
            int(match['point'] or 0), _SHAPE_XML_FIELDS.get(field, field))


def _xml_symbol_fields(data, positions):
    """Read the requested attributes without keeping the XML body in memory."""
    component_path = ['Library', 'Components', 'Component']
    part_path = component_path + ['Part']
    origin_path = part_path + ['Origin']
    pin_path = part_path + ['Pins', 'Pin']
    shape_path = part_path + ['Shapes', 'Shape']
    point_path = shape_path + ['Points']
    stack, path, values = [], [], {}
    component = part = pin = shape = point = 0
    units = None
    for event, node in ET.iterparse(BytesIO(data), events=('start', 'end')):
        if event == 'end':
            stack.pop()
            path.pop()
            if stack:
                stack[-1].remove(node)
            continue
        stack.append(node)
        path.append(node.tag)
        prefix, fields = (), ()
        if len(path) == 1:
            if node.tag != 'Library' or node.get('Type') != 'DipTrace-ComponentLibrary':
                return None, {}
            units = LengthUnits(node.attrib['Units'])
        elif path == component_path:
            component += 1
            part = 0
        elif path == part_path:
            part += 1
            pin = shape = 0
            prefix, fields = (component, part, 'Part', 0, 0), ('Width', 'Height')
        elif path == origin_path:
            prefix, fields = (component, part, 'Origin', 0, 0), _AXES
        elif path == pin_path:
            pin += 1
            prefix, fields = (component, part, 'Pin', pin, 0), (*_AXES, *_PIN_LENGTH_FIELDS.values())
        elif path == shape_path:
            shape += 1
            point = 0
            prefix, fields = (component, part, 'Shape', shape, 0), ('LineWidth',)
        elif node.tag in ('Item', 'Point') and path[:-1] == point_path:
            point += 1
            prefix, fields = (component, part, 'Shape', shape, point), _AXES
        for field in fields:
            key = (*prefix, field)
            if key in positions:
                text = node.get(field)
                values[key] = float(text) if text is not None else None
        if values.keys() == positions:
            break
    return units, values


def _same_pin_target(a, b):
    old, new = (pin.get('Pad') for pin in (a, b))
    if not isinstance(old, Record) or not isinstance(new, Record):
        # Unresolved selectors are compared separately as typed model facts.
        return type(old) is type(new)
    return (old.path == new.path and old.get('StringNumber') == new.get('StringNumber')
            and old.parent.parent.get('Name') == new.parent.parent.get('Name'))


def _projected_pin_name(source, saved, rule):
    if source == saved:
        return False
    if rule == PIN_NAME_TERMINATOR:
        return source.partition('\0')[0] == saved
    if rule == PIN_NAME_XML_CHARACTERS:
        return source.translate(_FORBIDDEN_XML_NAME_CHARACTERS) == saved
    return False


def _projected_points(first, last, project):
    if len(first) != len(last):
        return False
    for a, b in zip(first, last):
        for axis in _AXES:
            old, saved = a[axis], b[axis]
            if old != saved and project(old) != saved:
                return False
    return True


def _distinct_symbol_points(first, last):
    return len({(point['X'], point['Y']) for point in first}) == len({(point['X'], point['Y']) for point in last})


def _binary_symbol_points_follow_frame(old_part, new_part, old_points, new_points, frames):
    if len(old_points) != len(new_points):
        return False
    if old_part.path not in frames:
        bounds = symbol_bounds(old_part)
        center = bounds.center if bounds is not None else (0., 0.)
        frames[old_part.path] = center, _diptrace_native._standalone_binary_symbol_origin(old_part)
    center, origin = frames[old_part.path]
    if tuple(new_part['Origin_'+axis] for axis in _AXES) != origin:
        return False
    for axis, offset in zip(_AXES, center, strict=True):
        field = 'Origin_'+axis
        earlier = [old_part[field], *(point[axis] for point in old_points)]
        saved = [new_part[field], *(point[axis] for point in new_points)]
        wire = {i: _wire_grid(value-offset) for i, value in enumerate(earlier)}
        if not shared_decode_shift(wire, dict(enumerate(saved))):
            return False
    return True


def _elixml_symbol_frame(part, units, frames):
    if part.path not in frames:
        bounds = symbol_bounds(part)
        writer_center = bounds.center if bounds is not None else (0., 0.)
        bounds = _diptrace_native._standalone_xml_projected_symbol_bounds(part, writer_center, units=units.units)
        reader_center = bounds.center if bounds is not None else (0., 0.)
        frames[part.path] = dict(zip(_AXES, zip(writer_center, reader_center), strict=True))
    return frames[part.path]


def _elixml_symbol_points_follow_frame(old_part, new_part, old_points, new_points, frame, project):
    if len(old_points) != len(new_points):
        return False
    for axis, (writer, reader) in frame.items():
        field = 'Origin_'+axis
        if project(old_part[field]-writer)-reader != new_part[field]:
            return False
        if any(project(old[axis]-writer)-reader != new[axis] for old, new in zip(old_points, new_points)):
            return False
    return True


def _paired_text_drawing(before, after, owner, left, right):
    shapes = tuple(model.select(owner) for model in (before, after))
    if not all(len(rows) == 1 for rows in shapes):
        return False
    a, b = (row[0] for row in shapes)
    if (a['Type'] != 10 or not a['Enabled']
            or any(a.get(key) != b.get(key) for key in ('Type', 'Enabled', 'Locked'))
            or a.parent.child_count() != b.parent.child_count()
            or left.get(owner+'/Group') != right.get(owner+'/Group')):
        return False
    first, last = (shape.parent.parent for shape in (a, b))
    return (first.parent.parent['Name'] == last.parent.parent['Name']
            and all(first[key] == last[key] for key in ('PartName', 'PartType'))
            and [line['Text'] for line in a.select('TextLine/pt')] == [line['Text'] for line in b.select('TextLine/pt')])


def _symbol_text_angle_grid(before, after, left, right, *, binary=False, binary_values=None):
    rules = {}
    angles = ('number', 'radians')
    candidates = left if binary_values is None else binary_values
    projected_angle = _binary_degree_angle if binary else _wire_grid
    for path in candidates:
        if not path.endswith('/TextAngle') or not (match := _TEXT_ANGLE.fullmatch(path)) or not match['shape']:
            continue
        old, new = left.get(path, ()), right.get(path, ())
        if old == new or old[:2] != angles or new[:2] != angles or abs(old[2]) > _BINARY_COORDINATE_LIMIT:
            continue
        rounded = projected_angle(old[2])
        if (new[2] == rounded and (binary_values is None or binary_values[path] == rounded)
                and _paired_text_drawing(before, after, match['owner'], left, right)):
            rules[path] = _TEXT_ANGLE_GRID
    return rules


def _asc_symbol_print_matches(token, value, *, reference_print=False):
    if abs(value) > _BINARY_COORDINATE_LIMIT:
        return False
    projected = Fraction(str(_wire_grid(value)))
    if token == projected:
        return True
    if not reference_print or abs(token - projected) != Fraction(1, 10_000):
        return False
    # The editor and our writer can choose opposite neighbors at a print
    # boundary. Recentering can put the decoded authored value one binary64
    # step to either side of the nearest representation of that midpoint.
    midpoint = float((token + projected) / 2)
    return value == midpoint or value == nextafter(midpoint, value)


def component_asc_symbol_grid(before, after, left, right, load_wire, *, reference_print=False):
    """Verify saved origin, pin and drawing coordinates in the same symbol frame."""
    if not hasattr(before, 'one') or not hasattr(after, 'one'):
        return {}
    rules = _symbol_text_angle_grid(before, after, left, right)
    candidates, extents = {}, defaultdict(list)
    for path, earlier in left.items():
        if '/Parts[1]/' not in path or (saved := right.get(path)) is None:
            continue
        if earlier == saved or saved[:2] != earlier[:2]:
            continue
        if earlier[:2] == ('number', '') and (extent := _EXTENT.fullmatch(path)):
            extents[extent['symbol']].append((path, None))
            continue
        if earlier[:2] != ('number', 'shared length'):
            continue
        if origin := _ORIGIN.fullmatch(path):
            candidates[origin['symbol']] = origin['symbol']
        elif (member := _FIELD.fullmatch(path)) and member['field'] in _AXES:
            candidates[member['owner']] = member['symbol']
    if not candidates and not extents:
        return rules
    try:
        wire = load_wire()
    except (TypeError, ValueError):
        return rules

    parts = {}
    for owner, symbol in candidates.items():
        try:
            if symbol not in parts:
                original, reopened = (model.one(symbol) for model in (before, after))
                printed = wire.one(symbol.replace('/Parts[1]/Part[', '/Part[', 1))
                bounds = symbol_bounds(original)
                parts[symbol] = None
                if (bounds is not None and original.parent.parent['Name'] == reopened.parent.parent['Name']
                        and all(original[key] == reopened[key] for key in ('PartName', 'PartType', 'Type'))
                        and printed.scalar('PartName') == reopened['PartName']):
                    if (reference_print or tuple(reopened['Origin_'+axis] for axis in _AXES)
                            == _diptrace_native._standalone_binary_symbol_origin(original)):
                        parts[symbol] = original, reopened, printed, bounds.center
            frame = parts[symbol]
            if frame is None:
                continue
            old_part, new_part, printed, center = frame
            if owner == symbol:
                old_points, saved_points, points, first_field = (), (), (), 0
            else:
                a, b = (model.one(owner) for model in (before, after))
                members = _asc_symbol_members(a, b, printed, before, after, left, right, rules)
                if members is None:
                    continue
                old_points, saved_points, points, first_field = members
            if len(old_points) != len(saved_points) or len(points) != len(old_points):
                continue
            for index, (axis, offset) in enumerate(zip(_AXES, center, strict=True)):
                origin = 'Origin_'+axis
                earlier = [old_part[origin], *(pt[axis] for pt in old_points)]
                saved = [new_part[origin], *(pt[axis] for pt in saved_points)]
                positions = [_asc_named_number(printed, 'Origin'+axis)[0],
                             *(_asc_positional_number(pt, index + first_field)[0] for pt in points)]
                if any(abs(value) > _BINARY_COORDINATE_LIMIT
                       or not _asc_symbol_print_matches(token, value - offset, reference_print=reference_print)
                       for token, value in zip(positions, earlier, strict=True)):
                    break
                if not shared_decode_shift(dict(enumerate(positions)), dict(enumerate(saved))):
                    break
            else:
                if owner == symbol:
                    rules.update((owner+'/Origin_'+axis, COMPONENT_ASC_SYMBOL_COORDINATE_GRID) for axis in _AXES
                                 if old_part['Origin_'+axis] != new_part['Origin_'+axis])
                for a, b in zip(old_points, saved_points, strict=True):
                    rules.update((a.path+'/'+axis, COMPONENT_ASC_SYMBOL_COORDINATE_GRID) for axis in _AXES if a[axis] != b[axis])
        except (IndexError, LookupError, TypeError, ValueError):
            continue
    if extents:
        rules.update(_component_symbol_extents(before, after, left, right, extents, wire, None, rules,
                                               destination='asc', reference_print=reference_print))
    return rules


def reference_component_asc_symbol_grid(source, reference, generated, left, right, input_delta, load_wire,
                                        *, load_reference=None):
    """Use the same ASC grid proof from the authored and canonical symbols."""
    if source is None or input_delta is None:
        return {}, {}
    authored, written = input_delta
    candidates = {path for path in left.keys() & authored.keys() & written.keys()
                  if right.get(path) == written[path] and (load_reference is not None or left[path] == authored[path])
                  and (_ORIGIN.fullmatch(path) or _EXTENT.fullmatch(path) or _FIELD.fullmatch(path))}
    if not candidates:
        return {}, {}
    retained = {path for path in candidates if left[path] == authored[path]}
    canonical = component_asc_symbol_grid(reference, generated, left, right, load_wire) if retained else {}
    verified = {path: canonical[path] for path in retained & canonical.keys()
                if canonical[path] in (COMPONENT_ASC_SYMBOL_COORDINATE_GRID, _ASC_EXTENT)}
    adjacent = candidates - retained if load_reference is not None else set()
    if not (verified or adjacent):
        return {}, {}
    original = component_asc_symbol_grid(source, generated, authored, written, load_wire)
    verified = {path: rule for path, rule in verified.items() if original.get(path) == rule}
    adjacent = {path for path in adjacent & original.keys()
                if original[path] in (COMPONENT_ASC_SYMBOL_COORDINATE_GRID, _ASC_EXTENT)}
    if not adjacent:
        return verified, {}
    reference_delta = source._comparison_delta(reference)
    printed = component_asc_symbol_grid(source, reference, *reference_delta, load_reference, reference_print=True)
    midpoints = {path: original[path] for path in adjacent if printed.get(path) == original[path]}
    return verified | midpoints, midpoints


def reference_component_asc_declared_extents(before, after, *, source, generated, agrees):
    """Verify distinct extent prints when both ASC files reopen the same symbol."""
    rules = {}
    scope = '/Library/Components/Component/Part'
    for old, new in zip(before.select(scope), after.select(scope)):
        if old.path != new.path or old.values[:2] != new.values[:2]:
            continue
        try:
            sizes = []
            for field in ('Width', 'Height'):
                original, old_path = _asc_named_number(old, field)
                written, path = _asc_named_number(new, field)
                if old_path == path and min(original, written) > 0 and abs(original - written) == Fraction(1, 10_000):
                    sizes.append((field.lower(), original, written, path))
            if not sizes or not agrees(old.path):
                continue
            parts = matched_native_symbol_parts(old, new, (source, generated))
            if not parts:
                continue
            authored, reopened = parts
            if (authored.parent.parent['RefDes'] != reopened.parent.parent['RefDes']
                    or (old.scalar('PartName', '') or '') != authored['PartName']
                    or (new.scalar('PartName', '') or '') != reopened['PartName']):
                continue
            original_bounds, reopened_bounds = map(symbol_bounds, parts)
            if original_bounds is None or reopened_bounds is None:
                continue
            for field, original, written, path in sizes:
                if (original == Fraction(str(_wire_grid(getattr(original_bounds, field))))
                        and written == Fraction(str(_wire_grid(getattr(reopened_bounds, field))))):
                    rules[path] = _ASC_EXTENT
        except (IndexError, LookupError, TypeError, ValueError):
            continue
    return rules


def reference_component_asc_midpoint_fields(before, after, verified):
    """Map the two verified symbol prints to their literal ASC fields."""
    @cache
    def compatibility_points(tree, shape_path):
        shape = tree.one(shape_path)
        earlier, current = (shape.one(name) for name in ('Points', 'Points_New'))
        if earlier.arguments or current.arguments:
            return ()
        copies = earlier.children(), current.children()
        if (len(copies[0]) != len(copies[1]) or any(pt.kind != 'pt' or pt.children() or len(pt.arguments) != 2
                                                   for points in copies for pt in points)):
            return ()
        coordinates = tuple(tuple(tuple(_asc_positional_number(pt, i)[0] for i in range(2)) for pt in points)
                            for points in copies)
        return copies[0] if coordinates[0] == coordinates[1] else ()

    def tokens(tree, scope, field, member):
        owner = tree.one(scope)
        if member is None:
            return (_asc_named_number(owner, field.replace('Origin_', 'Origin')),)
        index = _AXES.index(field)
        if member['pin']:
            return (_asc_positional_number(owner, index+1),)
        result = (_asc_positional_number(owner, index),)
        try:
            copies = compatibility_points(tree, owner.parent.parent.path)
        except (IndexError, LookupError, TypeError, ValueError):
            return result
        if copies:
            result += (_asc_positional_number(copies[int(member['point'])-1], index),)
        return result

    rules = {}
    for path, rule in verified.items():
        owner, field = path.rsplit('/', 1)
        scope = owner.replace('/Parts[1]/Part[', '/Part[', 1)
        member = _FIELD.fullmatch(path)
        try:
            earlier, written = (tokens(tree, scope, field, member) for tree in (before, after))
        except (IndexError, LookupError, TypeError, ValueError):
            continue
        for (old, old_path), (new, new_path) in zip(earlier, written):
            if old_path == new_path and old != new:
                rules[old_path] = rule
    return rules


def _asc_symbol_wire_frame(part, origins):
    coordinates = ({origins[0][1]: origins[0][0]}, {origins[1][1]: origins[1][0]})
    members = []

    def collect(row, offset):
        for axis in range(2):
            number, path = _asc_positional_number(row, offset + axis)
            coordinates[axis][path] = number

    for pin in part.select('Pins/Pin'):
        if len(pin.arguments) != 3:
            raise ValueError('invalid symbol pin position')
        identity = ('Enabled', 'Locked', 'Name', 'StringNumber', 'Type', 'Orientation', 'Number', 'Group')
        members.append((pin.path, pin.values[0], tuple(pin.one(field).values for field in identity)))
        collect(pin, 1)

    for shape in part.select('Shapes/Shape'):
        kind = shape.scalar('Type')
        if type(kind) is not int or not 0 <= kind <= 10:
            raise ValueError('invalid symbol drawing type')
        identity = ('Enabled', 'Locked', 'Type', 'Group')
        members.append((shape.path, shape.values, tuple(shape.one(field).values for field in identity)))
        tables = shape.children('Points_New')
        if len(tables) > 1:
            raise ValueError('duplicate current drawing positions')
        if kind != 10 or not tables:
            # Geometry can repeat its points, and older text can store its anchor here.
            tables = (*tables, *shape.children('Points'))
        for table in tables:
            if table.arguments:
                raise ValueError('invalid symbol drawing positions')
            for point in table.children():
                if point.kind != 'pt' or point.children() or len(point.arguments) != 2:
                    raise ValueError('invalid symbol drawing point')
                collect(point, 0)
    return coordinates, members


def component_asc_relative_symbol_frame(before, after):
    """Verify that each serialized position follows its symbol's printed origin."""
    scope = '/Library/Components/Component/Part'
    saved = {part.path: part for part in after.select(scope)}
    rules = {}
    for first in before.select(scope):
        last = saved.get(first.path)
        if last is None or not first.values or first.values != last.values:
            continue
        try:
            a, b = (tuple(_asc_named_number(part, 'Origin'+axis) for axis in _AXES)
                    for part in (first, last))
            shifts = tuple(old[0] - new[0] for old, new in zip(a, b, strict=True))
            if not any(shifts):
                continue
            previous, old_members = _asc_symbol_wire_frame(first, a)
            current, new_members = _asc_symbol_wire_frame(last, b)
        except (IndexError, LookupError, TypeError, ValueError):
            continue
        if old_members != new_members:
            continue
        for old, new, shift in zip(previous, current, shifts, strict=True):
            if shift and len(old) >= 2 and old.keys() == new.keys() and all(
                    old[path] - new[path] == shift for path in old):
                rules.update(dict.fromkeys(old, COMPONENT_ASC_SYMBOL_FRAME))
    return rules


def _asc_symbol_members(a, b, printed, before, after, left, right, angle_rules):
    owner = a.path
    if (any(a.get(key) != b.get(key) for key in ('Type', 'Enabled', 'Locked'))
            or left.get(owner+'/Group') != right.get(owner+'/Group')):
        return None
    rows = printed.select(f'{a.parent.kind}/{a.kind}')
    if not a.parent.child_count() == b.parent.child_count() == len(rows):
        return None
    row = rows[a.ordinal]
    if row.scalar('Type') != a['Type']:
        return None
    if a.kind == 'Pin':
        identity = ('Name', *_PIN_FIELDS)
        if (any(a[field] != b[field] for field in identity)
                or left.get(owner+'/Pad') != right.get(owner+'/Pad') or not _same_pin_target(a, b)):
            return None
        if not a['Enabled'] and (row.values[:1] != (a.ordinal,) or row.scalar('Enabled') != 'N'
                                 or row.scalar('Locked') != ('Y' if a['Locked'] else 'N')
                                 or any(row.scalar(field, '') != b[field] for field in identity)):
            return None
        return (a,), (b,), (row,), 1
    if not a['Enabled']:
        return None
    if a['Type'] == 10:
        if (not _paired_text_drawing(before, after, owner, left, right)
                or any(a.get(key) != b.get(key) and owner+'/'+key not in angle_rules for key in _TEXT_FIELDS)):
            return None
    elif a['Type'] not in range(1, 10) or a['PenWidth'] != b['PenWidth']:
        return None
    return a.select('Points_New/pt'), b.select('Points_New/pt'), row.select('Points_New/pt'), 0


def component_symbol_geometry(before, after, left, right, data, destination, *, binary_values=None, pin_names=None,
                              drawing_lines=(), drawing_fonts=(), pin_key_rules=()):
    """Require exact saved quantities on matching owners and a verified symbol frame."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    text = destination == 'elixml'
    rules = dict(pin_key_rules)
    if not text or binary_values is not None:
        rules.update(_symbol_text_angle_grid(before, after, left, right, binary=True, binary_values=binary_values))
    candidates, extents, origins = defaultdict(list), defaultdict(list), defaultdict(list)
    positions = set()
    length = ('number', 'shared length')
    for path in left.keys() & right.keys():
        old, new = left[path], right[path]
        if (binary_values is None and old != new and old[:2] == new[:2] == ('number', '')
                and (extent := _EXTENT.fullmatch(path))):
            position = (int(extent['component']), int(extent['part']), 'Part', 0, 0, extent['field'])
            extents[extent['symbol']].append((path, position))
            positions.add(position)
            continue
        if old == new or old[:2] != length or new[:2] != length or abs(old[2]) > _BINARY_COORDINATE_LIMIT:
            continue
        if (origin := _ORIGIN.fullmatch(path)) and (binary_values is None or path in binary_values):
            position = (int(origin['component']), int(origin['part']), 'Origin', 0, 0, origin['axis'])
            origins[origin['symbol']].append((path, position))
            positions.add(position)
            continue
        if binary_values is not None and path not in binary_values:
            continue
        match = _FIELD.fullmatch(path)
        if match is None or (position := _position(match)) is None:
            continue
        if match['field'] == 'PenWidth' and (old[2] <= 0 or new[2] <= 0):
            continue
        candidates[match['owner']].append((path, position))
        positions.add(position)
    pin_names = pin_names or {}
    for owner in pin_names:
        match = re.fullmatch(_MEMBER, owner)
        if match and match['pin']:
            candidates.setdefault(owner, [])
    if not positions and not candidates and not drawing_lines and not drawing_fonts:
        return rules

    if text and positions:
        if not data:
            return rules
        try:
            units, wire = _xml_symbol_fields(data, positions)
        except (ET.ParseError, KeyError, ValueError):
            return rules
        if units is None:
            return rules

        def display_projection(value):
            return units.to_shared(units.from_shared(value))

        project = display_projection
    else:
        units, wire = None, {}
        project = _wire_grid

    if binary_values is None:
        point_projection = project
    else:
        def point_projection(value):
            return project(_wire_grid(value))

    binary_grid = not text or binary_values is not None
    coordinate_rule = _ELI_COORDINATE if binary_grid else _ELIXML_COORDINATE
    stroke_rule = _ELI_STROKE if binary_grid else _ELIXML_STROKE
    binary_frames, xml_frames = {}, {}
    for owner, fields in candidates.items():
        first, last = (document.select(owner) for document in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        a, b = first[0], last[0]
        if (not a['Enabled'] or left.get(owner+'/Group') != right.get(owner+'/Group')
                or any(a.get(key) != b.get(key) for key in ('Type', 'Enabled', 'Locked'))
                or a.parent.child_count(a.kind) != b.parent.child_count(b.kind)):
            continue
        old_part, new_part = (row.parent.parent for row in (a, b))
        if (old_part['PartName'] != new_part['PartName'] or old_part['PartType'] != new_part['PartType']
                or old_part.parent.parent['Name'] != new_part.parent.parent['Name']):
            continue
        text_drawing = False
        if a.kind == 'Pin':
            pad = owner+'/Pad'
            if (any(a.get(key) != b.get(key) for key in _PIN_FIELDS)
                    or (rules.get(pad) != UNAVAILABLE_PAD_KEY
                        and (left.get(pad) != right.get(pad) or not _same_pin_target(a, b)))):
                continue
            old_name, new_name = a['Name'], b['Name']
            if old_name != new_name:
                rule = pin_names.get(owner)
                path = owner+'/Name'
                if (left.get(path) != ('text', '', old_name) or right.get(path) != ('text', '', new_name)
                        or not _projected_pin_name(old_name, new_name, rule)):
                    continue
                rules[path] = rule
            old_points, new_points = (a,), (b,)
        else:
            old_points, new_points = (row.select('Points_New/pt') for row in (a, b))
            text_drawing = a['Type'] == 10
            if text_drawing:
                first_lines, last_lines = ([row['Text'] for row in shape.select('TextLine/pt')] for shape in (a, b))
                if (first_lines != last_lines
                        or any(a.get(key) != b.get(key) and owner+'/'+key not in rules for key in _TEXT_FIELDS)):
                    continue
            elif a['Type'] not in range(10):
                continue
            if not _distinct_symbol_points(old_points, new_points):
                continue
        if not fields or not old_points:
                continue
        positions_agree = _projected_points(old_points, new_points, point_projection)
        same_frame = all(new_part[field] == point_projection(old_part[field]) for field in ('Origin_X', 'Origin_Y'))
        xml_frame = None
        centered = False
        if not (same_frame and positions_agree):
            if not text:
                centered = _binary_symbol_points_follow_frame(old_part, new_part, old_points, new_points, binary_frames)
            elif not binary_grid:
                frame = _elixml_symbol_frame(old_part, units, xml_frames)
                if _elixml_symbol_points_follow_frame(old_part, new_part, old_points, new_points, frame, project):
                    xml_frame = frame
                    centered = True
        if a.kind != 'Pin' and not (positions_agree or centered):
            continue
        for path, position in fields:
            stroke = position[-1] == 'LineWidth'
            relative = position[-1] in _PIN_LENGTH_FIELDS.values()
            if text_drawing and stroke:
                continue
            written = left[path][2] if binary_values is None else binary_values[path]
            if stroke or relative:
                if project(written) != right[path][2]:
                    continue
            elif not (centered or (same_frame and positions_agree and project(written) == right[path][2])):
                continue
            if text:
                axis = position[-1]
                sign = _xml_symbol_axis_sign(axis)
                if xml_frame is not None and not (stroke or relative):
                    written -= xml_frame[axis][0]
                if wire.get(position) != sign * units.from_shared(written):
                    continue
            if relative:
                rules[path] = _ELI_PIN_LENGTH if binary_grid else ELIXML_PIN_DISPLAY_UNITS
            elif xml_frame is not None and not stroke:
                rules[path] = _ELIXML_CENTERED_COORDINATE
            else:
                rules[path] = stroke_rule if stroke else coordinate_rule
    for owner, fields in origins.items():
        old, saved = (doc.one(owner) for doc in (before, after))
        if (old.parent.parent['Name'] != saved.parent.parent['Name']
                or any(old[key] != saved[key] for key in ('PartName', 'PartType', 'Type'))):
            continue
        if not text:
            expected = _diptrace_native._standalone_binary_symbol_origin(old)
            for path, position in fields:
                if expected[position[-1] == 'Y'] == right[path][2]:
                    rules[path] = _ELI_COORDINATE
            continue
        for path, position in fields:
            written = left[path][2] if binary_values is None else binary_values[path]
            reopened = right[path][2]
            axis = position[-1]
            sign = _xml_symbol_axis_sign(axis)
            if (wire.get(position) == sign*units.from_shared(written) and project(written) == reopened
                    and project(reopened) == reopened):
                rules[path] = coordinate_rule
            elif not binary_grid:
                frame = _elixml_symbol_frame(old, units, xml_frames)
                if (_elixml_symbol_points_follow_frame(old, saved, (), (), frame, project)
                        and wire.get(position) == sign*units.from_shared(written-frame[axis][0])):
                    rules[path] = _ELIXML_CENTERED_COORDINATE
    if drawing_lines or drawing_fonts:
        rules.update(standalone_xml_drawing_omissions(before, after, left, right, drawing_lines, rules,
                                                      symbol=True, font_owners=drawing_fonts))
    if extents:
        rules.update(_component_symbol_extents(before, after, left, right, extents, wire, units, rules,
                                               destination=destination))
    return rules


def _component_symbol_extents(before, after, left, right, extents, wire, units, accounted, *, destination,
                              reference_print=False):
    blocked = set()
    for path in (left.keys() | right.keys()) - accounted.keys():
        member = re.match(_MEMBER, path)
        if member is None or member['symbol'] not in extents or left.get(path) == right.get(path):
            continue
        if member['shape'] and path[member.end():] in ('/FontName', '/FontColor'):
            old, saved = (doc.select(member['owner']) for doc in (before, after))
            # A stored geometric font setting is independent of the body bounds.
            if len(old) == len(saved) == 1 and old[0]['Type'] == saved[0]['Type'] != 10:
                continue
        blocked.add(member['symbol'])
    rules = {}
    for owner in extents.keys() - blocked:
        old, saved = (doc.one(owner) for doc in (before, after))
        if (old.parent.parent['Name'] != saved.parent.parent['Name']
                or any(old[key] != saved[key] for key in ('PartName', 'PartType', 'Type'))):
            continue
        bounds = tuple(symbol_bounds(part) for part in (old, saved))
        if None in bounds:
            continue
        for path, position in extents[owner]:
            field = path.rsplit('/', 1)[1]
            a, b = (getattr(body, field.lower()) for body in bounds)
            if a <= 0 or (a, b) != (left[path][2], right[path][2]):
                continue
            if destination == 'asc':
                try:
                    printed = wire.one(owner.replace('/Parts[1]/Part[', '/Part[', 1))
                    token = _asc_named_number(printed, field)[0]
                    if (_asc_symbol_print_matches(token, a, reference_print=True) if reference_print
                            else token == Fraction(str(_wire_grid(b)))):
                        rules[path] = _ASC_EXTENT
                except (IndexError, LookupError, TypeError, ValueError):
                    continue
            elif units is None:
                rules[path] = _ELI_EXTENT
            elif wire.get(position) == units.from_shared(a):
                rules[path] = _ELIXML_EXTENT
    return rules


def reference_symbol_extent_bounds(reference, generated, source, left, right):
    """Measure the two decoded bodies and the body that supplied the XML extent."""
    if source is None:
        return {}
    owners = {match['symbol'] for path in left.keys() & right.keys()
              if left[path] != right[path] and (match := _EXTENT.fullmatch(path))}
    result = {}
    for owner in sorted(owners):
        try:
            measured = tuple(symbol_bounds(document.one(owner)) for document in (reference, generated, source))
        except (ValueError, LookupError):
            continue
        if None not in measured:
            result[owner] = measured
    return result


def _elixml_reserved_pin_rows(first, last, written, units):
    earlier, saved = (entry.select('Parts/Part') for entry in (first, last))
    raw = written.children('Part')
    if not len(earlier) == len(saved) == len(raw):
        return ()
    rows = []
    frames = {}
    for old_part, new_part, part in zip(earlier, saved, raw, strict=True):
        if (any(old_part[field] != new_part[field] for field in ('PartName', 'PartType', 'Type'))
                or (part.scalar('PartName', '') or '') != old_part['PartName']):
            return ()
        pins = [pin for pin in old_part.select('Pins/Pin') if pin['Enabled']]
        reopened = new_part.select('Pins/Pin')
        wire = part.select('Pins/Pin')
        frame = _elixml_symbol_frame(old_part, units, frames)
        if (len(wire) != len(pins) or not _elixml_symbol_points_follow_frame(
                old_part, new_part, pins, reopened, frame, lambda value: units.to_shared(units.from_shared(value)))):
            return ()
        for old, new, pin in zip(pins, reopened, wire, strict=True):
            if (not new['Enabled'] or any(old[field] != new[field] for field in ('Name', 'Type', *_PIN_FIELDS))
                    or (pin.scalar('Name', ''), pin.scalar('PadNumber', '')) != (old['Name'], old['StringNumber'])
                    or not all(_number_equals(_xml_key(pin, axis), sign*units.from_shared(old[axis]-frame[axis][0]))
                               for axis, sign in (('X', 1), ('Y', -1)))):
                return ()
            rows.append((old, new, _xml_key(pin, 'PadId')))
    return rows


def _elixml_unavailable_pin_keys(before, after, owners, load_wire):
    """Verify a warned key change outside the written footprint's live positions."""
    if not owners or load_wire is None or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    components = {match['symbol'].split('/Parts[1]/', 1)[0] for owner in owners
                  if (match := re.fullmatch(_MEMBER, owner)) is not None and match['pin'] is not None}
    if not components:
        return {}
    try:
        document = load_wire()
        units = LengthUnits(document.metadata['units'])
    except (KeyError, ValueError):
        return {}
    footprints = _standalone_xml_patterns(document)
    rules = {}
    for owner in sorted(components):
        pattern = footprints.get(owner+'/Pattern[1]')
        if pattern is None:
            continue
        earlier, saved = (doc.select(owner) for doc in (before, after))
        if len(earlier) != 1 or len(saved) != 1:
            continue
        first, last = earlier[0], saved[0]
        old_pattern, new_pattern = (doc.child('Pattern') for doc in (first, last))
        written = document.one(owner)
        if (not first['Name'] == last['Name'] == written.one('Part[1]').scalar('Name', '')
                or old_pattern is None or new_pattern is None or any(
                    not old_pattern[field] == new_pattern[field] == pattern.scalar(field, '')
                    for field in ('Name', 'Name_Unique'))):
            continue
        old_pads, new_pads = (native.select('Pads/Pad') for native in (old_pattern, new_pattern))
        wire = pattern.select('Pads/Pad')
        live = tuple(_xml_key(pad, 'Id') for pad in wire)
        if (any(type(key) is not int for key in live) or live != tuple(range(1, len(live)+1))
                or tuple(pad.get('Id') for pad in new_pads) != live
                or len(old_pads) != len(live) or any(
                    (old['StringNumber'], old['Name']) != (new['StringNumber'], new['Name'])
                    or (raw.scalar('Number', ''), raw.scalar('Note', '')) != (new['StringNumber'], new['Name'])
                    for old, new, raw in zip(old_pads, new_pads, wire, strict=True))):
            continue
        before_keys, written_keys = defaultdict(set), defaultdict(set)
        candidates = []
        for old, new, key in _elixml_reserved_pin_rows(first, last, written, units):
            original, saved = unavailable_pin_key(old), unavailable_pin_key(new)
            before_keys[original].add((saved, key))
            written_keys[key].add((original, saved))
            if old.path in owners and original in live and saved is not None and saved > len(live) and key == saved:
                candidates.append((old, new, original, saved))
        for old, new, original, saved in candidates:
            if before_keys[original] == {(saved, saved)} and written_keys[saved] == {(original, saved)}:
                for field in _PIN_PAD_FIELDS:
                    if field == 'Pad' or (old.get(field), new.get(field)) == (original, saved):
                        rules[new.path+'/'+field] = UNAVAILABLE_PAD_KEY
    return rules


def component_symbol_projection(before, after, left, right, data, owners, destination, *, pin_names=None,
                                drawing_lines=(), drawing_fonts=(), unavailable_pins=(), load_wire=None):
    """Check surviving symbols after reported member and drawing-text omissions."""
    aligned_paths = {}
    projected = disabled_library_projection(before, owners, _STANDALONE_SYMBOL_MEMBER, source_paths=aligned_paths)
    if projected is None:
        pin_key_rules = _elixml_unavailable_pin_keys(before, after, unavailable_pins, load_wire)
        geometry = component_symbol_geometry(before, after, left, right, data, destination, pin_names=pin_names,
                                             drawing_lines=drawing_lines, drawing_fonts=drawing_fonts,
                                             pin_key_rules=pin_key_rules)
        return geometry, {}, {}

    omitted = before._comparison_delta(projected)
    aligned = projected._comparison_delta(after)
    projected_paths = {original: saved for saved, original in aligned_paths.items()}
    names = {projected_paths.get(owner, owner): rule for owner, rule in (pin_names or {}).items() if owner not in owners}
    line_owners = {projected_paths.get(owner, owner) for owner in drawing_lines if owner not in owners}
    font_owners = {projected_paths.get(owner, owner) for owner in drawing_fonts if owner not in owners}
    pin_key_rules = _elixml_unavailable_pin_keys(projected, after,
        {projected_paths.get(owner, owner) for owner in unavailable_pins if owner not in owners}, load_wire)
    geometry = component_symbol_geometry(projected, after, *aligned, data, destination, pin_names=names,
                                         drawing_lines=line_owners, drawing_fonts=font_owners,
                                         pin_key_rules=pin_key_rules)
    compound = _ELI_COMPACTED_GRID if destination == 'eli' else _ELIXML_COMPACTED_UNITS
    rules, exposed = compare_omitted_members(left, right, omitted, aligned, geometry,
                                             omission_rule=_COMPONENT_SYMBOL_PROJECTION,
                                             compound_rule=compound)
    for path in aligned[0].keys() | aligned[1].keys():
        member = re.match(_MEMBER, path)
        if member is None or member['owner'] not in aligned_paths:
            continue
        if destination == 'elixml' and (member['pin'] is None or path[member.end()+1:] not in _PIN_PAD_FIELDS):
            continue
        # A compacted ordinal can describe a different member in the input.
        exposed[path] = aligned[0].get(path), aligned[1].get(path)
        if path in geometry:
            rules[path] = UNAVAILABLE_PAD_KEY if geometry[path] == UNAVAILABLE_PAD_KEY else compound
        else:
            rules.pop(path, None)
    for path in geometry.keys() & rules.keys():
        if (geometry[path] in (NON_TEXT_DRAWING_CONTENT, COMPONENT_ELIXML_GEOMETRIC_FONT)
                and rules[path] == _ELIXML_COMPACTED_UNITS):
            # Report the value on the surviving drawing before compaction.
            exposed[path] = aligned[0].get(path), aligned[1].get(path)
            rules[path] = geometry[path]
    source_paths = {}
    for path in exposed:
        if member := re.match(_MEMBER, path):
            owner = member['owner']
            source_paths[path] = aligned_paths.get(owner, owner) + path[member.end():]
    return rules, exposed, source_paths


def component_symbol_xml_grid_projection(before, after, model_rules):
    """Verify returning XML attributes for model fields with a proven binary projection."""
    units = _xml_display_units(before, after)
    if not model_rules or units is None:
        return {}
    original_units, output_units = units
    positions = []
    scopes = set()
    part_path = '/Library/Components/Component/Part'
    for path, rule in model_rules.items():
        if origin := _ORIGIN.fullmatch(path):
            owner = origin['symbol'].replace('/Parts[1]/Part[', '/Part[', 1) + '/Origin[1]'
            positions.append((owner, 0, origin['axis'], rule))
            scopes.add(part_path+'/Origin')
            continue
        match = _FIELD.fullmatch(path)
        if match is None or (position := _position(match)) is None:
            continue
        component, part, kind, member, point, field = position
        collection = 'Pins' if kind == 'Pin' else 'Shapes'
        owner = f'/Library[1]/Components[1]/Component[{component}]/Part[{part}]/{collection}[1]/{kind}[{member}]'
        positions.append((owner, point, field, rule))
        scopes.add(part_path+f'/{collection}/{kind}')

    wanted = {owner for owner, _, _, _ in positions}
    old_members, new_members = ({node.path: node for scope in scopes
                                 for node in document.select(scope) if node.path in wanted}
                                for document in (before, after))
    rules = {}
    for owner, point, field, rule in positions:
        a, b = old_members.get(owner), new_members.get(owner)
        if a is None or b is None:
            continue
        if any(_xml_key(a, key) != _xml_key(b, key) for key in ('Type', 'Group', 'Id', 'Locked', 'PadId', 'Orientation')):
            continue
        if point:
            old_points, new_points = (shape.child('Points') for shape in (a, b))
            if old_points is None or new_points is None:
                continue
            first, last = old_points.children(), new_points.children()
            if len(first) != len(last) or point > len(first):
                continue
            a, b = first[point-1], last[point-1]
            if a.kind not in ('Item', 'Point') or a.path != b.path:
                continue
        old, new = (_xml_attribute(row, field) for row in (a, b))
        if old is None or new is None or len(old.values) != 1 or len(new.values) != 1:
            continue
        initial, saved = old.values[0], new.values[0]
        if initial == saved or any(type(value) not in (int, float, Decimal) for value in (initial, saved)):
            continue
        if field == 'Angle':
            if (rule == _TEXT_ANGLE_GRID and _xml_key(a, 'Type') == 'Text'
                    and abs(initial) <= _BINARY_COORDINATE_LIMIT and saved == Decimal(str(_binary_degree_angle(initial)))):
                rules[new.path+'/@0'] = rule
            continue
        internal = original_units.to_shared(initial)
        if abs(internal) <= _BINARY_COORDINATE_LIMIT and float(saved) == output_units.from_shared(_wire_grid(internal)):
            rules[new.path+'/@0'] = rule
    return rules


def repeated_elixml_symbol_grid(binary, actual, data, left, right, binary_rules, reopened_changes, *, verified=()):
    """Follow proved ELI changes through each reopened ELIXML symbol."""
    returned = component_symbol_geometry(binary, actual, *reopened_changes, data, 'elixml')
    rules = binary_return_rules(left, right, binary_rules, reopened_changes, returned, _SYMBOL_PART.match)
    first, last = reopened_changes
    # A size can remain exact through ELI and change only on the next XML readback.
    extents = {path for path, rule in returned.items() if rule == _ELIXML_EXTENT
               and first[path] == left.get(path) and last[path] == right.get(path)}
    if extents:
        accounted = set(verified) | rules.keys() | extents
        blocked = {owner[0] for path in (left.keys() | right.keys()) - accounted
                   if left.get(path) != right.get(path) and (owner := _SYMBOL_PART.match(path))}
        rules.update((path, _ELIXML_EXTENT) for path in extents if _SYMBOL_PART.match(path)[0] not in blocked)
    return rules


def reference_symbol_text_angle_print(before, after, left, right, input_delta, *, source, saved):
    profile = before.metadata.get('source_version')
    if profile not in ('4.3.0.5', '5.3.5.1') or profile != after.metadata.get('source_version'):
        return {}, {}
    source_facts, output_facts = input_delta
    model, wire = {}, {}
    for path in left:
        if not path.endswith('/TextAngle') or not (match := _TEXT_ANGLE.fullmatch(path)) or not match['shape']:
            continue
        owner = match['owner']
        if not _paired_text_drawing(source, saved, owner, source_facts, output_facts):
            continue
        expected, actual = left[path], right.get(path, ())
        if expected == actual or expected[:2] != ('number', 'radians') or actual[:2] != expected[:2]:
            continue
        if source.one(owner)['TextAngle'] != actual[2]:
            continue
        xml_path = owner.replace('/Parts[1]/Part[', '/Part[', 1)
        shapes = tuple(tree.select(xml_path) for tree in (before, after))
        if not all(len(rows) == 1 for rows in shapes):
            continue
        a, b = (row[0] for row in shapes)
        if (_xml_key(a, 'Type') != 'Text' or
                any(_xml_key(a, key) != _xml_key(b, key) for key in ('Type', 'Group', 'Id', 'Locked'))):
            continue
        lines = [tuple(row.values for collection, item in (('Lines', 'Item'), ('TextLines', 'TextLine'))
                       for row in _xml_records(shape, collection, item)) for shape in (a, b)]
        if lines[0] != lines[1]:
            continue
        old, new = (_xml_attribute(row, 'Angle') for row in (a, b))
        if (old is not None and new is not None and _xml_measured_rounding(old, new, 6, include_zero=True)
                and float(old.values[0]) == expected[2] and float(new.values[0]) == actual[2]):
            model[path] = _ELIXML_TEXT_ANGLE_PRINT
            wire[_xml_wire_pair(old.path+'/@0', new.path+'/@0')] = _ELIXML_TEXT_ANGLE_PRINT
    return model, wire


def _reference_symbol_points(old, new, source, saved, left, right, input_delta, *, truncated_name=None):
    origins = tuple(part.child('Origin') for part in (old, new))
    if None in origins:
        return None
    rows = [(*origins, source, saved, 'Origin_')]
    authored, output = input_delta
    for collection, kind in (('Pins', 'Pin'), ('Shapes', 'Shape')):
        a, b = (_xml_records(part, collection, kind) for part in (old, new))
        first, last = (part.select(f'{collection}/{kind}') for part in (source, saved))
        if not len(a) == len(b) == len(first) == len(last):
            return None
        keys = ('Enabled', 'Type', 'Group', 'Locked')
        if kind == 'Pin':
            keys += (*_PIN_FIELDS, 'Pad')
        for u, v, p, q in zip(a, b, first, last, strict=True):
            if (not p['Enabled'] or p.path != q.path or any(
                    facts.get(q.path+'/'+key) != other.get(q.path+'/'+key)
                    for facts, other in ((left, right), (authored, output)) for key in keys)):
                return None
            if kind == 'Pin':
                name = q.path+'/Name'
                if left.get(name) != right.get(name):
                    return None
                if p['Name'] != q['Name'] and (truncated_name is None or not truncated_name(p.path)
                        or not _projected_pin_name(p['Name'], q['Name'], PIN_NAME_TERMINATOR)
                        or any(row.scalar('Name', '') != q['Name'] for row in (u, v))):
                    return None
                rows.append((u, v, p, q, ''))
                continue
            if tuple(row.values for row in _xml_records(u, 'Lines', 'Item')) != tuple(
                    row.values for row in _xml_records(v, 'Lines', 'Item')):
                return None
            points = (u.child('Points'), v.child('Points'))
            a_points, b_points = (point.children() if point is not None else () for point in points)
            p_points, q_points = (drawing.select('Points_New/pt') for drawing in (p, q))
            if not len(a_points) == len(b_points) == len(p_points) == len(q_points):
                return None
            for h, j, vertex, reopened in zip(a_points, b_points, p_points, q_points, strict=True):
                if h.kind not in ('Item', 'Point') or h.kind != j.kind:
                    return None
                rows.append((h, j, vertex, reopened, ''))
    return rows


def _reference_symbol_axis(rows, axis, center, left, right, units):
    sign = -1 if axis == 'Y' else 1
    wires = ({}, {})
    values = ({}, {})
    model, syntax = {}, {}
    for old, new, source, saved, prefix in rows:
        a, b = (_xml_attribute(row, axis) for row in (old, new))
        if (a is None or b is None or any(row.arguments[0].kind != 'number' or row.arguments[0].unit
                                        for row in (a, b))):
            return None
        field = prefix+axis
        key = saved.path+'/'+field
        if (float(b.values[0]) != sign*units.from_shared(source[field]-center)
                or (a.values != b.values and not _xml_measured_rounding(a, b, 6, include_zero=True))):
            return None
        expected = left.get(key, ('number', 'shared length', saved[field]))
        actual = right.get(key, expected)
        if expected[:2] != ('number', 'shared length') or actual != ('number', 'shared length', saved[field]):
            return None
        for wire, decoded, token, fact in zip(wires, values, (a, b), (expected, actual), strict=True):
            wire[key] = sign*units.to_shared(token.values[0])
            decoded[key] = fact[2]
        if expected != actual:
            model[key] = _ELIXML_REFERENCE_FRAME
        if a.values != b.values:
            syntax[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = _ELIXML_REFERENCE_FRAME
    if all(shared_decode_shift(wire, decoded) for wire, decoded in zip(wires, values, strict=True)):
        return model, syntax
    return None


def reference_symbol_print_frame(before, after, left, right, input_delta, *, source, saved, covered=(),
                                 truncated_name=None):
    """Verify a symbol recentered after six-decimal inch printing."""
    if not hasattr(source, 'select') or any(
            (tree.metadata.get('source_version'), tree.metadata.get('units')) != ('4.3.0.5', 'inch')
            for tree in (before, after)):
        return {}, {}
    candidates = {match['symbol'] for path in left.keys() & right.keys()
                  if path not in covered and left[path] != right[path]
                  and (match := _FIELD.fullmatch(path)) and match['field'] in _AXES}
    if not candidates:
        return {}, {}
    units = LengthUnits('inch')
    model, syntax = {}, {}
    for path in candidates:
        xml_path = path.replace('/Parts[1]/Part[', '/Part[')
        parts = (before.select(xml_path), after.select(xml_path), source.select(path), saved.select(path))
        if any(len(part) != 1 for part in parts):
            continue
        old, new, original, reopened = (part[0] for part in parts)
        if (old.scalar('PartName') != new.scalar('PartName')
                or any(_xml_key(old, key) != _xml_key(new, key) for key in ('PartType', 'Type'))
                or original.parent.parent['Name'] != reopened.parent.parent['Name']
                or any(original[key] != reopened[key] or left.get(path+'/'+key) != right.get(path+'/'+key)
                       for key in ('PartName', 'PartType'))):
            continue
        rows = _reference_symbol_points(old, new, original, reopened, left, right, input_delta,
                                        truncated_name=truncated_name)
        bounds = symbol_bounds(original)
        if rows is None or len(rows) < 2 or bounds is None:
            continue
        axes = [_reference_symbol_axis(rows, axis, center, left, right, units)
                for axis, center in zip(_AXES, bounds.center, strict=True)]
        if any(result is None for result in axes):
            continue
        for modeled, printed in axes:
            model.update(modeled)
            syntax.update(printed)
        for a, b, authored, saved_pin, _ in rows:
            if (authored.kind == 'Pin' and elixml_unassigned_pad_spelling(a, b)
                    and authored.get('Pad') is None and saved_pin.get('Pad') is None):
                first, last = (_xml_attribute(pin, 'PadId') for pin in (a, b))
                syntax[_xml_wire_pair(first.path+'/@0', last.path+'/@0')] = ELIXML_UNASSIGNED_PAD_RULE
        for extent in ('Width', 'Height'):
            a, b = (_xml_attribute(row, extent) for row in (old, new))
            if (a is None or b is None or float(b.values[0]) != units.from_shared(original[extent])
                    or (a.values != b.values and not _xml_measured_rounding(a, b, 6))):
                continue
            if a.values != b.values:
                syntax[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = _ELIXML_REFERENCE_FRAME
            key = path+'/'+extent
            if (key in left and key in right and left[key][:2] == ('number', '')
                    and right[key] == ('number', '', reopened[extent])):
                model[key] = _ELIXML_REFERENCE_FRAME
    return model, syntax
