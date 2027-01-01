"""Verify PCB ASC's single-footprint cache representation."""

import re


SECONDARY_PATTERN_NOTICE = 'cached-secondary-patterns'
_SLOT = '/Board[1]/CacheLib[1]/Slots[1]/Slot'
_DEFINITION = re.compile(re.escape(_SLOT) + r'\[(\d+)\]/Definition\[([1-9]\d*)\]')


def _part_identity(part):
    return tuple(part[field] for field in ('Name', 'RefDes', 'PartName', 'PartType', 'Enabled'))


def _pin_assignments_match(part, saved, wire):
    pins, reopened = (item.select('Pins/Pin') for item in (part, saved))
    written = wire.select('cl_Pins/cl_Pin')
    if len(pins) != len(reopened) or len(pins) != len(written):
        return False
    for pin, copy, raw in zip(pins, reopened, written, strict=True):
        names = pin['Name'], pin.get('StringNumber', '')
        if (names != (copy['Name'], copy.get('StringNumber', ''))
                or names != (raw.scalar('cl_Name', ''), raw.scalar('cl_StringNumber', ''))
                or not raw.values or raw.values[0] != pin.ordinal
                or pin['Enabled'] != copy['Enabled']
                or pin['Number'] != copy['Number'] or copy['Number'] != raw.scalar('cl_Number')):
            return False
        old_pad, new_pad = (item.target('Pad') for item in (pin, copy))
        if old_pad is None or new_pad is None:
            if pin.get('Pad') is None and copy.get('Pad') is None:
                continue
            return False
        if old_pad.path != new_pad.path or old_pad['StringNumber'] != new_pad['StringNumber']:
            return False
    return True


def pcb_asc_secondary_patterns(before, after, left, right, owners, *, load_asc):
    """Account for reported footprint loss on a retained secondary cache definition."""
    if not owners or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    slots, saved_slots = (doc.select(_SLOT) for doc in (before, after))
    wire = load_asc().select('/Board/CacheLib/cl_Components/cl_Component')
    if len(slots) != len(saved_slots) or len(slots) != len(wire):
        return {}
    omitted = []
    for owner in owners:
        if (match := _DEFINITION.fullmatch(owner)) is None:
            continue
        slot, unit = map(int, match.groups())
        if not (1 <= slot <= len(slots) and unit > 1):
            continue
        source, saved, raw = slots[slot-1], saved_slots[slot-1], wire[slot-1]
        parts, saved_parts = (item.select('Definition/Part') for item in (source, saved))
        raw_parts = raw.children('cl_Part')
        identities = [_part_identity(part) for part in parts]
        if (unit > len(parts) or len(identities) != len(set(identities))
                or identities != [_part_identity(part) for part in saved_parts]
                or [child.kind for child in raw.children()] != ['cl_Part']*len(parts)+['cl_Pattern']
                or [identity[:4] for identity in identities] != [
                    (*part.values, part.scalar('cl_PartName', ''), part.scalar('cl_PartType')) for part in raw_parts]):
            continue
        primary, saved_primary = (item.target('PinDefinition') for item in (source, saved))
        if (primary != parts[0].parent or saved_primary != saved_parts[0].parent
                or not primary.child_count('Pattern') or not saved_primary.child_count('Pattern')):
            continue
        name = primary.one('Pattern')['Name']
        if name != saved_primary.one('Pattern')['Name'] or raw.child('cl_Pattern').values != (name,):
            continue
        original, reopened = parts[unit-1].parent, saved_parts[unit-1].parent
        if (original.path == reopened.path == owner
                and original.child_count('Pattern') == 1 and not reopened.child_count('Pattern')
                and all(_pin_assignments_match(a, b, raw_part)
                        for a, b, raw_part in zip(parts, saved_parts, raw_parts, strict=True))):
            omitted.append(original.one('Pattern').path + '/')
    if not omitted:
        return {}
    prefixes = tuple(omitted)
    return {path: SECONDARY_PATTERN_NOTICE for path in left.keys()-right.keys() if path.startswith(prefixes)}
