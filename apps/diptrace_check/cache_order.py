"""Match saved sibling records and keep their original order visible."""
from collections import Counter, defaultdict
from io import BytesIO
from xml.etree import ElementTree as ET

from diptracelib import format_capabilities

from .acceptance import _xml_key


PCB_XML_ACTIVE_CACHE_ORDER = 'pcb-xml-active-cache-order'
PCB_XML_CACHE_SELECTION_NOTICE = 'library-cache-selection'
PCB_CACHE_PART_IDENTITY = ('Name', 'PartName', 'RefDes', 'PartType', 'Type', 'Enabled')
SCHEMATIC_XML_ACTIVE_CACHE_ORDER = 'schematic-xml-active-cache-order'
_PCB_XML_DECLARATION_ORDER = 'pcb-xml-declaration-cache-links'
_SCHEMATIC_XML_CACHE_CAPACITY = 'schematic-xml-empty-cache-link-capacity'
_PCB_SLOT_TABLE = '/Board[1]/CacheLib[1]/Slots[1]'
_PCB_LINK_TABLE = '/Board[1]/DesignCache_Links[1]'
_SCHEMATIC_SLOT_TABLE = '/Schematic[1]/CacheLib[1]/Slots[1]'
_SCHEMATIC_LINK_TABLE = '/Schematic[1]/DesignCache_Links[1]'
_SCHEMATIC_STYLE_TABLE = '/Schematic[1]/CacheLib[1]/ComponentStyles[1]'
_XML_COMPONENTS = ['Source', 'Library', 'Components']


def _permutation(first, last, selected, reopened):
    if len(first) != len(last) or len(selected) != len(first) or tuple(last) != reopened:
        return None
    if any(slot is None or slot.ordinal >= len(first) or first[slot.ordinal] != slot for slot in selected):
        return None
    order = tuple(slot.ordinal for slot in selected)
    if len(set(order)) != len(first) or order == tuple(range(len(first))):
        return None
    return order


def _reorder(table, child_name, order):
    rows = table.children(child_name)
    for position, offset in enumerate(order):
        if rows[offset].ordinal != position:
            rows[offset].move_to(table, child_name, ordinal=position)


def _align(before, first, last, order, table_path):
    original = tuple(slot.path for slot in first)
    projected = before.clone()
    _reorder(projected.one(table_path), 'Slot', order)
    reordered = tuple(original[offset] for offset in order)
    mapping = {path: slot.path for path, slot in zip(reordered, last) if path != slot.path}
    return projected, table_path+'/@order', original, reordered, mapping


def _pcb_slot_labels(slot, *, include_value=False):
    definitions = list(slot.children('Definition'))
    if (primary := slot.target('PinDefinition')) is not None:
        definitions.remove(primary)
        definitions.insert(0, primary)
    fields = ('Name', 'PartName', 'RefDes', 'Value') if include_value else ('Name', 'PartName', 'RefDes')
    return tuple(tuple(definition.child('Part').get(field, '') for field in fields)
                 for definition in definitions)


def written_pcb_cache_slots(designs, written):
    """Bind each written PCB cache part to the same aligned slot and definition."""
    earlier, reopened = (doc.select('CacheLib/Slots/Slot') for doc in designs)
    if not len(earlier) == len(reopened) == len(written):
        return ()
    slots = []
    for index, (old, saved, wire) in enumerate(zip(earlier, reopened, written, strict=True)):
        parts = wire.children('Part')
        labels = tuple((part.scalar('Name', '') or '', part.scalar('PartName', '') or '', _xml_key(part, 'RefDes') or '')
                       for part in parts)
        if (_xml_key(wire, 'Id') not in (None, index)
                or any(primary is not None and primary.ordinal != 0
                       for primary in (old.target('PinDefinition'), saved.target('PinDefinition')))
                or _pcb_slot_labels(old) != labels or _pcb_slot_labels(saved) != labels):
            parts = ()
        slots.append(parts)
    return slots


def _equivalent_pcb_duplicates(document, slots, labels):
    groups = defaultdict(list)
    for index, label in enumerate(labels):
        groups[label].append(index)
    order = list(range(len(slots)))
    duplicates = []
    for indices in groups.values():
        if len(indices) < 2:
            continue
        duplicates.extend(slots[index].path for index in indices)
        for index, following in zip(indices, indices[1:] + indices[:1], strict=True):
            order[index] = following
    if not duplicates:
        return True
    if not hasattr(document, '_comparison_delta'):
        return False

    # Rotating the duplicate slots makes the native comparison check each
    # body against another in its group, with local references remapped.
    shifted = document.clone()
    _reorder(shifted.one(_PCB_SLOT_TABLE), 'Slot', order)
    left, right = document._comparison_delta(shifted)
    positions = {path + '/Index' for path in duplicates}
    within_duplicates = tuple(path + '/' for path in duplicates)
    return not any(path not in positions and path.startswith(within_duplicates)
                   for path in left.keys() | right.keys())


def _pcb_complete_cache_order(before, after):
    tables = before.select(_PCB_SLOT_TABLE), after.select(_PCB_SLOT_TABLE)
    if any(len(table) != 1 for table in tables):
        return None
    first, last = (table[0].children('Slot') for table in tables)
    earlier, saved = (doc.select(_PCB_LINK_TABLE+'/Link') for doc in (before, after))
    selected, reopened = (tuple(link.target('Slot') for link in links) for links in (earlier, saved))
    order = _permutation(first, last, selected, reopened)
    if order is None or any(doc.one('/Board').get('DesignCache_Count') != len(first)-1 for doc in (before, after)):
        return None
    return first, last, earlier, saved, selected, order


def verified_pcb_cache_order(before, after, data, owners):
    if _PCB_SLOT_TABLE not in owners or not hasattr(before, 'clone') or not hasattr(after, 'select'):
        return None
    selection = _pcb_complete_cache_order(before, after)
    if selection is None:
        return None
    first, last, _, _, selected, order = selection
    labels = [_pcb_slot_labels(slot) for slot in selected]
    if labels != [_pcb_slot_labels(slot) for slot in last]:
        return None
    written = _xml_cache_slots(data, 'Id', include_part_value=True)
    if written is None or len(written) != len(labels):
        return None
    counts = Counter(labels)
    unverified_values = set()
    for index, (key, parts) in enumerate(written):
        label = labels[index]
        if key != str(index) or tuple(part[:3] for part in parts) != label:
            return None
        if counts[label] > 1 and any(
                _pcb_slot_labels(slot, include_value=True) != parts for slot in (selected[index], last[index])):
            unverified_values.add(label)
    identities = [parts if counts[label] > 1 and label not in unverified_values else label
                  for label, (_, parts) in zip(labels, written, strict=True)]
    if len(set(identities)) != len(identities):
        original_labels = [label for _, label in sorted(zip(order, identities, strict=True))]
        if not (_equivalent_pcb_duplicates(before, first, original_labels)
                and _equivalent_pcb_duplicates(after, last, identities)):
            return None
    return _align(before, first, last, order, _PCB_SLOT_TABLE)


def pcb_xml_declaration_cache_links(before, after, left, right, data, version, owners):
    """Verify positional cache links reconstructed from the older XML declaration order."""
    if ('/Board[1]' not in owners or not data
            or not hasattr(before, 'select') or not hasattr(after, 'select')):
        return {}
    selection = _pcb_complete_cache_order(before, after)
    if selection is None:
        return {}
    first, last, earlier, saved, _, order = selection
    labels = [_pcb_slot_labels(slot) for slot in first]
    profile = dict(format_capabilities('dipxml', family='pcb').write_declarations).get(version)
    if (profile is None or labels != [_pcb_slot_labels(slot) for slot in last]
            or _xml_cache_slots(data, 'Id', pcb_profile=profile) != [(None, part) for part in labels]):
        return {}
    if len(set(labels)) != len(labels) and not (
            _equivalent_pcb_duplicates(before, first, labels) and _equivalent_pcb_duplicates(after, last, labels)):
        return {}
    rules = {}
    for i, (old, new, position) in enumerate(zip(earlier, saved, order, strict=True)):
        if position == i or old.incoming() or new.incoming():
            continue
        for field, a, b in (
                ('Slot', ('reference', '', first[position].path), ('reference', '', last[i].path)),
                ('SlotIndex', ('integer', '', position), ('integer', '', i))):
            path = new.path+'/'+field
            if left.get(path) == a and right.get(path) == b:
                rules[path] = _PCB_XML_DECLARATION_ORDER
    return rules


def _xml_cache_slots(data, key, *, schematic_count=None, pcb_profile=None, include_part_value=False):
    component_path = _XML_COMPONENTS + ['Component']
    part_path = component_path + ['Part']
    retained = ('Name', 'PartName', 'Value') if include_part_value else ('Name', 'PartName')
    stack, slots, variants = [], [], []
    for event, element in ET.iterparse(BytesIO(data), events=('start', 'end')):
        if event == 'start':
            if (not stack and pcb_profile is not None
                    and (element.tag != 'Source' or element.get('Type') != 'DipTrace-PCB'
                         or element.get('Version') != pcb_profile)):
                return None
            if schematic_count is not None and element.tag == 'DesignCache' and stack == ['Source', 'Schematic']:
                return slots if element.get('Count') == str(schematic_count) else None
            stack.append(element.tag)
            continue
        stack.pop()
        if schematic_count is None and element.tag == 'Components' and stack == _XML_COMPONENTS[:-1]:
            return slots
        if schematic_count is None or len(slots) < schematic_count:
            if stack == part_path and element.tag in retained:
                continue
            if element.tag == 'Part' and stack == component_path:
                label = (element.findtext('Name', ''), element.findtext('PartName', ''), element.get('RefDes', ''))
                variants.append((*label, element.findtext('Value', '')) if include_part_value else label)
            elif element.tag == 'Component' and stack == _XML_COMPONENTS:
                slots.append((element.get(key), tuple(variants)))
                variants.clear()
        element.clear()
    return None


def _schematic_slot_labels(slot):
    fields = ('Name', 'PartName', 'RefDes', 'PartType', 'Type')
    return tuple(tuple(part.get(field) for field in fields) for part in slot.select('Definition/Part'))


def schematic_slot_order(document, table):
    return tuple(map(_schematic_slot_labels, document.select(table+'/Slot')))


def schematic_active_cache_order_matches(before, after):
    """Check that authored and reopened active links resolve at the same model paths."""
    count = before.one('/Schematic').get('DesignCache_Count') + 1
    if count <= 0 or after.one('/Schematic').get('DesignCache_Count') != count-1:
        return False
    original, written = (doc.select(_SCHEMATIC_LINK_TABLE+'/Link')[:count] for doc in (before, after))
    if len(original) != count or len(written) != count:
        return False
    return all(a is not None and b is not None and a.path == b.path and _schematic_slot_labels(a) == _schematic_slot_labels(b)
               for a, b in ((old.target('Slot'), new.target('Slot')) for old, new in zip(original, written, strict=True)))


def verified_schematic_cache_order(before, after, data):
    if not hasattr(before, 'clone') or not hasattr(after, 'select'):
        return None
    tables = before.select(_SCHEMATIC_SLOT_TABLE), after.select(_SCHEMATIC_SLOT_TABLE)
    if any(len(table) != 1 for table in tables):
        return None
    first, last = (table[0].children('Slot') for table in tables)
    count = len(first)
    if any(doc.one('/Schematic').get('DesignCache_Count') != count-1 for doc in (before, after)):
        return None
    links = before.select('/Schematic/DesignCache_Links/Link')
    selected = tuple(link.target('Slot') for link in links[:count])
    reopened = tuple(link.target('Slot') for link in after.select('/Schematic/DesignCache_Links/Link'))
    order = _permutation(first, last, selected, reopened)
    if order is None:
        return None
    labels = [_schematic_slot_labels(slot) for slot in selected]
    if labels != [_schematic_slot_labels(slot) for slot in last]:
        return None
    expected = [(f'CompType{i}', tuple(part[:3] for part in variants)) for i, variants in enumerate(labels)]
    if _xml_cache_slots(data, 'ComponentStyle', schematic_count=count) != expected:
        return None
    return _align(before, first, last, order, _SCHEMATIC_SLOT_TABLE)


def schematic_xml_empty_cache_link_capacity(before, after, data, left, right):
    """Verify empty tail entries outside the active DCHXML cache prefix."""
    empty = ('null', '', None)
    if not data or not hasattr(before, 'select') or not hasattr(after, 'select') or not any(
            path.startswith(_SCHEMATIC_LINK_TABLE+'/Link[') and path.endswith('/Slot') and fact == empty
            and path not in right for path, fact in left.items()):
        return {}
    count = before.one('/Schematic')['DesignCache_Count'] + 1
    links, saved = (doc.select(_SCHEMATIC_LINK_TABLE+'/Link') for doc in (before, after))
    if count < 0 or len(saved) != count or len(links) <= count or after.one('/Schematic')['DesignCache_Count'] != count-1:
        return {}
    selected, reopened = (tuple(link.target('Slot') for link in prefix) for prefix in (links[:count], saved))
    if (None in selected or len({slot.path for slot in selected}) != count
            or reopened != tuple(after.select(_SCHEMATIC_SLOT_TABLE+'/Slot'))[:count]):
        return {}
    labels = [_schematic_slot_labels(slot) for slot in selected]
    if labels != [_schematic_slot_labels(slot) for slot in reopened]:
        return {}
    expected = [(f'CompType{index}', tuple(part[:3] for part in variants)) for index, variants in enumerate(labels)]
    if _xml_cache_slots(data, 'ComponentStyle', schematic_count=count) != expected:
        return {}

    facts = {'@record': ('record', '', 'DesignCacheLink'), 'Slot': empty, 'SlotIndex': ('integer', '', 0)}
    rules = {}
    for row in links[count:]:
        paths = {row.path+'/'+field: fact for field, fact in facts.items()}
        if all(left.get(path) == fact and path not in right for path, fact in paths.items()):
            rules.update(dict.fromkeys(paths, _SCHEMATIC_XML_CACHE_CAPACITY))
    return rules


def matched_schematic_reference_order(source, reference, generated):
    """Align reordered schematic records on unique, corroborated persistent IDs."""
    if source is None or not hasattr(reference, 'clone') or not hasattr(generated, 'select'):
        return reference, ()
    projected = reference
    changes = []
    for collection, child, labels in (('Components', 'Part', ('RefDes', 'PartName', 'PartNumber')),
                                      ('Nets', 'Net', ('Name',))):
        path = f'/Schematic[1]/{collection}[1]'
        tables = [design.select(path) for design in (source, reference, generated)]
        if any(len(table) != 1 for table in tables):
            continue
        original, first, last = (table[0].children(child) for table in tables)

        def identities(rows):
            return tuple(tuple(row[field] for field in ('HiddenId', *labels)) for row in rows)

        old, saved = identities(first), identities(last)
        if old == saved or saved != identities(original):
            continue
        keys = [identity[0] for identity in old]
        if (len(set(keys)) != len(keys) or any(type(key) is not int or key < 0 for key in keys)
                or len(old) != len(saved) or set(old) != set(saved)):
            continue
        positions = {identity: i for i, identity in enumerate(old)}
        order = tuple(positions[identity] for identity in saved)
        if projected is reference:
            projected = reference.clone()
        _reorder(projected.one(path), child, order)
        to_reference = {row.path: first[offset].path for row, offset in zip(last, order) if row.path != first[offset].path}
        changes.append((path, old, saved, to_reference))
    return projected, changes


def matched_schematic_supplemental_styles(reference, generated):
    """Keep a reference-only style from shifting comparisons of later styles."""
    path = _SCHEMATIC_STYLE_TABLE
    tables = [design.select(path) for design in (reference, generated)]
    if any(len(table) != 1 for table in tables):
        return reference, ()
    first, last = (table[0].children('Slot') for table in tables)
    original, saved = (tuple(map(_schematic_slot_labels, rows)) for rows in (first, last))
    positions = {identity: i for i, identity in enumerate(original)}
    saved_identities = set(saved)
    if (not saved or original[:len(saved)] == saved or len(positions) != len(original)
            or len(saved_identities) != len(saved) or not saved_identities.issubset(positions)
            or any(not any(part[0] for part in identity) for identity in original)):
        return reference, ()

    matched = tuple(positions[identity] for identity in saved)
    unmatched = sorted(set(range(len(first))) - set(matched))
    order = (*matched, *unmatched)
    projected = reference.clone()
    table = projected.one(path)
    _reorder(table, 'Slot', order)
    to_reference = {row.path: first[offset].path for row, offset in zip(table.children('Slot'), order, strict=True)
                    if row.path != first[offset].path}
    return projected, ((path, original, saved, to_reference),)


def remap_sibling_path(path, slots, table):
    if path.startswith(table+'/'):
        prefix, _, suffix = path[len(table)+1:].partition('/')
        target = slots.get(f'{table}/{prefix}')
        if target is not None:
            return f'{target}/{suffix}' if suffix else target
    return path
