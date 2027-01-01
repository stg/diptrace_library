"""Verify canonical PCB losses of separately stored footprint metadata."""

import re


CACHED_PATTERN_METADATA = 'cached-pattern-metadata'
PLACED_PATTERN_METADATA = 'placed-pattern-metadata'
_CACHE_PATTERN = re.compile(
    r'/Board\[1\]/CacheLib\[1\]/Slots\[1\]/Slot\[(?P<slot>\d+)\]'
    r'/Definition\[(?P<definition>\d+)\]/Pattern\[1\]')
_PLACED_PATTERN = re.compile(r'/Board\[1\]/Components\[1\]/Component\[(?P<component>\d+)\]/Pattern\[1\]')
_SYMBOL_IDENTITY = ('Name', 'PartName', 'RefDes', 'Value', 'PartType', 'Type', 'Enabled')
_COMPONENT_IDENTITY = ('Name', 'RefDes', 'Value', 'HiddenId')
_FOOTPRINT_IDENTITY = ('Name', 'Name_Unique', 'Type', 'Mounting')
_OMITTED_TEXT = ('RefDes', 'Value', 'Datasheet')
_PLACED_TEXT = {'RefDes': 'RefDes', 'Datasheet': 'Datasheet', 'Pattern_Manufacturer': 'Manufacturer'}


def _identity(record, fields):
    return tuple(record.get(field) for field in fields)


def _symbols(document, slot):
    return tuple(_identity(row, _SYMBOL_IDENTITY) for row in document.select(slot+'/Definition/Part'))


def _pads(pattern):
    return tuple(pad.get('StringNumber') for pad in pattern.select('Pads/Pad') if pad.get('Enabled', True))


def _matching_footprint(before, after, owner):
    old, new = before.select(owner), after.select(owner)
    if len(old) != 1 or len(new) != 1:
        return None
    original, saved = old[0], new[0]
    if (_identity(original, _FOOTPRINT_IDENTITY) == _identity(saved, _FOOTPRINT_IDENTITY)
            and _pads(original) == _pads(saved)):
        return original, saved
    return None


def _lost_text(left, right, path, *, empty=False):
    fact = left.get(path)
    return bool(fact and fact[:2] == ('text', '') and fact[2]
                and (path not in right or (empty and right[path] == ('text', '', ''))))


def pcb_cached_footprint_metadata(before, after, left, right, owners, *, load_asc=None):
    """Keep warnings visible and account for the omitted field on the same footprint."""
    rules = {}
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return rules
    for owner in owners:
        match = _CACHE_PATTERN.fullmatch(owner)
        if match is None:
            continue
        fields = [name for name in _OMITTED_TEXT if _lost_text(left, right, owner+'/'+name)]
        if not fields or not (patterns := _matching_footprint(before, after, owner)):
            continue
        _, saved = patterns
        slot = owner.split('/Definition[', 1)[0]
        old_symbols, new_symbols = _symbols(before, slot), _symbols(after, slot)
        index = int(match['definition']) - 1
        if (old_symbols != new_symbols or not 0 <= index < len(old_symbols)
                or old_symbols.count(old_symbols[index]) != 1):
            continue
        primary = slot+'/Definition[1]/Part'
        if ('Datasheet' in fields
                and before.one(primary).get('Datasheet', '') != after.one(primary).get('Datasheet', '')):
            fields.remove('Datasheet')
        if load_asc is not None:
            raw_slot = f"/Board/CacheLib/cl_Components/cl_Component[{match['slot']}]"
            templates = load_asc().select(raw_slot+'/cl_Pattern')
            if len(templates) != 1 or templates[0].values != (saved.get('Name'),):
                continue
            template = templates[0]
            fields = [name for name in fields if name == 'Datasheet' or not template.children('cl_'+name)]
            if ('Datasheet' in fields and (len(template.children('cl_Datasheet')) > 1
                    or template.scalar('cl_Datasheet', '') != after.one(primary).get('Datasheet', ''))):
                fields.remove('Datasheet')
        rules.update((owner+'/'+name, CACHED_PATTERN_METADATA) for name in fields)
    return rules


def pcb_placed_footprint_metadata(before, after, left, right, owners, *, load_asc=None):
    """Verify that only separate footprint text was lost on a retained component."""
    rules = {}
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return rules
    for owner in owners:
        if (match := _PLACED_PATTERN.fullmatch(owner)) is None:
            continue
        fields = [name for name in _PLACED_TEXT if _lost_text(
            left, right, owner+'/'+name, empty=name == 'Pattern_Manufacturer')]
        if not fields or not (patterns := _matching_footprint(before, after, owner)):
            continue
        original, saved = (pattern.parent for pattern in patterns)
        if _identity(original, _COMPONENT_IDENTITY) != _identity(saved, _COMPONENT_IDENTITY):
            continue
        raw = None
        if load_asc is not None:
            rows = load_asc().select(f"/Board/Components/Component[{match['component']}]")
            header = (saved.get('Name'), saved.get('RefDes'))
            if (len(rows) != 1 or rows[0].values != (header if header[1] else header[:1])
                    or rows[0].scalar('Pattern') != patterns[1].get('Name')):
                continue
            raw = rows[0]
        for field in fields:
            component_field = _PLACED_TEXT[field]
            component_text = saved.get(component_field, '')
            if original.get(component_field, '') != component_text:
                continue
            if raw is not None:
                members = raw.children(component_field)
                if field == 'RefDes':
                    if members:
                        continue
                elif len(members) > 1 or raw.scalar(component_field, '') != component_text:
                    continue
                if field != component_field and raw.children(field):
                    continue
            rules[owner+'/'+field] = PLACED_PATTERN_METADATA
    return rules
