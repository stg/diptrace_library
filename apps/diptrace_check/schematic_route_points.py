"""Verify equivalent storage of schematic wire points and junctions."""
from decimal import Decimal
from fractions import Fraction
import math
import re

from diptracelib import Record
from diptracelib.common import xml
from diptracelib.common.measurements import LengthUnits, SHARED_PER_UNIT, UNIT_NAMES

from .acceptance import (
    ACTIVE_ROUTE_SELECTION, LEGACY_DCHXML_LENGTH_PLACES,
    _exact_xml_length, _number_equals, _wire_grid, _xml_attribute, _xml_contents, _xml_key, _xml_wire_pair,
    reference_xml_retained_length,
)


ROUTE_POINT_COMPACTION = 'schematic-text-coincident-route-point'
ROUTE_XML_TERMINAL_POINT = 'schematic-xml-coincident-route-tail'
ROUTE_XML_INTERIOR_POINT = 'schematic-xml-coincident-route-interior'
ROUTE_XML_SCALE = 'schematic-xml-route-coordinate-scale'
NET_CLASS_XML_SCALE = 'schematic-xml-net-class-length-units'
NET_CLASS_XML_PRINT = 'schematic-xml-net-class-length-precision'
ROUTE_OVERLAP = 'schematic-text-overlapping-junction'
ROUTE_STRAIGHT_HANDLES = 'schematic-text-straight-segment-handles'
ROUTE_RETAINED_SEGMENT = 'schematic-asc-retained-segment-handles'
ROUTE_ENTRY_HANDLE = 'schematic-text-corner-entry-handle'
ROUTE_CORNER_CONNECTOR = 'schematic-asc-coincident-corner-connector'
XML_FREE_ENDPOINT = 'schematic-xml-free-endpoint'
XML_FREE_BUS_SELECTORS = 'schematic-xml-free-bus-selectors'
XML_FREE_NET_SELECTORS = 'schematic-xml-free-net-selectors'
XML_REGION_OMISSION = 'schematic-xml-region-omission'
DCH_COINCIDENT_ROUTE_POINT = 'schematic-dch-coincident-route-point'
DCH_ROUTE_GRID = 'schematic-dch-route-coordinate-grid'
_ROUTE_OWNER = r'/Schematic\[1\]/(?:Nets\[1\]/Net|Buses\[1\]/Bus)\[\d+\]'
_WIRE = r'/Lines\[1\]/Line\[\d+\]'
_ROUTE_POINT_RECORD = re.compile(rf'({_ROUTE_OWNER}){_WIRE}/Points\[1\]/pt\[\d+\]/@record')
_WIRE_FIELD = re.compile(rf'(?P<wire>(?P<owner>{_ROUTE_OWNER}){_WIRE})/(?P<field>.+)')
_WIRE_COORDINATE = re.compile(r'Points\[1\]/pt\[\d+\]/[XY]')
_REGION_OWNER = re.compile(rf'(?P<wire>{_ROUTE_OWNER}{_WIRE})|'
                           r'(?P<direct>/Schematic\[1\]/(?:Buses\[1\]/Bus|PageConnectors\[1\]/PageConnector)\[\d+\])')
_LENGTH = ('number', 'shared length')
_CLASS_SCOPE = '/Schematic/NetClasses/NetClass'
_NET_SCOPE = '/Schematic/Nets/Net'
_INHERITED_CLASS_LENGTHS = ('Width', 'Clearance')
_DIFFERENTIAL_LENGTHS = ('DifClearance', 'MaxUncoupledLength', 'Tolerance', 'Phase', 'Phase_ErrorLength')


def schematic_xml_net_class_lengths(before, after, left, right, load_wire):
    """Verify the saved class measurements and the same values inherited by its nets."""
    candidates = {path for path, fact in left.items()
                  if path.startswith(('/Schematic[1]/Nets[1]/', '/Schematic[1]/NetClasses[1]/'))
                  and path.endswith(('/Width', '/Clearance')) and path in right and fact != right[path]}
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    syntax = load_wire()
    display = syntax.metadata.get('units')
    if display not in UNIT_NAMES:
        return {}
    units = LengthUnits(display)
    old_classes, new_classes = (doc.select(_CLASS_SCOPE) for doc in (before, after))
    raw_classes = syntax.select('/Source'+_CLASS_SCOPE)
    if not len(old_classes) == len(new_classes) == len(raw_classes):
        return {}

    verified, rules = {}, {}
    for first, last, raw in zip(old_classes, new_classes, raw_classes, strict=True):
        if (first.path != last.path or any(first.get(key) != last.get(key) for key in ('Name', 'Type', 'UpdateId'))
                or (_xml_key(raw, 'Id'), _xml_key(raw, 'UpdateId'), raw.scalar('Name'))
                != (last.ordinal, last['UpdateId'], last['Name'])):
            continue
        fields = {}
        for field in _INHERITED_CLASS_LENGTHS:
            start, end = first[field], last[field]
            if start >= 0. and end >= 0. and _exact_xml_length(_xml_attribute(raw, field), start, end, units):
                fields[field] = start, end
                if (path := last.path+'/'+field) in candidates:
                    rules[path] = NET_CLASS_XML_SCALE
        if fields:
            verified[last.path] = fields

    old_nets, new_nets = (doc.select(_NET_SCOPE) for doc in (before, after))
    raw_nets = syntax.select('/Source'+_NET_SCOPE)
    if not len(old_nets) == len(new_nets) == len(raw_nets):
        return rules
    for first, last, raw in zip(old_nets, new_nets, raw_nets, strict=True):
        original, saved = (net.target('Class') for net in (first, last))
        if (original is None or saved is None or original.path != saved.path or saved.path not in verified
                or first.path != last.path or first['Name'] != last['Name'] or first['Enabled'] != last['Enabled']
                or (_xml_key(raw, 'Id'), _xml_key(raw, 'NetClass'), raw.scalar('Name'))
                != (last.ordinal, saved.ordinal, last['Name'])):
            continue
        for field, pair in verified[saved.path].items():
            if (path := last.path+'/'+field) in candidates and (first[field], last[field]) == pair:
                rules[path] = NET_CLASS_XML_SCALE
    return rules


def reference_schematic_net_class_print(before, after, left, right, input_delta, *, original, actual):
    """Verify legacy class measurements and the nets that still inherit them."""
    display = before.metadata.get('units')
    places = LEGACY_DCHXML_LENGTH_PLACES.get(display)
    if (places is None or any((doc.metadata.get('source_version'), doc.metadata.get('units')) != ('4.3.0.5', display)
                              for doc in (before, after))
            or input_delta is None or not any(path.startswith('/Schematic[1]/NetClasses[1]/') for path in left)
            or not all(hasattr(doc, 'select') for doc in (original, actual))):
        return {}, {}
    units = LengthUnits(display)
    classes = [doc.select(_CLASS_SCOPE) for doc in (original, actual)]
    raw_classes = [doc.select('/Source'+_CLASS_SCOPE) for doc in (before, after)]
    if len({len(rows) for rows in (*classes, *raw_classes)}) != 1:
        return {}, {}
    modeled, serialized, inherited = {}, {}, {}
    source, output = input_delta
    for first, last, old, saved in zip(*classes, *raw_classes, strict=True):
        identity = first.ordinal, first['UpdateId'], first['Name']
        if (first.path != last.path or first['Type'] != last['Type']
                or any((_xml_key(row, 'Id'), _xml_key(row, 'UpdateId'), row.scalar('Name')) != identity
                       for row in (old, saved))
                or _xml_key(old, 'Type') != _xml_key(saved, 'Type')):
            continue
        fields = _INHERITED_CLASS_LENGTHS + (_DIFFERENTIAL_LENGTHS if first['Type'] == 1 else ())
        for field in fields:
            path = first.path+'/'+field
            if path not in left or path not in right:
                continue
            proof = reference_xml_retained_length(old, saved, field, 1, first.path, units, places,
                                                  left, right, input_delta, authored=(*_LENGTH, first[field]),
                                                  positive=field in (*_INHERITED_CLASS_LENGTHS, 'DifClearance'))
            if proof is not None:
                modeled[path] = NET_CLASS_XML_PRINT
                a, b = _xml_attribute(old, field), _xml_attribute(saved, field)
                serialized[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = NET_CLASS_XML_PRINT
                if field in _INHERITED_CLASS_LENGTHS:
                    inherited[path] = first[field], left[path], right[path]

    if not inherited:
        return modeled, serialized
    nets = [doc.select(_NET_SCOPE) for doc in (original, actual)]
    raw_nets = [doc.select('/Source'+_NET_SCOPE) for doc in (before, after)]
    if len({len(rows) for rows in (*nets, *raw_nets)}) != 1:
        return modeled, serialized
    for first, last, old, saved in zip(*nets, *raw_nets, strict=True):
        earlier, written = (net.target('Class') for net in (first, last))
        if (earlier is None or written is None or earlier.path != written.path or first.path != last.path
                or any(first[name] != last[name] for name in ('Name', 'Enabled'))):
            continue
        identity = first.ordinal, earlier.ordinal, first['Name']
        if any((_xml_key(row, 'Id'), _xml_key(row, 'NetClass'), row.scalar('Name')) != identity for row in (old, saved)):
            continue
        if any(left.get(path) != right.get(path) or source.get(path) != output.get(path)
               for path in (first.path+'/'+name for name in ('Class', 'Name', 'Enabled'))):
            continue
        for field in _INHERITED_CLASS_LENGTHS:
            path = first.path+'/'+field
            if inherited.get(earlier.path+'/'+field) == (first[field], left.get(path), right.get(path)):
                modeled[path] = NET_CLASS_XML_PRINT
    return modeled, serialized


def _wire_position(point):
    return point['X'], point['Y']


def _dch_duplicate_route_tail(before, after, wire, paths):
    original, saved = (doc.select(wire+'/Points/pt') for doc in (before, after))
    if len(original) < 3 or len(original) != len(saved) + 1:
        return False
    last = original[-1]
    if (paths != {last.path+'/'+key for key in ('@record', 'X', 'Y', 'Dir')}
            or any(point.incoming() for point in (original[-2], last, saved[-1]))):
        return False

    def vertex(point):
        return (*_wire_position(point), point['Dir'])

    return (vertex(last) == vertex(original[-2])
            and all(vertex(a) == vertex(b) for a, b in zip(original[:-1], saved, strict=True)))


def initial_dch_route_geometry(before, after, left, right, *, verify_grid):
    """Verify DCH wire coordinates and redundant terminal points."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = {}
    for path in left.keys() | right.keys():
        if (match := _WIRE_FIELD.fullmatch(path)) is not None:
            candidates.setdefault((match['owner'], match['wire']), []).append((path, match['field']))
    rules = {}
    for (owner, wire), fields in candidates.items():
        if any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in
               ('@record', 'Name', 'HiddenId', 'Global', 'ActiveRoute', 'ActiveRoute/@target-position')):
            continue
        if len(fields) == 4 and all(path not in right for path, _ in fields):
            paths = {path for path, _ in fields}
            if _dch_duplicate_route_tail(before, after, wire, paths):
                rules.update(dict.fromkeys(paths, DCH_COINCIDENT_ROUTE_POINT))
            continue
        if not verify_grid:
            continue
        for path, field in fields:
            old, saved = left.get(path), right.get(path)
            if (not _WIRE_COORDINATE.fullmatch(field) or not old or not saved
                    or old[:2] != _LENGTH or saved[:2] != _LENGTH or _wire_grid(old[2]) != saved[2]):
                break
        else:
            points = [[_wire_position(point) for point in document.select(wire+'/Points/pt')]
                      for document in (before, after)]
            if points[0] and len(points[0]) == len(points[1]) and len(set(points[0])) == len(set(points[1])):
                rules.update((path, DCH_ROUTE_GRID) for path, _ in fields)
    return rules


def shifted_active_route_points(before, after, left, right):
    """Expose a selection whose point index survived removal of earlier vertices."""
    owners = set()
    for path in left.keys() ^ right.keys():
        if (match := _ROUTE_POINT_RECORD.fullmatch(path)) is not None:
            owners.add(match[1])
    for path in owners:
        selector = path+'/ActiveRoute'
        if selector in left or selector in right:
            continue
        first, last = (doc.select(path) for doc in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        a, b = first[0], last[0]
        identity = ('Name', 'HiddenId', 'Global') if a.type == 'Net' else ('Name',)
        if any(a[field] != b[field] for field in identity):
            continue
        old, saved = (owner.get('ActiveRoute') for owner in (a, b))
        if not all(isinstance(point, Record) and point.type == 'WirePoint' for point in (old, saved)):
            continue
        first_pos, last_pos = _wire_position(old), _wire_position(saved)
        if first_pos == last_pos or old.path != saved.path or old.parent.parent['Page'] != saved.parent.parent['Page']:
            continue
        positions = [[_wire_position(point) for point in target.parent.children('pt')] for target in (old, saved)]
        long, short = sorted(positions, key=len, reverse=True)
        if len(long) != len(short) and _is_ordered_subset(short, long):
            yield selector+'/@target-position', first_pos, last_pos


def _is_ordered_subset(short, long):
    remaining = iter(long)
    return all(any(position == candidate for candidate in remaining) for position in short)


def _ordered_segments(points):
    for first, last in zip(points, points[1:]):
        start, end = _wire_position(first), _wire_position(last)
        if start != end:
            yield (first, last), (start, end, last['Dir'])


def _attached_segment(wire, side):
    start, end = (wire.get(field+side) for field in ('SegmentStart', 'Endpoint'))
    if not all(isinstance(point, Record) and point.type == 'WirePoint' for point in (start, end)):
        return None
    target = end.parent.parent
    if start.parent != end.parent or target.parent != wire.parent:
        return None
    segments = []
    selected = None
    for nodes, geometry in _ordered_segments(target.select('Points/pt')):
        if nodes == (start, end):
            selected = len(segments)
        segments.append(geometry)
    if selected is None:
        return None
    return target.path, target.get('Page'), selected, tuple(segments)


def reference_route_handles(reference, actual, left, right, input_delta, *, rule):
    """Verify wire selectors shifted by coincident points in a canonical save."""
    if input_delta is None:
        return {}
    candidates = {}
    for path in left.keys() & right.keys():
        owner, _, field = path.rpartition('/')
        if (owner.startswith('/Schematic[1]/Nets[1]/') and '/Lines[1]/Line[' in owner
                and field in ('SegmentStart1', 'SegmentStart2', 'Endpoint1', 'Endpoint2')
                and left[path] != right[path] and left[path][0] == right[path][0] == 'reference'):
            candidates.setdefault((owner, field[-1]), []).append(path)

    rules = {}
    for (owner, side), paths in candidates.items():
        selectors = (owner+'/SegmentStart'+side, owner+'/Endpoint'+side)
        if any(path in facts for path in selectors for facts in input_delta):
            continue
        old, saved = (doc.one(owner) for doc in (reference, actual))
        if any(row.type != 'Wire' or row.get('ConnectMode'+side) != 1 for row in (old, saved)):
            continue
        nets = (old.parent.parent, saved.parent.parent)
        if any(nets[0][field] != nets[1][field] for field in ('Name', 'HiddenId', 'Global')):
            continue
        branches = [row.select('Points/pt') for row in (old, saved)]
        if any(not points for points in branches) or old.get('Page') != saved.get('Page'):
            continue
        endpoint = 0 if side == '1' else -1
        if (_wire_position(branches[0][endpoint]) != _wire_position(branches[1][endpoint])
                or [shape for _, shape in _ordered_segments(branches[0])] !=
                   [shape for _, shape in _ordered_segments(branches[1])]):
            continue
        first, last = (_attached_segment(row, side) for row in (old, saved))
        if first is not None and first == last:
            rules.update(dict.fromkeys(paths, rule))
    return rules


def projected_free_endpoints(left, right, owners):
    """Account for the two model fields of an exported free wire end."""
    rules = {}
    for owner in owners:
        for side in ('1', '2'):
            mode = owner+'/ConnectMode'+side
            optional_mode = owner+'/FreeMode'+side
            endpoint = owner+'/Endpoint'+side
            segment = owner+'/SegmentStart'+side
            if (left.get(mode) == left.get(optional_mode) == ('integer', '', 4)
                    and right.get(mode) == ('integer', '', -1) and optional_mode not in right
                    and all(path not in left and path not in right for path in (endpoint, segment))):
                rules.update(dict.fromkeys((mode, optional_mode), XML_FREE_ENDPOINT))
    return rules


def schematic_xml_active_route_omissions(left, right, owners):
    """Verify the omitted routing selection on a retained net or bus."""
    rules = {}
    for owner in owners:
        if (not re.fullmatch(_ROUTE_OWNER, owner)
                or any(left.get(owner+'/'+name) != right.get(owner+'/'+name) for name in ('@record', 'Name', 'Enabled'))):
            continue
        selection = owner+'/ActiveRoute'
        first, last = left.get(selection), right.get(selection)
        if first is None or first[0] not in ('reference', 'unresolved') or last != ('null', '', None):
            continue
        rules[selection] = ACTIVE_ROUTE_SELECTION
        for field in ('ActiveLine', 'ActivePoint'):
            path = owner+'/'+field
            old, saved = left.get(path, ()), right.get(path)
            if old[:2] == ('integer', '') and old != saved and saved == ('integer', '', -1):
                rules[path] = ACTIVE_ROUTE_SELECTION
        unavailable = owner+'/UnavailableActivePoint'
        if first[0] == 'reference' and unavailable not in right and left.get(unavailable, ())[:2] == ('integer', ''):
            rules[unavailable] = ACTIVE_ROUTE_SELECTION
    return rules


def schematic_xml_region_omissions(left, right, owners, verified):
    """Account for assigned region indices lost on the same saved route object."""
    if not owners:
        return {}
    blocked = set()
    for path in left.keys() | right.keys():
        if path in verified or left.get(path) == right.get(path):
            continue
        match = _REGION_OWNER.match(path)
        if match is not None and path != match[0]+'/Region':
            blocked.add(match[0])
    rules = {}
    for owner in owners:
        match = _REGION_OWNER.fullmatch(owner)
        if match is None or owner in blocked:
            continue
        if match['wire']:
            route, _, _ = owner.partition('/Lines[1]/')
            if any(left.get(route+'/'+field) != right.get(route+'/'+field) for field in ('@record', 'Name', 'Enabled')):
                continue
        path = owner+'/Region'
        first, last = left.get(path, ()), right.get(path)
        if first[:2] == ('integer', '') and first[2] != -1 and last == ('integer', '', -1):
            rules[path] = XML_REGION_OMISSION
    return rules


def initial_dchxml_route_units(before, after, left, right, load_wire, verified):
    """Verify exact, stable XML unit projection on an otherwise unchanged wire."""
    candidates, blocked = {}, set()
    for path in left.keys() | right.keys():
        if path in verified or left.get(path) == right.get(path) or (match := _WIRE_FIELD.fullmatch(path)) is None:
            continue
        if _WIRE_COORDINATE.fullmatch(match['field']):
            candidates.setdefault((match['owner'], match['wire']), []).append(path)
        elif match['field'] != 'Region':
            blocked.add(match['wire'])
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    source = load_wire()
    unit = source.metadata.get('units')
    if unit not in SHARED_PER_UNIT:
        return {}
    units = LengthUnits(unit)
    rules = {}
    for (owner, wire), fields in candidates.items():
        if (wire in blocked or any(left.get(owner+'/'+field) != right.get(owner+'/'+field)
                                  for field in ('@record', 'Name', 'Enabled', 'Global'))):
            continue
        old, new = (doc.select(wire+'/Points/pt') for doc in (before, after))
        raw_path = '/Source[1]' + wire.replace('/Lines[1]/Line[', '/Wires[1]/Wire[')
        raw_points = source.select(raw_path+'/Points[1]')
        if not old or len(old) != len(new) or len(raw_points) != 1:
            continue
        try:
            written = _points(raw_points[0], True)
        except ValueError:
            continue
        if (len(written) != len(old)
                or len({_wire_position(row) for row in old}) != len({_wire_position(row) for row in new})):
            continue
        for a, b, (x, y, direction) in zip(old, new, written, strict=True):
            if a['Dir'] != direction or b['Dir'] != direction:
                break
            coords = ((a['X'], b['X'], x), (-a['Y'], -b['Y'], y))
            if not all(_number_equals(printed, units.from_shared(initial)) and decoded == units.to_shared(printed)
                       and _number_equals(printed, units.from_shared(decoded)) for initial, decoded, printed in coords):
                break
        else:
            rules.update(dict.fromkeys(fields, ROUTE_XML_SCALE))
    return rules


def _scalar(node, name, default=None):
    fields = node.children(name)
    if not fields:
        return default
    field, = fields
    value, = field.arguments
    if field.children() or value.unit:
        raise ValueError(f'{field.path} is not a plain scalar')
    return value.value


def _points(table, is_xml):
    result = []
    if table.arguments:
        return None
    for row in table.children():
        if is_xml:
            fields = row.children()
            if (row.kind != 'Point' or row.arguments or len(fields) != 3
                    or {field.kind for field in fields} != {'X', 'Y', 'Dir'}
                    or any(xml.syntax_role(field) != 'attribute' for field in fields)):
                return None
            x, y, direction = (_scalar(row, key) for key in ('X', 'Y', 'Dir'))
        else:
            if row.kind != 'pt' or row.children() or len(row.arguments) != 3 or any(v.unit for v in row.arguments):
                return None
            x, y, direction = row.values
        if type(x) not in (int, Decimal) or type(y) not in (int, Decimal) or type(direction) is not int:
            return None
        result.append((x, y, direction))
    return result


def _point_pairs(first, last):
    if len(first) == len(last):
        yield first, last
        return
    expanded = first if len(first) > len(last) else last
    for index in sorted({1, len(expanded) - 2}):
        previous, current, following = expanded[index - 1:index + 2]
        axis = current[2]
        if (current in (previous, following) and axis in (0, 1) and axis == following[2]
                and previous[1 - axis] == following[1 - axis] and previous[axis] != following[axis]):
            compact = expanded[:index] + expanded[index + 1:]
            yield (compact, last) if expanded is first else (first, compact)


def _retained_route_segments(first, last, key, old_ends, new_ends, *, target_agrees=None):
    """Verify that removing the last duplicate leaves every incoming segment intact."""
    long, short = (first, last) if len(first) > len(last) else (last, first)
    if long[-1] != long[-2] or long[:-1] != short:
        return False
    for index, (old_wire, new_wire) in enumerate(zip(old_ends, new_ends, strict=True)):
        for side, (before, after) in enumerate(zip(old_wire, new_wire, strict=True), 1):
            if any(end[0] in (1, 'Wire') and end[1] == key for end in (before, after)):
                if before != after or not 0 < before[2] < len(short):
                    return False
                if target_agrees is not None and not target_agrees(index, side, before[2]):
                    return False
    return True


def _coordinate_projection(first, last, scale, owner):
    if scale is None:
        return ({}, ()) if first == last else None
    modeled, saved = {}, []
    factor = Fraction(str(scale))
    for index, (previous, current) in enumerate(zip(first, last, strict=True), 1):
        if previous[2] != current[2]:
            return None
        for field, a, b, sign in zip(('X', 'Y'), previous[:2], current[:2], (1, -1), strict=True):
            if a == b:
                continue
            old, new = float(a)*scale, float(b)*scale
            printed = float(b)
            if not math.isfinite(old) or not math.isfinite(new) or new / scale != printed:
                return None
            # Compare the exact decimal unit conversion before the single
            # binary64 rounding and division used to print the new value.
            if old != new and float(Fraction(a)*factor) / scale != printed:
                return None
            saved.append((index, field))
            if old != new:
                model_path = f'{owner}/Points[1]/pt[{index}]/{field}'
                modeled[model_path] = (('number', 'shared length', sign*old), ('number', 'shared length', sign*new))
    return modeled, saved


def _route_uses(net, wires, is_xml):
    key = 'Id' if is_xml else 'Number'
    keys = [_scalar(wire, key) for wire in wires]
    if any(type(value) is not int for value in keys) or len(set(keys)) != len(keys):
        raise ValueError('wire keys must be unambiguous')
    active = -1 if is_xml else _scalar(net, 'ActiveLine', -1)
    if type(active) is not int:
        raise ValueError('active route must be an integer selector')
    used = {active}
    selectors = []
    for wire in wires:
        ends = []
        for side in ('1', '2'):
            if is_xml:
                mode = _scalar(wire, 'Connected'+side, 'Free')
                target = _scalar(wire, 'Object'+side, -1)
                point = _scalar(wire, 'SubObject'+side, -1)
                owner = _scalar(wire, 'Bus'+side, -1)
                modes = ('Free', 'Pin', 'Wire', 'Bus', -1, 0, 1, 3, 4)
            else:
                mode = _scalar(wire, 'ConnectMode'+side, -1)
                target = _scalar(wire, 'Connect'+side)
                point = _scalar(wire, 'ConnectL'+side)
                owner = _scalar(wire, 'ConnectB'+side)
                modes = (-1, 0, 1, 3, 4)
            if type(mode) not in (int, str) or mode not in modes or any(type(v) is not int for v in (target, point, owner)):
                raise ValueError('route selectors must be understood')
            if mode in (1, 'Wire'):
                used.add(target)
            ends.append((mode, target, point, owner))
        selectors.append(tuple(ends))
    return keys, used, selectors


def _wire_path(wire, is_xml):
    if not is_xml:
        return wire.path
    return wire.path.removeprefix('/Source[1]').replace('/Wires[', '/Lines[').replace('/Wire[', '/Line[')


def _point_facts(points, x_scale, y_scale, owner):
    facts = {}
    for ordinal, (x, y, direction) in enumerate(points, 1):
        prefix = f'{owner}/Points[1]/pt[{ordinal}]'
        facts[prefix+'/@record'] = ('record', '', 'WirePoint')
        facts[prefix+'/X'] = ('number', 'shared length', float(x)*x_scale)
        facts[prefix+'/Y'] = ('number', 'shared length', float(y)*y_scale)
        facts[prefix+'/Dir'] = ('integer', '', direction)
    return facts


def _point_model_delta(first, last, scale, owner):
    x_scale, y_scale = (1, 1) if scale is None else (scale, -scale)
    left, right = (_point_facts(points, x_scale, y_scale, owner) for points in (first, last))
    return {path: (left.get(path), right.get(path)) for path in left.keys() | right.keys()
            if left.get(path) != right.get(path)}


def _same_wire_sheet(wires, is_xml):
    field = 'Sheet' if is_xml else 'Page'
    sheet = _scalar(wires[0], field)
    return type(sheet) is int and sheet >= 0 and all(_scalar(wire, field) == sheet for wire in wires[1:])


def _between(first, middle, last):
    return min(first, last) < middle < max(first, last)


def _covered_corner(short, long, host, side, short_segment, long_segment):
    # Read each branch from its pin towards its junction. Only a straight
    # extension with one coincident handle at the junction is in scope.
    pin, corner = short if side == 1 else short[::-1]
    pin_long, junction, handle = long if side == 1 else long[::-1]
    if pin != pin_long or junction[:2] != handle[:2]:
        return False
    axis = int(pin[0] == corner[0])
    cross = 1 - axis
    lead = junction if side == 1 else pin_long
    if (pin[cross] != corner[cross] or pin[cross] != junction[cross]
            or not _between(pin[axis], corner[axis], junction[axis])
            or short[1][2] != axis or lead[2] != axis or long[1 if side == 0 else 2][2] != cross
            or short[0][2] != long[0][2]):
        return False
    if (not 0 < short_segment < len(host) or not 0 < long_segment < len(host)
            or abs(short_segment - long_segment) != 1):
        return False
    first, last = host[long_segment - 1:long_segment + 1]
    shared = host[min(short_segment, long_segment)]
    outer = host[short_segment if short_segment > long_segment else short_segment - 1]
    return (shared[:2] == corner[:2] and outer[axis] == corner[axis] and outer[cross] != corner[cross]
            and first[cross] == last[cross] == junction[cross] and _between(first[axis], junction[axis], last[axis])
            and last[2] == axis and host[short_segment][2] == cross)


def _overlapping_junction(index, old, new, p, q, operands, is_xml, scale, model_agrees):
    keys, used, old_ends, new_ends = operands
    if {len(p), len(q)} != {2, 3} or keys[index] in used:
        return
    sides = [side for side in range(2) if old_ends[index][side] != new_ends[index][side]]
    if len(sides) != 1:
        return
    side, = sides
    mode, key, a, owner = old_ends[index][side]
    new_mode, new_key, b, new_owner = new_ends[index][side]
    pin_mode, part, pin, _ = old_ends[index][1 - side]
    if (mode not in (1, 'Wire') or (mode, key, owner) != (new_mode, new_key, new_owner)
            or pin_mode not in (0, 'Pin') or min(part, pin) < 0 or key not in keys or key == keys[index]):
        return
    host = keys.index(key)
    if old_ends[host] != new_ends[host]:
        return
    first_host, last_host = (_points(wires[host].one('Points'), is_xml) for wires in (old, new))
    if first_host is None or first_host != last_host:
        return
    if not _same_wire_sheet((old[index], old[host], new[index], new[host]), is_xml):
        return
    short, long, short_segment, long_segment = (p, q, a, b) if len(p) == 2 else (q, p, b, a)
    if not _covered_corner(short, long, first_host, side, short_segment, long_segment):
        return
    host_path = _wire_path(old[host], is_xml)
    if not model_agrees(host_path):
        return
    branch = _wire_path(old[index], is_xml)
    modeled = _point_model_delta(p, q, scale, branch)
    suffix = str(side + 1)
    selector = 'ConnectL'+suffix
    modeled[branch+'/'+selector] = (('integer', '', a), ('integer', '', b))
    references = (branch+'/Endpoint'+suffix, branch+'/SegmentStart'+suffix)
    for path, offset in zip(references, (1, 0), strict=True):
        modeled[path] = tuple(('reference', '', f'{host_path}/Points[1]/pt[{value + offset}]') for value in (a, b))
    if model_agrees(branch, modeled, required=references, pins=('Endpoint'+str(2 - side),)):
        return modeled, ('SubObject' if is_xml else 'ConnectL')+suffix


def _axis_contains(start, end, anchor, axis):
    cross = 1 - axis
    return (start[cross] == end[cross] == anchor[cross]
            and _between(start[axis], anchor[axis], end[axis]))


def _straight_segment_handles(index, old, new, first, last, operands, is_xml, scale, model_agrees):
    """Verify two coincident interior handles and every dependent junction."""
    keys, _, old_ends, new_ends = operands
    if {len(first), len(last)} != {2, 4} or not _same_wire_sheet((old[index], new[index]), is_xml):
        return
    long, short = (first, last) if len(first) == 4 else (last, first)
    start, one, two, end = long
    axis = end[2]
    if (axis not in (0, 1) or one[2] != axis or two[2] != 1 - axis or one[:2] != two[:2]
            or not _axis_contains(start, end, one, axis)
            or short[0][1 - axis] != short[1][1 - axis]):
        return
    host = _wire_path(old[index], is_xml)
    retained = [start, end]
    aligned = (retained, short) if long is first else (short, retained)
    if _coordinate_projection(*aligned, scale, host) is None:
        return
    own_modes = tuple(end[0] for end in old_ends[index])
    if any(mode not in (0, 'Pin', -1, 'Free') for mode in own_modes):
        return
    pins = tuple(f'Endpoint{side}' for side, mode in enumerate(own_modes, 1) if mode in (0, 'Pin'))
    modeled = _point_model_delta(first, last, scale, host)
    if not pins or not model_agrees(host, modeled, pins=pins):
        return

    for pos, (old_wire, new_wire) in enumerate(zip(old_ends, new_ends, strict=True)):
        for side, (a, b) in enumerate(zip(old_wire, new_wire, strict=True), 1):
            if not any(end[0] in (1, 'Wire') and end[1] == keys[index] for end in (a, b)):
                continue
            if a != b or a[2] != 1 or pos == index:
                return
            if not _same_wire_sheet((old[index], old[pos], new[pos]), is_xml):
                return
            branch = _wire_path(old[pos], is_xml)
            p, q = (_points(wire.one('Points'), is_xml) for wire in (old[pos], new[pos]))
            if not p or not q or len(p) != len(q):
                return
            at = 0 if side == 1 else -1
            near, far = (p[at], q[at]) if long is first else (q[at], p[at])
            if not _axis_contains(start, one, near, axis) or not _axis_contains(*short, far, axis):
                return
            geometry = _coordinate_projection(p, q, scale, branch)
            targets = {f'SegmentStart{side}': host+'/Points[1]/pt[1]', f'Endpoint{side}': host+'/Points[1]/pt[2]'}
            if geometry is None or not model_agrees(branch, geometry[0], targets=targets):
                return
    return modeled


def _interior_handle_positions(expanded, compacted):
    """Map retained point positions across coincident pairs on straight legs."""
    mapping = {}
    old, new = 0, 0
    while old < len(expanded) and new < len(compacted):
        if expanded[old] == compacted[new]:
            mapping[old+1] = new+1
            old += 1
            new += 1
            continue
        if not 0 < old < len(expanded)-2:
            return None
        previous, one, two, following = expanded[old-1:old+3]
        axis = following[2]
        if (axis not in (0, 1) or one[2] != axis or two[2] != 1-axis or one[:2] != two[:2]
                or not _axis_contains(previous, following, one, axis)):
            return None
        old += 2
    return mapping if old == len(expanded) and new == len(compacted) else None


def _asc_retained_segment_handles(index, old, new, first, last, operands, model_agrees):
    """Verify interior handles removed away from every selected host segment."""
    keys, _, old_ends, new_ends = operands
    expanded_first = len(first) > len(last)
    expanded, compacted = (first, last) if expanded_first else (last, first)
    mapping = _interior_handle_positions(expanded, compacted)
    if mapping is None or not _same_wire_sheet((old[index], new[index]), False):
        return

    host = _wire_path(old[index], False)
    modeled = _point_model_delta(first, last, None, host)
    host_proof = modeled.copy()
    required = ()
    active = tuple((_scalar(wires[index].parent.parent, 'ActiveLine', -1),
                    _scalar(wires[index].parent.parent, 'ActivePoint', -1)) for wires in (old, new))
    if any(line == keys[index] for line, _ in active):
        if active[0] != active[1]:
            return
        selected = active[0][1]
        if selected != -1:
            if type(selected) is not int or not 0 <= selected < len(compacted):
                return
            earlier, saved = first[selected][:2], last[selected][:2]
            if earlier != saved:
                # The editor's active selection is a separate observable change.
                # Require it in the model comparison without accepting it here.
                path = old[index].parent.parent.path+'/ActiveRoute/@target-position'
                host_proof[path] = tuple(('reference-position', 'shared length', tuple(map(float, point)))
                                         for point in (earlier, saved))
                required = (path,)
    pins = tuple(f'Endpoint{side}' for side, end in enumerate(old_ends[index], 1) if end[0] == 0)
    if not model_agrees(host, host_proof, required=required, pins=pins):
        return

    serialized = []
    for pos, (old_wire, saved_wire) in enumerate(zip(old_ends, new_ends, strict=True)):
        selectors = {}
        targets = {}
        for side, (a, b) in enumerate(zip(old_wire, saved_wire, strict=True), 1):
            if not any(end[0] == 1 and end[1] == keys[index] for end in (a, b)):
                continue
            if a[:2] != b[:2] or a[3] != b[3] or pos == index:
                return
            long, short = (a[2], b[2]) if expanded_first else (b[2], a[2])
            if mapping.get(long) != short or mapping.get(long+1) != short+1:
                return
            start, end = compacted[short-1:short+1]
            route, written = (_points(wire.one('Points'), False) for wire in (old[pos], new[pos]))
            anchor = 0 if side == 1 else -1
            if (not route or route != written or not _same_wire_sheet((old[index], new[index], old[pos], new[pos]), False)
                    or end[2] not in (0, 1) or not _axis_contains(start, end, route[anchor], end[2])):
                return

            branch = _wire_path(old[pos], False)
            for name, offset in (('SegmentStart', 0), ('Endpoint', 1)):
                field = f'{name}{side}'
                first_target, last_target = (f'{host}/Points[1]/pt[{selector+offset}]' for selector in (a[2], b[2]))
                targets[field] = last_target
                if a[2] != b[2]:
                    selectors[branch+'/'+field] = (('reference', '', first_target), ('reference', '', last_target))
            if a[2] != b[2]:
                field = f'ConnectL{side}'
                selectors[branch+'/'+field] = (('integer', '', a[2]), ('integer', '', b[2]))
                serialized.append(f'{new[pos].path}/{field}[1]/@0')
        if targets:
            if not model_agrees(branch, selectors, required=selectors, targets=targets):
                return
            modeled.update(selectors)
    if serialized:
        return modeled, serialized


def _corner_entry_handle(index, old, new, first, last, operands, is_xml, scale, model_agrees):
    """Verify a zero-length entry handle against its perpendicular host leg."""
    keys, _, old_ends, new_ends = operands
    long, short = (first, last) if len(first) > len(last) else (last, first)
    if long[0][:2] != long[1][:2]:
        return
    mode, key, segment, _ = old_ends[index][0]
    if mode not in (1, 'Wire') or old_ends[index][1][0] not in (0, 'Pin') or key not in keys or key == keys[index]:
        return
    host = keys.index(key)
    if old_ends[host] != new_ends[host] or not _same_wire_sheet((old[index], new[index], old[host], new[host]), is_xml):
        return
    host_path = _wire_path(old[host], is_xml)
    a, b = (_points(wires[host].one('Points'), is_xml) for wires in (old, new))
    if a is None or b is None or len(a) != len(b) or not 0 < segment < len(a):
        return
    geometry = _coordinate_projection(a, b, scale, host_path)
    if geometry is None or not model_agrees(host_path, geometry[0]):
        return
    for branch_points, host_points in ((first, a), (last, b)):
        start, end = host_points[segment - 1:segment + 1]
        branch_start = branch_points[0]
        # The first nonzero branch leg leaves the selected host at its end.
        following = branch_points[2 if branch_points is long else 1]
        axis = end[2]
        if (axis not in (0, 1) or start[axis] == end[axis] or start[1 - axis] != end[1 - axis]
                or branch_start != end or following[2] != 1 - axis or following[axis] != end[axis]
                or following[1 - axis] == end[1 - axis] or long[1][2] != 1 - axis):
            return
    branch = _wire_path(old[index], is_xml)
    retained = long[:1] + long[2:]
    aligned = (retained, short) if long is first else (short, retained)
    if _coordinate_projection(*aligned, scale, branch) is None:
        return
    modeled = _point_model_delta(first, last, scale, branch)
    targets = {'SegmentStart1': f'{host_path}/Points[1]/pt[{segment}]',
               'Endpoint1': f'{host_path}/Points[1]/pt[{segment + 1}]'}
    if model_agrees(branch, modeled, pins=('Endpoint2',), targets=targets):
        return modeled


def _asc_corner_connector(index, old, new, first, last, operands, model_agrees):
    """Verify a redundant middle point joining consecutive legs of one corner."""
    keys, used, ends, _ = operands
    long, short = (first, last) if len(first) > len(last) else (last, first)
    if (len(short) != 2 or len(long) != 3 or keys[index] in used or short != [long[0], long[2]]
            or tuple(point[2] for point in long) != (-1, 0, 1)
            or any(point[:2] != long[0][:2] for point in long[1:])):
        return False
    (mode1, host_key, first_segment, owner1), (mode2, other_key, second_segment, owner2) = ends[index]
    if ((mode1, mode2) != (1, 1) or host_key != other_key or owner1 != owner2 or host_key == keys[index]
            or host_key not in keys or abs(first_segment - second_segment) != 1):
        return False
    host = keys.index(host_key)
    branches = old[index], new[index]
    hosts = old[host], new[host]
    if (not _same_wire_sheet((*branches, *hosts), False) or _xml_contents(hosts[0]) != _xml_contents(hosts[1])
            or _xml_contents(branches[0], omit_elements=('Points',))
            != _xml_contents(branches[1], omit_elements=('Points',))):
        return False
    points = _points(hosts[0].one('Points'), False)
    corner = min(first_segment, second_segment)
    if points is None or not 0 < corner < len(points) - 1:
        return False
    start, middle, end = points[corner-1:corner+2]
    if (middle[:2] != short[0][:2] or {middle[2], end[2]} != {0, 1}
            or not all(a[axis] != b[axis] and a[1-axis] == b[1-axis]
                       for a, b, axis in ((start, middle, middle[2]), (middle, end, end[2])))):
        return False
    host_path = hosts[0].path
    targets = {field+str(side): f'{host_path}/Points[1]/pt[{segment+offset}]'
               for side, segment in enumerate((first_segment, second_segment), 1)
               for field, offset in (('SegmentStart', 0), ('Endpoint', 1))}
    return model_agrees(host_path, {}) and model_agrees(branches[0].path, {}, targets=targets)


def _cleared_free_selectors(first, last):
    cleared = {}
    for side in ('1', '2'):
        names = tuple(field+side for field in ('Connected', 'Bus', 'Object', 'SubObject'))
        fields = [tuple(_xml_attribute(row, name) for name in names) for row in (first, last)]
        if any(field is None for row in fields for field in row):
            continue
        old, saved = (tuple(field.values[0] for field in row) for row in fields)
        if (saved != ('Free', -1, -1, -1) or old[:2] != saved[:2]
                or any(type(value) is not int or value < -1 for value in (*old[1:], *saved[1:]))):
            continue
        changed = tuple(name for name, value in zip(names[2:], old[2:], strict=True) if value != -1)
        if changed:
            cleared[side] = changed
    return cleared


def _xml_route_point_reprint(first, last, p, q, scale, model_agrees, selector_rule):
    if p is None or q is None or len(p) != len(q) or len(p) < 2:
        return None
    cleared = _cleared_free_selectors(first, last)
    selectors = tuple(field for names in cleared.values() for field in names)
    if ((p == q and not cleared)
            or _xml_contents(first, omit=selectors, omit_elements=('Points',))
            != _xml_contents(last, omit=selectors, omit_elements=('Points',))
            or (cleared and not _same_wire_sheet((first, last), True))):
        return None
    owner = _wire_path(first, True)
    proof = _coordinate_projection(p, q, scale, owner)
    targets = {field+side: None for side in cleared for field in ('Endpoint', 'SegmentStart')}
    if proof is not None and model_agrees(owner, proof[0], targets=targets):
        return *proof, tuple((f'{last.path}/{field}[1]/@0', selector_rule) for field in selectors)
    return None


def _bus_point_tables(before, after, scale, model_agrees):
    scope = '/Source/Schematic/Buses/Bus'
    saved_buses = {bus.path: bus for bus in after.select(scope)}
    for previous in before.select(scope):
        current = saved_buses.get(previous.path)
        if (current is None or _xml_contents(previous, omit_elements=('Wires',))
                != _xml_contents(current, omit_elements=('Wires',))):
            continue
        old, new = (bus.select('Wires/Wire') for bus in (previous, current))
        if len(old) != len(new):
            continue
        try:
            keys = tuple(_scalar(wire, 'Id') for wire in old)
        except ValueError:
            continue
        if any(type(key) is not int or key < 0 for key in keys) or len(set(keys)) != len(keys):
            continue
        for first, last in zip(old, new, strict=True):
            try:
                a, b = first.one('Points'), last.one('Points')
                p, q = _points(a, True), _points(b, True)
                proof = _xml_route_point_reprint(first, last, p, q, scale, model_agrees, XML_FREE_BUS_SELECTORS)
                if proof is not None:
                    yield a, b, None, *proof
            except (LookupError, OverflowError, TypeError, ValueError):
                continue


def _reopened_xml_wire_points(reopened, owner, printed, scale):
    rows = reopened.select(owner)
    if len(rows) != 1:
        return False
    points = [(*_wire_position(point), point['Dir']) for point in rows[0].select('Points/pt')]
    return points == [(float(x)*scale, float(y)*-scale, direction) for x, y, direction in printed]


def _zero_length_xml_branch(index, old, new, first, keys, ends, scale, model_agrees, reopened):
    """Check the unchanged host junction of a branch with no nonzero leg."""
    if len(first) != 3 or first[0] != first[1] or tuple(point[2] for point in first) != (0, 0, 1):
        return False
    joins = ends[index]
    if {a[0] for a in joins} != {'Pin', 'Wire'}:
        return False
    _, host_key, segment, owner = next(a for a in joins if a[0] == 'Wire')
    if (host_key not in keys or host_key == keys[index]
            or owner not in (-1, _scalar(old[index].parent.parent, 'Id'))):
        return False
    host = keys.index(host_key)
    wires = old[index], old[host], new[host]
    if not _same_wire_sheet(wires, True) or _xml_contents(wires[1]) != _xml_contents(wires[2]):
        return False
    points = _points(new[host].one('Points'), True)
    target = _wire_path(new[host], True)
    side = 1 if joins[0][0] == 'Wire' else 2
    branch = _wire_path(new[index], True)
    targets = {f'SegmentStart{side}': f'{target}/Points[1]/pt[{segment}]',
               f'Endpoint{side}': f'{target}/Points[1]/pt[{segment+1}]'}
    return (points is not None and 0 < segment < len(points)
            and all(point[:2] == first[0][:2] for point in points[segment-1:segment+1])
            and model_agrees(branch, {}, targets=targets)
            and model_agrees(target, {}) and _reopened_xml_wire_points(reopened, target, points, scale))


def _retained_xml_interior_segments(index, old, new, first, last, operands, scale, model_agrees, reopened):
    """Verify a removed coincident point and the exact leg of each attached branch."""
    removed = next((i for i, (a, b) in enumerate(zip(first, last)) if a != b), len(last))
    if not 0 < removed < len(first)-1 or first[:removed] + first[removed+1:] != last:
        return None
    previous, point, following = first[removed-1:removed+2]
    axis = following[2]
    keys, used, old_ends, new_ends = operands
    if point[:2] != previous[:2] or axis not in (0, 1):
        return None
    if point[:2] == following[:2]:
        return () if keys[index] not in used and _zero_length_xml_branch(
            index, old, new, first, keys, old_ends, scale, model_agrees, reopened) else None
    if point[2] != axis or point[1-axis] != following[1-axis]:
        return None

    host = _wire_path(old[index], True)+'/Points[1]'
    net = _scalar(old[index].parent.parent, 'Id')
    key = keys[index]
    selectors = []
    for pos, (old_wire, saved_wire) in enumerate(zip(old_ends, new_ends, strict=True)):
        targets, changed = {}, []
        branch_points = None
        for side, (a, b) in enumerate(zip(old_wire, saved_wire, strict=True), 1):
            if not any(end[0] in ('Wire', 1) and end[1] == key for end in (a, b)):
                continue
            start, end = a[2], b[2]
            if (pos == index or a[0] not in ('Wire', 1) or a[:2] != b[:2] or a[3] != b[3] or a[3] not in (-1, net)
                    or not 0 < start < len(first) or not 0 < end < len(last)
                    or start == removed or end != start - (start > removed)):
                return None
            p, q = last[end-1:end+1]
            if first[start-1][:2] != p[:2] or first[start] != q or p[:2] == q[:2]:
                return None
            if branch_points is None:
                branch_points = _points(new[pos].one('Points'), True)
            if not branch_points or q[2] not in (0, 1) or p[1-q[2]] != q[1-q[2]]:
                return None
            anchor = branch_points[0 if side == 1 else -1]
            if anchor[:2] not in (p[:2], q[:2]) and not _axis_contains(p, q, anchor, q[2]):
                return None
            targets[f'SegmentStart{side}'] = f'{host}/pt[{end}]'
            targets[f'Endpoint{side}'] = f'{host}/pt[{end+1}]'
            if start != end:
                changed.append(f'SubObject{side}')
        if targets:
            owner = _wire_path(new[pos], True)
            if (not _same_wire_sheet((old[index], old[pos], new[pos]), True)
                    or _xml_contents(old[pos], changed) != _xml_contents(new[pos], changed)
                    or not model_agrees(owner, {}, targets=targets)
                    or not _reopened_xml_wire_points(reopened, owner, branch_points, scale)):
                return None
            selectors.extend((f'{new[pos].path}/{field}[1]/@0', ROUTE_XML_INTERIOR_POINT) for field in changed)
    return tuple(selectors)


def compare_point_tables(before, after, format, model_agrees, *, verified_repeat=False, reopened_xml_repeat=None):
    is_xml = format == 'dchxml'
    if is_xml:
        units = before.metadata.get('units')
        if units != after.metadata.get('units') or units not in SHARED_PER_UNIT:
            return
        scale = SHARED_PER_UNIT[units]
        yield from _bus_point_tables(before, after, scale, model_agrees)
    else:
        try:
            units, written_units = (_scalar(tree.root, 'Units') for tree in (before, after))
        except (LookupError, ValueError):
            return
        if units != written_units or not isinstance(units, str):
            return
        scale = None
    scope = '/Source/Schematic/Nets/Net' if is_xml else '/Schematic/Nets/Net'
    wire_scope = 'Wires/Wire' if is_xml else 'Lines/Line'
    net_key = 'Id' if is_xml else 'Number'
    written_nets = {net.path: net for net in after.select(scope)}
    for previous in before.select(scope):
        current = written_nets.get(previous.path)
        if current is None:
            continue
        old, new = previous.select(wire_scope), current.select(wire_scope)
        if len(old) != len(new):
            continue
        operands = None
        for index, (first, last) in enumerate(zip(old, new, strict=True)):
            try:
                a, b = first.one('Points'), last.one('Points')
                difference = abs(len(a.children()) - len(b.children()))
                if (difference > 2 and (is_xml or difference % 2)) or (not difference and not is_xml):
                    continue
                p, q = (_points(table, is_xml) for table in (a, b))
                if p is None or q is None or (p == q and not is_xml) or min(len(p), len(q)) < 2:
                    continue
                if operands is None:
                    if (type(_scalar(previous, net_key)) is not int or _scalar(previous, net_key) != _scalar(current, net_key)
                            or previous.values != current.values or _scalar(previous, 'Name') != _scalar(current, 'Name')
                            or any(_scalar(net, 'Enabled', True) not in (True, 'Y') for net in (previous, current))):
                        break
                    old_keys, old_used, old_ends = _route_uses(previous, old, is_xml)
                    new_keys, new_used, new_ends = _route_uses(current, new, is_xml)
                    if old_keys != new_keys:
                        break
                    operands = old_keys, old_used | new_used, old_ends, new_ends
                keys, used, old_ends, new_ends = operands
                if old_ends[index] != new_ends[index]:
                    if is_xml and not difference:
                        proof = _xml_route_point_reprint(first, last, p, q, scale, model_agrees, XML_FREE_NET_SELECTORS)
                        if proof is not None:
                            yield a, b, None, *proof
                            continue
                    if p == q:
                        continue
                    result = _overlapping_junction(index, old, new, p, q, operands, is_xml, scale, model_agrees)
                    if result is not None:
                        modeled, selector = result
                        yield a, b, ROUTE_OVERLAP, modeled, (), ((f'{last.path}/{selector}[1]/@0', ROUTE_OVERLAP),)
                    continue
                if p == q:
                    continue
                owner = _wire_path(first, is_xml)
                if (is_xml and reopened_xml_repeat is not None and len(p) == len(q) + 1
                        and _same_wire_sheet((first, last), True)
                        and _xml_contents(first, omit_elements=('Points',)) == _xml_contents(last, omit_elements=('Points',))
                        and model_agrees(owner, {}) and _reopened_xml_wire_points(reopened_xml_repeat, owner, q, scale)):
                    def target_agrees(branch, side, segment):
                        host = owner+'/Points[1]'
                        return model_agrees(_wire_path(new[branch], True), {}, targets={
                            f'SegmentStart{side}': f'{host}/pt[{segment}]',
                            f'Endpoint{side}': f'{host}/pt[{segment + 1}]',
                        })

                    if _retained_route_segments(p, q, keys[index], old_ends, new_ends, target_agrees=target_agrees):
                        yield a, b, ROUTE_XML_TERMINAL_POINT, {}, (), ()
                        continue
                    selectors = _retained_xml_interior_segments(index, old, new, p, q, operands, scale,
                                                               model_agrees, reopened_xml_repeat)
                    if selectors is not None:
                        yield a, b, ROUTE_XML_INTERIOR_POINT, {}, (), selectors
                        continue
                if not is_xml and difference == 1 and _asc_corner_connector(index, old, new, p, q, operands, model_agrees):
                    yield a, b, ROUTE_CORNER_CONNECTOR, {}, (), ()
                    continue
                if not is_xml and difference and difference % 2 == 0:
                    result = _asc_retained_segment_handles(index, old, new, p, q, operands, model_agrees)
                    if result is not None:
                        modeled, selectors = result
                        yield a, b, ROUTE_RETAINED_SEGMENT, modeled, (), tuple(
                            (path, ROUTE_RETAINED_SEGMENT) for path in selectors)
                        continue
                if difference > 2:
                    continue
                if difference == 2:
                    if not is_xml and keys[index] in (_scalar(previous, 'ActiveLine'), _scalar(current, 'ActiveLine')):
                        continue
                    result = _straight_segment_handles(index, old, new, p, q, operands, is_xml, scale, model_agrees)
                    if result is not None:
                        yield a, b, ROUTE_STRAIGHT_HANDLES, result, (), ()
                    continue
                if difference and keys[index] in used:
                    key = keys[index]
                    if (not verified_repeat or is_xml
                            or key in (_scalar(previous, 'ActiveLine'), _scalar(current, 'ActiveLine'))
                            or not _retained_route_segments(p, q, key, old_ends, new_ends)):
                        continue
                for first_points, last_points in _point_pairs(p, q):
                    proof = _coordinate_projection(first_points, last_points, scale, owner)
                    if proof is None:
                        continue
                    modeled, coordinate_fields = proof
                    if model_agrees(owner, modeled):
                        yield a, b, ROUTE_POINT_COMPACTION if difference else None, modeled, coordinate_fields, ()
                        break
                else:
                    if difference:
                        result = _corner_entry_handle(index, old, new, p, q, operands, is_xml, scale, model_agrees)
                        if result is not None:
                            yield a, b, ROUTE_ENTRY_HANDLE, result, (), ()
            except (LookupError, OverflowError, TypeError, ValueError):
                continue


def unchanged_dchxml_route_prints(before, after, model_agrees, *, reopened_repeat=None):
    """Verify decimal spellings and repeated saves with unchanged routes."""
    rules = {}
    compacted = []
    for first, last, table_rule, modeled, fields, selectors in compare_point_tables(
            before, after, 'dchxml', model_agrees, reopened_xml_repeat=reopened_repeat):
        if table_rule in (ROUTE_XML_TERMINAL_POINT, ROUTE_XML_INTERIOR_POINT):
            compacted.append((first, last, table_rule))
            rules.update(selectors)
            continue
        if table_rule is not None or modeled:
            continue
        if not selectors and (_xml_contents(first.parent, omit_elements=('Points',))
                              != _xml_contents(last.parent, omit_elements=('Points',))):
            continue
        rules.update(selectors)
        for index, name in fields:
            suffix = f'/Point[{index}]/{name}[1]/@0'
            rules[_xml_wire_pair(first.path+suffix, last.path+suffix)] = ROUTE_XML_SCALE
    return rules, compacted
