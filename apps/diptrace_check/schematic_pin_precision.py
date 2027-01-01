"""Verify saved schematic pins, their pad assignments and attached wire tips."""

from collections import defaultdict
from math import fsum, ulp
import re

from diptracelib import Record
from diptracelib.common.measurements import LengthUnits

from .acceptance import (
    LEGACY_DCHXML_LENGTH_PLACES, SCHEMATIC_PIN_LABEL_CONFLICT, _DCHXML_CACHED_OWNER, _xml_key, _xml_wire_pair,
    reference_dchxml_length_print, schematic_pin_label_matches,
)
from .schematic_extents import _length_on_grid, same_dch_placement_frame
from .schematic_xml_geometry import _placed_symbol_frame, _placed_symbol_rows


DCH_PIN_GRID = 'schematic-dch-pin-grid'
_DCHXML_PIN_PRECISION = 'dchxml-placed-pin-mm-precision'
_DCHXML_PIN_UNIT_PRECISION = 'dchxml-placed-pin-unit-precision'
_PIN = re.compile(
    r'(?P<part>/Schematic\[1\]/(?:Components\[1\]/Part\[(?P<placed>\d+)\]'
    r'|CacheLib\[1\]/Slots\[1\]/Slot\[\d+\]/Definition\[\d+\]/Part\[1\]))'
    r'/Pins\[1\]/Pin\[(?P<index>\d+)\]/(?P<field>.+)'
)
_CACHED_PART = re.compile(_DCHXML_CACHED_OWNER + r'/Part\[1\]')
_LENGTHS = ('X', 'Y', 'Length')
_PIN_IDENTITY = (
    '@record', 'Enabled', 'Type', 'Orientation', 'Name', 'StringNumber', 'ModelSig', 'ElectricType',
    'Group', 'GroupRef', 'Pad', 'Net', 'UnconfirmedNet', 'NoConnect', 'FConnect', 'Hidden',
)
_CACHE_FRAME = ('@record', 'Name', 'PartName', 'RefDes', 'Enabled', 'PartType', 'Type')
_CACHE_ORIGIN = ('Origin_X', 'Origin_Y')
_TIP_DIRECTIONS = ((-1, 0), (0, -1), (1, 0), (0, 1))
_PLACED_PIN_FIELDS = ('Name', 'StringNumber', 'Type', 'ElectricType', 'Orientation', 'Locked', 'NoConnect')
_PIN_TARGET_FIELDS = {
    'Pad': ('Name', 'StringNumber', 'Enabled'),
    'Connector': ('RefDes', 'PartName'),
    'Net': ('Name', 'HiddenId'),
}


def _tip_offset(pin):
    x, y = _TIP_DIRECTIONS[pin['Orientation']]
    length = pin['Length']
    return (length*x, length*y)


def _position_classes(points):
    first_use = {}
    return tuple(first_use.setdefault(point, index) for index, point in enumerate(points))


def _pin_positions(pins):
    anchors = []
    tips = []
    for pin in pins:
        point = (pin['X'], pin['Y'])
        anchors.append(point)
        tips.append(tuple(fsum((value, offset)) for value, offset in zip(point, _tip_offset(pin))))
    return _position_classes(anchors), _position_classes(tips)


def _same_pin_uses(old, saved, old_part, saved_part, *, reopen=None):
    before, after = ({(use.name, use.source.path): use.source for use in pin.incoming()} for pin in (old, saved))
    if before.keys() != after.keys():
        return False
    old_offsets, saved_offsets = _tip_offset(old), _tip_offset(saved)
    for (role, path), first in before.items():
        if role not in ('Endpoint1', 'Endpoint2'):
            continue
        earlier, written = (wire.select('Points/pt') for wire in (first, after[role, path]))
        if not earlier or not written:
            return False
        index = 0 if role == 'Endpoint1' else -1
        old_end, saved_end = earlier[index], written[index]
        for axis, old_offset, saved_offset in zip(('X', 'Y'), old_offsets, saved_offsets, strict=True):
            original_tip = (old_part[axis], old[axis], old_offset)
            written_tip = (saved_part[axis], saved[axis], saved_offset)
            if old_end[axis] == saved_end[axis] and fsum(original_tip) == fsum(written_tip):
                # An existing gap survives with both endpoints in the same position.
                continue
            if (reopen is not None and original_tip == tuple(map(reopen, written_tip))
                    and old_end[axis] == reopen(saved_end[axis])):
                # The mixed comparison still checks the exact reopened positions.
                continue
            terms = ((*original_tip, -old_end[axis]), (*written_tip, -saved_end[axis]))
            # Bound arithmetic through the coordinate sum at binary64 precision.
            if any(abs(fsum(values)) > sum(ulp(value) for value in values) for values in terms):
                return False
    return True


def _pin_targets(pin):
    targets = []
    for role, fields in _PIN_TARGET_FIELDS.items():
        target = pin.get(role)
        if target is None:
            targets.append(None)
        elif isinstance(target, Record):
            targets.append((target.path, *(target.get(field) for field in fields)))
        else:
            return None
    return tuple(targets)


def _placed_pin_binding(pin):
    uses = pin.incoming()
    if pin.get('UnconfirmedNet') is not None or sum(
            use.name == 'Pin' and use.source.type == 'NetMember' for use in uses) > 1:
        return None
    targets = _pin_targets(pin)
    if targets is None:
        return None
    owners = {(use.name, use.source.path) for use in uses}
    return tuple(pin.get(field) for field in _PLACED_PIN_FIELDS), targets, owners


def _pin_label_binding(pin):
    part = pin.parent.parent
    targets = _pin_targets(pin)
    if targets is None:
        return None
    return (
        pin.type, tuple(pin.get(field) for field in ('Enabled', 'Type', 'Orientation', 'Name', 'Number', 'UnconfirmedNet')),
        tuple(part.get(field) for field in ('Name', 'RefDes', 'PartName', 'PartType')),
        targets, {(use.name, use.source.path) for use in pin.incoming()},
    )


def schematic_dch_pin_label_receipts(before, after, owners):
    """Record the reported label changes with identical pin and pad selectors."""
    receipts = {}
    for owner in owners:
        original, saved = (model.select(owner) for model in (before, after))
        if len(original) != 1 or len(saved) != 1:
            continue
        old, new = original[0], saved[0]
        if (schematic_pin_label_matches(old, new, 'dch')
                and (binding := _pin_label_binding(old)) is not None and binding == _pin_label_binding(new)):
            receipts[owner+'/StringNumber'] = old, new, binding
    return receipts


def reference_cached_pin_label_bindings(reference, left, right):
    """Keep the editor readback's cached pin identities and targets."""
    bindings = {}
    for path in left.keys() & right.keys():
        match = _PIN.fullmatch(path)
        if match is None or match['placed'] or match['field'] != 'StringNumber':
            continue
        owner = path.rsplit('/', 1)[0]
        rows = reference.select(owner)
        if len(rows) == 1 and (binding := _pin_label_binding(rows[0])) is not None:
            bindings[owner] = binding
    return bindings


def reference_cached_xml_pin_labels(before, after, left, right, *, authored, actual, bindings, notices, input_path):
    """Account for a warned label projection when the editor kept the authored label."""
    if not bindings or not notices or before.metadata.get('source_version') != '4.3.0.5':
        return {}, {}
    tables = tuple(doc.select('/Source/Schematic/DesignCache') for doc in (before, after))
    if any(len(rows) != 1 for rows in tables):
        return {}, {}
    counts = tuple(_xml_key(rows[0], 'Count') for rows in tables)
    components = tuple(doc.select('/Source/Library/Components/Component') for doc in (before, after))
    if type(counts[0]) is not int or counts[0] != counts[1] or not 0 < counts[0] <= min(map(len, components)):
        return {}, {}
    modeled, serialized = {}, {}
    for owner, binding in bindings.items():
        if (input_path(owner) if input_path is not None else owner) not in notices:
            continue
        field = owner+'/StringNumber'
        original, output = (model.select(owner) for model in (authored, actual))
        if len(original) != 1 or len(output) != 1:
            continue
        first, saved = original[0], output[0]
        if (not schematic_pin_label_matches(first, saved, 'dchxml')
                or binding != _pin_label_binding(first) or binding != _pin_label_binding(saved)
                or (left.get(field), right.get(field)) != (('text', '', first['StringNumber']),
                                                          ('text', '', saved['StringNumber']))):
            continue
        pin = _PIN.fullmatch(field)
        part = _CACHED_PART.fullmatch(pin['part'])
        if part is None or int(part['slot']) > counts[0]:
            continue
        slot, unit, position = int(part['slot']) - 1, int(part['variant']) - 1, int(pin['index']) - 1
        raw_slots = tuple(rows[slot] for rows in components)
        key = _xml_key(raw_slots[0], 'ComponentStyle')
        parts = [row.children('Part') for row in raw_slots]
        if not key or key != _xml_key(raw_slots[1], 'ComponentStyle') or not all(unit < len(rows) for rows in parts):
            continue
        pins = [rows[unit].select('Pins/Pin') for rows in parts]
        if not all(position < len(rows) for rows in pins):
            continue
        earlier, written = (rows[position] for rows in pins)
        if any(_xml_key(row, 'PadId') != saved['Number'] or _xml_key(row, 'Id') not in (None, position)
               or row.scalar('Name', '') != saved['Name'] for row in (earlier, written)):
            continue
        labels = [row.children('PadNumber') for row in (earlier, written)]
        if len(labels[0]) != 1 or len(labels[1]) > 1:
            continue
        (a,), written_labels = labels
        b = written_labels[0] if written_labels else None
        output_label = saved['StringNumber']
        if a.children() or a.values != (first['StringNumber'],):
            continue
        written_value = b.values if b is not None else ()
        if written_value != (output_label,) and (output_label or written_value):
            continue
        if b is not None and b.children():
            continue
        modeled[field] = SCHEMATIC_PIN_LABEL_CONFLICT
        if b is None or not b.values:
            other = b.path if b is not None else written.path+a.path[len(earlier.path):]
            for suffix in ('', '/@0', '/@content'):
                serialized[_xml_wire_pair(a.path+suffix, other+suffix)] = SCHEMATIC_PIN_LABEL_CONFLICT
            if tuple(row.kind for row in earlier.children() if row.kind != 'PadNumber') == tuple(
                    row.kind for row in written.children() if row.kind != 'PadNumber'):
                serialized[_xml_wire_pair(earlier.path+'/@content', written.path+'/@content')] = SCHEMATIC_PIN_LABEL_CONFLICT
        else:
            serialized[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = SCHEMATIC_PIN_LABEL_CONFLICT
    return modeled, serialized


def schematic_asc_pin_label_return(reopened, receipts):
    """Require the next ASC read to retain the exact DCH projection."""
    verified = {}
    for path, (old, saved, binding) in receipts.items():
        pins = reopened.select(old.path)
        if (len(pins) == 1 and pins[0]['StringNumber'] == saved['StringNumber']
                and _pin_label_binding(pins[0]) == binding):
            verified[path] = old, saved
    return verified


def _asc_label_field(document, path, prefix, pin):
    matches = document.select(path)
    if len(matches) != 1:
        return None
    raw, = matches
    part = pin.parent.parent
    if (not raw.values or raw.values[0] != pin.ordinal
            or raw.parent.parent.values != (part['Name'], part['RefDes'])):
        return None
    for tag, kind in (('StringNumber', 'string'), ('Name', 'string'), ('Number', 'number')):
        fields = raw.children(prefix+tag)
        if len(fields) != 1 or fields[0].children():
            return None
        arguments = fields[0].arguments
        if len(arguments) != 1 or (arguments[0].kind, arguments[0].unit, arguments[0].value) != (kind, '', pin[tag]):
            return None
    return raw, raw.child(prefix+'StringNumber')


def schematic_asc_pin_label_fields(before, after, verified):
    """Account only for the two exact ASC tokens that show the label change."""
    rules = {}
    for old, saved in verified.values():
        part = old.parent.parent
        if old.type == 'CachedPin':
            definition = part.parent
            path = (f'/Schematic/CacheLib/cl_Components/cl_Component[{definition.parent.ordinal+1}]'
                    f'/cl_Part[{definition.ordinal+1}]/cl_Pins/cl_Pin[{old.ordinal+1}]')
            prefix = 'cl_'
        else:
            path = f'/Schematic/Components/Part[{part.ordinal+1}]/Pins/Pin[{old.ordinal+1}]'
            prefix = ''
        first = _asc_label_field(before, path, prefix, old)
        last = _asc_label_field(after, path, prefix, saved)
        if first is not None and last is not None and first[0].values == last[0].values:
            rules[last[1].path+'/@0'] = SCHEMATIC_PIN_LABEL_CONFLICT
    return rules


def reference_placed_pin_bindings(source, reference, actual, left, right):
    """Keep ordered pin and connection evidence from all three native models."""
    if source is None:
        return {}
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        match = _PIN.fullmatch(path)
        if match and match['placed'] and match['field'] in _LENGTHS:
            candidates[match['part']].add(int(match['index']) - 1)
    verified = {}
    for owner, indices in candidates.items():
        parts = [doc.select(owner) for doc in (source, reference, actual)]
        if any(len(part) != 1 for part in parts):
            continue
        tables = [part[0].select('Pins/Pin') for part in parts]
        if len(set(map(len, tables))) != 1 or any(
                not pin['Enabled'] or not 0 <= pin['Orientation'] < 4 for pins in tables for pin in pins):
            continue
        original, expected, saved = map(_pin_positions, tables)
        if original != expected or original != saved:
            continue
        for index in indices:
            if not 0 <= index < len(tables[0]):
                continue
            first, old, last = (pins[index] for pins in tables)
            binding = _placed_pin_binding(first)
            if binding is not None and binding == _placed_pin_binding(old) == _placed_pin_binding(last):
                verified.setdefault(owner, set()).add(index)
    return verified


def _same_xml_pin_selection(earlier, saved, overrides, index, pin):
    definition_fields = ('Id', 'PadId', 'Type', 'ElectricType', 'Orientation', 'Locked', 'Group')
    if (any(_xml_key(earlier, key) != _xml_key(saved, key) for key in definition_fields)
            or _xml_key(saved, 'Id') not in (None, index)
            or any((row.scalar(tag) or '') != (pin.get(field) or '') for row in (earlier, saved)
                   for tag, field in (('Name', 'Name'), ('PadNumber', 'StringNumber')))):
        return False
    return (all(_xml_key(row, 'Id') in (None, index) for row in overrides)
            and all(_xml_key(overrides[0], field) == _xml_key(overrides[1], field)
                    for field in ('NetId', 'NotConnected')))


def reference_placed_xml_pin_print(before, after, left, right, input_delta, *, source_model, actual, verified):
    """Verify legacy printing in the selected unit's local pin frame."""
    display = before.metadata.get('units')
    if not verified or display not in LEGACY_DCHXML_LENGTH_PLACES or any(
            (tree.metadata.get('source_version'), tree.metadata.get('units')) != ('4.3.0.5', display)
            for tree in (before, after)):
        return {}, {}
    # A reusable definition may supply a different default prefix. The
    # placed designation and the checked pin bindings identify this use.
    earlier, saved = (_placed_symbol_rows(tree, verified, include_prefix=False) for tree in (before, after))
    units = LengthUnits(display)
    rule = _DCHXML_PIN_PRECISION if display == 'mm' else _DCHXML_PIN_UNIT_PRECISION
    modeled, serialized = {}, {}
    for owner in earlier.keys() & saved.keys():
        frame = _placed_symbol_frame(owner, earlier[owner], saved[owner], source_model, actual,
                                     left, right, input_delta, units)
        if frame is None:
            continue
        authored, reopened, axes, origin_proofs = frame
        if origin_proofs is None:
            continue
        instances = earlier[owner][1], saved[owner][1]
        definitions = earlier[owner][2], saved[owner][2]
        tables = [row.select('Pins/Pin') for row in (*definitions, *instances, authored, reopened)]
        if len(set(map(len, tables))) != 1:
            continue
        for index in verified[owner]:
            if not 0 <= index < len(tables[0]):
                continue
            old, new, first_override, last_override, original, written = (pins[index] for pins in tables)
            if not _same_xml_pin_selection(old, new, (first_override, last_override), index, written):
                continue
            measurements = (*axes, ('Length', 1))
            proofs = [reference_dchxml_length_print(old, new, raw, sign, written.path, field, original[field],
                                                   written[field], left, right, input_delta, units)
                      for field, (raw, sign) in zip(_LENGTHS, measurements, strict=True)]
            expected_length = _xml_key(old, 'Length')
            if None in proofs or (expected_length == 0) != (original['Length'] == 0):
                continue
            for field, proof in zip(_LENGTHS, proofs, strict=True):
                if proof:
                    path = written.path+'/'+field
                    if path in left:
                        modeled[path] = rule
                    serialized[proof] = rule
    return modeled, serialized


def initial_dch_pin_grid(before, after, left, right, angles, *, length_projection=_length_on_grid,
                         reopen=None):
    """Account for exact DCH wire values on the same ordered pins."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(lambda: defaultdict(list))
    for path in left.keys() & right.keys():
        if left[path] == right[path] or not (match := _PIN.fullmatch(path)):
            continue
        if match['field'] in _LENGTHS:
            candidates[(match['part'], bool(match['placed']))][int(match['index'])].append(path)
    if not candidates:
        return {}
    rules = {}
    for (owner, placed), fields in candidates.items():
        if placed:
            if not same_dch_placement_frame(owner, left, right, angles, length_projection=length_projection):
                continue
        else:
            if any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in _CACHE_FRAME):
                continue
            origins = [(left.get(owner+'/'+key), right.get(owner+'/'+key)) for key in _CACHE_ORIGIN]
            if any(a != b and (reopen is None or not _length_on_grid(a, b) or reopen(b[2]) != a[2])
                   for a, b in origins):
                continue
        parts = [doc.select(owner) for doc in (before, after)]
        if any(len(side) != 1 for side in parts):
            continue
        original, written = (side[0] for side in parts)
        old, saved = (part.select('Pins/Pin') for part in (original, written))
        if (len(old) != len(saved) or not old or any(not 0 <= pin['Orientation'] < 4 for pin in (*old, *saved))
                or _pin_positions(old) != _pin_positions(saved)):
            continue
        for index, paths in fields.items():
            if not 1 <= index <= len(old):
                continue
            earlier, later = old[index-1], saved[index-1]
            prefix = earlier.path+'/'
            if (any(left.get(prefix+field) != right.get(prefix+field) for field in _PIN_IDENTITY)
                    or any(not length_projection(left[path], right[path]) for path in paths)
                    or (earlier['Length'] != 0 and later['Length'] == 0)
                    or not _same_pin_uses(earlier, later, original, written, reopen=reopen)):
                continue
            rules.update(dict.fromkeys(paths, DCH_PIN_GRID))
    return rules
