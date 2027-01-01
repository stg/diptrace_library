"""Verify standalone XML drawings retained from the authored footprint."""

from collections import defaultdict
from dataclasses import dataclass

from diptracelib import _diptrace_native
from diptracelib.common.source_tree import SourceElement

from .acceptance import (
    _MEASURED_FOOTPRINT_XML_PROFILES, _STANDALONE_XML_INCH_PRECISION,
    _exact_xml_length, _initial_xml_centered_axis, _standalone_xml_patterns, _xml_attribute, _xml_dimension_object_users,
    _xml_contents, _xml_display_units, _xml_key, _xml_local_selector_changes, _xml_measured_rounding, _xml_records,
    _xml_wire_pair,
)
from .asc_frames import shared_decode_shift


RETAINED_INACTIVE_DRAWING = 'standalone-xml-retained-inactive-drawing'
_PATTERN_IDENTITY = ('Name', 'Name_Unique', 'Type', 'PatternOrientation')
_DRAWING_IDENTITY = ('Type', 'Layer', 'Locked', 'AllLayers')


@dataclass(frozen=True, slots=True)
class RetainedDrawings:
    owners: tuple
    before: SourceElement
    after: SourceElement
    order: tuple
    first_retained: int
    wire_rules: dict
    model_rules: dict


def _wire_vertices(raw):
    points = raw.child('Points')
    if points is None or points.arguments:
        return ()
    rows = points.children()
    if len(points.items) == len(rows) and all(row.kind in ('Item', 'Point') and len(row.items) == 2 for row in rows):
        return rows
    return ()


def _saved_vertices(source, saved, raw, original, reopened, fields, units, center):
    if (any(original[name] != reopened[name] for name in _DRAWING_IDENTITY)
            or any(drawing.get(field) is not None for drawing in (original, reopened) for field in ('Group', 'Pad'))
            or any(drawing.select('TextLine/pt') for drawing in (original, reopened))):
        return False
    # The proof covers only the drawing attributes and the explicit point list.
    # A new field must be understood before accepting the whole inserted row.
    if any(node.kind not in ('Id', 'Type', 'Locked', 'Layer', 'LineWidth', 'AllLayers', 'Points') for node in raw.children()):
        return False
    width = original['Width']
    stroke = _xml_attribute(raw, 'LineWidth')
    if width == -1.:
        if reopened['Width'] != width or stroke is not None:
            return False
    elif not _exact_xml_length(stroke, width, reopened['Width'], units):
        return False
    a, b = (row.select('Points_New/pt') for row in (original, reopened))
    printed = _wire_vertices(raw)
    if not len(a) == len(b) == len(printed) or not any(point['X'] or point['Y'] for point in a):
        return False
    for axis, sign, offset in zip('XY', (1, -1), center, strict=True):
        origin = 'Origin'+axis
        values = {0: (source[origin], saved[origin])}
        tokens = {0: _xml_attribute(fields, axis)}
        for i, (first, last, node) in enumerate(zip(a, b, printed, strict=True), 1):
            values[i] = first[axis], last[axis]
            tokens[i] = _xml_attribute(node, axis)
        if not _initial_xml_centered_axis(values, tokens, units, sign, offset):
            return False
    return True


def retained_inactive_footprint_vertices(source, saved, definition, units):
    """Prove inactive geometry in a retained padless footprint declaration."""
    authored, reopened = (footprint.select('Shapes/Shape') for footprint in (source, saved))
    shapes = definition.child('Shapes')
    origin = definition.child('Origin')
    if shapes is None or origin is None or shapes.arguments:
        return None
    rows = shapes.children('Shape')
    if not authored or not len(authored) == len(reopened) == len(rows) == len(shapes.items):
        return None
    for index, (first, last, row) in enumerate(zip(authored, reopened, rows, strict=True), 1):
        if (first['Type'] != 0 or last['Type'] != 0 or _xml_key(row, 'Type') != 'None'
                or _xml_key(row, 'Id') != index or first.incoming() or last.incoming()
                or not _saved_vertices(source, saved, row, first, last, origin, units, (0., 0.))):
            return None
    return {point.path+'/'+axis for row in reopened for point in row.select('Points_New/pt') for axis in 'XY'}


def _live_drawing_precision(drawings, patterns, rows, origins, units, center):
    """Verify legacy rounding on a matched live drawing in its saved footprint frame."""
    earlier, saved, source = drawings
    old, new = rows
    rule = _STANDALONE_XML_INCH_PRECISION
    if (_xml_key(old, 'Type') == 'Text'
            or _xml_contents(old, ('Id', 'LineWidth'), omit_elements=('Points',))
            != _xml_contents(new, ('Id', 'LineWidth'), omit_elements=('Points',))):
        return {}, {}
    model, wire = {}, {}

    def retain(field, a, b, same_value):
        if a.values != b.values:
            wire[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = rule
        if not same_value:
            model[field] = rule

    a, b = (_xml_attribute(row, 'LineWidth') for row in rows)
    if (a is not None and b is not None and a.values != b.values and _xml_measured_rounding(a, b, 6)
            and earlier['Width'] == units.to_shared(a.values[0])
            and _exact_xml_length(b, source['Width'], saved['Width'], units)):
        retain(earlier.path+'/Width', a, b, earlier['Width'] == saved['Width'])

    printed, written = map(_wire_vertices, rows)
    points = tuple(drawing.select('Points_New/pt') for drawing in drawings)
    if not printed or any(len(side) != len(printed) for side in (written, *points)):
        return model, wire
    first, last, authored = patterns
    for axis, sign, offset in zip('XY', (1, -1), center, strict=True):
        origin = 'Origin'+axis
        before, after = ([_xml_attribute(row, axis) for row in (anchor, *vertices)]
                         for anchor, vertices in zip(origins, (printed, written), strict=True))
        if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
               for token in (*before, *after)):
            continue
        matches = [a.values == b.values or _xml_measured_rounding(a, b, 6, include_zero=True)
                   for a, b in zip(before, after, strict=True)]
        if not matches[0]:
            continue
        # A changed point remains visible. Verify the origin and the other
        # coordinates against one decode shift on each side.
        matched = [i for i, equal in enumerate(matches) if equal]
        a = (first[origin], *(pt[axis] for pt in points[0]))
        b = (last[origin], *(pt[axis] for pt in points[1]))
        c = (authored[origin], *(pt[axis] for pt in points[2]))
        if (not shared_decode_shift({i: sign*units.to_shared(before[i].values[0]) for i in matched},
                                    {i: a[i] for i in matched})
                or not _initial_xml_centered_axis({i: (c[i], b[i]) for i in matched},
                                                  {i: after[i] for i in matched}, units, sign, offset)):
            continue
        for i in matched[1:]:
            retain(points[0][i-1].path+'/'+axis, before[i], after[i], a[i] == b[i])
    return model, wire


def _verify_owner(owner, footprints, order, retained, references, units, *, attached, inch_precision):
    reference, actual, source = references
    patterns = [doc.select(owner) for doc in (reference, actual, source)]
    if any(len(rows) != 1 for rows in patterns):
        return None
    first, last, authored = (rows[0] for rows in patterns)
    if any(first[name] != last[name] or last[name] != authored[name] for name in _PATTERN_IDENTITY):
        return None
    old_shapes, new_shapes, authored_shapes = (row.select('Shapes/Shape') for row in (first, last, authored))
    earlier, saved = (_xml_records(row, 'Shapes', 'Shape') for row in footprints)
    if not (len(new_shapes) == len(authored_shapes) == len(saved) and len(old_shapes) == retained):
        return None
    origins = tuple(row.child('Origin') for row in footprints)
    if origins[1] is None:
        return None
    bounds = _diptrace_native._standalone_xml_footprint_bounds(authored, attached=attached)
    center = bounds.center if bounds is not None else (0., 0.)
    if not all(authored_shapes[index]['Type'] == new_shapes[index]['Type'] == 0
               and not new_shapes[index].incoming() and _saved_vertices(
                   authored, last, saved[index], authored_shapes[index], new_shapes[index], origins[1], units, center)
               for index in order[retained:]):
        return None
    model, wire = {}, {}
    for i, index in enumerate(order[:retained]):
        drawings = old_shapes[i], new_shapes[index], authored_shapes[index]
        if any(len({row[name] for row in drawings}) != 1 for name in _DRAWING_IDENTITY):
            return None
        if inch_precision and None not in origins:
            modeled, serialized = _live_drawing_precision(drawings, (first, last, authored),
                                                         (earlier[i], saved[index]), origins, units, center)
            model.update(modeled)
            wire.update(serialized)
    return model, wire


def retained_xml_drawings(before, after, reference, actual, source, candidates):
    """Match unchanged live drawing order and prove each extra drawing from source and saved coordinates."""
    if not candidates or source is None:
        return ()
    keys = ('source_format', 'source_version', 'units')
    profile = tuple(before.metadata.get(key) for key in keys)
    if (profile != tuple(after.metadata.get(key) for key in keys) or profile[0] not in ('elixml', 'libxml')
            or (units := _xml_display_units(before, after)) is None):
        return ()
    attached = profile[0] == 'elixml'
    inch_precision = (profile[1] in _MEASURED_FOOTPRINT_XML_PROFILES and profile[2] == 'inch'
                      and all(_xml_key(tree.one('/Library'), 'Units') == 'inch' for tree in (before, after)))
    old, new = map(_standalone_xml_patterns, (before, after))
    lookup = []
    for patterns in (old, new):
        users = defaultdict(set)
        for owner, row in patterns.items():
            users[row.path].add(owner)
        lookup.append(users)
    results, seen = [], set()
    for owner in sorted(candidates & old.keys() & new.keys()):
        first, last = old[owner], new[owner]
        pair = first.path, last.path
        if pair in seen or lookup[0][first.path] != lookup[1][last.path]:
            continue
        seen.add(pair)
        if (first.scalar('Name') != last.scalar('Name') or first.scalar('Name_Unique', '') != last.scalar('Name_Unique', '')
                or _xml_key(first, 'Type') != _xml_key(last, 'Type')):
            continue
        earlier, saved = (_xml_records(row, 'Shapes', 'Shape') for row in (first, last))
        if not earlier or len(earlier) >= len(saved):
            continue
        if any(len(table.items) != len(rows) for table, rows in ((first.child('Shapes'), earlier), (last.child('Shapes'), saved))):
            continue
        active = [i for i, row in enumerate(saved) if _xml_key(row, 'Type') != 'None']
        if len(active) != len(earlier) or any(_xml_key(row, 'Type') in (None, 'None') for row in earlier):
            continue
        order = tuple(active + [i for i, row in enumerate(saved) if _xml_key(row, 'Type') == 'None'])
        a, b = (tuple(_xml_key(row, 'Id') for row in rows) for rows in (earlier, saved))
        if (any(type(key) is not int or key <= 0 for key in (*a, *b)) or len(set(a)) != len(a)
                or b != tuple(range(1, len(b)+1))):
            continue
        old_users, new_users = (_xml_dimension_object_users(row, 'Shape') for row in (first, last))
        old_keys, new_keys = {key: i for i, key in enumerate(a)}, {b[j]: i for i, j in enumerate(active)}
        if (old_users.keys() != new_users.keys() or any(_xml_key(row, field) not in keys
                for users, keys in ((old_users, old_keys), (new_users, new_keys))
                for row, fields in users.values() for field in fields)):
            continue
        selectors = _xml_local_selector_changes(old_users, new_users, old_keys, new_keys,
                                                 rule=RETAINED_INACTIVE_DRAWING, pair_paths=True)
        if selectors is None:
            continue
        owners = tuple(sorted(lookup[0][first.path]))
        proofs = tuple(_verify_owner(key, (first, last), order, len(active), (reference, actual, source), units[1],
                                    attached=attached, inch_precision=inch_precision) for key in owners)
        if None in proofs:
            continue
        selectors.update({_xml_wire_pair(earlier[i].path+'/Id[1]/@0', saved[j].path+'/Id[1]/@0'): RETAINED_INACTIVE_DRAWING
                          for i, j in enumerate(active) if a[i] != b[j]})
        common_wire = set.intersection(*(set(wire.items()) for _, wire in proofs))
        selectors.update(common_wire)
        model = {path: rule for fields, _ in proofs for path, rule in fields.items()}
        results.append(RetainedDrawings(owners, first.child('Shapes'), last.child('Shapes'), order, len(active), selectors, model))
    return tuple(results)
