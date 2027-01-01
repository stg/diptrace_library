"""Check correspondence and redundancy in a DCHXML reference's style tables."""

from collections import Counter, defaultdict
import re

from diptracelib.common import xml

from .acceptance import _xml_attribute, _xml_contents, _xml_key
from .project_xml_positions import project_xml_part_identity, schematic_xml_initialized_base_name


DUPLICATE_STYLE_RULE = 'schematic-xml-duplicate-reference-style'
PIN_NET_KEY_RULE = 'schematic-xml-placed-pin-net-key'
_NON_BLOCK_ID_RULE = 'schematic-xml-non-block-id-default'
_PLACEMENT_PAGE_ID = re.compile(r'(?P<part>/Schematic\[1\]/Components\[1\]/Part\[\d+\])/PageHiddenId')
_NON_BLOCK_TYPES = ('Normal', 'Power', 'Net Port', 'Hierarchy Connector')
_SHEET_TYPES = ('Normal', 'Hierarchy Block')
_COMPONENTS = '/Source/Library/Components'
_PATTERNS = '/Source/Library/Library/Patterns'
_PLACEMENTS = '/Source/Schematic/Components/Part'
HIERARCHY_STYLE_TARGETS = 'schematic-xml-derived-hierarchy-style-targets'
_HIERARCHY_STYLE_PAGE = re.compile(
    r'(?P<part>/Schematic\[1\]/CacheLib\[1\]/ComponentStyles\[1\]/Slot\[\d+\]/Definition\[\d+\]/Part\[1\])/HierarchyPage')


def _style_table(document, scope, kind, key):
    tables = document.select(scope)
    if not tables:
        return None, {}
    if len(tables) != 1:
        raise ValueError('ambiguous style table')
    table, = tables
    rows = table.children(kind)
    entries = {_xml_key(row, key): row for row in rows}
    if len(entries) != len(rows) or not all(isinstance(name, str) and name for name in entries):
        raise ValueError('missing or ambiguous style key')
    return table, entries


def _placement_groups(document, *, package_units=False, aligned=None):
    placements = document.select(_PLACEMENTS)
    ids = Counter(_xml_key(row, 'Id') for row in placements)
    owners = defaultdict(list)
    for row in placements:
        identity = _xml_key(row, 'Id')
        label = row.scalar('RefDes')
        part = _xml_key(row, 'ComponentPart')
        placement = (identity, _xml_key(row, 'Sheet'), label, part) if (
            type(identity) is int and identity >= 0 and ids[identity] == 1 and label
            and type(part) is int and part >= 0
        ) else None
        if aligned is not None:
            target = aligned.get(row.path)
            placement = (*target, *placement[2:]) if placement is not None and target is not None else None
        if package_units:
            if placement is not None and _xml_key(row, 'AllowParts') is True:
                placement += (_xml_key(row, 'UpdateId'), row.scalar('PartName'))
            else:
                placement = None
        owners[_xml_key(row, 'ComponentStyle')].append(placement)
    return {key: frozenset(rows) for key, rows in owners.items() if None not in rows}


def _unique_declarations(entries, identity):
    keyed = [(identity(key, node), node) for key, node in entries.items()]
    counts = Counter(key for key, _ in keyed)
    return {key: node for key, node in keyed if key is not None and counts[key] == 1}


def _part_roster(node):
    labels = tuple(map(project_xml_part_identity, node.children('Part')))
    return labels if any(any(part[:3]) for part in labels) else None


def _complete_multipart_identity(node, owners):
    parts = _part_roster(node)
    if not parts or len(parts) < 2 or not owners:
        return None
    names = tuple(part[1] for part in parts)
    if not all(names) or len(set(names)) != len(names):
        return None
    packages = defaultdict(list)
    for _, _, reference, index, update_id, name in owners:
        if (type(update_id) is not int or update_id <= 0 or index >= len(parts) or name != names[index]):
            return None
        packages[reference, update_id].append(index)
    expected = list(range(len(parts)))
    if any(sorted(units) != expected for units in packages.values()):
        return None
    return tuple((name, symbol_type, part_type) for _, name, _, symbol_type, part_type in parts), owners


def schematic_xml_component_pairs(before, after, *, placement_pairs=()):
    """Align named supplemental declarations and leave their order and content measurable."""
    profiles = tuple((doc.metadata.get('source_version'), doc.metadata.get('units')) for doc in (before, after))
    if profiles[0] != profiles[1] or profiles[0][0] not in ('4.3.0.5', '5.3.5.1') or profiles[0][1] is None:
        return None
    try:
        (first, original), (last, generated) = (
            _style_table(doc, _COMPONENTS, 'Component', 'ComponentStyle') for doc in (before, after))
        old_count, new_count = (_xml_key(doc.one('/Source/Schematic/DesignCache'), 'Count') for doc in (before, after))
    except (LookupError, ValueError):
        return None
    if (first is None or last is None or first.path != last.path
            or len(first.items) != len(original) or len(last.items) != len(generated)
            or type(old_count) is not int or type(new_count) is not int or old_count != new_count
            or not 0 <= old_count <= min(len(original), len(generated))):
        return None

    # Keep the active cache's comparison positions. Only supplemental style
    # declarations are associated using their chosen parts and placements.
    active = list(zip(list(original.values())[:old_count], list(generated.values())[:old_count], strict=True))
    old, new = (dict(list(table.items())[old_count:]) for table in (original, generated))
    if not old or not new:
        return first, last, active

    def used(entries, groups):
        def identity(key, node):
            labels, owners = _part_roster(node), groups.get(key)
            if labels and owners and all(0 <= owner[3] < len(labels) for owner in owners):
                return labels, owners
            return None

        return _unique_declarations(entries, identity)

    def multipart_users(entries, document, aligned=None):
        remaining = {key: node for key, node in entries.items() if len(node.children('Part')) > 1}
        if not remaining:
            return {}
        owners = _placement_groups(document, package_units=True, aligned=aligned)
        return _unique_declarations(remaining, lambda key, node: _complete_multipart_identity(node, owners.get(key)))

    pairs = []

    def add_matches(first_users, last_users):
        for key in first_users.keys() & last_users.keys():
            earlier, saved = first_users[key], last_users[key]
            pairs.append((earlier, saved))
            del old[_xml_key(earlier, 'ComponentStyle')]
            del new[_xml_key(saved, 'ComponentStyle')]

    add_matches(used(old, _placement_groups(before)), used(new, _placement_groups(after)))
    # A complete package can identify the same ordered units even when the
    # two writers spell the secondary name or prefix differently. The matched
    # declaration still compares those fields and the entire symbol body.
    add_matches(multipart_users(old, before), multipart_users(new, after))
    if placement_pairs and old and new:
        old_owners = {earlier.path: (earlier.path, _xml_key(earlier, 'Sheet')) for earlier, _ in placement_pairs}
        new_owners = {saved.path: old_owners[earlier.path] for earlier, saved in placement_pairs}
        add_matches(used(old, _placement_groups(before, aligned=old_owners)),
                    used(new, _placement_groups(after, aligned=new_owners)))
        add_matches(multipart_users(old, before, old_owners), multipart_users(new, after, new_owners))
    add_matches(_unique_declarations(old, lambda _, node: _part_roster(node)),
                _unique_declarations(new, lambda _, node: _part_roster(node)))
    return first, last, active + pairs


def _component_signature(component, patterns):
    selectors = tuple(_xml_attribute(row, 'Style') for row in component.select('Part/Pattern'))
    if any(field is None or field.values[0] not in patterns for field in selectors):
        return None
    body = _xml_contents(component, ('ComponentStyle',), omit_paths={field.path for field in selectors})
    return body, tuple(patterns[field.values[0]] for field in selectors)


def _style_uses(document, field, keys):
    uses = defaultdict(set)
    if keys:
        for node in document.root.walk():
            if node.kind == field and xml.syntax_role(node) == 'attribute' and len(node.values) == 1:
                if (key := node.values[0]) in keys:
                    uses[key].add(node.path)
    return uses


def _placement_identity(row, *, include_index=True):
    keys = ('Id', 'UpdateId', 'Sheet', 'ComponentPart') if include_index else ('Id', 'UpdateId', 'Sheet')
    return (row.path, *(_xml_key(row, item) for item in keys),
            *(row.scalar(item) for item in ('RefDes', 'PartName', 'PartRefDes')))


def _footprint_binding(parts, index):
    part = parts[index]
    if index and part.child('Pattern') is None and not part.select('InternalConnections/IntCon'):
        return parts[0]
    return part


def _footprint_style(part):
    patterns = part.children('Pattern')
    if not patterns:
        return None
    if len(patterns) != 1 or not (style := _xml_key(patterns[0], 'Style')):
        raise ValueError('ambiguous footprint style')
    return style


def schematic_xml_pin_bindings(part):
    return tuple((pin.scalar('Name'), *(_xml_key(pin, field) for field in ('Id', 'PadId', 'Type', 'ElectricType')))
                 for pin in part.select('Pins/Pin'))


def _selected_part(row, styles):
    parts = styles.get(_xml_key(row, 'ComponentStyle'), ())
    index = _xml_key(row, 'ComponentPart')
    return parts[index] if type(index) is int and 0 <= index < len(parts) else None


def _hierarchy_pin_roster(part, page):
    roster = []
    for pin in part.select('Pins/Pin'):
        connector = pin.target('Connector')
        if (not pin['Enabled'] or connector is None or connector['PartType'] != 3 or not connector['Enabled']
                or connector.target('Sheet') != page or connector['RefDes'] != pin['StringNumber']):
            return ()
        roster.append((pin['Name'], pin['StringNumber'], pin['Type'], connector.path))
    return tuple(roster)


def _hierarchy_placement_identity(part):
    sheet = part.target('Sheet')
    return (sheet.ordinal if sheet is not None else -1, part['HiddenId'], part['Name'], part['RefDes'])


def schematic_xml_derived_hierarchy_targets(before, after, left, right, load_wire):
    """Verify new supplemental links copied from already resolved placements."""
    candidates = {match['part'] for path, fact in right.items() if path not in left and fact[0] == 'reference'
                  and (match := _HIERARCHY_STYLE_PAGE.fullmatch(path)) is not None}
    if not candidates or not all(hasattr(doc, 'select') for doc in (before, after)):
        return {}
    wire = load_wire()
    try:
        _, styles = _style_table(wire, _COMPONENTS, 'Component', 'ComponentStyle')
    except ValueError:
        return {}
    placements = wire.select(_PLACEMENTS)
    ids = Counter(_xml_key(row, 'Id') for row in placements)
    by_path = {row.path.removeprefix('/Source[1]'): row for row in placements}
    users = defaultdict(list)
    for path, row in by_path.items():
        users[_xml_key(row, 'ComponentStyle'), _xml_key(row, 'ComponentPart')].append(path)
    definitions = defaultdict(list)
    for (name, variant), instances in users.items():
        parts = styles[name].children('Part') if name in styles else ()
        if type(variant) is int and 0 <= variant < len(parts):
            definition = parts[variant]
            if _xml_key(definition, 'PartType') == 'Hierarchy Block':
                names = tuple(definition.scalar(field) or '' for field in ('Name', 'PartName', 'RefDes'))
                identity = (_xml_key(definition, 'Int1'), *names)
                definitions[identity].append((definition, instances))
    sheets = wire.select('/Source/Schematic/SheetSettings/Sheets/Sheet')

    rules = {}
    for owner in candidates:
        if (before.select(owner) or (style := after.one(owner))['PartType'] != 4
                or (page := style.target('HierarchyPage')) is None or page['PageType'] != 1 or page.ordinal >= len(sheets)):
            continue
        sheet = sheets[page.ordinal]
        if ((sheet.scalar('Id'), sheet.scalar('Name'), sheet.scalar('Type'))
                != (page.ordinal, page['Name'], 'Hierarchy Block')):
            continue
        roster = _hierarchy_pin_roster(style, page)
        if not roster or len(set(roster)) != len(roster):
            continue
        identity = page.ordinal, style['Name'], style['PartName'], style['RefDes']
        matching = definitions.get(identity, ())
        if len(matching) != 1:
            continue
        definition, instances = matching[0]
        instance_ids = [_xml_key(by_path[path], 'Id') for path in instances]
        if any(type(key) is not int or ids[key] != 1 for key in instance_ids):
            continue
        pins = definition.select('Pins/Pin')
        if len(pins) != len(roster):
            continue
        for pin, (name, label, _, path) in zip(pins, roster, strict=True):
            connector = by_path.get(path)
            if (connector is None or ids[_xml_key(connector, 'Id')] != 1
                    or type(_xml_key(connector, 'Id')) is not int or _xml_key(connector, 'Sheet') != page.ordinal
                    or connector.scalar('RefDes') != label or (pin.scalar('Name') or '') != name
                    or (pin.scalar('PadNumber') or '') != label or _xml_key(pin, 'PadId') != _xml_key(connector, 'Id')):
                break
        else:
            if not all(_unchanged_hierarchy_instance(before, after, by_path[path], path, page, roster) for path in instances):
                continue
            if right[owner+'/HierarchyPage'] == ('reference', '', page.path):
                rules[owner+'/HierarchyPage'] = HIERARCHY_STYLE_TARGETS
            for pin, (_, _, _, connector) in zip(style.select('Pins/Pin'), roster, strict=True):
                field = pin.path+'/Connector'
                if field not in left and right.get(field) == ('reference', '', connector):
                    rules[field] = HIERARCHY_STYLE_TARGETS
    return rules


def _unchanged_hierarchy_instance(before, after, wire, path, page, roster):
    original, saved = (doc.select(path) for doc in (before, after))
    if not len(original) == len(saved) == 1:
        return False
    for part in (original[0], saved[0]):
        child = part.target('HierarchyPage')
        if (part['PartType'] != 4 or not part['Enabled'] or child is None or child.path != page.path
                or any(child[field] != page[field] for field in ('Name', 'PageType', 'PageHiddenId'))
                or _hierarchy_placement_identity(part) != (_xml_key(wire, 'Sheet'), _xml_key(wire, 'UpdateId'),
                    wire.scalar('Name', ''), wire.scalar('RefDes', ''))
                or _hierarchy_pin_roster(part, child) != roster):
            return False
    return True


def schematic_xml_non_block_ids(before, after, left, right, load_wire):
    """Verify an unset block ID with an unchanged placement and sheet target."""
    candidates = {match['part']: path for path, fact in left.items()
                  if path.endswith('/PageHiddenId') and fact == ('integer', '', 0)
                  and right.get(path) == ('integer', '', -1) and (match := _PLACEMENT_PAGE_ID.fullmatch(path))}
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    tree = load_wire()
    try:
        _, definitions = _style_table(tree, _COMPONENTS, 'Component', 'ComponentStyle')
    except ValueError:
        return {}
    styles = {key: row.children('Part') for key, row in definitions.items()}
    placements = {row.path.removeprefix('/Source[1]'): row for row in tree.select(_PLACEMENTS)}
    sheets = tree.select('/Source/Schematic/SheetSettings/Sheets/Sheet')
    keys = Counter(row.scalar('Id') for row in sheets)
    rules = {}
    for owner, path in candidates.items():
        original, saved = (doc.select(owner) for doc in (before, after))
        wire = placements.get(owner)
        if len(original) != 1 or len(saved) != 1 or wire is None or wire.children('BlockId'):
            continue
        old, new = original[0], saved[0]
        part_type = new['PartType']
        part = _selected_part(wire, styles)
        if (not 0 <= part_type < len(_NON_BLOCK_TYPES) or part is None
                or _xml_key(part, 'PartType') != _NON_BLOCK_TYPES[part_type]
                or any(old[field] != new[field] for field in ('PartType', 'RefDes', 'Name', 'HiddenId', 'PartName', 'PartNumber'))
                or (wire.scalar('RefDes', '') or '') != new['RefDes'] or _xml_key(wire, 'UpdateId') != new['HiddenId']
                or _xml_key(wire, 'PartNumber') != new['PartNumber']
                or old.get('HierarchyPage') is not None or new.get('HierarchyPage') is not None):
            continue
        a, b = old.target('Sheet'), new.target('Sheet')
        if (a is None or b is None or a.path != b.path or b.ordinal >= len(sheets)
                or a['Name'] != b['Name'] or a['PageType'] != b['PageType']
                or not 0 <= b['PageType'] < len(_SHEET_TYPES)):
            continue
        sheet = sheets[b.ordinal]
        key = sheet.scalar('Id')
        if (type(key) is int and key >= 0 and keys[key] == 1 and _xml_key(wire, 'Sheet') == key
                and (sheet.scalar('Name', '') or '') == b['Name'] and sheet.scalar('Type') == _SHEET_TYPES[b['PageType']]):
            rules[path] = _NON_BLOCK_ID_RULE
    return rules


def _placed_hierarchy_connectors(document, placements, owners, styles):
    """Resolve the hierarchy pin selector in the placed-component namespace."""
    blocks = [(row, _selected_part(row, styles)) for row in placements if row.path in owners]
    blocks = [(row, unit) for row, unit in blocks if unit is not None and _xml_key(unit, 'PartType') == 'Hierarchy Block']
    if not blocks:
        return {}
    ids = Counter(_xml_key(row, 'Id') for row in placements)
    ports = {}
    for row in placements:
        key = _xml_key(row, 'Id')
        if row.path not in owners or type(key) is not int or key < 0 or ids[key] != 1:
            continue
        unit = _selected_part(row, styles)
        if unit is not None and _xml_key(unit, 'PartType') == 'Hierarchy Connector':
            ports[key] = row
    sheets = defaultdict(list)
    for sheet in document.select('/Source/Schematic/SheetSettings/Sheets/Sheet'):
        index = sheet.scalar('Id')
        if type(index) is int and index >= 0:
            sheets[index].append(sheet)
    targets = {}
    for row, unit in blocks:
        child = _xml_key(unit, 'Int1')
        identity = _xml_key(row, 'BlockId')
        if type(child) is not int or type(identity) is not int or child < 0 or identity <= 0 or len(sheets[child]) != 1:
            continue
        sheet, = sheets[child]
        if sheet.scalar('Type') != 'Hierarchy Block' or sheet.scalar('BlockId') != identity:
            continue
        for pin in unit.select('Pins/Pin'):
            key = _xml_key(pin, 'PadId')
            name = pin.scalar('PadNumber')
            port = ports.get(key) if type(key) is int and key >= 0 else None
            if port is not None and name and port.scalar('RefDes') == name and _xml_key(port, 'Sheet') == child:
                targets[row.path, pin.path] = owners[port.path]
    return targets


def schematic_xml_placed_pin_net_keys(before, after, placement_pairs):
    """Verify local net keys against the same saved net and all of its placed pins."""
    earlier_owners = {row.path: row.path for row, _ in placement_pairs}
    saved_owners = {row.path: earlier.path for earlier, row in placement_pairs}

    def net_pins(document, owners):
        try:
            _, styles = _style_table(document, _COMPONENTS, 'Component', 'ComponentStyle')
        except ValueError:
            return {}
        variants = {key: component.children('Part') for key, component in styles.items()}
        placed = document.select(_PLACEMENTS)
        connectors = _placed_hierarchy_connectors(document, placed, owners, variants)
        nets = document.select('/Source/Schematic/Nets/Net')
        ids = Counter(_xml_key(net, 'Id') for net in nets)
        names = Counter(net.scalar('Name') for net in nets)
        use = defaultdict(list)
        for row in placed:
            owner = owners.get(row.path)
            unit = _selected_part(row, variants)
            part_type = _xml_key(unit, 'PartType') if unit is not None else None
            pins = row.select('Pins/Pin')
            definitions = unit.select('Pins/Pin') if unit is not None else ()
            for position, pin in enumerate(pins):
                selector = _xml_attribute(pin, 'NetId')
                if selector is None or type(selector.values[0]) is not int or selector.values[0] < 0:
                    continue
                signature = None
                if owner is not None and len(pins) == len(definitions):
                    definition = definitions[position]
                    target = (connectors.get((row.path, definition.path)) if part_type == 'Hierarchy Block'
                              else _xml_key(definition, 'PadId'))
                    if ((_xml_key(pin, 'Id') == _xml_key(definition, 'Id') == position)
                            and (part_type != 'Hierarchy Block' or target is not None)):
                        signature = (
                            owner, position, part_type, definition.scalar('Name') or '', definition.scalar('PadNumber') or '',
                            target, *(_xml_key(definition, field) for field in ('Type', 'ElectricType', 'Orientation')),
                            _xml_key(pin, 'NotConnected') is True,
                        )
                use[selector.values[0]].append((signature, selector))
        verified = {}
        for row in nets:
            index, hidden = (_xml_key(row, field) for field in ('Id', 'HiddenId'))
            label = row.scalar('Name')
            pins = use.get(index, ())
            if (type(index) is int and index >= 0 and ids[index] == 1 and label and names[label] == 1 and
                    type(hidden) is int and hidden >= 0 and pins and all(key is not None for key, _ in pins)):
                users = dict(pins)
                if len(users) == len(pins):
                    identity = (label, hidden, _xml_key(row, 'Global') is True, _xml_key(row, 'UniteByName') is True)
                    verified[identity] = users
        return verified

    earlier, saved = net_pins(before, earlier_owners), net_pins(after, saved_owners)
    rules = {}
    for identity in earlier.keys() & saved.keys():
        old, new = earlier[identity], saved[identity]
        if old.keys() != new.keys():
            continue
        for key in old:
            first, last = old[key], new[key]
            if first.values != last.values:
                paths = first.path+'/@0', last.path+'/@0'
                rules[paths[0] if paths[0] == paths[1] else paths] = PIN_NET_KEY_RULE
    return rules


def schematic_xml_footprint_selections(document, *, check_pins=False):
    """Resolve each ordinary placement's footprint through its selected symbol part."""
    incomplete = None if check_pins else []
    try:
        _, styles = _style_table(document, _COMPONENTS, 'Component', 'ComponentStyle')
    except ValueError:
        return incomplete
    parts = {style: row.children('Part') for style, row in styles.items()}
    placements = document.select(_PLACEMENTS)
    identities = Counter(_xml_key(row, 'Id') for row in placements)
    selections = []
    for row in placements:
        variants = parts.get(_xml_key(row, 'ComponentStyle'))
        variant = _xml_key(row, 'ComponentPart')
        if not variants or type(variant) is not int or not 0 <= variant < len(variants):
            return incomplete
        try:
            style = _footprint_style(_footprint_binding(variants, variant))
        except ValueError:
            return incomplete
        if style is None:
            continue
        identity, sheet = (_xml_key(row, key) for key in ('Id', 'Sheet'))
        label = row.scalar('RefDes')
        owner = None
        if (type(identity) is int and identity >= 0 and identities[identity] == 1
                and type(sheet) is int and sheet >= 0 and label):
            owner = (identity, sheet, label, _xml_key(row, 'UpdateId'))
            if check_pins:
                owner += (schematic_xml_pin_bindings(variants[variant]),)
        selections.append((style, owner))
    return selections


def _inherited_footprint_roster(symbol):
    roster = _part_roster(symbol)
    if not roster or len(roster) == 1:
        return roster
    name, _, prefix, _, _ = roster[0]
    parts = symbol.children('Part')
    if not name or not prefix or len(parts[0].children('Pattern')) != 1:
        return roster
    # A legacy secondary unit can omit the primary name and prefix.
    # This identity follows the footprint; its actual header stays in the diff.
    identity = [roster[0]]
    for index, entry in enumerate(roster[1:], 1):
        label, unit, refdes, shape, kind = entry
        if unit and (label, refdes) == (name, prefix) and _footprint_binding(parts, index) is parts[0]:
            entry = (None, unit, None, shape, kind)
        identity.append(entry)
    return tuple(identity)


def schematic_xml_active_parts(document, *, legacy_footprint_headers=False):
    """Yield the ordered parts of each active component and their identities."""
    try:
        _, styles = _style_table(document, _COMPONENTS, 'Component', 'ComponentStyle')
        count = _xml_key(document.one('/Source/Schematic/DesignCache'), 'Count')
    except (LookupError, ValueError):
        return
    if type(count) is not int or not 0 <= count <= len(styles):
        return
    active = list(styles.values())[:count]
    identity = _inherited_footprint_roster if legacy_footprint_headers else _part_roster
    rosters = list(map(identity, active))
    occurrences = Counter(rosters)
    for symbol, roster in zip(active, rosters, strict=True):
        parts = symbol.children('Part')
        for index in range(len(parts)):
            owner = (roster, index) if roster is not None and occurrences[roster] == 1 else None
            yield owner, parts, index


def schematic_xml_active_footprint_selections(document, *, legacy_headers=False):
    """Resolve footprint use in a uniquely identified active symbol's ordered parts."""
    selections = []
    for owner, parts, index in schematic_xml_active_parts(document, legacy_footprint_headers=legacy_headers):
        try:
            style = _footprint_style(_footprint_binding(parts, index))
        except ValueError:
            return []
        if style is not None:
            selections.append((style, owner))
    return selections


def schematic_xml_supplemental_footprint_selectors(before, after, component_pairs, footprint_keys, *, legacy_headers=False):
    """Follow supplemental styles through retained declarations or verified placed aliases."""
    _, old = _style_table(before, _COMPONENTS, 'Component', 'ComponentStyle')
    _, saved = _style_table(after, _COMPONENTS, 'Component', 'ComponentStyle')
    count, new_count = (_xml_key(doc.one('/Source/Schematic/DesignCache'), 'Count') for doc in (before, after))
    if type(count) is not int or count != new_count or not 0 <= count <= min(len(old), len(saved)):
        return []
    active = dict(list(old.items())[:count])
    saved_active = dict(list(saved.items())[:count])
    pairs = {a.path: b for a, b in component_pairs if _xml_key(b, 'ComponentStyle') not in saved_active}
    inline = not any(doc.select(_COMPONENTS+'/Categories') for doc in (before, after))
    active_by_part = defaultdict(list)
    if inline:
        for key, row in active.items():
            if len(row.children('Part')) == 1:
                active_by_part[_part_roster(row)].append(key)
    placements = {row.path: row for row in after.select(_PLACEMENTS)}
    original_users = defaultdict(list)
    for row in before.select(_PLACEMENTS):
        original_users[_xml_key(row, 'ComponentStyle')].append(row)
    omitted = old.keys() - saved.keys() if inline else set()
    old_uses, new_uses = (_style_uses(doc, 'ComponentStyle', omitted) for doc in (before, after))

    result = []
    identity = _inherited_footprint_roster if legacy_headers else _part_roster
    for index, (key, row) in enumerate(list(old.items())[count:], count):
        parts = row.children('Part')
        tokens = [(_xml_attribute(p, 'Style') if p is not None else None) for p in
                  (part.child('Pattern') for part in parts)]
        if not any(token is not None and token.values[0] in footprint_keys for token in tokens):
            continue
        if (target := pairs.get(row.path)) is not None:
            target_parts = target.children('Part')
            if identity(row) != identity(target) or len(parts) != len(target_parts):
                continue
            for position, (part, selected) in enumerate(zip(parts, target_parts, strict=True)):
                inherited = _footprint_binding(parts, position) is parts[0]
                written_inherited = _footprint_binding(target_parts, position) is target_parts[0]
                if inherited != written_inherited or schematic_xml_pin_bindings(part) != schematic_xml_pin_bindings(selected):
                    break
            else:
                for part, selected, token in zip(parts, target_parts, tokens, strict=True):
                    pattern = selected.child('Pattern')
                    if (token is not None and pattern is not None and len(selected.children('Pattern')) == 1
                            and len(part.children('Pattern')) == 1
                            and (written := _xml_attribute(pattern, 'Style')) is not None):
                        result.append((token, written))
            continue
        if (not inline or key in saved or len(parts) != 1 or len(parts[0].children('Pattern')) != 1
                or not original_users[key] or (row.child('Id') is not None and (
                    type(_xml_key(row, 'Id')) is not int or _xml_key(row, 'Id') != index))):
            continue
        candidates = active_by_part.get(_part_roster(row), ())
        if len(candidates) != 1 or candidates[0] not in saved_active:
            continue
        anchor = candidates[0]
        earlier, written = active[anchor], saved_active[anchor]
        if (earlier.path != written.path or _xml_key(earlier, 'Id') != _xml_key(written, 'Id')
                or _part_roster(earlier) != _part_roster(written)):
            continue
        part, = parts
        primary = earlier.child('Part')
        carrier = written.child('Part')
        # Compare declaration and part independently so only the top-level
        # style identifiers and the one inline category can differ.
        if (_xml_contents(row, ('Id', 'ComponentStyle'), omit_elements=('Part',))
                != _xml_contents(earlier, ('Id', 'ComponentStyle'), omit_elements=('Part',))
                or _xml_contents(part, omit_elements=('Category',)) != _xml_contents(primary, omit_elements=('Category',))):
            continue
        categories = [item.children('Category') for item in (part, primary, carrier)]
        if (any(len(entries) != 1 for entries in categories)
                or _xml_contents(categories[1][0]) != _xml_contents(categories[2][0])
                or schematic_xml_pin_bindings(part) != schematic_xml_pin_bindings(carrier)
                or len(carrier.children('Pattern')) != 1):
            continue
        for user in original_users[key]:
            target = placements.get(user.path)
            stored = user.children('Category')
            if (target is None or _xml_key(user, 'ComponentPart') != 0 or _xml_key(target, 'ComponentStyle') != anchor
                    or len(stored) != 1 or _xml_contents(stored[0]) != _xml_contents(categories[0][0])):
                break
            defaulted = ('BaseName',) if schematic_xml_initialized_base_name(user, target) else ()
            if (_xml_contents(user, ('ComponentStyle',), omit_elements=defaulted)
                    != _xml_contents(target, ('ComponentStyle',), omit_elements=defaulted)):
                break
        else:
            uses = {_xml_attribute(row, 'ComponentStyle').path, *(_xml_attribute(user, 'ComponentStyle').path
                                                                 for user in original_users[key])}
            if (uses == old_uses[key] and not new_uses[key]
                    and (token := _xml_attribute(carrier.child('Pattern'), 'Style')) is not None):
                result.append((tokens[0], token))
    return result


def _same_pad_and_net_bindings(earlier, saved, reference, actual, old_pattern, new_pattern):
    def pads(pattern):
        return tuple((_xml_key(row, 'Id'), row.scalar('Number'), row.scalar('Name'))
                     for row in pattern.select('Pads/Pad'))

    def pins(part):
        return tuple(tuple(_xml_key(row, field) for field in ('Id', 'PadId', 'Type', 'ElectricType'))
                     for row in part.select('Pins/Pin'))

    def nets(part):
        return tuple((row.scalar('NetId', -1), row.scalar('NotConnected', False)) for row in part.select('Pins/Pin'))

    return (old_pattern is not None and new_pattern is not None and pads(old_pattern) == pads(new_pattern)
            and pins(earlier) == pins(saved) and nets(reference) == nets(actual))


def _same_variant(old, new, reference, actual, patterns):
    index = _xml_key(reference, 'ComponentPart')
    earlier, saved = (style.children('Part') for style in (old, new))
    if type(index) is not int or not 0 <= index < min(len(earlier), len(saved)):
        return False
    original, written = earlier[index], saved[index]
    first, last = _footprint_binding(earlier, index), _footprint_binding(saved, index)
    attachments = [part.child('Pattern') for part in (first, last)]
    keys = [None if row is None else _xml_key(row, 'Style') for row in attachments]
    if keys[0] != keys[1] or (any(row is not None for row in attachments) and keys[0] is None):
        return False
    old_pattern, new_pattern = (table.get(key) for table, key in zip(patterns, keys, strict=True))
    if keys[0] is not None and (
            old_pattern is None or new_pattern is None or any(old_pattern.scalar(field) != new_pattern.scalar(field)
                                                              for field in ('Name', 'Name_Unique'))):
        return False
    if (original.scalar('PartName') != written.scalar('PartName')
            or _xml_key(original, 'PartType') != _xml_key(written, 'PartType')):
        return False
    fields = ('Name', 'RefDes')
    if first is original:
        return last is written and all(original.scalar(field) == written.scalar(field) for field in fields)

    # An inherited secondary can repeat its primary labels with either
    # spelling of the attachment. Verify the effective pad and net bindings
    # before classifying the redirect of a placement on that unit.
    if old_pattern is None or _xml_contents(attachments[0]) != _xml_contents(attachments[1]):
        return False
    first_connections, last_connections = (tuple(_xml_contents(row) for row in part.select('InternalConnections/IntCon'))
                                           for part in (first, last))
    if first_connections != last_connections or (last is written and first_connections):
        return False
    for field in fields:
        value = original.scalar(field)
        if value in (None, '', ()):
            value = first.scalar(field)
            if value != saved[0].scalar(field):
                return False
        stored = written.scalar(field)
        if stored in (None, '', ()) and last is not written:
            stored = last.scalar(field)
        if value != stored:
            return False
    return _same_pad_and_net_bindings(original, written, reference, actual, old_pattern, new_pattern)


def _active_style_matches(old, active, original_patterns):
    pattern_bodies = {key: _xml_contents(row, ('PatternStyle',)) for key, row in original_patterns.items()}
    active_bodies = defaultdict(list)
    for key in active:
        if (signature := _component_signature(old[key], pattern_bodies)) is not None:
            active_bodies[signature].append(key)
    replacements = {}
    for key in tuple(old)[len(active):]:
        matches = active_bodies.get(_component_signature(old[key], pattern_bodies), ())
        if len(matches) == 1:
            replacements[key] = matches[0]
    return replacements, pattern_bodies


def _redirected_placements(before, after, old, new, replacements, patterns):
    redirected = defaultdict(set)
    placements = {row.path: row for row in after.select(_PLACEMENTS)}
    for row in before.select(_PLACEMENTS):
        old_key = _xml_key(row, 'ComponentStyle')
        if old_key not in replacements or row.path not in placements:
            continue
        actual = placements[row.path]
        target = replacements[old_key]
        if (_placement_identity(row) == _placement_identity(actual) and type(_xml_key(row, 'Id')) is int
                and _xml_key(actual, 'ComponentStyle') == target
                and _same_variant(old[target], new[target], row, actual, patterns)):
            redirected[old_key].add(_xml_attribute(row, 'ComponentStyle').path)
    return redirected


def _removed_styles(before, after, old, new, redirected):
    occupied = {row.path for row in new.values()}
    old_uses = _style_uses(before, 'ComponentStyle', redirected)
    new_uses = _style_uses(after, 'ComponentStyle', redirected.keys() - new.keys())
    return {key: old[key] for key, uses in redirected.items()
            if key not in new and old[key].path not in occupied and not new_uses.get(key)
            and old_uses[key] == uses | {_xml_attribute(old[key], 'ComponentStyle').path}}


def _removed_footprints(before, after, old, new, bodies, removed_styles):
    occupied = {row.path for row in new.values()}
    retained = {bodies[key] for key in old.keys() & new.keys()}
    discarded = defaultdict(set)
    for component in removed_styles.values():
        for row in component.select('Part/Pattern'):
            if (field := _xml_attribute(row, 'Style')) is not None and field.values[0] not in new:
                discarded[field.values[0]].add(field.path)
    old_uses = _style_uses(before, 'Style', discarded)
    new_uses = _style_uses(after, 'Style', discarded)
    return {key: old[key] for key, paths in discarded.items()
            if old[key].path not in occupied and bodies[key] in retained
            and old_uses[key] == paths and not new_uses.get(key)}


def _table_removed_tail(old_table, new_table, old, new, removed, kind):
    return (removed and new_table is not None and len(removed) == len(old)-len(new)
            and tuple(old)[:len(new)] == tuple(new)
            and _xml_contents(old_table, omit_elements=(kind,)) == _xml_contents(new_table, omit_elements=(kind,)))


def duplicate_reference_styles(before, after):
    """Return the duplicate declarations, their tables and the redirected keys."""
    metadata = tuple((doc.metadata.get('source_version'), doc.metadata.get('units')) for doc in (before, after))
    if metadata[0] != metadata[1] or metadata[0][0] != '4.3.0.5' or metadata[0][1] is None:
        return (), ()
    try:
        (old_table, old), (new_table, new) = (
            _style_table(doc, _COMPONENTS, 'Component', 'ComponentStyle') for doc in (before, after))
        cache_count, saved_count = (_xml_key(doc.one('/Source/Schematic/DesignCache'), 'Count') for doc in (before, after))
        if (type(cache_count) is not int or cache_count != saved_count or not 1 <= cache_count <= len(new)
                or cache_count >= len(old) or tuple(old)[:cache_count] != tuple(new)[:cache_count]):
            return (), ()
        (old_patterns, original), (new_patterns, written) = (
            _style_table(doc, _PATTERNS, 'Pattern', 'PatternStyle') for doc in (before, after))
        replacements, bodies = _active_style_matches(old, tuple(old)[:cache_count], original)
        redirected = _redirected_placements(before, after, old, new, replacements, (original, written))
        components = _removed_styles(before, after, old, new, redirected)
        patterns = _removed_footprints(before, after, original, written, bodies, components)
    except (LookupError, ValueError):
        return (), ()

    paths = {path+'/@0' for uses in redirected.values() for path in uses}
    if _table_removed_tail(old_table, new_table, old, new, components, 'Component'):
        paths.add(old_table.path+'/@content')
    if _table_removed_tail(old_patterns, new_patterns, original, written, patterns, 'Pattern'):
        paths.add(old_patterns.path+'/@content')
    return (*components.values(), *patterns.values()), paths
