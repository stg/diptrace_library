"""Verify PCB routing precision against canonical text exports."""

from collections import defaultdict
from functools import cache
import math
import re

from diptracelib.common.measurements import LengthUnits, UNIT_NAMES

from .acceptance import (
    PCB_TRACE_POINT_DEFAULTS,
    PCB_XML_TRACE_SHIELD_PROFILES, PCB_XML_TRACE_SHIELD_RULE, PCB_XML_TRACE_SHIELD_VALUE,
    _PCB_CENTER_PATH, _PCB_DISABLED, _PCB_NET_IDENTITY, _PCB_NET_OMITTABLE_FLAGS, _PCB_NET_PATH,
    _PCB_TRACE_POINT, _PCB_UNASSIGNED,
    _PCB_XML_ROUTE_DEFAULTS,
    _BINARY_COORDINATE_LIMIT,
    _asc_scalar,
    _exact_xml_length,
    _matching_unpaired_pcb_nets,
    _order_with_insertions,
    _pcb_asc_printed_angle,
    _pcb_asc_printed_length,
    _pcb_owner_unchanged,
    _pcb_unused_xml_endpoint_indices,
    _positive_length_change,
    _same_pcb_xml_placement_units,
    _wire_grid,
    _xml_attribute,
    _xml_contents,
    _xml_key,
    asc_projected_text,
    reference_xml_retained_length,
)


PCB_XML_TRACE_PRECISION = 'pcb-xml-trace-geometry-precision'
_TRACE_UNITS = 'pcb-xml-trace-display-units'
_TRACE_PHASE_UNITS = 'pcb-xml-trace-phase-units'
_TRACE_PHASE_LENGTHS = ('PhaseFwd', 'PhaseBack')
_POSITIONAL_TRACE_GRID = 'pcb-positional-trace-grid'
_ASC_UNASSIGNED_TRACE_SHIELD = 'pcb-asc-unassigned-trace-shield'
_RATLINE_GRID = 'pcb-positional-ratline-grid'
_ASC_RATLINE_PRECISION = 'pcb-asc-ratline-coordinate-precision'
_XML_RATLINE_UNITS = 'pcb-xml-ratline-coordinate-units'
_XML_RATLINE_PRECISION = 'pcb-xml-reference-ratline-coordinate-precision'
PCB_LEGACY_XML_RATLINE_PRINT_PLACES = {'mm': 4, 'mil': 4, 'inch': 6}
_RATLINE_COORDINATES = ('X1', 'Y1', 'X2', 'Y2')
_RATLINE_FIELD = re.compile(r'(?P<line>/Board\[1\]/Ratlines\[1\]/Ratline\[\d+\])/[XY][12]')
_RATLINE_ROWS = '/Board/Ratlines/Ratline'
_XML_RATLINE_ADDRESS = ('Id', 'Comp1', 'Comp2', 'Pad1', 'Pad2')
_TRACE_LENGTH_COLUMNS = {'X': 0, 'Y': 1, 'Width': 4}
_TRACE_LENGTH = ('number', 'shared length')
_ASC_ENDPOINT_SELECTORS = (
    ('Connect1', 'Object1'), ('ConnectL1', 'SubObject1'), ('ConnectP1', 'Point1'),
    ('Connect2', 'Object2'), ('ConnectP2', 'SubObject2'), ('ConnectL2', 'Point2'),
)
_ASC_ENDPOINT_MODES = {'Free': -1, 'Pad': 0, 'Trace': 1, 'Segment': 5, 'Separate Trace': 6}
_TRACE_PRINT_PLACES = {
    '4.3.0.5': {'mm': 4, 'mil': 4, 'inch': 6},
    '4.9.5.0': {'mm': 4},
    '5.3.5.1': {'mm': 5},
}
_NETS = '/Source/Board/Nets/Net'
_MODEL_NETS = '/Board[1]/Nets[1]/'
_NET_SETTING = re.compile(rf'(?P<owner>{_PCB_NET_PATH})/(?P<field>[^/]+|Teardrops\[1\]/@record)')
_NET_ROUTING_LENGTHS = ('Width', 'Clearance')
_NET_TEARDROPS = 'Teardrops[1]/@record'
_NET_XML_DEFAULTS = {
    'AllowLoops': (_PCB_DISABLED, ('4.3.0.5', '4.9.5.0', '5.3.5.1'), 'pcb-xml-disallow-loops-default'),
    'HiddenId': (('integer', '', -1), ('4.3.0.5',), 'pcb-xml-unlinked-net-id-default'),
}
_ASC_NET_DEFAULTS = {
    'AllowLoops': (_PCB_DISABLED, 'pcb-asc-disallow-loops-default'),
    'HiddenId': (_PCB_UNASSIGNED, 'pcb-asc-unlinked-net-id-default'),
}
_ENDPOINT_FIELDS = ('Connected1', 'Connected2', 'Object1', 'Object2', 'SubObject1', 'SubObject2',
                    'Group', 'PairSeparateTrace')
_POINT_FIELDS = ('@record', 'Layer', 'Via', 'Meander', 'MeanderAngle', 'PairTarget', 'PairNecked')
_PAIR_PRECISION = 'pcb-xml-differential-route-precision'
_ASC_PAIR_PRECISION = 'pcb-asc-differential-route-precision'
_PAIR_DEFAULTS = 'pcb-xml-differential-route-defaults'
_PAIRS = '/Source/Board/DifferentialPairs/DifferentialPair'
_PAIR_PATH = r'/Board\[1\]/DifferentialPairs\[1\]/DifferentialPair\[\d+\]'
_PAIR_OWNER = re.compile(rf'^{_PAIR_PATH}(?=/|$)')
_PAIR_VERTEX = re.compile(rf'(?P<pair>{_PAIR_PATH})/Segments\[1\]/Segment\[\d+\]/CenterPoints\[1\]/CenterPoint\[\d+\]'
                          r'(?:/(?:PosPoints\[1\]/PosPoint|NegPoints\[1\]/NegPoint)\[\d+\])?')
_PAIR_VERTEX_UNITS = 'pcb-xml-differential-coordinate-units'
_PAIR_SHIELD_FIELDS = ('ShieldGroup', 'PosShieldGroup', 'NegShieldGroup')
_ASC_PAIR_SHIELD = re.compile(
    rf'{_PCB_CENTER_PATH}/(?:PosShieldGroup|NegShieldGroup'
    r'|(?:PosPoints\[1\]/PosPoint|NegPoints\[1\]/NegPoint)\[\d+\]/ShieldGroup)'
    rf'|{_PAIR_PATH}/(?:PosSeparateTraces\[1\]/PosTrace|NegSeparateTraces\[1\]/NegTrace)\[\d+\]'
    r'/Points\[1\]/Point\[\d+\]/ShieldGroup'
)
_ASC_PAIR_UNASSIGNED_SHIELD = 'pcb-asc-unassigned-differential-shield'
_PAIR_IDENTIFIERS = ('PosNet', 'NegNet', 'PosNetIndex', 'NegNetIndex', 'NetClass')
_SIDE_COLLECTIONS = ('PosPoints', 'NegPoints')
_ASC_PAIR_KEYS = ('Number', 'PosNet', 'NegNet', 'NetClass')
_ASC_SEGMENT_KEYS = ('PosLine', 'NegLine', 'StartPoint', 'StartSegment', 'EndPoint', 'EndSegment')
_ASC_CENTER_KEYS = ('Layer', 'ViaStyle', 'Type', 'PosLineSide', 'Necked', 'Selected', 'PhaseError',
                    'PosLine_StartPoint', 'PosLine_EndPoint', 'NegLine_StartPoint', 'NegLine_EndPoint')
_ASC_SEPARATE_KEYS = ('NetLine_Link', 'Group', 'ConnectMode1', 'ConnectMode2',
                      'Connect1', 'Connect2', 'ConnectL1', 'ConnectL2')
_PAIR_EMPTY_ROUTES = {'PosSeparateTraces': 'PcbPositiveTraces', 'NegSeparateTraces': 'PcbNegativeTraces'}
_PAIR_EMPTY_SIDES = {'PosPoints': 'PcbPositivePoints', 'NegPoints': 'PcbNegativePoints'}


def _xml_net_class_lengths(before, saved, wire_net, tree, units, fields):
    if not fields or units is None:
        return {}
    old, new = (net.target('Class') for net in (before, saved))
    if (old is None or new is None or old.path != new.path or old['Name'] != new['Name']
            or not old.get('AllLayers', False) or not new.get('AllLayers', False)):
        return {}
    rows = tree.select('/Source[1]'+new.path)
    if len(rows) != 1:
        return {}
    raw_class, = rows
    key = _xml_key(wire_net, 'NetClass')
    if (key != new.ordinal or _xml_key(raw_class, 'Id') != key or _xml_key(raw_class, 'AllLayers') is not True
            or (raw_class.scalar('Name', '') or '') != new['Name']):
        return {}
    properties = tuple(row.select('LayProperties/LayProperty') for row in (old, new, raw_class))
    if any(len(layer_rules) != 1 for layer_rules in properties):
        return {}
    earlier, written, raw = (layer_rules[0] for layer_rules in properties)
    verified = {}
    for field in fields:
        token = _xml_attribute(raw, field)
        if (wire_net.child(field) is not None or token is None or token.arguments[0].kind != 'number'
                or token.arguments[0].unit or earlier.get(field) != before[field] or written.get(field) != saved[field]):
            continue
        display = float(token.values[0])
        if (display == units.from_shared(before[field]) == units.from_shared(saved[field])
                and units.to_shared(display) == saved[field]):
            verified[saved.path+'/'+field] = 'pcb-xml-net-inherited-routing-units'
    return verified


def _same_net_connections(first, last):
    def targets(net):
        pads = (row.get('Pad') for row in net.select('Pads/Item'))
        return tuple(getattr(pad, 'path', pad) for pad in pads)

    def incoming(net):
        return {(ref.source.path, ref.name) for ref in net.incoming()}

    return targets(first) == targets(last) and incoming(first) == incoming(last)


def initial_pcb_xml_net_settings(before, after, left, right, load_wire):
    """Verify omitted inactive net flags and settings rebuilt from the XML class."""
    candidates = defaultdict(set)
    for path in left.keys() | right.keys():
        if not path.startswith(_MODEL_NETS) or (match := _NET_SETTING.fullmatch(path)) is None:
            continue
        field = match['field']
        a, b = left.get(path), right.get(path)
        if (b is None and (field in _PCB_NET_OMITTABLE_FLAGS and a == _PCB_DISABLED
                           or field in _NET_XML_DEFAULTS and a == _NET_XML_DEFAULTS[field][0])
                or field == _NET_TEARDROPS and a is None and b == ('record', '', 'PcbTeardrops')
                or field in _NET_ROUTING_LENGTHS and _positive_length_change(a, b)):
            candidates[match['owner']].add(field)
    if not candidates or not hasattr(after, 'select'):
        return {}
    tree = load_wire()
    unit = tree.metadata.get('units')
    profile = tree.metadata.get('source_version')
    units = LengthUnits(unit) if unit is not None and after.root.get('Units') == unit else None
    rules = {}
    for owner, fields in candidates.items():
        if any(left.get(owner+'/'+name) != right.get(owner+'/'+name) for name in _PCB_NET_IDENTITY):
            continue
        rows = tree.select('/Source[1]'+owner)
        nets = after.select(owner)
        if len(rows) != 1 or len(nets) != 1:
            continue
        wire, saved = rows[0], nets[0]
        if _xml_key(wire, 'Id') != saved.ordinal or (wire.scalar('Name', '') or '') != saved['Name']:
            continue
        rules.update((owner+'/'+field, 'pcb-xml-disabled-net-flags') for field in _PCB_NET_OMITTABLE_FLAGS
                     if field in fields and wire.child(field) is None and not saved.has(field))
        defaults = [field for field in fields.intersection(_NET_XML_DEFAULTS)
                    if profile in _NET_XML_DEFAULTS[field][1] and wire.child(field) is None and not saved.has(field)]
        if defaults and hasattr(before, 'select') and _same_net_connections(before.one(owner), saved):
            rules.update((owner+'/'+field, _NET_XML_DEFAULTS[field][2]) for field in defaults)
        if (_NET_TEARDROPS in fields and wire.child('Teardrops') is None
                and saved.child_count('Teardrops') == 1 and not saved.one('Teardrops').children()):
            rules[owner+'/'+_NET_TEARDROPS] = 'pcb-xml-empty-net-teardrops'
        dimensions = fields.intersection(_NET_ROUTING_LENGTHS)
        if dimensions and hasattr(before, 'select'):
            rules.update(_xml_net_class_lengths(before.one(owner), saved, wire, tree, units, dimensions))
    return rules


def initial_pcb_xml_trace_units(after, left, right, load_wire):
    """Check the exact display-unit conversion of ordinary trace geometry and phase."""
    if not hasattr(after, 'select'):
        return {}
    lengths = {'X': 1, 'Y': -1, 'Width': 1}
    candidates = defaultdict(list)
    for path in left.keys() & right.keys():
        point, _, field = path.rpartition('/')
        if ((field in lengths or field in _TRACE_PHASE_LENGTHS) and left[path] != right[path]
                and left[path][:2] == right[path][:2] == _TRACE_LENGTH
                and (match := _PCB_TRACE_POINT.fullmatch(point)) is not None and match['net'] is not None):
            candidates[point].append(path)
    if not candidates or (unit := after.root.get('Units')) is None:
        return {}
    tree = load_wire()
    if tree.metadata.get('units') != unit:
        return {}
    units = LengthUnits(unit)
    display_phase = tree.metadata.get('source_version') == '5.3.5.1'
    defaults = {**PCB_TRACE_POINT_DEFAULTS, 'ShieldGroup': PCB_XML_TRACE_SHIELD_VALUE}
    point_fields = set(_POINT_FIELDS) | defaults.keys()
    rules = {}
    for point, paths in candidates.items():
        scope = _PCB_TRACE_POINT.fullmatch(point)
        identities = ((scope['net'], ('@record', 'Name', 'Number')),
                      (scope['trace'], ('@record', 'Target1', 'Target2', 'Group', 'NetTrace')),
                      (point, point_fields))
        if any(left.get(owner+'/'+field, defaults.get(field)) != right.get(owner+'/'+field, defaults.get(field))
               for owner, fields in identities for field in fields):
            continue
        rows = tree.select('/Source[1]'+point)
        if len(rows) != 1:
            continue
        wire, = rows
        route = wire.parent.parent
        net = route.parent.parent
        saved = after.one(point)
        saved_net = after.one(scope['net'])
        if (_xml_key(wire, 'Id') != saved.ordinal or _xml_key(route, 'Id') != saved.parent.parent.ordinal
                or _xml_key(net, 'Id') != saved_net.ordinal or net.scalar('Name') != saved_net['Name']):
            continue
        for field, sign in lengths.items():
            path = point+'/'+field
            old = left[path][2] if path in left else saved.get(field)
            new = saved.get(field)
            token = _xml_attribute(wire, field)
            if field == 'Width' and old in (None, -1) and new in (None, -1) and token is None:
                continue
            if (old is None or new is None or token is None or token.arguments[0].kind != 'number'
                    or field == 'Width' and old != new and (old <= 0 or new <= 0)):
                break
            shown = float(token.values[0])
            if shown != sign*units.from_shared(old) or sign*units.to_shared(shown) != new or shown != sign*units.from_shared(new):
                break
        else:
            for path in paths:
                field = path.rsplit('/', 1)[1]
                if field in lengths:
                    rules[path] = _TRACE_UNITS
                elif display_phase and _exact_xml_length(_xml_attribute(wire, field), left[path][2], saved[field], units):
                    rules[path] = _TRACE_PHASE_UNITS
    return rules


def asc_positional_net(tree, net):
    rows = tree.select(net.path)
    if len(rows) != 1:
        return None
    raw_net, = rows
    if raw_net.values != (net['Name'],) or raw_net.scalar('Number') != net.ordinal:
        return None
    return raw_net


def initial_pcb_asc_net_defaults(before, after, left, right, load_asc):
    """Verify omitted link and loop defaults on the same connected net."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(set)
    for path in left.keys() - right.keys():
        if (match := _NET_SETTING.fullmatch(path)) is not None:
            field = match['field']
            default = _ASC_NET_DEFAULTS.get(field)
            if default is not None and left[path] == default[0]:
                candidates[match['owner']].add(field)
    rules = {}
    for owner, fields in candidates.items():
        if any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in _PCB_NET_IDENTITY):
            continue
        old, new = (doc.select(owner) for doc in (before, after))
        if len(old) != 1 or len(new) != 1 or not _same_net_connections(old[0], new[0]):
            continue
        saved = new[0]
        wire = asc_positional_net(load_asc(), saved)
        if wire is None or wire.scalar('NetClass') != saved.get('NetClass', -1):
            continue
        rules.update((owner+'/'+field, _ASC_NET_DEFAULTS[field][1]) for field in fields
                     if not wire.children(field) and not saved.has(field))
    return rules


def _asc_trace_grid_lines(tree, net):
    raw_net = asc_positional_net(tree, net)
    if raw_net is None:
        return None
    lines = raw_net.select('Lines/Line')
    return lines if len(lines) == net.one('Traces').child_count('Trace') else None


def _asc_trace_grid_rows(lines, trace, count):
    if lines is None:
        return None
    raw_trace = lines[trace.ordinal]
    if (raw_trace.scalar('OldNumber') != trace.ordinal
            or any(raw_trace.scalar(tag) != trace.get(field, -1) for tag, field in _ASC_ENDPOINT_SELECTORS)):
        return None
    for side in ('1', '2'):
        mode = _ASC_ENDPOINT_MODES.get(trace.get('Connected'+side))
        if mode is None or raw_trace.scalar('ConnectMode'+side) != mode:
            return None
    points = raw_trace.select('Points/pt')
    return points if len(points) == count else None


def _asc_trace_grid_matches(wire, saved):
    if wire.children() or len(wire.arguments) != 22:
        return False
    values = wire.values
    if (values[2] != saved['Lay'] or values[7] != saved.get('Jumper', 0)
            or values[9] != ('Y' if saved.get('Arc', False) else 'N')
            or values[10] != saved.get('ViaStyle', -1)
            or values[14] != ('Y' if saved.get('Selected', False) else 'N')):
        return False
    for field, column in _TRACE_LENGTH_COLUMNS.items():
        token = wire.arguments[column]
        value = saved.get(field, -1 if field == 'Width' else None)
        if token.kind != 'number' or token.unit or float(token.value) != value:
            return False
    return True


def _trace_grid_lengths(point, left, right):
    changed = []
    inherited = (*_TRACE_LENGTH, -1)
    for field in _TRACE_LENGTH_COLUMNS:
        path = point+'/'+field
        old, new = left.get(path), right.get(path)
        if old == new or (field == 'Width' and (old, new) in ((None, inherited), (inherited, None))):
            continue
        if (old is None or new is None or old[:2] != new[:2] or old[:2] != _TRACE_LENGTH
                or abs(old[2]) > _BINARY_COORDINATE_LIMIT or new[2] != _wire_grid(old[2])
                or (field == 'Width' and (old[2] <= 0. or new[2] <= 0.))):
            return None
        changed.append(path)
    return changed


def _collapsed_trace_vertices(before, after):
    earlier, saved = ([(point['X'], point['Y']) for point in rows] for rows in (before, after))
    collapsed = set()
    for index in range(len(earlier)-1):
        if earlier[index] != earlier[index+1] and saved[index] == saved[index+1]:
            collapsed.update((index, index+1))
    return collapsed


def initial_pcb_positional_trace_grid(before, after, left, right, *, load_asc=None):
    """Verify retained trace lengths and the absent ASC spelling of an unassigned shield."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(set)
    for path, fact in left.items():
        point, _, field = path.rpartition('/')
        length = field in _TRACE_LENGTH_COLUMNS and path in right and fact != right[path]
        unassigned = load_asc is not None and field == 'ShieldGroup' and fact == _PCB_UNASSIGNED and path not in right
        if (length or unassigned) and (scope := _PCB_TRACE_POINT.fullmatch(point)) is not None and scope['net'] is not None:
            candidates[scope['trace']].add(point)
    if not candidates:
        return {}
    tree = load_asc() if load_asc is not None else None

    @cache
    def asc_lines(path):
        return _asc_trace_grid_lines(tree, after.one(path))

    rules = {}
    for trace, paths in candidates.items():
        net = trace.rsplit('/Traces[1]/', 1)[0]
        scopes = ((net, ('@record', 'Name', 'Number')),
                  (trace, ('@record', 'Target1', 'Target2', 'Connected1', 'Connected2', 'Group', 'NetTrace')))
        if any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for owner, fields in scopes for field in fields):
            continue
        old, saved = (doc.select(trace) for doc in (before, after))
        if len(old) != 1 or len(saved) != 1:
            continue
        previous, reopened = (rows[0].select('Points/Point') for rows in (old, saved))
        if len(previous) != len(reopened):
            continue
        wire = _asc_trace_grid_rows(asc_lines(net), saved[0], len(reopened)) if tree is not None else None
        if tree is not None and wire is None:
            continue
        collapsed = _collapsed_trace_vertices(previous, reopened)
        for index, point in enumerate(reopened):
            if point.path not in paths or index in collapsed:
                continue
            if any(left.get(point.path+'/'+field, PCB_TRACE_POINT_DEFAULTS.get(field))
                   != right.get(point.path+'/'+field, PCB_TRACE_POINT_DEFAULTS.get(field))
                   for field in (*_POINT_FIELDS, *PCB_TRACE_POINT_DEFAULTS)):
                continue
            if wire is not None and not _asc_trace_grid_matches(wire[index], point):
                continue
            lengths = _trace_grid_lengths(point.path, left, right)
            if lengths is None:
                continue
            rules.update(dict.fromkeys(lengths, _POSITIONAL_TRACE_GRID))
            shield = point.path+'/ShieldGroup'
            if wire is not None and left.get(shield) == _PCB_UNASSIGNED and shield not in right:
                rules[shield] = _ASC_UNASSIGNED_TRACE_SHIELD
    return rules


def _ratline_pad_identity(target, projected_names, projected_pad_labels):
    if target is None:
        return None
    part = target.parent.parent.parent
    name = None if part.path+'/Name' in projected_names else part['Name']
    labels = tuple(None if target.path+'/'+field in projected_pad_labels else target[field]
                   for field in ('StringNumber', 'Name'))
    return target.path, labels, part['RefDes'], name, part.get('HiddenId')


def _asc_ratline_values(line, coordinates, endpoints):
    selectors = tuple(line['ComponentIndex'+end] for end in ('1', '2')) + tuple(
        pad.ordinal+1 if pad is not None else -1 for pad in endpoints)
    return ('Y' if line.get('Enabled', True) else 'N', *coordinates, *selectors,
            'Y' if line.get('Hidden', False) else 'N')


def _asc_ratline_grid_matches(wire, expected):
    if wire.children() or len(wire.arguments) != 10:
        return False
    if any(token.kind != 'number' or token.unit for token in wire.arguments[1:9]):
        return False
    values = wire.values
    return (values[0] == expected[0] and values[9] == expected[9]
            and all(type(value) is int for value in values[5:9]) and values[5:9] == expected[5:9]
            and tuple(map(float, values[1:5])) == expected[1:5])


def _ratline_candidates(left, right):
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if (path.startswith('/Board[1]/Ratlines[1]/') and left[path] != right[path]
                and (match := _RATLINE_FIELD.fullmatch(path))):
            candidates[match['line']].add(path)
    return candidates


def _same_ratline_targets(first, last, left, right, *, projected_names=(), projected_pad_labels=()):
    if (first.get('Enabled', True) != last.get('Enabled', True) or first.get('Hidden', False) != last.get('Hidden', False)
            or any(left.get(first.path+'/'+key) != right.get(last.path+'/'+key) for key in ('Pad1', 'Pad2'))):
        return None
    old, new = (tuple(row.target(key) for key in ('Pad1', 'Pad2')) for row in (first, last))
    if any(_ratline_pad_identity(a, projected_names, projected_pad_labels)
           != _ratline_pad_identity(b, projected_names, projected_pad_labels)
           for a, b in zip(old, new, strict=True)):
        return None
    return new


def _ratline_collapsed(earlier, saved):
    return earlier[:2] != earlier[2:] and saved[:2] == saved[2:]


def pcb_positional_ratline_grid(before, after, left, right, *, load_asc=None):
    """Verify rounding on a connection guide with the same two ordered targets."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = _ratline_candidates(left, right)
    if not candidates:
        return {}
    written = None
    if load_asc is not None:
        written = load_asc().select('/Board/Connections/Connection')
        if len(written) != len(after.select('/Board/Ratlines/Ratline')):
            return {}
    rules = {}
    for owner, paths in candidates.items():
        old, new = (doc.select(owner) for doc in (before, after))
        if len(old) != 1 or len(new) != 1:
            continue
        first, last = old[0], new[0]
        pads = _same_ratline_targets(first, last, left, right)
        if pads is None:
            continue
        earlier, saved = (tuple(row[field] for field in _RATLINE_COORDINATES) for row in (first, last))
        if (any(type(a) not in (int, float) or not math.isfinite(a) or abs(a) > _BINARY_COORDINATE_LIMIT
                or b != _wire_grid(a) for a, b in zip(earlier, saved, strict=True))
                or _ratline_collapsed(earlier, saved)):
            continue
        if written is None or _asc_ratline_grid_matches(written[last.ordinal], _asc_ratline_values(last, saved, pads)):
            rules.update(dict.fromkeys(paths, _RATLINE_GRID))
    return rules


def pcb_asc_ratline_evidence(source, reference, actual, left, right, input_delta, notices):
    """Collect guide coordinates and pad bindings before releasing the reference model."""
    candidates = _ratline_candidates(left, right)
    if not candidates or input_delta is None:
        return ()
    scope = '/Board/Ratlines/Ratline'
    authored, canonical, saved = (doc.select(scope) for doc in (source, reference, actual))
    if not len(authored) == len(canonical) == len(saved):
        return ()
    notice_owners = defaultdict(set)
    for notice in notices:
        if (notice.operation == 'export' and notice.format == 'asc'
                and notice.rule in ('asc-text-sanitization', 'asc-text-encoding')):
            notice_owners[notice.rule].update(notice.paths)
    projected_names = asc_projected_text(*input_delta, notice_owners)
    rows = [None]*len(saved)
    for original, old, new in zip(authored, canonical, saved, strict=True):
        paths = candidates.get(new.path)
        if not paths or original.path != old.path or old.path != new.path:
            continue
        if _same_ratline_targets(original, new, *input_delta, projected_names=projected_names) is None:
            continue
        pads = _same_ratline_targets(old, new, left, right)
        if pads is None:
            continue
        source_xy, old_xy, new_xy = (tuple(row[field] for field in _RATLINE_COORDINATES)
                                     for row in (original, old, new))
        if source_xy != new_xy or _ratline_collapsed(new_xy, old_xy):
            continue
        changed = [(column, new.path+'/'+field) for column, (field, a, b)
                   in enumerate(zip(_RATLINE_COORDINATES, old_xy, new_xy, strict=True), 1) if a != b]
        if all(path in paths for _, path in changed):
            rows[new.ordinal] = (_asc_ratline_values(old, old_xy, pads), _asc_ratline_values(new, new_xy, pads), changed)
    return rows


def reference_pcb_asc_ratline_precision(before, after, left, right, input_delta, *, evidence):
    """Verify the legacy ASC print of both endpoints of a retained connection guide."""
    earlier, later = (tree.select('/Board/Connections/Connection') for tree in (before, after))
    if not len(evidence) == len(earlier) == len(later):
        return {}, {}
    modeled, serialized = {}, {}
    for row, old_wire, new_wire in zip(evidence, earlier, later, strict=True):
        if row is None or old_wire.path != new_wire.path:
            continue
        old, new, changed = row
        if (not _asc_ratline_grid_matches(old_wire, old) or not _asc_ratline_grid_matches(new_wire, new)):
            continue
        if all(_pcb_asc_printed_length(path, old_wire.arguments[column], new_wire.arguments[column],
                                       left, right, input_delta) for column, path in changed):
            for column, path in changed:
                modeled[path] = _ASC_RATLINE_PRECISION
                serialized[new_wire.path+f'/@{column}'] = _ASC_RATLINE_PRECISION
    return modeled, serialized


def _xml_ratline_pad_key(pad):
    if pad is None:
        return -1
    if pad.has('Id'):
        return pad['Id']
    pattern = pad.parent.parent
    if pattern['Type'] == 16 and pad.parent.child_count() == 1:
        return 1
    return None


def _xml_ratline_address(line, pads):
    return (line.ordinal, line['ComponentIndex1'], line['ComponentIndex2'], *map(_xml_ratline_pad_key, pads))


def _xml_ratline_matches(wire, address, hidden):
    return (None not in address and tuple(_xml_key(wire, field) for field in _XML_RATLINE_ADDRESS) == address
            and _xml_key(wire, 'Enabled') is not False and bool(_xml_key(wire, 'Hidden')) == hidden)


def pcb_xml_ratline_units(before, after, left, right, load_wire, *, projected_pad_labels=()):
    """Verify the display-unit print of the same guide and its ordered endpoints."""
    candidates = _ratline_candidates(left, right)
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    tree = load_wire()
    unit = tree.metadata.get('units')
    if unit not in UNIT_NAMES or after.root.get('Units') != unit:
        return {}
    units = LengthUnits(unit)
    scope = _RATLINE_ROWS
    old, new = (doc.select(scope) for doc in (before, after))
    written = tree.select('/Source'+scope)
    if not len(old) == len(new) == len(written):
        return {}
    rules = {}
    for first, last, wire in zip(old, new, written, strict=True):
        paths = candidates.get(last.path)
        if not paths or first.path != last.path or not last.get('Enabled', True):
            continue
        pads = _same_ratline_targets(first, last, left, right, projected_pad_labels=projected_pad_labels)
        if pads is None or not _xml_ratline_matches(wire, _xml_ratline_address(last, pads), last.get('Hidden', False)):
            continue
        earlier, saved = (tuple(line[field] for field in _RATLINE_COORDINATES) for line in (first, last))
        if not _ratline_collapsed(earlier, saved) and all(
                _exact_xml_length(_xml_attribute(wire, field), a, b, units, -1 if field.startswith('Y') else 1)
                for field, a, b in zip(_RATLINE_COORDINATES, earlier, saved, strict=True)):
            rules.update(dict.fromkeys(paths, _XML_RATLINE_UNITS))
    return rules


def pcb_xml_ratline_evidence(source, reference, actual, left, right, input_delta, load_projected_labels):
    """Keep ordered pad addresses and author coordinates for selected XML guides."""
    candidates = _ratline_candidates(left, right)
    if not candidates:
        return ()
    authored, canonical, saved = (doc.select(_RATLINE_ROWS) for doc in (source, reference, actual))
    if not len(authored) == len(canonical) == len(saved):
        return ()
    evidence = [None] * len(saved)
    for first, old, new in zip(authored, canonical, saved, strict=True):
        if (new.path not in candidates or first.path != old.path or old.path != new.path
                or not new.get('Enabled', True)):
            continue
        pads = _same_ratline_targets(old, new, left, right)
        if pads is None:
            continue
        if (_same_ratline_targets(first, new, *input_delta) is None
                and _same_ratline_targets(first, new, *input_delta, projected_pad_labels=load_projected_labels()) is None):
            continue
        earlier, compared, reopened = (tuple(row[field] for field in _RATLINE_COORDINATES)
                                       for row in (first, old, new))
        if _ratline_collapsed(earlier, compared) or _ratline_collapsed(earlier, reopened):
            continue
        old_pads = tuple(old.target(field) for field in ('Pad1', 'Pad2'))
        evidence[new.ordinal] = (_xml_ratline_address(old, old_pads), _xml_ratline_address(new, pads),
                                 new.get('Hidden', False), earlier)
    return evidence


def reference_pcb_xml_ratline_precision(before, after, left, right, input_delta, *, evidence):
    """Verify every coordinate in the 4.3 PCB XML print of a retained guide."""
    if not evidence:
        return {}, {}
    profile, unit = _same_pcb_xml_placement_units(before, after)
    if profile != '4.3.0.5' or unit not in PCB_LEGACY_XML_RATLINE_PRINT_PLACES:
        return {}, {}
    first, last = (doc.select('/Source'+_RATLINE_ROWS) for doc in (before, after))
    if not len(first) == len(last) == len(evidence):
        return {}, {}
    units = LengthUnits(unit)
    places = PCB_LEGACY_XML_RATLINE_PRINT_PLACES[unit]
    modeled, serialized = {}, {}
    for prior, written, measured in zip(first, last, evidence, strict=True):
        if measured is None or prior.path != written.path:
            continue
        old_address, new_address, hidden, source = measured
        if not (_xml_ratline_matches(prior, old_address, hidden) and _xml_ratline_matches(written, new_address, hidden)):
            continue
        scope = written.path.removeprefix('/Source[1]')
        paths = [reference_xml_retained_length(
            prior, written, field, -1 if field.startswith('Y') else 1, scope, units, places, left, right, input_delta,
            allow_equal=True, authored=(*_TRACE_LENGTH, value))
            for field, value in zip(_RATLINE_COORDINATES, source, strict=True)]
        if all(paths):
            for model_path, wire_path, changed in paths:
                if changed:
                    modeled[model_path] = _XML_RATLINE_PRECISION
                old_token, new_token = (_xml_attribute(row, model_path.rsplit('/', 1)[1]) for row in (prior, written))
                if old_token.values != new_token.values:
                    serialized[wire_path] = _XML_RATLINE_PRECISION
    return modeled, serialized


def _paired_rows(before, after, scope):
    first, last = (node.select(scope) for node in (before, after))
    earlier, saved = (tuple(_xml_key(row, 'Id') for row in rows) for rows in (first, last))
    if (earlier != saved or len(set(earlier)) != len(earlier)
            or any(type(key) is not int or key < 0 for key in earlier)):
        return ()
    return zip(first, last, strict=True)


def _endpoints_agree(before, after, *, allow_unused, separate=False):
    for field in _ENDPOINT_FIELDS:
        earliest, saved = (_xml_key(row, field) for row in (before, after))
        if earliest == saved or (separate and field == 'Group' and {earliest, saved} == {-1, None}):
            continue
        return False
    inactive = _pcb_unused_xml_endpoint_indices(before, after) if allow_unused else {}
    for field in ('Point1', 'Point2'):
        if _xml_key(before, field) != _xml_key(after, field):
            saved = _xml_attribute(after, field)
            if saved is None or saved.path+'/@0' not in inactive:
                return False
    return True


def _point_state_agrees(before, after, owner, left, right, input_delta):
    original_via, written_via = (_xml_key(row, 'ViaStyle') for row in (before, after))
    # The canonical XML can omit a selector that we write as explicitly unassigned.
    # Its spelling stays in review while the geometry follows the reopened reference.
    if (_xml_key(before, 'Lay') != _xml_key(after, 'Lay')
            or (original_via != written_via and (original_via, written_via) != (None, -1))
            or not _pcb_owner_unchanged(left, right, input_delta, owner, _POINT_FIELDS)):
        return False
    shields = tuple(_xml_key(row, 'ShieldGroup') for row in (before, after))
    field = owner+'/ShieldGroup'
    if all(value in (None, -1) for value in shields):
        if any(facts.get(field) not in (None, PCB_XML_TRACE_SHIELD_VALUE) for facts in (left, right, *input_delta)):
            return False
    elif shields[0] != shields[1] or not _pcb_owner_unchanged(left, right, input_delta, owner, ('ShieldGroup',)):
        return False
    source, output = input_delta
    for field in ('Arc', 'Jumper'):
        default = PCB_TRACE_POINT_DEFAULTS[field]
        path = owner+'/'+field
        encoded = _xml_key(after, field)
        if _xml_key(before, field) != encoded or left.get(path) != right.get(path):
            return False
        if (source.get(path) != output.get(path)
                and (source.get(path) != default or path in output or encoded is not None)):
            return False
    return True


def reference_pcb_trace_precision(before, after, left, right, input_delta, *, native_input):
    """Verify trace print rounding and unassigned shield selectors on the same vertices."""
    if not any(path.startswith(_MODEL_NETS) and '/Traces[1]/' in path for path in left):
        return {}, {}
    declared, written = ((tree.metadata.get('source_version'), tree.metadata.get('units')) for tree in (before, after))
    profile, unit = declared
    places = _TRACE_PRINT_PLACES.get(profile, {}).get(unit) if native_input else None
    check_shield = profile in PCB_XML_TRACE_SHIELD_PROFILES and any(
        path.startswith(_MODEL_NETS) and '/Traces[1]/' in path and path.endswith('/ShieldGroup') for path in left)
    if declared != written or (places is None and not check_shield):
        return {}, {}

    units = LengthUnits(unit) if places is not None else None
    unpaired = {first.path for first, _ in _matching_unpaired_pcb_nets(before, after, asc=False)}
    modeled, serialized = {}, {}
    for first, last in _paired_rows(before, after, _NETS):
        net = first.path.removeprefix('/Source[1]')
        if first.scalar('Name') != last.scalar('Name') or not _pcb_owner_unchanged(
                left, right, input_delta, net, ('@record', 'Name', 'Number')):
            continue
        for earlier, saved in _paired_rows(first, last, 'Traces/Trace'):
            trace = earlier.path.removeprefix('/Source[1]')
            if not _endpoints_agree(earlier, saved, allow_unused=first.path in unpaired) or not _pcb_owner_unchanged(
                    left, right, input_delta, trace, ('@record', 'Target1', 'Target2', 'Group')):
                continue
            for a, b in _paired_rows(earlier, saved, 'Points/Point'):
                point = a.path.removeprefix('/Source[1]')
                if not _point_state_agrees(a, b, point, left, right, input_delta):
                    continue
                path = point+'/ShieldGroup'
                shield = (_xml_attribute(a, 'ShieldGroup')
                          if check_shield and left.get(path) == PCB_XML_TRACE_SHIELD_VALUE and path not in right
                          and b.child('ShieldGroup') is None else None)
                verify_shield = shield is not None and shield.values == (-1,)
                matched_dimensions = set()
                for field, sign in (('X', 1), ('Y', -1), ('Width', 1)):
                    same_print = _xml_key(a, field) == _xml_key(b, field)
                    if (verify_shield and same_print
                            and _pcb_owner_unchanged(left, right, input_delta, point, (field,))):
                        matched_dimensions.add(field)
                        continue
                    if places is not None and (evidence := reference_xml_retained_length(
                            a, b, field, sign, point, units, places, left, right, input_delta,
                            allow_equal=verify_shield)) is not None:
                        matched_dimensions.add(field)
                        dimension, raw, changed = evidence
                        if changed:
                            modeled[dimension] = PCB_XML_TRACE_PRECISION
                        if not same_print:
                            serialized[raw] = PCB_XML_TRACE_PRECISION
                if verify_shield and len(matched_dimensions) == 3:
                    modeled[path] = PCB_XML_TRACE_SHIELD_RULE
                    for suffix in ('', '/@0', '/@content'):
                        serialized[shield.path+suffix] = PCB_XML_TRACE_SHIELD_RULE
    return modeled, serialized


def _pairs_with_changed_references(*deltas):
    blocked = set()
    for left, right in deltas:
        for path in left.keys() | right.keys():
            old, new = left.get(path), right.get(path)
            if old == new:
                continue
            references = [fact for fact in (old, new) if fact is not None and fact[0] in ('reference', 'unresolved')]
            if references:
                owners = (path, *(fact[2] for fact in references if fact[0] == 'reference'))
                blocked.update(match[0] for owner in owners if (match := _PAIR_OWNER.match(owner)))
    return blocked


def initial_pcb_asc_differential_shields(left, right):
    """Verify the omission of unassigned shield slots on an unchanged pair."""
    candidates = {}
    blocked = set()
    for path in left.keys() | right.keys():
        pair = _PAIR_OWNER.match(path)
        if pair is None or left.get(path) == right.get(path):
            continue
        if left.get(path) == _PCB_UNASSIGNED and path not in right and _ASC_PAIR_SHIELD.fullmatch(path):
            candidates[path] = pair[0]
        else:
            blocked.add(pair[0])
    if not candidates:
        return {}
    blocked.update(_pairs_with_changed_references((left, right)))
    return {path: _ASC_PAIR_UNASSIGNED_SHIELD for path, pair in candidates.items() if pair not in blocked}


def _xml_pair_vertex_address(wire, saved):
    side = saved.kind in ('PosPoint', 'NegPoint')
    center, raw_center = (saved.parent.parent, wire.parent.parent) if side else (saved, wire)
    segment, raw_segment = center.parent.parent, raw_center.parent.parent
    pair, raw_pair = segment.parent.parent, raw_segment.parent.parent
    net_class = pair.target('Class')
    if (_xml_key(raw_pair, 'NetClass') != (-1 if net_class is None else net_class.ordinal)
            or (raw_pair.scalar('Name', '') or '') != pair.get('Name', '')
            or _xml_key(raw_pair, 'Id') != pair.ordinal):
        return False
    address = (
        (raw_pair, pair, (('PosNet', 'PosNetIndex'), ('NegNet', 'NegNetIndex'))),
        (raw_segment, segment, (('PosTrace', 'PosTraceIndex'), ('NegTrace', 'NegTraceIndex'),
                               *((field, field) for field in ('StartPoint', 'StartSegment', 'EndPoint', 'EndSegment')))),
        (raw_center, center, tuple((field, field) for field in (
            'Lay', 'ViaStyle', 'PosTrace_StartPoint', 'PosTrace_EndPoint', 'NegTrace_StartPoint', 'NegTrace_EndPoint'))),
    )
    if side:
        address += ((wire, saved, (('Lay', 'Lay'), ('ViaStyle', 'ViaStyle'))),)
    shields = [(raw_center, center, field) for field in ('PosShieldGroup', 'NegShieldGroup')]
    if side:
        shields.append((wire, saved, 'ShieldGroup'))
    return (all(_xml_key(raw, field) == actual.get(member)
                for raw, actual, keys in address for field, member in keys)
            and all((_xml_key(raw, field) if raw.child(field) is not None else -1) == actual.get(field, -1)
                    for raw, actual, field in shields))


def initial_pcb_xml_differential_units(after, left, right, load_wire):
    """Verify written coordinates without changes to the pair's route state or references."""
    candidates = defaultdict(lambda: defaultdict(set))
    blocked = set()
    for path in left.keys() | right.keys():
        pair = _PAIR_OWNER.match(path)
        if pair is None or left.get(path) == right.get(path):
            continue
        vertex, _, axis = path.rpartition('/')
        if (axis in ('X', 'Y') and _PAIR_VERTEX.fullmatch(vertex)
                and left.get(path, ())[:2] == right.get(path, ())[:2] == _TRACE_LENGTH):
            candidates[pair[0]][vertex].add(axis)
        elif not (axis in _PAIR_SHIELD_FIELDS and left.get(path) == _PCB_UNASSIGNED and path not in right):
            blocked.add(pair[0])
    if not candidates or not hasattr(after, 'select'):
        return {}
    eligible = candidates.keys() - blocked - _pairs_with_changed_references((left, right))
    if not eligible:
        return {}
    tree = load_wire()
    unit = tree.metadata.get('units')
    if unit not in UNIT_NAMES or after.root.get('Units') != unit:
        return {}
    units = LengthUnits(unit)
    rules = {}
    for pair in eligible:
        for vertex, axes in candidates[pair].items():
            written, reopened = (tree.select('/Source[1]'+vertex), after.select(vertex))
            if len(written) != 1 or len(reopened) != 1:
                continue
            raw, saved = written[0], reopened[0]
            if not _xml_pair_vertex_address(raw, saved):
                continue
            coords = ((axis, sign, saved[axis]) for axis, sign in (('X', 1), ('Y', -1)))
            if all(_exact_xml_length(_xml_attribute(raw, axis), left.get(vertex+'/'+axis, (*_TRACE_LENGTH, value))[2],
                                     value, units, sign) for axis, sign, value in coords):
                rules.update((vertex+'/'+axis, _PAIR_VERTEX_UNITS) for axis in axes)
    return rules


def _ordered_rows(before, after, scope):
    earlier, saved = (row.select(scope) for row in (before, after))
    return zip(earlier, saved, strict=True) if len(earlier) == len(saved) else ()


def _same_differential_vertex(before, after, *, omit_elements=()):
    omitted = ('X', 'Y', 'Selected')
    return (bool(_xml_key(before, 'Selected')) == bool(_xml_key(after, 'Selected'))
            and _xml_contents(before, omit=omitted, omit_elements=omit_elements)
            == _xml_contents(after, omit=omitted, omit_elements=omit_elements))


def _differential_vertices(before, after):
    for old_segment, new_segment in _ordered_rows(before, after, 'Segments/Segment'):
        if _xml_contents(old_segment, omit_elements=('CenterPoints',)) != _xml_contents(
                new_segment, omit_elements=('CenterPoints',)):
            continue
        for old, new in _ordered_rows(old_segment, new_segment, 'CenterPoints/CenterPoint'):
            if not _same_differential_vertex(old, new, omit_elements=_SIDE_COLLECTIONS):
                continue
            yield old, new
            for side, collection in zip(('PosPoint', 'NegPoint'), _SIDE_COLLECTIONS, strict=True):
                for first, last in _ordered_rows(old, new, f'{collection}/{side}'):
                    if _same_differential_vertex(first, last):
                        yield first, last


def _xml_separate_vertices(before, after):
    defaults = {field: fact[2] for field, fact in PCB_TRACE_POINT_DEFAULTS.items()}
    omitted = ('X', 'Y', 'Id', *defaults)
    for side in ('Pos', 'Neg'):
        for earlier, saved in _paired_rows(before, after, f'{side}SeparateTraces/{side}Trace'):
            if (not _endpoints_agree(earlier, saved, allow_unused=True, separate=True)
                    or _xml_key(earlier, 'TraceId') != _xml_key(saved, 'TraceId')):
                continue
            old, new = (route.select('Points/Point') for route in (earlier, saved))
            old_ids, new_ids = (tuple(_xml_key(point, 'Id') for point in rows) for rows in (old, new))
            if (len(old) != len(new) or new_ids != tuple(range(len(new)))
                    or old_ids not in (new_ids, (None,)*len(new))):
                continue
            for a, b in zip(old, new, strict=True):
                if _xml_contents(a, omit=omitted) != _xml_contents(b, omit=omitted):
                    continue
                if all((_xml_key(a, field) if a.child(field) is not None else default)
                       == (_xml_key(b, field) if b.child(field) is not None else default)
                       for field, default in defaults.items()):
                    yield a, b


def _verified_xml_pairs(before, after, left, right, input_delta):
    blocked = _pairs_with_changed_references((left, right), input_delta)
    for first, last in _paired_rows(before, after, _PAIRS):
        pair = last.path.removeprefix('/Source[1]')
        if (pair not in blocked and first.scalar('Name') == last.scalar('Name')
                and all(_xml_key(first, key) == _xml_key(last, key) for key in _PAIR_IDENTIFIERS)):
            yield first, last


def reference_pcb_xml_differential_route_precision(before, after, left, right, input_delta):
    """Verify printed coordinates against the retained DIP route vertices."""
    if not any(_PAIR_OWNER.match(path) and path.endswith(('/X', '/Y')) for path in left):
        return {}, {}
    profile, display = _same_pcb_xml_placement_units(before, after)
    if profile != '4.3.0.5' or display not in ('mm', 'mil'):
        return {}, {}

    units = LengthUnits(display)
    modeled, serialized = {}, {}
    for first, last in _verified_xml_pairs(before, after, left, right, input_delta):
        for vertices in (_differential_vertices, _xml_separate_vertices):
            for a, b in vertices(first, last):
                owner = b.path.removeprefix('/Source[1]')
                for field, sign in (('X', 1), ('Y', -1)):
                    evidence = reference_xml_retained_length(a, b, field, sign, owner, units, 4, left, right, input_delta)
                    if evidence is not None:
                        path, raw, changed = evidence
                        if changed:
                            modeled[path] = _PAIR_PRECISION
                        serialized[raw] = _PAIR_PRECISION
    return modeled, serialized


def reference_pcb_xml_differential_defaults(before, after, left, right, input_delta):
    """Account for omitted inactive flags and empty differential tables in legacy XML."""
    empty_kinds = (*_PAIR_EMPTY_ROUTES, *_PAIR_EMPTY_SIDES)
    suffixes = ('/Selected', *(f'/{kind}[1]/@record' for kind in empty_kinds))
    flags = tuple('/'+field for field in PCB_TRACE_POINT_DEFAULTS)
    if not (any(_PAIR_OWNER.match(path) and path.endswith(suffixes) for path in right.keys()-left.keys())
            or any(_PAIR_OWNER.match(path) and path.endswith(flags) for path in left.keys()-right.keys())):
        return {}, {}
    profile, display = _same_pcb_xml_placement_units(before, after)
    if profile != '4.3.0.5' or display not in ('mm', 'mil'):
        return {}, {}

    units = LengthUnits(display)
    source, output = input_delta
    modeled, serialized = {}, {}

    def position_matches(a, b, point):
        return all(reference_xml_retained_length(a, b, axis, sign, point, units, 4, left, right, input_delta,
                                                allow_equal=True) is not None for axis, sign in (('X', 1), ('Y', -1)))

    def omit_flag(path, attribute, rule):
        modeled[path] = rule
        for suffix in ('', '/@0', '/@content'):
            serialized[attribute.path+suffix] = rule

    def omit_empty(old, new, collections):
        approved = set()
        for kind, record in collections.items():
            added = new.children(kind)
            if old.children(kind) or len(added) != 1 or added[0].items:
                continue
            child = added[0].path
            path = child.removeprefix('/Source[1]')+'/@record'
            if path not in left and right.get(path) == ('record', '', record) and path not in source and path not in output:
                modeled[path] = _PAIR_DEFAULTS
                serialized[child] = serialized[child+'/@content'] = _PAIR_DEFAULTS
                approved.add(child)
        if approved and _order_with_insertions(old, new, approved):
            serialized[new.path+'/@content'] = _PAIR_DEFAULTS

    for first, last in _verified_xml_pairs(before, after, left, right, input_delta):
        omit_empty(first, last, _PAIR_EMPTY_ROUTES)
        for a, b in _differential_vertices(first, last):
            point = b.path.removeprefix('/Source[1]')
            selection = point+'/Selected'
            flag = _xml_attribute(b, 'Selected')
            is_center = b.kind == 'CenterPoint'
            matches_selection = (a.child('Selected') is None and flag is not None and flag.values[0] is False
                                 and selection not in left and right.get(selection) == ('boolean', '', False)
                                 and selection not in source and selection not in output)
            if not (is_center or matches_selection) or not position_matches(a, b, point):
                continue
            if matches_selection:
                omit_flag(selection, flag, _PAIR_DEFAULTS)
            if is_center:
                omit_empty(a, b, _PAIR_EMPTY_SIDES)
        for a, b in _xml_separate_vertices(first, last):
            point = b.path.removeprefix('/Source[1]')
            omitted = []
            for name, fact in PCB_TRACE_POINT_DEFAULTS.items():
                path = point+'/'+name
                flag = _xml_attribute(a, name)
                if (flag is not None and b.child(name) is None and left.get(path) == fact and path not in right
                        and source.get(path) == fact and path not in output):
                    omitted.append((path, flag))
            if omitted and position_matches(a, b, point):
                for path, flag in omitted:
                    omit_flag(path, flag, _PCB_XML_ROUTE_DEFAULTS)
    return modeled, serialized


def _asc_separate_endpoints_agree(before, after):
    if any(before.scalar(key) != after.scalar(key) for key in _ASC_SEPARATE_KEYS):
        return False
    for end in ('1', '2'):
        a, b = (row.scalar('ConnectP'+end) for row in (before, after))
        if a == b:
            continue
        mode, component, pad = (before.scalar(key+end) for key in ('ConnectMode', 'Connect', 'ConnectL'))
        if not (all(type(v) is int for v in (a, b, mode, component, pad))
                and {a, b} == {-1, 0} and mode == 0 and component >= 0 and pad > 0):
            return False
    return True


def _asc_separate_vertices(before, after):
    for side in ('Pos', 'Neg'):
        rows = [node.select(f'SeparateLines_{side}/Line_{side}') for node in (before, after)]
        keys = [tuple(row.scalar('OldNumber') for row in table) for table in rows]
        ordinal = tuple(range(len(rows[1])))
        # Links address the side's list positions even when OldNumber is one-based.
        if keys[1] != ordinal or keys[0] not in (ordinal, tuple(range(1, len(ordinal)+1))):
            continue
        for number, (a, b) in enumerate(zip(*rows, strict=True), 1):
            if not _asc_separate_endpoints_agree(a, b):
                continue
            trace = f'{after.path}/{side}SeparateTraces[1]/{side}Trace[{number}]'
            for index, (old, new) in enumerate(_ordered_rows(a, b, 'Points/Point'), 1):
                if any(len(row.arguments) != 17 or row.children() for row in (old, new)):
                    continue
                if old.values[2:] == new.values[2:]:
                    yield f'{trace}/Points[1]/Point[{index}]', old, new


def reference_pcb_asc_differential_route_precision(before, after, left, right, input_delta):
    """Check ASC's printed pair coordinates and side-point meander angles."""
    fields = ('/X', '/Y', '/MeanderAngle')
    if not any(_PAIR_OWNER.match(path) and path.endswith(fields) for path in left):
        return {}, {}

    modeled, serialized = {}, {}
    blocked = _pairs_with_changed_references((left, right), input_delta)

    def retain(owner, field, original, written, raw, *, verify=_pcb_asc_printed_length):
        path = f'{owner}/{field}'
        if verify(path, original, written, left, right, input_delta):
            modeled[path] = _ASC_PAIR_PRECISION
            serialized[raw] = _ASC_PAIR_PRECISION

    for first, last in _ordered_rows(before, after, '/Board/DifferentialPairs/DifferentialPair'):
        if (last.path in blocked or first.values != last.values
                or any(first.scalar(key) != last.scalar(key) for key in _ASC_PAIR_KEYS)):
            continue
        for owner, old, new in _asc_separate_vertices(first, last):
            for column, axis in enumerate(('X', 'Y')):
                retain(owner, axis, old.arguments[column], new.arguments[column], new.path+f'/@{column}')
        for earlier, saved in _ordered_rows(first, last, 'Segments/Segment'):
            if any(earlier.scalar(key) != saved.scalar(key) for key in _ASC_SEGMENT_KEYS):
                continue
            for a, b in _ordered_rows(earlier, saved, 'CenterPoints/CenterPoint'):
                if any(a.scalar(key) != b.scalar(key) for key in _ASC_CENTER_KEYS):
                    continue
                for axis in ('X', 'Y'):
                    old, new = (_asc_scalar(row, axis) for row in (a, b))
                    if old is not None and new is not None:
                        retain(b.path, axis, old.arguments[0], new.arguments[0], new.path+'/@0')
                for collection, side in zip(_SIDE_COLLECTIONS, ('PosPoint', 'NegPoint'), strict=True):
                    for index, (old, new) in enumerate(_ordered_rows(a, b, f'{collection}/pt'), 1):
                        if any(len(row.arguments) != 9 or row.children() for row in (old, new)):
                            continue
                        if old.values[2:7] != new.values[2:7] or old.values[8] != new.values[8]:
                            continue
                        owner = f'{b.path}/{collection}[1]/{side}[{index}]'
                        for column, axis in enumerate(('X', 'Y')):
                            retain(owner, axis, old.arguments[column], new.arguments[column], new.path+f'/@{column}')
                        retain(owner, 'MeanderAngle', old.arguments[7], new.arguments[7], new.path+'/@7',
                               verify=_pcb_asc_printed_angle)
    return modeled, serialized
