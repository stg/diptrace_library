"""Verify secondary symbol headers retained in PCB XML."""

from collections import Counter, defaultdict
import re

from diptracelib.common import xml

from .acceptance import _pcb_xml_serialized_labels


_RULE = 'pcb-xml-retained-secondary-symbol-header'
_PROFILES = ('4.3.0.5', '4.9.5.0', '5.3.5.1')
_CACHE_SLOTS = '/Board[1]/CacheLib[1]/Slots[1]/Slot'
_XML_COMPONENTS = '/Source/Library/Components/Component'
_HEADER = re.compile(re.escape(_CACHE_SLOTS) + r'\[([1-9]\d*)\]/Definition\[([1-9]\d*)\]/Part\[1\]/(Name|RefDes)')
_EMPTY_TEXT = ('text', '', '')


def _slot_identity(slot):
    count = slot.child_count('Definition')
    if count < 2:
        return None
    parts = slot.select('Definition/Part')
    if len(parts) != count:
        return None
    primary = parts[0].parent
    if slot.target('PinDefinition') not in (None, primary) or not primary.child_count('Pattern'):
        return None
    name = parts[0]['Name']
    roster = tuple((part['PartName'], part['PartType'], part['Type']) for part in parts)
    if not name or len(set(roster)) != len(roster):
        return None
    return name, parts[0]['RefDes'], primary.one('Pattern')['Name'], roster


def _pin_targets(slot):
    pads = slot.select('Definition[1]/Pattern/Pads/Pad')
    if pads and slot.target('PinDefinition') is None:
        return None
    labels = tuple(pad['StringNumber'] for pad in pads)
    counts = Counter(labels)
    pad_positions = {pad.path: pad.ordinal for pad in pads}
    selections = []
    for part in slot.select('Definition/Part'):
        pins = []
        for pin in part.select('Pins/Pin'):
            if not pin['Enabled']:
                continue
            target = pin.get('Pad')
            if target is None:
                pad = (None, pin['Number'])
            else:
                position = pad_positions.get(getattr(target, 'path', None))
                if position is None or not labels[position] or counts[labels[position]] != 1:
                    return None
                pad = (position, labels[position])
            pins.append((pin['Name'], pin['Type'], pin['Orientation'], pin['ElectricType'], pad))
        selections.append(tuple(pins))
    return labels, tuple(selections)


def verify_pcb_cached_symbol_headers(source, reference, saved, left, right):
    """Prove the source, reference and output describe the same cached units."""
    if source is None or not left or not right:
        return {}
    candidates = defaultdict(list)
    for path, previous in left.items():
        if previous != _EMPTY_TEXT or not path.endswith(('/Name', '/RefDes')):
            continue
        last = right.get(path, ())
        if last[:2] != _EMPTY_TEXT[:2] or not last[2]:
            continue
        if (match := _HEADER.fullmatch(path)) is not None and (unit := int(match[2])) > 1:
            candidates[int(match[1])].append((unit, match[3], last[2], path))
    if not candidates:
        return {}

    tables = [defaultdict(list) for _ in range(3)]
    saved_at_position = {}
    for index, (table, doc) in enumerate(zip(tables, (source, reference, saved), strict=True)):
        for position, slot in enumerate(doc.select(_CACHE_SLOTS), 1):
            if (identity := _slot_identity(slot)) is not None:
                table[identity].append((position, slot))
                if index == 2 and position in candidates:
                    saved_at_position[position] = identity

    verified = defaultdict(list)
    for position, identity in saved_at_position.items():
        entries = [table[identity] for table in tables]
        if any(len(rows) != 1 for rows in entries) or entries[1][0][0] != position:
            continue
        slots = [rows[0][1] for rows in entries]
        authored, canonical, generated = [_pin_targets(slot) for slot in slots]
        if authored is None or authored != canonical or authored != generated:
            continue
        parts = [slot.select('Definition/Part') for slot in slots]
        for unit, field, value, path in candidates[position]:
            if unit > len(parts[0]):
                continue
            a, b, c = (table[unit-1] for table in parts)
            if a[field] == c[field] == value and not b[field]:
                verified[position, unit].append((field, value, path))
    return verified


def _leaf_value(part, field):
    leaves = part.children(field)
    if not leaves:
        return None, ''
    role = 'attribute' if field == 'RefDes' else 'element'
    if len(leaves) != 1 or xml.syntax_role(leaves[0]) != role:
        return None
    leaf = leaves[0]
    if leaf.children() or len(leaf.arguments) > 1:
        return None
    value = leaf.values[0] if leaf.arguments else ''
    return (leaf, value) if isinstance(value, str) else None


def pcb_xml_cached_symbol_headers(before, after, verified):
    """Account for the two header leaves and their directly affected order."""
    profile = before.metadata.get('source_version')
    if not verified or profile not in _PROFILES or profile != after.metadata.get('source_version'):
        return {}, {}
    canonical, generated = (doc.select(_XML_COMPONENTS) for doc in (before, after))
    modeled, serialized = {}, {}
    for (slot, unit), fields in verified.items():
        if slot > min(len(canonical), len(generated)):
            continue
        old, new = (rows[slot-1].children('Part') for rows in (canonical, generated))
        if len(old) != len(new) or unit > len(new):
            continue
        first, last = old[unit-1], new[unit-1]
        leaves, paths = [], []
        for field, value, path in fields:
            a, b = (_leaf_value(row, field) for row in (first, last))
            if a is not None and b is not None and not a[1] and b[0] is not None and b[1] == value:
                leaves.append((a[0], b[0]))
                paths.append(path)
        if wire := _pcb_xml_serialized_labels(first, last, leaves, _RULE):
            serialized.update(wire)
            modeled.update(dict.fromkeys(paths, _RULE))
    return modeled, serialized
