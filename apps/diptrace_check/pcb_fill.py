"""Expose the fields inside a DIPXML copper-fill payload for comparison."""
from array import array
import base64
from collections import defaultdict
from dataclasses import dataclass
from decimal import Decimal
import hashlib
import math
import re
import zlib

from diptracelib import Record
from diptracelib.common.measurements import LengthUnits

from .acceptance import (
    PCB_DIP_FILL_UNAVAILABLE,
    _PCB_POUR_FIELD, _PCB_POUR_IDENTITY, _PCB_POUR_POINT, _same_xml_id, _wire_grid,
    _xml_attribute, _xml_contents, _xml_display_units, _xml_length_reprint,
)
from .pcb_drawing_precision import _ordered_polygon_grid
from .pcb_placement_precision import _wire_number


_ELEMENT = '/Source/Board/CopperPourFillsZ'
_POURS = '/Board/CopperPours/CopperPour'
_POUR_FLAGS = ('Locked', 'PanelExclude', 'Selected')
_COMPRESSION_RULE = 'pcb-xml-fill-compression'
_UNIT_RULE = 'pcb-xml-fill-display-units'
_EMPTY_SEGMENT_RULE = 'pcb-xml-empty-fill-segment-table'
_PRECISION_RULE = 'pcb-xml-canonical-fill-precision'
_DIP_FILL_GRID = 'pcb-dip-copper-fill-grid'
_DIP_OUTLINE_GRID = 'pcb-dip-copper-pour-outline-grid'
_PRINT_STEP = {'mm': Decimal('.00001'), 'mil': Decimal('.0001'), 'inch': Decimal('.000001')}
_TOKEN = re.compile(rb'[^ \t\r\n]+')
_INTEGER = re.compile(rb'[+-]?[0-9]+')
_NUMBER = re.compile(rb'[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?')
_FILLED_MEMBER = re.compile(
    r'/Board\[1\]/CopperPours\[1\]/CopperPour\[\d+\]/Fill\[1\]/(?:'
    r'Lines\[1\]/Line\[\d+\]/(?:X1|X2|Y1|Y2)|'
    r'SpokeLine\[1\]/Line\[\d+\]/(?:X1|X2|Y1|Y2|Width)|'
    r'Polygons\[1\]/Poly\[\d+\]/Points\[1\]/pt\[\d+\]/[XY])')

# Each entry gives the decoded row name, followed by its fields in wire order.
_BLOCK = {
    b'L': ('HatchLines', ('X1', 'Y1', 'X2', 'Y2', 'Region')),
    b'S': ('SpokeLines', ('X1', 'Y1', 'X2', 'Y2', 'Width', 'Region')),
    b'P': ('Polygon', ('X', 'Y')),
}
_SEGMENT_TABLES = {
    'Lines[1]/@record': ('Lines', 'PcbFillLines', b'L'),
    'SpokeLine[1]/@record': ('SpokeLine', 'PcbSpokeLines', b'S'),
}


@dataclass(slots=True)
class _Block:
    tag: bytes
    offsets: array
    region: int | None = None


def _named_blocks(blocks):
    named = {}
    polygon = 0
    for block in blocks:
        name = _BLOCK[block.tag][0]
        if block.tag == b'P':
            polygon += 1
            name += f'[{polygon}]'
        named[name] = block
    return named


def _integer(token):
    if not _INTEGER.fullmatch(token):
        raise ValueError('invalid copper-fill integer')
    value = int(token)
    if not -(2**63) <= value < 2**63:
        raise ValueError('copper-fill integer is outside its saved domain')
    return value


def _parse_blocks(payload):
    pours = {}
    current = None
    tokens = iter(_TOKEN.finditer(payload))
    for token in tokens:
        tag = token[0]
        if tag == b'F':
            key = _integer(next(tokens)[0])
            if key in pours:
                raise ValueError('duplicate copper-fill pour')
            pours[key] = current = []
            continue
        if current is None or tag not in _BLOCK:
            raise ValueError('invalid copper-fill record')
        if tag in (b'L', b'S') and any(block.tag == tag for block in current):
            raise ValueError('duplicate copper-fill line collection')
        region = _integer(next(tokens)[0]) if tag == b'P' else None
        count = _integer(next(tokens)[0])
        if count < 0:
            raise ValueError('invalid copper-fill count')
        offsets = array('Q')
        for _ in range(count):
            for index, field in enumerate(_BLOCK[tag][1]):
                member = next(tokens)
                if index == 0:
                    offsets.append(member.start())
                if field == 'Region':
                    _integer(member[0])
                elif not _NUMBER.fullmatch(member[0]) or not math.isfinite(float(member[0])):
                    raise ValueError('invalid copper-fill coordinate')
        current.append(_Block(tag, offsets, region))
    return pours


def _ordered_indices(count):
    # Paths compare lexically, so Vertex[10] precedes Vertex[1]. Walk the
    # decimal prefixes without allocating a list of path strings to sort.
    def descendants(index):
        for child in range(index*10, min(index*10+10, count+1)):
            yield from descendants(child)
        yield index

    for index in range(1, min(10, count+1)):
        yield from descendants(index)


@dataclass(slots=True)
class _Payload:
    path: str
    encoding: tuple
    text: bytes
    pours: dict
    unit: str

    def rows(self):
        yield self.path, ('record', '', 'CopperPourFillsZ')
        yield self.path+'/@0', ('compressed-payload', '', self.encoding)
        yield self.path+'/@content', ('order', '', (('value', 0),))
        yield self.path+'/@pour-order', ('order', '', tuple(self.pours))
        for key, blocks in sorted(self.pours.items(), key=lambda pair: f'{pair[0]}]'):
            path = f'{self.path}/Pour[{key}]'
            yield path, ('record', '', 'Pour')
            yield path+'/@record-order', ('order', '', tuple(block.tag.decode('ascii') for block in blocks))
            names = _named_blocks(blocks)
            for name in sorted(names):
                yield from self._block_rows(path+'/'+name, names[name])

    def values(self, block, index):
        tokens = _TOKEN.finditer(self.text, block.offsets[index-1])
        return tuple(next(tokens)[0] for _ in _BLOCK[block.tag][1])

    def _block_rows(self, path, block):
        name, fields = _BLOCK[block.tag]
        yield path, ('record', '', name)
        yield path+'/Count', ('integer', '', len(block.offsets))
        if block.region is not None:
            yield path+'/Region', ('integer', '', block.region)
        member = 'Vertex' if block.tag == b'P' else 'Line'
        order = sorted(range(len(fields)), key=fields.__getitem__)
        for index in _ordered_indices(len(block.offsets)):
            prefix = f'{path}/{member}[{index}]'
            values = self.values(block, index)
            for position in order:
                field, value = fields[position], values[position]
                if field == 'Region':
                    fact = 'integer', '', int(value)
                else:
                    fact = 'serialized-number', self.unit, Decimal(value.decode('ascii'))
                yield f'{prefix}/{field}', fact


def _decode(element, unit):
    encoded = element.values[0].encode('ascii')
    packed = base64.b64decode(encoded.translate(None, b' \t\r\n'), validate=True)
    stream = zlib.decompressobj(wbits=-zlib.MAX_WBITS)
    payload = stream.decompress(packed)
    if not stream.eof or stream.unused_data:
        raise ValueError('invalid compressed copper-fill stream')
    encoding = len(encoded), hashlib.sha256(encoded).hexdigest()
    return _Payload(element.path, encoding, payload, _parse_blocks(payload), unit)


def compressed_fill_rows(before, after, *, projection=None):
    """Keep the encoding fingerprint and compare each decoded input independently."""
    elements = tuple(document.select(_ELEMENT) for document in (before, after))
    if not any(elements) or any(len(rows) > 1 for rows in elements):
        return None, None, {}
    first, last = (rows[0] if rows else None for rows in elements)
    if first is not None and last is not None and first.values == last.values:
        return None, None, {}
    try:
        payloads = []
        for document, element in zip((before, after), (first, last), strict=True):
            if element is None or not element.items:
                payloads.append(None)
                continue
            if (len(element.items) != 1 or len(element.values) != 1
                    or not isinstance(element.values[0], str)):
                return None, None, {}
            payloads.append(_decode(element, document.metadata.get('units', '')) if element.values[0].strip() else None)
    except (ValueError, StopIteration, zlib.error):
        # A malformed or unknown encoding remains an ordinary raw text difference.
        return None, None, {}
    a, b = payloads
    rules = {a.path+'/@0': _COMPRESSION_RULE} if a is not None and b is not None and a.path == b.path else {}
    if rules and projection is not None:
        rules.update(projection(before, after, a, b))
    tables = tuple({payload.path: payload.rows()} if payload is not None else None for payload in payloads)
    return *tables, rules


def _pour_outline_state(row):
    def reference(value):
        return (value.type, value.path) if isinstance(value, Record) else value

    settings = {field: reference(row.get(field)) for field in row.field_names()}
    vertices = tuple((point['X'], point['Y']) for point in row.select('Points/pt'))
    return settings, vertices


def unchanged_pcb_pours_without_fill(before, after):
    old, new = (doc.select(_POURS) for doc in (before, after))
    if len(old) != len(new):
        return ()
    matches = []
    for first, last in zip(old, new, strict=True):
        if all(row['Enabled'] and not row.children('Fill') for row in (first, last)):
            original, saved = map(_pour_outline_state, (first, last))
            if original == saved:
                settings, vertices = saved
                flags = tuple((field, settings.get(field)) for field in _POUR_FLAGS)
                matches.append((flags, vertices))
                continue
        matches.append(None)
    return tuple(matches)


def _pour_outline_prints(before, after, vertices, units):
    tables = [row.child('Points') for row in (before, after)]
    if any(table is None or table.arguments or len(table.items) != len(vertices) for table in tables):
        return None
    old, new = (table.children() for table in tables)
    if not len(old) == len(new) == len(vertices) or not vertices:
        return None
    changed = []
    for first, last, position in zip(old, new, vertices, strict=True):
        if any(point.kind != 'Point' or point.arguments or len(point.items) != 2 for point in (first, last)):
            return None
        for axis, value, sign in zip('XY', position, (1, -1), strict=True):
            a, b = (_xml_attribute(row, axis) for row in (first, last))
            if a is None or b is None:
                return None
            if a.values != b.values:
                if not _xml_length_reprint(a, b, value, units, sign):
                    return None
                changed.append(b.path+'/@0')
    return changed


def pcb_xml_pours_without_fill_fields(before, after, unchanged):
    if not unchanged or (units := _xml_display_units(before, after)) is None:
        return {}
    old, new = (tree.select('/Source'+_POURS) for tree in (before, after))
    if not len(old) == len(new) == len(unchanged):
        return {}
    rules = {}
    for first, last, state in zip(old, new, unchanged, strict=True):
        if state is None or not _same_xml_id(first, last):
            continue
        settings, vertices = state
        flags = {field: 'pcb-xml-copper-pour-default-flags' for field, value in settings
                 if value is False and first.child(field) is None and (flag := _xml_attribute(last, field)) is not None
                 and flag.values[0] is False}
        region = _xml_attribute(first, 'RegionsDone')
        if region is not None and type(region.values[0]) is bool and last.child('RegionsDone') is None:
            flags['RegionsDone'] = 'pcb-xml-copper-pour-unused-region-flag'
        if (_xml_contents(first, omit=flags, omit_elements=('Points',))
                != _xml_contents(last, omit=flags, omit_elements=('Points',))):
            continue
        changed = _pour_outline_prints(first, last, vertices, units)
        if changed is None:
            continue
        rules.update(dict.fromkeys(changed, 'pcb-xml-copper-pour-outline-print'))
        for field, rule in flags.items():
            path = (first.child(field) or last.child(field)).path
            rules.update((path+suffix, rule) for suffix in ('', '/@0', '/@content'))
    return rules


def pcb_xml_unavailable_fill_return(before, after, left, right, original, reopened, proven):
    """Verify that only the fill flag changed after DIP stored the pour unfilled."""
    blocked = set()
    for path in left.keys() | right.keys():
        match = _PCB_POUR_FIELD.fullmatch(path)
        if match and match['field'] != 'Poured' and left.get(path) != right.get(path):
            blocked.add(match['pour'])
    modeled, serialized = {}, {}
    for path in proven & left.keys() & right.keys():
        owner = path.removesuffix('/Poured')
        if (owner in blocked or left[path] != ('boolean', '', True) or right[path] != ('boolean', '', False)):
            continue
        pours = (original.select(owner), reopened.select(owner))
        if any(len(side) != 1 or side[0].child_count('Fill') for side in pours):
            continue
        incoming = [{(use.source.path, use.name) for use in side[0].incoming()} for side in pours]
        if incoming[0] != incoming[1]:
            continue
        raw = (before.select('/Source[1]'+owner), after.select('/Source[1]'+owner))
        if any(len(side) != 1 for side in raw):
            continue
        a, b = (side[0] for side in raw)
        first, saved = (_xml_attribute(row, 'Poured') for row in (a, b))
        if (not _same_xml_id(a, b) or first is None or saved is None or first.values[0] is not True
                or saved.values[0] is not False or _xml_contents(a, omit=('Poured',)) != _xml_contents(b, omit=('Poured',))):
            continue
        modeled[path] = PCB_DIP_FILL_UNAVAILABLE
        serialized[saved.path+'/@0'] = frozenset((path,))
    return modeled, serialized


def _on_print_grid(value, step):
    _, digits, exponent = value.as_tuple()
    tail = step.as_tuple().exponent - exponent
    return tail <= 0 or not any(digits[-tail:])


def reference_fill_precision(before, after, first, saved, left, right, input_delta):
    """Verify rounding against both decoded XML fields and the binary input fact."""
    if first.unit != saved.unit or saved.unit not in _PRINT_STEP:
        return {}, {}
    units, step = LengthUnits(saved.unit), _PRINT_STEP[saved.unit]
    scope = '/Source'+_POURS
    old, new = (tree.select(scope) for tree in (before, after))
    if len(old) != len(new):
        return {}, {}
    source, generated = input_delta
    modeled, serialized = {}, {}
    length = 'number', 'shared length'
    for index, (canonical, projected) in enumerate(zip(old, new), 1):
        key = canonical.scalar('Id')
        if (type(key) is not int or key != projected.scalar('Id')
                or key not in first.pours or key not in saved.pours
                or any(canonical.scalar(field) != projected.scalar(field)
                       for field in ('Lay', 'NetId', 'Poured', 'RegionsDone'))):
            continue
        owner = f'/Board[1]/CopperPours[1]/CopperPour[{index}]'
        owners = (owner+'/Layer', owner+'/Net', owner+'/Poured')
        if any(left.get(path) != right.get(path) or source.get(path) != generated.get(path) for path in owners):
            continue
        old_blocks, new_blocks = (_named_blocks(payload.pours[key]) for payload in (first, saved))
        for name, a in old_blocks.items():
            b = new_blocks.get(name)
            if b is None or len(a.offsets) != len(b.offsets) or a.region != b.region:
                continue
            raw = f'{first.path}/Pour[{key}]/{name}'
            fill = owner+'/Fill[1]'
            if a.tag == b'P':
                fill += '/Polygons[1]/Poly' + name.removeprefix('Polygon') + '/Points[1]/pt'
                raw += '/Vertex'
            else:
                fill += ('/Lines[1]/Line' if a.tag == b'L' else '/SpokeLine[1]/Line')
                raw += '/Line'
            fields = _BLOCK[a.tag][1]
            for member in range(1, len(a.offsets)+1):
                original_values, output_values = first.values(a, member), saved.values(b, member)
                if a.tag != b'P' and int(original_values[-1]) != int(output_values[-1]):
                    continue
                for field, printed, retained in zip(fields, original_values, output_values, strict=True):
                    if field == 'Region' or printed == retained:
                        continue
                    canonical_number, output_number = (Decimal(token.decode('ascii')) for token in (printed, retained))
                    if (canonical_number == output_number or not _on_print_grid(canonical_number, step)
                            or 2*abs(canonical_number-output_number) > step):
                        continue
                    sign = -1 if field.startswith('Y') else 1
                    old_value, new_value = (units.to_shared(sign*float(number))
                                            for number in (canonical_number, output_number))
                    path = f'{fill}[{member}]/{field}'
                    canonical_fact, generated_fact = (*length, old_value), (*length, new_value)
                    if left.get(path, canonical_fact) != canonical_fact or right.get(path, generated_fact) != generated_fact:
                        continue
                    authored = source.get(path, None if path in generated else generated_fact)
                    if (authored is None or authored[:2] != length
                            or units.from_shared(sign*authored[2]) != float(output_number)):
                        continue
                    serialized[f'{raw}[{member}]/{field}'] = _PRECISION_RULE
                    if path in left and path in right:
                        modeled[path] = _PRECISION_RULE
    return modeled, serialized


def fill_display_unit_projection(after, left, right):
    """Classify exact fixed points of the compressed writer's unit conversion."""
    if not hasattr(after, 'root'):
        return {}
    unit = after.root.get('Units')
    if unit is None:
        return {}
    units = LengthUnits(unit)
    rules = {}
    for path in left.keys() & right.keys():
        if '/Fill[1]/' not in path:
            continue
        first, saved = left[path], right[path]
        if (first[:2] != ('number', 'shared length') or first[:2] != saved[:2]
                or not _FILLED_MEMBER.fullmatch(path)):
            continue
        display = units.from_shared(first[2])
        if units.to_shared(display) == saved[2] and units.from_shared(saved[2]) == display:
            rules[path] = _UNIT_RULE
    return rules


def pcb_xml_empty_fill_segment_tables(before, after, left, right, verified_units, *, load_wire):
    """Verify that a retained fill's omitted segment collection was empty."""
    candidates = defaultdict(dict)
    for path in left.keys() - right.keys():
        scope, marker, field = path.partition('/Fill[1]/')
        if marker and field in _SEGMENT_TABLES and _PCB_POUR_FIELD.fullmatch(path):
            name, record, tag = _SEGMENT_TABLES[field]
            if left[path] == ('record', '', record):
                candidates[scope][path] = name, tag
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    deleted = {path for fields in candidates.values() for path in fields}
    changed = {path.partition('/Fill[1]/')[0] for path in left.keys() | right.keys()
               if '/Fill[1]/' in path and path not in deleted and path not in verified_units}
    scopes = candidates.keys() - changed
    if not scopes:
        return {}

    tree = load_wire()
    elements = tree.select(_ELEMENT)
    if (len(elements) != 1 or len(elements[0].items) != 1 or len(elements[0].values) != 1
            or not isinstance(elements[0].values[0], str)):
        return {}
    try:
        payload = _decode(elements[0], tree.metadata.get('units', ''))
    except (ValueError, StopIteration, zlib.error):
        return {}

    rules = {}
    for scope in scopes:
        original, reopened, written = (doc.select(path) for doc, path in
                                       ((before, scope), (after, scope), (tree, '/Source[1]'+scope)))
        if not len(original) == len(reopened) == len(written) == 1:
            continue
        first, last, wire = original[0], reopened[0], written[0]
        if (any(left.get(scope+'/'+field) != right.get(scope+'/'+field) for field in _PCB_POUR_IDENTITY)
                or first.child_count('Fill') != 1 or last.child_count('Fill') != 1
                or wire.scalar('Id') != last.ordinal or wire.scalar('Lay') != last['Lay']
                or wire.scalar('NetId', -1) != last['NetId'] or wire.scalar('Poured', False) is not last['Poured']
                or last.ordinal not in payload.pours):
            continue
        original_fill, reopened_fill = (row.one('Fill') for row in (first, last))
        tags = {block.tag for block in payload.pours[last.ordinal]}
        for path, (name, tag) in candidates[scope].items():
            earlier = original_fill.children(name)
            if (tag not in tags and not reopened_fill.children(name) and len(earlier) == 1
                    and not earlier[0].child_count() and not earlier[0].field_names()):
                rules[path] = _EMPTY_SEGMENT_RULE
    return rules


def _fill_coordinate_pairs(first, last):
    def region(row):
        target = row.target('Region')
        return row['RegionId'], target.path if target is not None else None

    pairs = set()
    for collection in ('Lines', 'SpokeLine'):
        old, new = (fill.select(collection+'/Line') for fill in (first, last))
        if len(old) != len(new):
            return None
        for a, b in zip(old, new, strict=True):
            if region(a) != region(b):
                return None
            if collection == 'SpokeLine' and (not _wire_number(a['Width']) or b['Width'] != _wire_grid(a['Width'])):
                return None
            for index in '12':
                source, saved = (tuple(row[axis+index] for axis in 'XY') for row in (a, b))
                if any(not _wire_number(x) or y != _wire_grid(x) for x, y in zip(source, saved, strict=True)):
                    return None
                pairs.add((source, saved))
    old, new = (fill.select('Polygons/Poly') for fill in (first, last))
    if len(old) != len(new):
        return None
    for a, b in zip(old, new, strict=True):
        vertices = _ordered_polygon_grid(a, b, retained_coincidences=True, retained_segment=True)
        if vertices is None or region(a) != region(b):
            return None
        pairs.update(((p['X'], p['Y']), (q['X'], q['Y']))
                     for p, q in zip(a.select('Points/pt'), vertices, strict=True))
    return pairs


def binary_fill_grid(before, after, left, right):
    """Verify the four-place DIP geometry of a retained copper fill."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(dict)
    for path in left.keys() & right.keys():
        if not path.startswith('/Board[1]/CopperPours[1]/') or left[path] == right[path]:
            continue
        match = _PCB_POUR_FIELD.fullmatch(path)
        if match and _PCB_POUR_POINT.fullmatch(match['field']):
            candidates[match['pour']][path] = _DIP_OUTLINE_GRID
        elif match and _FILLED_MEMBER.fullmatch(path):
            candidates[match['pour']][path] = _DIP_FILL_GRID
    rules = {}
    for path, fields in candidates.items():
        if any(left.get(path+'/'+field) != right.get(path+'/'+field)
               for field in (*_PCB_POUR_IDENTITY, 'Type', 'Group')):
            continue
        old, new = (model.select(path) for model in (before, after))
        if len(old) != 1 or len(new) != 1:
            continue
        outline = _ordered_polygon_grid(old[0], new[0])
        if outline is None:
            continue
        source, saved = (row.select('Fill') for row in (old[0], new[0]))
        if len(source) != 1 or len(saved) != 1:
            continue
        # Both directions must be one-to-one. Rounding can otherwise join or split
        # an endpoint even though each coordinate is represented on the wire grid.
        pairs = _fill_coordinate_pairs(source[0], saved[0])
        if pairs is None:
            continue
        pairs.update(((a['X'], a['Y']), (b['X'], b['Y']))
                     for a, b in zip(old[0].select('Points/pt'), outline, strict=True))
        if len({a for a, _ in pairs}) == len({b for _, b in pairs}) == len(pairs):
            rules.update(fields)
    return rules
