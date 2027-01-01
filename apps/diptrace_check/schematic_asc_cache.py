"""Verify the secondary cached data that schematic ASC cannot store."""

from collections import defaultdict
import re

from diptracelib import _diptrace_native


FOOTPRINT_VARIANTS = 'cached-footprint-variants'
SECONDARY_PAD_ASSIGNMENT = 'cached-secondary-pad-assignment'
SECONDARY_EMPTY_FOOTPRINT = 'cached-secondary-empty-footprint'
_SLOT = '/Schematic[1]/CacheLib[1]/Slots[1]/Slot'
_SECONDARY = re.compile(re.escape(_SLOT) + r'\[(?P<slot>[1-9]\d*)\]/Definition\[(?P<unit>[1-9]\d*)\]')
_FOOTPRINT_TABLES = ('Pads', 'Shapes', 'Holes', 'Dimensions', 'InternalConnections', 'Groups')


def _part_identity(part):
    return part['Name'], part['RefDes'], part['PartName']


def _pin_identity(pin):
    return pin['Name'], pin.get('StringNumber', ''), pin['Enabled']


def _retained_pin_numbers(part, saved, wire):
    original, reopened = (row.select('Pins/Pin') for row in (part, saved))
    written = wire.select('cl_Pins/cl_Pin')
    if len(original) != len(reopened) or len(reopened) != len(written):
        return
    for pin, copied, raw in zip(original, reopened, written, strict=True):
        names = _pin_identity(pin)
        if (names == _pin_identity(copied)
                and names[:2] == (raw.scalar('cl_Name', ''), raw.scalar('cl_StringNumber', ''))
                and raw.values and raw.values[0] == pin.ordinal
                and pin['Number'] == copied['Number'] == raw.scalar('cl_Number')):
            yield pin.path


def schematic_asc_secondary_cache(before, after, left, right, notices, *, load_wire):
    """Account for reported omissions on the retained unit in a single-footprint ASC row."""
    footprints = notices.get(FOOTPRINT_VARIANTS, ())
    pin_owners = notices.get(SECONDARY_PAD_ASSIGNMENT, ())
    empty_footprints = notices.get(SECONDARY_EMPTY_FOOTPRINT, ())
    if not (footprints or pin_owners or empty_footprints) or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(set)
    locations = [path.removesuffix('/Pattern[1]') for path in footprints if path.endswith('/Pattern[1]')]
    locations.extend(path.removesuffix('/Pattern[1]') for path in empty_footprints if path.endswith('/Pattern[1]'))
    locations.extend(path.split('/Part[1]/Pins[1]/', 1)[0] for path in pin_owners if '/Part[1]/Pins[1]/' in path)
    for path in locations:
        if (match := _SECONDARY.fullmatch(path)) is not None and (unit := int(match['unit'])) > 1:
            candidates[int(match['slot'])].add(unit)
    if not candidates:
        return {}

    wire = load_wire().select('/Schematic/CacheLib/cl_Components/cl_Component')
    slots, saved_slots = (doc.select(_SLOT) for doc in (before, after))
    if len(slots) != len(saved_slots) or len(saved_slots) != len(wire):
        return {}
    lost_tables, rebuilt_footprints = [], []
    rules = {}
    for index, units in candidates.items():
        if index > len(slots):
            continue
        slot, saved, raw = slots[index-1], saved_slots[index-1], wire[index-1]
        parts, saved_parts = (row.select('Definition/Part') for row in (slot, saved))
        raw_parts = raw.children('cl_Part')
        identities = [_part_identity(part) for part in parts]
        if ([child.kind for child in raw.children()] != ['cl_Part']*len(parts)+['cl_Pattern']
                or identities != [_part_identity(part) for part in saved_parts]
                or identities != [(*part.values, part.scalar('cl_PartName', '')) for part in raw_parts]
                or any(slot.get(field) != saved.get(field) for field in ('LibPath', 'VariablePath'))):
            continue
        for unit in units:
            if unit > len(parts):
                continue
            old_part, new_part, raw_part = parts[unit-1], saved_parts[unit-1], raw_parts[unit-1]
            pattern = new_part.parent.one('Pattern')
            if pattern['Name'] or any(pattern.child_count(table) and pattern.one(table).child_count()
                                      for table in _FOOTPRINT_TABLES):
                continue
            if pattern.path in footprints:
                lost_tables.extend(f'{pattern.path}/{table}[1]/' for table in _FOOTPRINT_TABLES)
                name = pattern.path+'/Name'
                if left.get(name, ())[:2] == ('text', '') and right.get(name) == ('text', '', ''):
                    rules[name] = FOOTPRINT_VARIANTS
            elif pattern.path in empty_footprints:
                original_pattern = old_part.parent.one('Pattern')
                if (_diptrace_native._is_empty_secondary_schematic_projection(original_pattern, pattern)
                        and not any(member.incoming() for root in (original_pattern, pattern)
                                    for member in root.walk(include_self=True))):
                    rebuilt_footprints.append(pattern.path+'/')
            for path in _retained_pin_numbers(old_part, new_part, raw_part):
                binding = path+'/Pad'
                if (path in pin_owners and left.get(binding, (None,))[0] in ('reference', 'unresolved')
                        and right.get(binding) == ('null', '', None)):
                    rules[binding] = SECONDARY_PAD_ASSIGNMENT

    # Only removed members are covered. Unexpected empty-footprint settings,
    # altered symbols and surviving geometry stay in their own comparisons.
    if lost_tables:
        prefixes = tuple(lost_tables)
        rules.update((path, FOOTPRINT_VARIANTS) for path in left.keys()-right.keys() if path.startswith(prefixes))
    if rebuilt_footprints:
        prefixes = tuple(rebuilt_footprints)
        rules.update((path, SECONDARY_EMPTY_FOOTPRINT) for path in left.keys() | right.keys()
                     if left.get(path) != right.get(path) and path.startswith(prefixes))
    return rules
