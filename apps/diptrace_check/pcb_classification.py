"""Verify equivalent selections in independently numbered PCB XML catalogues."""
from collections import Counter, defaultdict
import re

from diptracelib.common import xml

from .acceptance import (
    PCB_DIP_EMPTY_CACHE, _PCB_CACHE_PART, _PCB_CACHE_PATTERN, _PCB_PLACED_PATTERN, _xml_attribute, _xml_key, _xml_subtree_rules,
    _xml_unique_keys, _xml_wire_pair,
)
from .cache_order import PCB_CACHE_PART_IDENTITY, written_pcb_cache_slots
from .project_catalogues import (
    catalogue_declarations, classification_fields, classification_selection, inline_catalogue_changes,
    matching_owners, resolves_selection, unique_owners, wire_catalogue_declarations, wire_classification_selection,
)


_CACHE = '/Board/CacheLib/'
_SCOPES = {
    'placed': (_PCB_PLACED_PATTERN, '/Board/Components/Component/Pattern', 'Pattern', 'PatternCategories'),
    'cached': (_PCB_CACHE_PATTERN, _CACHE+'Slots/Slot/Definition/Pattern', 'Pattern', 'PatternCategories'),
    'symbol': (_PCB_CACHE_PART, _CACHE+'Slots/Slot/Definition/Part', 'Component', 'Categories'),
}
_SELECTORS = {
    scope: re.compile(rf'(?P<owner>{path})/(?:{prefix}_CategoryIndex|'
                      rf'{prefix}_CategoryTypes\[1\]/CategoryType\[\d+\]/(?:TypeIndex|SubTypeIndex))')
    for scope, (path, _, prefix, _) in _SCOPES.items()
}
_RULE = 'pcb-xml-reference-classification-key'
_INLINE_SYMBOL_KEY = 'pcb-xml-inline-component-classification-key'
_INLINE_PATTERN_KEY = 'pcb-xml-inline-pattern-classification-key'
_CACHED_CATEGORY_NAME = 'pcb-xml-cached-symbol-category-name'
_CATEGORY_LEVELS = (('Types', 'Type'), ('SubTypes', 'SubType'))
PCB_INDEPENDENT_LIBRARY_NOTICE = 'independent-library-definitions'
_PATTERN_CATALOGUE = '/Board[1]/CacheLib[1]/PatternCategories[1]'
_COMPONENT_CATALOGUE = '/Board[1]/CacheLib[1]/Categories[1]'
PCB_REFERENCE_UNUSED_PATTERN_CATALOGUE = 'pcb-xml-reference-unused-pattern-catalogue'
PCB_REFERENCE_REBUILT_PATTERN_CATALOGUE = 'pcb-xml-reference-rebuilt-pattern-catalogue'
_PCB_REFERENCE_BLANK_VIA_CATEGORY = 'pcb-xml-reference-blank-via-category'
_PCB_REFERENCE_BLANK_STANDALONE_CATEGORY = 'pcb-xml-reference-blank-standalone-category'
_STANDALONE_CATEGORY_TYPES = {15: 'MtHole', 16: 'Via'}


def pcb_dip_empty_cache(document, absent, present):
    """Verify the mandatory binary directory contains only empty tables."""
    root = '/Board[1]/CacheLib[1]'
    tables = ('Categories', 'Slots', 'Subfolders')
    markers = {root+'/@record': ('record', '', 'CacheLibrary')}
    markers.update({f'{root}/{kind}[1]/@record': ('record', '', kind) for kind in tables})
    if not hasattr(document, 'one') or any(path in absent or present.get(path) != fact for path, fact in markers.items()):
        return {}
    cache = document.one(root)
    if cache.child_count() != len(tables) or any(cache.child(kind).child_count() for kind in tables):
        return {}
    return dict.fromkeys(markers, PCB_DIP_EMPTY_CACHE)


def pcb_xml_empty_catalogues(document, absent, present):
    """Compare an empty PCB XML catalogue with its absent binary or ASC form."""
    rules = {}
    for kind in ('Categories', 'PatternCategories'):
        path = f'/Board[1]/CacheLib[1]/{kind}[1]'
        record = path+'/@record'
        if record in absent or present.get(record) != ('record', '', 'Categories'):
            continue
        if not document.one(path).child_count():
            rules[record] = 'pcb-xml-empty-catalogue'
    return rules


def _owner_identity(owner, scope):
    if scope == 'placed':
        placement = owner.parent
        return placement.get('RefDes'), placement.get('Name'), owner.get('Name')
    definition = owner.parent
    primary = definition.parent.child('Definition')
    if not definition.child_count('Part') or not primary.child_count('Part'):
        return ()
    part = definition.child('Part')
    return (primary.child('Part').get('Name'), owner.get('Name'),
            *(part.get(field) for field in ('Name', 'PartName', 'PartType', 'Type', 'RefDes')))


def _placement_classification_owner(pattern):
    placement = pattern.parent
    return (placement.get('RefDes'), placement.get('Name'), placement.get('HiddenId'), pattern.get('Type'))


def _owners(document, scope, *, unique=True):
    records = _SCOPES[scope][1]
    if unique:
        return unique_owners(document, records, lambda row: _owner_identity(row, scope))
    return {row.path: (row, _owner_identity(row, scope)) for row in document.select(records)}


def pcb_xml_inline_catalogues(source, generated, left, right):
    """Verify newly declared classifications against the matching owners' inline selections."""
    rules = {}
    for table, prefix, scopes, rule in (
            (_PATTERN_CATALOGUE, 'Pattern', ('placed', 'cached'), 'pcb-xml-inline-pattern-catalogue'),
            (_COMPONENT_CATALOGUE, 'Component', ('symbol',), 'pcb-xml-inline-component-catalogue')):
        first = table+'/Category[1]/@record'
        if first in left or right.get(first) != ('record', '', 'CatalogCategory') or source.select(table+'/Category'):
            continue
        owners = (pair for scope in scopes for pair in matching_owners(_owners(source, scope), _owners(generated, scope)))
        rules.update(inline_catalogue_changes(generated.one(table), owners, prefix, left, right, rule))
    return rules


def _classification_key_changes(left, right):
    candidates = defaultdict(lambda: defaultdict(set))
    for path in left:
        if (not path.endswith(('CategoryIndex', 'TypeIndex')) or path not in right or left[path] == right[path]
                or not left[path][:2] == right[path][:2] == ('integer', '')):
            continue
        for scope, matcher in _SELECTORS.items():
            if match := matcher.fullmatch(path):
                candidates[scope][match['owner']].add(path)
                break
    return candidates


def _written_classification_owner(scope, old, saved, slots, placements, templates):
    if scope == 'placed':
        placement = saved.parent
        if (placement.ordinal >= len(placements) or placement.get('HiddenId') != old.parent.get('HiddenId')
                or placement.get('BottomSide') != old.parent.get('BottomSide')):
            return None
        written = placements[placement.ordinal]
        if (_xml_key(written, 'Id') != placement.ordinal or written.scalar('RefDes') != placement['RefDes']
                or written.scalar('UpdateId', -1) != placement.get('HiddenId', -1)
                or (_xml_key(written, 'Side') == 'Bottom') != placement['BottomSide']):
            return None
        template = templates.get(_xml_key(written, 'PatternStyle'))
    else:
        slot, variant = saved.parent.parent.ordinal, saved.parent.ordinal
        if slot >= len(slots) or variant >= len(slots[slot]):
            return None
        written = slots[slot][variant]
        if scope == 'symbol':
            return written if all(old.get(field) == saved.get(field) for field in PCB_CACHE_PART_IDENTITY) else None
        selector = written.child('Pattern')
        template = templates.get(_xml_key(selector, 'Style')) if selector is not None else None
    if template is None or old['Type'] != saved['Type']:
        return None
    name = template.scalar('Name', '')
    return template if ('' if name == () else name) == saved['Name'] else None


def _verified_inline_keys(old, saved, written, prefix, catalogue, fields, rule):
    first, last = (classification_selection(row, prefix) for row in (old, saved))
    wire = wire_classification_selection(written) if written is not None else None
    if wire is None or not resolves_selection(last, catalogue):
        return {}
    previous, current, printed = map(classification_fields, (first, last, wire))
    if (tuple((field, name) for field, _, name in previous) != tuple((field, name) for field, _, name in current)
            or tuple((key, name) for _, key, name in printed) != tuple((key, name) for _, key, name in current)
            or any((name and (type(key) is not int or key < 0)) or (not name and key not in (-1, None))
                   for _, key, name in previous)):
        return {}
    return {path: rule for path, _, name in current if name and path in fields}


def pcb_xml_inline_classification_keys(source, generated, left, right, load_wire):
    """Verify regenerated keys against the named selections and written catalogue."""
    candidates = _classification_key_changes(left, right)
    if not candidates:
        return {}
    wire = load_wire()
    slots = (written_pcb_cache_slots((source.one('/Board'), generated.one('/Board')),
                                     wire.select('/Source/Library/Components/Component'))
             if 'symbol' in candidates or 'cached' in candidates else ())
    placements = wire.select('/Source/Board/Components/Component') if 'placed' in candidates else ()
    library = '/Source/Library/Library'
    templates = (_xml_unique_keys(wire, library+'/Patterns/Pattern', 'PatternStyle')
                 if 'placed' in candidates or 'cached' in candidates else {})
    rules = {}
    for scopes, prefix, model_table, wire_table, key, rule in (
            (('symbol',), 'Component', _COMPONENT_CATALOGUE, '/Source/Library/Categories', 'Index', _INLINE_SYMBOL_KEY),
            (('placed', 'cached'), 'Pattern', _PATTERN_CATALOGUE, library+'/Categories', 'Number', _INLINE_PATTERN_KEY)):
        scopes = tuple(scope for scope in scopes if scope in candidates)
        if not scopes or source.select(model_table+'/Category'):
            continue
        rows = generated.select(model_table+'/Category')
        declarations = _declared_categories(rows)
        tables = wire.select(wire_table)
        if (not declarations or len(tables) != 1 or wire_catalogue_declarations(
                tables[0], 'Category', _CATEGORY_LEVELS, key_name=key) != declarations):
            continue
        catalogue = catalogue_declarations(rows)
        for scope in scopes:
            # The written slot and variant also identify cached footprints with repeated names.
            earlier, reopened = (_owners(doc, scope, unique=scope != 'cached') for doc in (source, generated))
            for path in candidates[scope].keys() & earlier.keys() & reopened.keys():
                old, old_identity = earlier[path]
                saved, saved_identity = reopened[path]
                if old_identity and old_identity == saved_identity:
                    saved_owner = _written_classification_owner(scope, old, saved, slots, placements, templates)
                    rules.update(_verified_inline_keys(old, saved, saved_owner, prefix, catalogue, candidates[scope][path], rule))
    return rules


def _named_pattern_selections(document, *, unassigned=()):
    selections = {}
    for scope in ('placed', 'cached'):
        for footprint in document.select(_SCOPES[scope][1]):
            if footprint.path in unassigned:
                continue
            (_, index, name), children = classification_selection(footprint, 'Pattern')
            if not name and index in (-1, None) and not children:
                continue
            owner = _owner_identity(footprint, scope)
            if not owner or not name:
                return None
            types = []
            for (_, type_key, type_name), (_, subtype_key, subtype_name) in children:
                if not type_name or (not subtype_name and subtype_key not in (-1, None)):
                    return None
                types.append((type_key, type_name, subtype_key, subtype_name))
            selections[footprint.path] = (owner, footprint.get('Type'), index, name, tuple(types))
    return selections


def omitted_pcb_pattern_catalogue(before, after, left, right, owners):
    """Account for reported table loss when all named selections survive."""
    table = _PATTERN_CATALOGUE
    if (table not in owners or not hasattr(before, 'select') or not hasattr(after, 'select')
            or left.get(table+'/@record') != ('record', '', 'Categories')
            or left.get(table+'/Category[1]/@record') != ('record', '', 'CatalogCategory')):
        return {}
    prefix = table+'/'
    if any(path.startswith(prefix) for path in right):
        return {}
    retained = _retained_unnamed_patterns((before, after))
    selections = _named_pattern_selections(before, unassigned=retained)
    if selections is None or selections != _named_pattern_selections(after, unassigned=retained):
        return {}
    return {path: 'pcb-omitted-independent-pattern-catalogue' for path in left if path.startswith(prefix)}


def _declared_categories(rows, levels=('Type', 'Subtype')):
    keys, names = (Counter(row[field] for row in rows) for field in ('Index', 'Name'))
    if any(key < 0 or count != 1 for key, count in keys.items()) or any(not name or count != 1 for name, count in names.items()):
        return None
    entries = []
    for row in rows:
        children = _declared_categories(row.children(levels[0]), levels[1:]) if levels else ()
        if children is None:
            return None
        entries.append((row['Index'], row['Name'], children))
    return tuple(entries)


def _declared_pattern_names(declarations, parents=()):
    for _, name, children in declarations:
        trail = (*parents, name)
        yield trail
        yield from _declared_pattern_names(children, trail)


def _pattern_catalogue_fields(table):
    members = table.select('Category') + table.select('Category/Type') + table.select('Category/Type/Subtype')
    return {table.path+'/@record', *(row.path+'/'+field for row in members for field in ('@record', 'Index', 'Name'))}


def _wire_component_catalogue(wire):
    tables = wire.select('/Source/Library/Categories')
    return wire_catalogue_declarations(tables[0], 'Category', _CATEGORY_LEVELS, key_name='Index') if len(tables) == 1 else None


def _wire_symbol_category(part):
    rows = part.children('Category')
    if len(rows) != 1 or xml.syntax_role(rows[0]) != 'element':
        return None
    category, = rows
    index = _xml_attribute(category, 'Index')
    if index is None or type(index.values[0]) is not int or index.values[0] < 0:
        return None
    names = category.children('Name')
    if len(names) > 1 or len(category.items) != 1+len(names):
        return None
    name = names[0] if names else None
    if name is not None and (xml.syntax_role(name) != 'element' or len(name.items) != 1
                             or len(name.arguments) != 1 or not isinstance(name.values[0], str)):
        return None
    return category, index.values[0], name


def pcb_xml_cached_symbol_category_names(source, generated, left, right, load_wire):
    """Verify a resolved label against the same declared cache selector."""
    suffix = '/Component_CategoryName'
    candidates = {path.removesuffix(suffix) for path, fact in left.items()
                  if path.endswith(suffix) and fact == ('text', '', '')
                  and right.get(path, fact) != fact and re.fullmatch(_PCB_CACHE_PART, path.removesuffix(suffix))}
    if not candidates or not all(hasattr(doc, 'select') for doc in (source, generated)):
        return {}
    tables = [_declared_categories(doc.select(_COMPONENT_CATALOGUE+'/Category')) for doc in (source, generated)]
    if not tables[0] or tables[0] != tables[1]:
        return {}
    wire = load_wire()
    if _wire_component_catalogue(wire) != tables[0]:
        return {}
    slots = written_pcb_cache_slots((source.one('/Board'), generated.one('/Board')),
                                    wire.select('/Source/Library/Components/Component'))
    names = {key: name for key, name, _ in tables[0]}
    scope = _SCOPES['symbol'][1]
    old, new = [{row.path: row for row in doc.select(scope)} for doc in (source, generated)]
    rules = {}
    for path in candidates & old.keys() & new.keys():
        first, last = old[path], new[path]
        (_, key, old_name), earlier = classification_selection(first, 'Component')
        (_, index, name), saved = classification_selection(last, 'Component')
        if old_name or earlier or saved or key != index or names.get(key) != name or not name:
            continue
        part = _written_classification_owner('symbol', first, last, slots, (), {})
        category = _wire_symbol_category(part) if part is not None else None
        if category and category[1] == key and (category[2] is None or category[2].values == (name,)):
            rules[path+suffix] = _CACHED_CATEGORY_NAME
    return rules


def pcb_xml_serialized_cached_symbol_category_names(before, after):
    """Account for an inline name already supplied by the same XML catalogue."""
    tables = [_wire_component_catalogue(wire) for wire in (before, after)]
    if not tables[0] or tables[0] != tables[1]:
        return {}
    names = {key: name for key, name, _ in tables[0]}
    if (len(names) != len(tables[0]) or len(set(names.values())) != len(names)
            or any(key < 0 or not name for key, name in names.items())):
        return {}
    roster = [wire.select('/Source/Library/Components/Component') for wire in (before, after)]
    if len(roster[0]) != len(roster[1]):
        return {}
    rules = {}
    for a, b in zip(*roster, strict=True):
        if any(_xml_key(a, field) != _xml_key(b, field) for field in ('Id', 'ComponentStyle')):
            continue
        parts = a.children('Part'), b.children('Part')
        identity = [tuple((part.scalar('Name', '') or '', part.scalar('PartName', '') or '',
                           *(_xml_key(part, field) for field in ('RefDes', 'PartType', 'Type'))) for part in side)
                    for side in parts]
        if identity[0] != identity[1]:
            continue
        for old, new in zip(*parts, strict=True):
            if not old.scalar('Name', ''):
                continue
            previous, written = _wire_symbol_category(old), _wire_symbol_category(new)
            if previous is None or written is None or previous[1] != written[1]:
                continue
            old_name, new_name = previous[2], written[2]
            if (old_name is None) == (new_name is None):
                continue
            present = old_name if old_name is not None else new_name
            if present.values == (names.get(previous[1]),):
                rules.update(_xml_subtree_rules(present, _CACHED_CATEGORY_NAME))
                rules[previous[0].path+'/@content'] = _CACHED_CATEGORY_NAME
    return rules


def pcb_blank_standalone_category_evidence(source, reference, generated, right):
    """Find blank category slots on the same standalone placements."""
    documents = source, reference, generated
    if any(not hasattr(doc, 'select') for doc in documents):
        return None
    original, earlier, written = (doc.select(_COMPONENT_CATALOGUE+'/Category') for doc in documents)
    if any(row['Index'] == 0 for row in original):
        return None
    catalogue = None
    if any(row['Index'] == 0 for row in (*earlier, *written)):
        # Older XML rebuilds a symbol catalogue independently of mounting holes.
        catalogue = _declared_categories(earlier)
        if not catalogue or catalogue != _declared_categories(written):
            return None
    suffix = '/Component_CategoryIndex'
    evidence = {}
    for path, fact in right.items():
        if (fact != ('integer', '', 0) or not path.startswith('/Board[1]/Components[1]/Component[')
                or path.count('/') != 4 or not path.endswith(suffix)):
            continue
        owner = path.removesuffix(suffix)
        placements = [doc.select(owner) for doc in documents]
        if any(len(side) != 1 for side in placements):
            continue
        a, b, c = (side[0] for side in placements)
        if not a['RefDes'] or any(len({row.get(key) for row in (a, b, c)}) != 1
                                  for key in ('RefDes', 'Name', 'HiddenId', 'BottomSide', 'Enabled')):
            continue
        kinds = [row.one('Pattern')['Type'] for row in (a, b, c)]
        kind = _STANDALONE_CATEGORY_TYPES.get(kinds[0])
        if len(set(kinds)) != 1 or kind is None or (catalogue is not None and kind != 'MtHole'):
            continue
        selections = [classification_selection(row, 'Component') for row in (a, b, c)]
        if (any(types for _, types in selections)
                or [fields[1:] for fields, _ in selections] != [(0, ''), (None, None), (0, '')]):
            continue
        if kind == 'Via':
            vias = [row.target('Via') for row in (a, b, c)]
            if None in vias or len({(style.path, style['Name']) for style in vias}) != 1:
                continue
        evidence[owner] = a['RefDes'], a['Name'], kind
    return (evidence, catalogue) if evidence else None


def reference_pcb_blank_standalone_categories(before, after, left, right, _input_delta, *, evidence):
    """Compare a blank key zero and an omitted category on the same standalone object."""
    owners, catalogue = evidence
    if catalogue is not None and any(_wire_component_catalogue(tree) != catalogue for tree in (before, after)):
        return {}, {}
    modeled, serialized = {}, {}
    rule = _PCB_REFERENCE_BLANK_STANDALONE_CATEGORY

    def fields(node, omit=None):
        return tuple((xml.syntax_role(row), row.kind) for row in node.children() if row != omit)

    for owner, (refdes, name, kind) in owners.items():
        first, last = (tree.select('/Source[1]'+owner) for tree in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        old, new = first[0], last[0]
        if (any((row.scalar('RefDes'), row.scalar('Name'), _xml_key(row, 'Type')) != (refdes, name, kind)
                for row in (old, new)) or _xml_key(old, 'Id') is None
                or any(_xml_key(old, key) != _xml_key(new, key) for key in ('Id', 'UpdateId', 'ViaStyle'))):
            continue
        categories = new.children('Category')
        if old.children('Category') or len(categories) != 1:
            continue
        category, = categories
        if (xml.syntax_role(category) != 'element' or len(category.items) != 1
                or type(key := _xml_key(category, 'Index')) is not int or key != 0):
            continue
        paths = {owner+'/Component_CategoryIndex': ('integer', '', 0), owner+'/Component_CategoryName': ('text', '', '')}
        if any(path in left or right.get(path) != value for path, value in paths.items()):
            continue
        modeled.update(dict.fromkeys(paths, rule))
        serialized.update(_xml_subtree_rules(category, rule))
        if fields(old) == fields(new, omit=category):
            serialized[new.path+'/@content'] = rule
    return modeled, serialized


def _blank_via_categories(documents, saved_declarations):
    """Match the omitted classification of the same placed, styled via."""
    if any(key == 0 for key, _, _ in saved_declarations):
        return set()
    original, reference, generated = (_owners(doc, 'placed') for doc in documents)
    unassigned = set()
    for path in original.keys() & reference.keys() & generated.keys():
        footprints, identities = zip(original[path], reference[path], generated[path], strict=True)
        if not identities[0] == identities[1] == identities[2] or any(row.get('Type') != 16 for row in footprints):
            continue
        categories = [classification_selection(row, 'Pattern') for row in footprints]
        if (any(types for _, types in categories)
                or [fields[1:] for fields, _ in categories] != [(0, ''), (None, None), (0, '')]):
            continue
        styles = [row.parent.target('Via') for row in footprints]
        if None not in styles and len({(style.path, style.get('Name')) for style in styles}) == 1:
            unassigned.add(path)
    return unassigned


def _retained_unnamed_patterns(documents):
    """Find unchanged numeric keys with no name or dependent selections."""
    retained = set()
    for scope in ('placed', 'cached'):
        owners = ([unique_owners(doc, _SCOPES[scope][1], _placement_classification_owner) for doc in documents]
                  if scope == 'placed' else [_owners(doc, scope) for doc in documents])
        source, *comparisons = owners
        for path in set(source).intersection(*comparisons):
            patterns, identities = zip(*(table[path] for table in owners), strict=True)
            if len(set(identities)) != 1 or len({row.get('Type') for row in patterns}) != 1:
                continue
            selections = [classification_selection(row, 'Pattern') for row in patterns]
            (_, key, name), children = selections[0]
            if (not name and type(key) is int and key >= 0 and not children
                    and all(fields[1:] == (key, name) and not rows for fields, rows in selections[1:])):
                retained.add(path)
    return retained


def _unclassified_cached_placeholders(documents, saved_declarations):
    """Keep an unresolved placeholder key separate from the named catalogue."""
    declared = {key for key, _, _ in saved_declarations}
    owners = [_owners(doc, 'cached') for doc in documents]
    source, reference, generated = owners
    placeholders = set()
    for path in source.keys() & reference.keys() & generated.keys():
        patterns, identities = zip(*(table[path] for table in owners), strict=True)
        if (len(set(identities)) != 1
                or any(row.get('Name') or row.get('Type') != patterns[0].get('Type')
                       or any(row.select(field) for field in ('Pads/Pad', 'Shapes/Shape', 'Holes/Hole', 'Dimensions/Dimension'))
                       for row in patterns)):
            continue
        selections = [classification_selection(row, 'Pattern') for row in patterns]
        (_, key, name), children = selections[0]
        if (type(key) is int and key >= 0 and key not in declared and not name and not children
                and selections[1][0][1:] == (-1, '') and not selections[1][1]
                and selections[2] == selections[0]):
            placeholders.add(path)
    return placeholders


def _implicit_reference_via_omissions(footprints, missing):
    """Isolate absent legacy via classifications from their generated catalogue."""
    if not missing:
        return {}
    owners = [{_owner_identity(row, 'placed'): row for row in rows} for rows in footprints]
    omitted = {}
    for identity in missing:
        original, reference, generated = (table[identity] for table in owners)
        if (not identity[0] or any(row['Type'] != 16 or len(row.select('Pads/Pad')) != 1
                                  for row in (original, reference, generated))):
            return None
        components = [row.parent for row in (original, reference, generated)]
        styles = [part.target('Via') for part in components]
        pads = [row.one('Pads/Pad') for row in (original, reference, generated)]
        before, children = classification_selection(reference, 'Pattern')
        if (before[1:] != (None, None) or children or None in styles
                or len({(style.path, style['Name']) for style in styles}) != 1
                or len({part.get('HiddenId') for part in components}) != 1
                or len({(pad['NetNumber'], getattr(pad.get('Net'), 'path', None)) for pad in pads}) != 1):
            return None
        omitted[reference.parent.path] = identity[0], classification_fields(classification_selection(generated, 'Pattern'))
    return omitted


def reference_pcb_pattern_catalogue(source, reference, generated, left, right):
    """Prove that a DIP's existing selections fully determine the generated XML catalogue."""
    documents = source, reference, generated
    if any(not hasattr(doc, 'select') for doc in documents):
        return None
    if source.select(_PATTERN_CATALOGUE+'/Category') or any(doc.select(_CACHE+'Patterns/Pattern') for doc in documents):
        return None
    old_tables, new_tables = (doc.select(_PATTERN_CATALOGUE) for doc in (reference, generated))
    if len(old_tables) != 1 or len(new_tables) > 1:
        return None
    old = old_tables[0]
    new = new_tables[0] if new_tables else None
    earlier = _declared_categories(old.children('Category'))
    saved = _declared_categories(new.children('Category')) if new is not None else ()
    if not earlier or saved is None:
        return None
    unassigned = _blank_via_categories(documents, saved)
    retained = _retained_unnamed_patterns(documents)
    ignored = unassigned | retained
    selections = [_named_pattern_selections(doc, unassigned=ignored) for doc in documents]
    if any(side is None for side in selections):
        placeholders = _unclassified_cached_placeholders(documents, saved)
        if not placeholders:
            return None
        selections = [_named_pattern_selections(doc, unassigned=ignored | placeholders) for doc in documents]
        if any(side is None for side in selections) or not any(selections):
            return None

    assigned = set()
    implicit_vias = {}
    catalogues = [catalogue_declarations(table.children('Category')) if table is not None else {}
                  for table in (old, new)]
    for scope in ('placed', 'cached'):
        footprints = [[row for row in doc.select(_SCOPES[scope][1]) if row.path not in retained] for doc in documents]
        rosters = [Counter(_owner_identity(row, scope) for row in side) for side in footprints]
        if scope == 'placed' and not any(selections) and not rosters[0] == rosters[1] == rosters[2]:
            # With no selected names or keys, a footprint name cannot bind
            # the table. Match the same uniquely identified placements.
            rosters = [Counter(_placement_classification_owner(row) for row in side) for side in footprints]
            if any(not key[0] or count != 1 for key, count in rosters[0].items()):
                return None
        if () in rosters[0] or not rosters[0] == rosters[1] == rosters[2]:
            return None
        signatures = []
        for rows, selected, catalogue in zip(footprints, selections, (None, *catalogues), strict=True):
            by_owner = {}
            for row in rows:
                if row.path not in selected:
                    continue
                owner, shape, _, category, types = selected[row.path]
                if rosters[0][owner] != 1:
                    return None
                if catalogue is not None and not resolves_selection(classification_selection(row, 'Pattern'), catalogue):
                    return None
                by_owner[owner] = shape, category, tuple((kind, subtype) for _, kind, _, subtype in types)
            signatures.append(by_owner)
        authored, canonical, reopened = signatures
        if authored != reopened or any(authored.get(owner) != signature for owner, signature in canonical.items()):
            return None
        missing = authored.keys() - canonical.keys()
        if missing:
            if scope != 'placed' or (implicit_vias := _implicit_reference_via_omissions(footprints, missing)) is None:
                return None
        for _, category, types in authored.values():
            assigned.add((category,))
            assigned.update((category, kind) for kind, _ in types)
            assigned.update((category, kind, subtype) for kind, subtype in types if subtype)

    if assigned != set(_declared_pattern_names(saved)):
        return None
    rule = PCB_REFERENCE_REBUILT_PATTERN_CATALOGUE if assigned else PCB_REFERENCE_UNUSED_PATTERN_CATALOGUE
    paths = _pattern_catalogue_fields(old)
    if assigned:
        paths.update(_pattern_catalogue_fields(new))
    modeled = {path: rule for path in paths if left.get(path) != right.get(path)}
    for path in unassigned:
        for field, fact in (('Pattern_CategoryName', ('text', '', '')),
                            ('Pattern_CategoryIndex', ('integer', '', 0))):
            address = path+'/'+field
            if address not in left and right.get(address) == fact:
                modeled[address] = _PCB_REFERENCE_BLANK_VIA_CATEGORY
    return earlier, saved, rule, modeled, implicit_vias


def _wire_implicit_via_omissions(before, after, omitted):
    if not omitted:
        return True
    templates = _xml_unique_keys(after, '/Source/Library/Library/Patterns/Pattern', 'PatternStyle')
    for owner, (label, selection) in omitted.items():
        old, new = (tree.select('/Source[1]'+owner) for tree in (before, after))
        if len(old) != 1 or len(new) != 1:
            return False
        first, last = old[0], new[0]
        if (any(row.scalar('RefDes') != label or _xml_key(row, 'Type') != 'Via' for row in (first, last))
                or _xml_key(first, 'PatternStyle') not in (None, '')
                or _xml_key(first, 'ViaStyle') is None
                or any(_xml_key(first, field) != _xml_key(last, field) for field in ('Id', 'UpdateId', 'ViaStyle'))):
            return False
        template = templates.get(_xml_key(last, 'PatternStyle'))
        printed = wire_classification_selection(template) if template is not None else None
        if printed is None or tuple(item[1:] for item in classification_fields(printed)) != tuple(item[1:] for item in selection):
            return False
    return True


def reference_pcb_pattern_catalogue_wire(before, after, earlier, saved, implicit_vias):
    """Match the model proof to the complete ordered declarations in the supplied XML."""
    if not _wire_implicit_via_omissions(before, after, implicit_vias):
        return None
    libraries = [tree.select('/Source/Library/Library') for tree in (before, after)]
    if any(len(side) != 1 for side in libraries):
        return None
    first, last = (side[0] for side in libraries)
    old, new = (node.children('Categories') for node in (first, last))
    if len(old) != 1 or len(new) > 1 or (saved and not new):
        return None

    for table, definitions in ((old, earlier), (new, saved)):
        if table and (xml.syntax_role(table[0]) != 'element' or wire_catalogue_declarations(
                table[0], 'Category', _CATEGORY_LEVELS, key_name='Number') != definitions):
            return None
    parent_order = not new and not first.arguments and not last.arguments and tuple(
        row.kind for row in first.children() if xml.syntax_role(row) == 'element' and row != old[0]
    ) == tuple(row.kind for row in last.children() if xml.syntax_role(row) == 'element')
    return old+new, first.path+'/@content' if parent_order else None


def reference_pcb_pattern_selector_keys(pairs, earlier, saved):
    """Compare only raw selector numbers on the same bound footprint."""
    def keyed(rows):
        return {key: (name, keyed(children)) for key, name, children in rows}

    tables = keyed(earlier), keyed(saved)
    rules = {}
    for before, after in pairs:
        name = before.scalar('Name')
        if not name or name != after.scalar('Name'):
            continue
        selections = wire_classification_selection(before), wire_classification_selection(after)
        if not all(selection is not None and resolves_selection(selection, catalogue)
                   for selection, catalogue in zip(selections, tables, strict=True)):
            continue
        old, new = map(classification_fields, selections)
        if tuple(item[2] for item in old) != tuple(item[2] for item in new):
            continue
        rules.update((_xml_wire_pair(old_path, new_path), _RULE)
                     for (old_path, old_key, _), (new_path, new_key, _) in zip(old, new, strict=True)
                     if old_key != new_key)
    return rules


def reference_pcb_classification_keys(source, reference, generated, left, right):
    """Account for changed selectors with the same named trail from an inline source."""
    if source is None or any(not hasattr(doc, 'select') for doc in (source, reference, generated)):
        return {}
    candidates = _classification_key_changes(left, right)

    rules = {}
    for scope, owners in candidates.items():
        _, _, prefix, container = _SCOPES[scope]
        table = _CACHE+container+'/Category'
        if source.select(table):
            continue
        tables = [catalogue_declarations(doc.select(table)) for doc in (reference, generated)]
        indexes = [_owners(doc, scope) for doc in (source, reference, generated)]
        for path, fields in owners.items():
            bound = [index.get(path) for index in indexes]
            if any(row is None for row in bound) or len({key for _, key in bound}) != 1:
                continue
            selections = [classification_selection(row, prefix) for row, _ in bound]
            if not all(resolves_selection(selection, catalogue) for selection, catalogue in zip(selections[1:], tables)):
                continue
            flattened = list(map(classification_fields, selections))
            if len({tuple((field, name) for field, _, name in selection) for selection in flattened}) != 1:
                continue
            rules.update((field, _RULE) for (field, _, name) in flattened[0] if name and field in fields)
    return rules
