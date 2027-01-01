"""Compare version-dependent fields on matching project XML cached pins."""

from collections import Counter, defaultdict
import re

from diptracelib import Record, UnresolvedReference
from diptracelib.common.measurements import LengthUnits, UNIT_NAMES

from .acceptance import (
    _exact_xml_length, _number_equals, _same_pcb_xml_placement_units,
    _xml_attribute, _xml_contents, _xml_key, _xml_records, _xml_unique_keys,
)
from .cache_order import PCB_CACHE_PART_IDENTITY, written_pcb_cache_slots
from .component_symbol_geometry import _PIN_LENGTH_FIELDS, _same_pin_target, _xml_symbol_axis_sign
from .elixml_pins import _FONT_FIELDS, xml_pin_font_defaults
from .project_xml_positions import project_xml_part_identity, project_xml_positional_id, project_xml_profile_change


_PIN_LENGTHS = {'X': 'X', 'Y': 'Y', **{wire: model for model, wire in _PIN_LENGTH_FIELDS.items()}}
_PIN_UNITS_RULE = 'pcb-xml-cached-pin-length-units'
PCB_XML_UNAVAILABLE_PIN_PAD = 'unavailable-symbol-pin-pad'
_PCB_XML_REPEATED_PIN_PAD = 'pcb-xml-repeated-unavailable-pin-pad'
PCB_XML_CACHED_SYMBOL_LENGTH_UNITS = 'pcb-xml-cached-symbol-length-units'
_PART_LENGTHS = ('Width', 'Height', 'Origin_X', 'Origin_Y')
_CACHED_PART_FIELD = re.compile(
    r'(?P<part>/Board\[1\]/CacheLib\[1\]/Slots\[1\]/Slot\[(?P<slot>[1-9]\d*)\]'
    r'/Definition\[(?P<definition>[1-9]\d*)\]/Part\[1\])'
    r'(?:/Pins\[1\]/Pin\[(?P<pin>[1-9]\d*)\])?/(?P<field>\w+)')
_LENGTH_FACT = ('number', 'shared length')


def _pcb_cached_part_models(library, document):
    components = library.select('Components/Component')
    slots = document.select('/Board/CacheLib/Slots/Slot')
    if len(components) != len(slots):
        return {}
    matches = {}
    for component, slot in zip(components, slots, strict=True):
        parts, definitions = component.children('Part'), slot.children('Definition')
        if len(parts) != len(definitions):
            continue
        for wire, definition in zip(parts, definitions, strict=True):
            native = definition.select('Part')
            if (len(native) == 1 and native[0].get('Name') == wire.scalar('Name')
                    and (native[0].get('PartName') or '') == (wire.scalar('PartName') or '')):
                matches[wire.path] = native[0]
    return matches


def _pcb_cached_pin_models(before, after, parts, count):
    original, saved = (table.get(row.path) for table, row in zip(parts, (before, after), strict=True))
    if (original is None or saved is None or original.path != saved.path
            or any(original.get(key) != saved.get(key) for key in ('Origin_X', 'Origin_Y', 'RefDes', 'PartType', 'Type'))):
        return ()
    pins = tuple(part.select('Pins/Pin') for part in (original, saved))
    if all(len(side) == count for side in pins):
        return tuple(zip(*pins, strict=True))
    return ()


def _same_pcb_cached_pin(original, saved):
    if (not original['Enabled'] or not saved['Enabled'] or not _same_pin_target(original, saved)
            or any(original.get(key) != saved.get(key) for key in ('Name', 'StringNumber', 'Orientation', 'Type', 'ElectricType'))):
        return False
    for role in ('Pad', 'Group'):
        a, b = original.get(role), saved.get(role)
        if isinstance(a, UnresolvedReference) or isinstance(b, UnresolvedReference):
            if not (isinstance(a, UnresolvedReference) and isinstance(b, UnresolvedReference) and a.selectors == b.selectors):
                return False
        elif isinstance(a, Record) or isinstance(b, Record):
            if not (isinstance(a, Record) and isinstance(b, Record) and a.path == b.path):
                return False
        elif a != b:
            return False
    return True


def _pcb_primary_pad_keys(component, part, patterns):
    primary = part.parent.parent.target('PinDefinition')
    if primary is None or primary.ordinal != 0:
        return ()
    selector = component.children('Part')[0].child('Pattern')
    footprint = patterns.get(_xml_key(selector, 'Style')) if selector is not None else None
    if footprint is None:
        return ()
    pads = tuple((_xml_key(row, 'Id'), row.scalar('Number', '') or '') for row in footprint.select('Pads/Pad'))
    keys = tuple(key for key, _ in pads)
    if (any(type(key) is not int or key < 0 for key in keys) or len(set(keys)) != len(keys)
            or pads != tuple((pad['Id'], pad['StringNumber']) for pad in primary.select('Pattern/Pads/Pad'))):
        return ()
    return keys


def pcb_xml_unavailable_pin_reprints(before, after, *, models, warned):
    """Follow a first import's unavailable pin selector through a repeated save."""
    if not warned or _same_pcb_xml_placement_units(before, after)[1] is None:
        return {}
    libraries = tuple(tree.one('/Source/Library') for tree in (before, after))
    parts = tuple(_pcb_cached_part_models(library, model) for library, model in zip(libraries, models, strict=True))
    patterns = tuple(_xml_unique_keys(library, 'Library/Patterns/Pattern', 'PatternStyle') for library in libraries)
    components = tuple(library.select('Components/Component') for library in libraries)
    if len(components[0]) != len(components[1]):
        return {}
    rules = {}
    for prior, saved in zip(*components, strict=True):
        a, b = (component.children('Part') for component in (prior, saved))
        if not a or len(a) != len(b) or _xml_key(prior, 'Id') != _xml_key(saved, 'Id'):
            continue
        primary = tuple(table.get(part.path) for table, part in zip(parts, (a[0], b[0]), strict=True))
        if any(part is None for part in primary):
            continue
        earlier_keys, later_keys = (_pcb_primary_pad_keys(component, part, styles)
                                    for component, part, styles in zip((prior, saved), primary, patterns, strict=True))
        if not earlier_keys or earlier_keys != later_keys:
            continue
        for previous, current in zip(a, b, strict=True):
            first, last = (part.select('Pins/Pin') for part in (previous, current))
            if (len(first) != len(last) or any(_xml_key(row, 'PartType') != 'Normal' for row in (previous, current))):
                continue
            native = _pcb_cached_pin_models(previous, current, parts, len(first))
            for old, new, (old_pin, new_pin) in zip(first, last, native):
                if (old_pin.path not in warned or not _same_pcb_cached_pin(old_pin, new_pin)
                        or old_pin.get('Pad') is not None or any(pin['Number'] != -1 for pin in (old_pin, new_pin))):
                    continue
                earlier, later = (_xml_attribute(row, 'PadId') for row in (old, new))
                if earlier is None or later is None or earlier.path != later.path:
                    continue
                key, saved_key = earlier.values[0], later.values[0]
                if (type(key) is int and key > 0 and key not in earlier_keys and saved_key == -1
                        and _xml_contents(old, omit=('PadId',)) == _xml_contents(new, omit=('PadId',))):
                    rules[earlier.path+'/@0'] = _PCB_XML_REPEATED_PIN_PAD
    return rules


def _pcb_cached_pin_positions(before, after, models, units):
    if not _same_pcb_cached_pin(*models):
        return ()
    verified = []
    for wire, model in _PIN_LENGTHS.items():
        old, new = (_xml_attribute(row, wire) for row in (before, after))
        if (old is None or new is None or old.values == new.values
                or old.arguments[0].kind != 'number' or old.arguments[0].unit):
            continue
        sign = _xml_symbol_axis_sign(wire)
        source, result = (pin.get(model) for pin in models)
        if (source is not None and source == result == sign*units.to_shared(old.values[0])
                and _exact_xml_length(new, source, result, units, sign)):
            verified.append(old)
    return verified


def _written_part_lengths(first, last, wire, units):
    lengths = {field for field in ('Width', 'Height')
               if _exact_xml_length(_xml_attribute(wire, field), first[field], last[field], units)}
    origin = wire.children('Origin')
    if len(origin) == 1:
        for axis in 'XY':
            field = 'Origin_'+axis
            if _exact_xml_length(_xml_attribute(origin[0], axis), first[field], last[field], units, _xml_symbol_axis_sign(axis)):
                lengths.add(field)
    return lengths


def _written_pin_lengths(first, last, wire, units):
    if (not _same_pcb_cached_pin(first, last)
            or (_xml_key(wire, 'Id') not in (None, last.ordinal))
            or any((wire.scalar(tag, '') or '') != last[field]
                   for tag, field in (('Name', 'Name'), ('PadNumber', 'StringNumber')))):
        return set()
    orientation = last['Orientation']
    if not _number_equals(_xml_key(wire, 'Orientation'), orientation*90 if 0 <= orientation <= 3 else orientation):
        return set()
    pad = last.get('Pad')
    key = _xml_key(wire, 'PadId')
    if isinstance(pad, Record):
        if type(key) is not int or key < 0 or pad.get('Id') != key:
            return set()
    elif pad is not None or key not in (None, -1):
        return set()
    if last.get('Group') is not None or _xml_key(wire, 'Group') not in (None, -1):
        return set()
    if {(use.source.path, use.name) for use in first.incoming()} != {(use.source.path, use.name) for use in last.incoming()}:
        return set()
    return {model for tag, model in _PIN_LENGTHS.items()
            if _exact_xml_length(_xml_attribute(wire, tag), first[model], last[model], units, _xml_symbol_axis_sign(tag))}


def pcb_xml_cached_symbol_lengths(before, after, left, right, load_wire, *, verified=()):
    """Verify declared cached symbol dimensions, origins and pin lengths on first save."""
    candidates = defaultdict(lambda: defaultdict(set))
    for path in left.keys() & right.keys():
        if (not path.startswith('/Board[1]/CacheLib[1]/Slots[1]/') or path in verified or left[path] == right[path]
                or left[path][:2] != _LENGTH_FACT or right[path][:2] != _LENGTH_FACT
                or (match := _CACHED_PART_FIELD.fullmatch(path)) is None):
            continue
        pin, field = match['pin'], match['field']
        if field in (_PART_LENGTHS if pin is None else _PIN_LENGTHS.values()):
            index = None if pin is None else int(pin)-1
            candidates[match['part'], int(match['slot'])-1, int(match['definition'])-1][index].add(field)
    if not candidates:
        return {}
    tree = load_wire()
    libraries = tree.select('/Source/Library')
    display = _xml_key(libraries[0], 'Units') if len(libraries) == 1 else None
    if display not in UNIT_NAMES:
        return {}
    units = LengthUnits(display)
    slots = written_pcb_cache_slots((before.one('/Board'), after.one('/Board')), libraries[0].select('Components/Component'))
    rules = {}
    for (path, slot, definition), members in candidates.items():
        original, saved = (doc.select(path) for doc in (before, after))
        if (slot >= len(slots) or definition >= len(slots[slot]) or len(original) != 1 or len(saved) != 1):
            continue
        a, b = original[0], saved[0]
        if any(a.get(field) != b.get(field) for field in PCB_CACHE_PART_IDENTITY):
            continue
        wire = slots[slot][definition]
        lengths = _written_part_lengths(a, b, wire, units)
        rules.update((path+'/'+field, PCB_XML_CACHED_SYMBOL_LENGTH_UNITS) for field in members.get(None, ()) if field in lengths)
        if (not any(index is not None for index in members)
                or any(a[field] != b[field] and field not in lengths for field in ('Origin_X', 'Origin_Y'))):
            continue
        earlier, reopened, printed = (row.select('Pins/Pin') for row in (a, b, wire))
        if not len(earlier) == len(reopened) == len(printed):
            continue
        for index, fields in members.items():
            if index is None or index >= len(reopened):
                continue
            checked = _written_pin_lengths(earlier[index], reopened[index], printed[index], units)
            rules.update((reopened[index].path+'/'+field, _PIN_UNITS_RULE) for field in fields & checked)
    return rules


def project_xml_cached_pin_fields(before, after, *, models=None):
    """Verify positional keys and equivalent defaults across editor profiles."""
    versions = tuple(tree.metadata.get('source_version') for tree in (before, after))
    if not project_xml_profile_change(versions):
        return {}
    libraries = tuple(tree.select('/Source/Library') for tree in (before, after))
    if any(len(side) != 1 or _xml_key(side[0], 'Version') != version
           for side, version in zip(libraries, versions, strict=True)):
        return {}
    display = tuple(_xml_key(side[0], 'Units') for side in libraries)
    if not display[0] or display[0] != display[1]:
        return {}
    parts = tuple(side[0].select('Components/Component/Part') for side in libraries)
    counts = tuple(Counter(map(project_xml_part_identity, side)) for side in parts)
    earlier = {part.path: part for part in parts[0]}
    pcb = before.metadata.get('source_format') == 'dipxml'
    pcb_models = ()
    if pcb and models is not None and all(hasattr(document, 'select') for document in models) and display[0] in UNIT_NAMES:
        units = LengthUnits(display[0])
        pcb_models = tuple(_pcb_cached_part_models(side[0], document)
                           for side, document in zip(libraries, models, strict=True))
    accepted = {}
    for current in parts[1]:
        previous = earlier.get(current.path)
        key = project_xml_part_identity(current)
        if (previous is None or not key[0] or project_xml_part_identity(previous) != key
                or any(count[key] != 1 for count in counts)):
            continue
        first, last = (_xml_records(part, 'Pins', 'Pin') for part in (previous, current))
        if len(first) != len(last):
            continue
        pin_models = _pcb_cached_pin_models(previous, current, pcb_models, len(first)) if pcb_models else ()
        for index, (old, new) in enumerate(zip(first, last, strict=True)):
            modern, legacy = (old, new) if versions[0] == '5.3.5.1' else (new, old)
            delays = modern.children('SignalDelay')
            delay = _xml_attribute(modern, 'SignalDelay')
            zero = (pcb and not legacy.children('SignalDelay') and len(delays) == 1 and delay is not None
                    and _number_equals(delay.values[0], 0))
            pin_id = project_xml_positional_id(old, new, versions, index)
            omitted = tuple(field for field, projected in (('SignalDelay', zero), ('Id', pin_id is not None)) if projected)
            if (_xml_contents(old, omit=omitted, omit_elements=('NameFont',))
                    != _xml_contents(new, omit=omitted, omit_elements=('NameFont',))):
                positions = _pcb_cached_pin_positions(old, new, pin_models[index], units) if pin_models else ()
                if not positions:
                    continue
                omitted += tuple(field.kind for field in positions)
                if (_xml_contents(old, omit=omitted, omit_elements=('NameFont',))
                        != _xml_contents(new, omit=omitted, omit_elements=('NameFont',))):
                    continue
                accepted.update((field.path+'/@0', _PIN_UNITS_RULE) for field in positions)
            if zero:
                for suffix in ('', '/@0', '/@content'):
                    accepted[delay.path+suffix] = 'project-xml-cached-pin-zero-delay'
            if pin_id is not None:
                for suffix in ('', '/@0', '/@content'):
                    accepted[pin_id.path+suffix] = 'project-xml-cached-pin-positional-id'
            if font := xml_pin_font_defaults(old, new, versions):
                for field in _FONT_FIELDS:
                    for suffix in ('', '/@0', '/@content'):
                        accepted[f'{font}/{field}[1]{suffix}'] = 'project-xml-cached-pin-font-defaults'
    return accepted
