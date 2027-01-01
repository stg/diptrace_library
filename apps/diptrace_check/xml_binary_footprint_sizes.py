"""Recover a footprint envelope from the independent six-place inch prints."""

from itertools import product

from diptracelib import _diptrace_native

from .acceptance import (
    _binary_degree_angle, _number_equals, _standalone_pattern_identity, _standalone_pattern_identity_matches,
    _standalone_xml_consumers, _standalone_xml_patterns, _standalone_xml_projected_owners,
    _wire_grid, _xml_attribute, _xml_contour_vertices, _xml_display_units, _xml_key,
    _xml_pad_styles, _xml_records, _xml_wire_pair, paired_standalone_xml_patterns,
)
from .xml_binary_grid import (
    binary_axis_shifts, binary_footprint_matches_printed_positions, inch_print, printed_footprint_body, xml_number,
)


_SIZE_RULE = 'standalone-binary-measured-footprint-size'
_FIRST_SIZE_RULE = 'standalone-xml-first-measured-footprint-size'
_EMPTY_SIZE_RULE = 'standalone-xml-empty-footprint-extent'


def _local_length_matches(token, native, units, sign=1):
    if token is None:
        return native == 0
    value = xml_number(token)
    return (value is not None and sign*units.to_shared(float(value)) == native
            and inch_print(sign*units.from_shared(_wire_grid(native))) == value)


def _local_scalar_matches(token, native, project):
    if token is None:
        return native == 0
    value = xml_number(token)
    return value is not None and float(value) == native and inch_print(project(native)) == value


def _local_pad_matches(wire, pad, styles, units):
    style = styles.get(_xml_key(wire, 'Style'))
    stack = style.child('MainStack') if style is not None else None
    if stack is None or wire.scalar('Number', '') != pad.get('StringNumber'):
        return False
    side = _xml_key(style, 'Side') or 'Top'
    x_sign = -1 if (_xml_key(wire, 'Side') or side) != side else 1
    width, height = (_xml_attribute(stack, field) for field in ('Width', 'Height'))
    if pad['PadShape_New'] == 20 and height is None and pad['PadWidth_New'] == pad['PadHeight_New']:
        height = width
    fields = ((width, 'PadWidth_New', 1), (height, 'PadHeight_New', 1),
              (_xml_attribute(stack, 'XOff'), 'PadShape_X', x_sign), (_xml_attribute(stack, 'YOff'), 'PadShape_Y', -1))
    if not all(_local_length_matches(token, pad[field], units, sign) for token, field, sign in fields):
        return False
    if pad['PadShape_New'] == 20 and pad['SurfacePad'] and not _local_length_matches(_xml_attribute(style, 'Hole'), pad['PadHole'], units):
        return False
    if (not _local_scalar_matches(_xml_attribute(wire, 'Angle'), pad['PadAngle'], _binary_degree_angle)
            or not _local_scalar_matches(_xml_attribute(stack, 'Corner'), pad['PadCorner'], _wire_grid)):
        return False
    if pad['PadShape_New'] != 3:
        return True
    wire_points, native = _xml_contour_vertices(stack), pad.select('PadPoints_New/pt')
    return (wire_points is not None and len(wire_points) == len(native)
            and all(_local_length_matches(x, pt['X'], units, x_sign) and _local_length_matches(y, pt['Y'], units, -1)
                    for (x, y), pt in zip(wire_points, native, strict=True)))


def _source_size_candidates(wire, model, styles, units, measure, attached):
    pads, holes = (_xml_records(wire, name, kind) for name, kind in (('Pads', 'Pad'), ('Holes', 'Hole')))
    native_pads, native_holes = (model.select(path) for path in ('Pads/Pad', 'Holes/Hole'))
    if (len(pads) != len(native_pads) or len(holes) != len(native_holes)
            or not all(_local_pad_matches(a, b, styles, units) for a, b in zip(pads, native_pads, strict=True))
            or not all(_local_length_matches(_xml_attribute(a, 'Diam'), b['Diam'], units)
                       for a, b in zip(holes, native_holes, strict=True))):
        return ()
    positions = printed_footprint_body(wire, model)
    if positions is None:
        return ()
    printed, modeled = positions
    options = [binary_axis_shifts(printed[axis], modeled[axis], axis, units) for axis in 'XY']
    sizes = set()
    for shift in product(*options):
        body = measure(model, shift, attached=attached)
        if body is None:
            return ()
        sizes.add(tuple(inch_print(units.from_shared(getattr(body, field))) for field in ('width', 'height')))
    return sizes


def _empty_footprint_sizes(before, after, owners, models, units, checked):
    collections = ('Pads/Pad', 'Shapes/Shape', 'Holes/Hole')
    if any(pattern.select(path) for pattern in (before, after) for path in collections):
        return {}
    owned = [model.select(owner) for owner in sorted(owners) for model in models]
    if any(len(rows) != 1 for rows in owned):
        return {}
    patterns = [rows[0] for rows in owned]
    if any(pattern.select(path) for pattern in patterns for path in collections):
        return {}
    rules = {}
    for field in ('Width', 'Height'):
        values = {pattern[field] for pattern in patterns}
        old, new = (_xml_attribute(row, field) for row in (before, after))
        old_size, new_size = map(xml_number, (old, new))
        if len(values) != 1 or old_size is None or new_size is None or old_size == new_size:
            continue
        path = _xml_wire_pair(old.path+'/@0', new.path+'/@0')
        if path in checked:
            continue
        value, = values
        if (value > 0 and old_size == inch_print(units[0].from_shared(value))
                and _number_equals(new.values[0], units[1].from_shared(value))):
            rules[path] = _EMPTY_SIZE_RULE
    return rules


def standalone_xml_first_save_sizes(before, after, *, models, checked, declarations):
    """Verify legacy declared sizes through the first standalone XML save."""
    format = before.metadata.get('source_format')
    units = _xml_display_units(before, after)
    if (format not in ('elixml', 'libxml') or format != after.metadata.get('source_format')
            or units is None or units[0].units != 'inch' or before.metadata.get('source_version') != '4.3.0.5'):
        return {}
    measure = getattr(_diptrace_native, '_standalone_xml_projected_footprint_bounds', None)
    attached = format == 'elixml'
    old, new = map(_standalone_xml_patterns, (before, after))
    old_owners, new_owners = map(_standalone_xml_consumers, (old, new))
    pairs = (declarations.matches if declarations is not None
             else paired_standalone_xml_patterns(before, after, format, include_unnamed=True))
    styles = _xml_pad_styles(before, '/Library/Library' if attached else '/Library')
    rules = {}
    for a, b in pairs:
        name, unique = _standalone_pattern_identity(a)
        identity = name or '', unique
        if (not _standalone_pattern_identity_matches(identity, _standalone_pattern_identity(b),
                                                     allow_unnamed=not attached and declarations is None)
                or _xml_key(a, 'Type') != _xml_key(b, 'Type')):
            continue
        owners = new_owners.get(b.path, set())
        earlier = old_owners.get(a.path)
        if not earlier or (earlier != owners if declarations is None else not earlier.issubset(owners)):
            continue
        empty = _empty_footprint_sizes(a, b, owners, models, units, checked)
        for path, rule in empty.items():
            earlier_path = path if isinstance(path, str) else path[0]
            if earlier_path not in checked:
                rules[earlier_path] = rule
        pending = []
        for field in ('Width', 'Height'):
            first, final = (_xml_attribute(row, field) for row in (a, b))
            old_size, new_size = map(xml_number, (first, final))
            if old_size is not None and new_size is not None and old_size > 0 and old_size != new_size:
                # The comparison aligns a coalesced declaration to its source path.
                path = first.path+'/@0'
                if path not in checked and path not in rules:
                    pending.append((field, path, old_size, final))
        if not pending:
            continue
        names = tuple(sorted(owners))
        selected = [[model.select(owner) for owner in names] for model in models]
        if any(len(rows) != 1 for side in selected for rows in side):
            continue
        original, reopened = ([rows[0] for rows in side] for side in selected)
        if any((row['Name'], row['Name_Unique'] or '') != identity for row in (*original, *reopened)):
            continue
        source_bounds, saved_bounds = ([_diptrace_native._standalone_xml_footprint_bounds(row, attached=attached)
                                       for row in side] for side in (original, reopened))
        if any(box is None for box in (*source_bounds, *saved_bounds)):
            continue
        inferred = None
        for field, path, old_size, final in pending:
            axis = field.lower()
            if not all(_number_equals(final.values[0], units[1].from_shared(getattr(box, axis)))
                       for box in (*source_bounds, *saved_bounds)):
                continue
            # A header that already agrees with the loaded body on the source
            # print grid needs no reconstruction of geometry before printing.
            if all(inch_print(units[0].from_shared(getattr(box, axis))) == old_size for box in source_bounds):
                rules[path] = _FIRST_SIZE_RULE
                continue
            if measure is None:
                continue
            if inferred is None:
                inferred = [_source_size_candidates(old[owner], row, styles, units[0], measure, attached)
                            for owner, row in zip(names, original, strict=True)]
            if all({size[field == 'Height'] for size in candidates} == {old_size} for candidates in inferred):
                rules[path] = _FIRST_SIZE_RULE
    return rules


def standalone_binary_footprint_sizes(before, after, *, models, frames, grid, checked, attached, declarations):
    """Verify printed extents against measured bodies on both sides of a binary save."""
    measure = getattr(_diptrace_native, '_standalone_xml_projected_footprint_bounds', None)
    units = _xml_display_units(before, after)
    if units is None or units[0].units != 'inch' or before.metadata['source_version'] != '4.3.0.5':
        return {}
    old, new = map(_standalone_xml_patterns, (before, after))
    owner_sets = tuple(map(_standalone_xml_consumers, (old, new)))
    pairs = (declarations.matches if declarations is not None
             else paired_standalone_xml_patterns(before, after, 'elixml' if attached else 'libxml'))
    matches = {a.path: b.path for a, b in declarations.matches} if declarations is not None else {}
    source_frames, saved_frames = frames
    styles = _xml_pad_styles(before, '/Library/Library' if attached else '/Library')
    rules = {}
    for a, b in pairs:
        if not (owners := _standalone_xml_projected_owners(a, b, owner_sets, matches)):
            continue
        identity = _standalone_pattern_identity(a)
        if not identity[0] or identity != _standalone_pattern_identity(b) or _xml_key(a, 'Type') != _xml_key(b, 'Type'):
            continue
        rules.update(_empty_footprint_sizes(a, b, owners, models, units, checked))
        inferred = None
        reprints_source = None
        for index, field in enumerate(('Width', 'Height')):
            first, final = (_xml_attribute(row, field) for row in (a, b))
            old_size, new_size = map(xml_number, (first, final))
            if old_size is None or new_size is None or old_size <= 0:
                continue
            path = _xml_wire_pair(first.path+'/@0', final.path+'/@0')
            if path in checked or path in rules:
                continue
            keys = [owner+'/'+field for owner in owners]
            if not all(grid.get(key) == _SIZE_RULE and key in saved_frames and saved_frames[key][0] == identity
                       and _number_equals(final.values[0], units[1].from_shared(saved_frames[key][1])) for key in keys):
                continue
            if all(key in source_frames and source_frames[key][0] == identity
                   and inch_print(units[0].from_shared(source_frames[key][1])) == old_size for key in keys):
                rules[path] = _SIZE_RULE
                continue
            if measure is None:
                continue
            if inferred is None:
                inferred = [_source_size_candidates(a, models[0].one(owner), styles, units[0], measure, attached)
                            for owner in sorted(owners)]
            prints = [{size[index] for size in candidates} for candidates in inferred]
            if all(values == {old_size} for values in prints):
                rules[path] = _SIZE_RULE
            elif (all(old_size in values for values in prints)
                  and all(inch_print(units[0].from_shared(saved_frames[key][1])) == old_size for key in keys)):
                if reprints_source is None:
                    reprints_source = all(binary_footprint_matches_printed_positions(a, models[1].one(owner), units[0])
                                          for owner in owners)
                if reprints_source:
                    rules[path] = _SIZE_RULE
    return rules
