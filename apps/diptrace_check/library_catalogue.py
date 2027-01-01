"""Verify standalone library catalogue declarations and selectors."""

from collections import Counter, defaultdict
from io import BytesIO
from xml.etree import ElementTree as ET

from diptracelib import Record, UnresolvedReference

from .acceptance import _xml_attribute, _xml_contents, _xml_key, paired_standalone_xml_patterns
from .component_symbol_geometry import paired_elixml_parts


CATALOGUE_RESOLUTION_NOTICES = {
    'libxml': 'catalogue-selection-by-name',
    'elixml': 'library-catalogue-selection',
}
_RULE = 'standalone-xml-existing-catalogue-selection'
_CREATED_RULE = 'standalone-xml-created-catalogue-selection'
CATALOGUE_ORDER_NOTICE = 'standalone-xml-catalogue-order'
UNNAMED_CATALOGUE_RULE = 'standalone-xml-unnamed-catalogue-selection'
REOPENED_PATTERN_KEY_RULE = 'libxml-reopened-catalogue-selection-key'
EMPTY_CATALOGUE_ROW_RULE = 'standalone-xml-explicit-empty-catalogue-row'


def repeated_component_asc_classification(before, after):
    """Find exact secondary copies of the unchanged entry classification."""
    scope = '/Library/Components/Component'
    fields = ('CategoryName', 'CategoryIndex', 'CategoryTypes')
    earlier, saved = (tree.select(scope) for tree in (before, after))
    if len(earlier) != len(saved):
        return
    for old, new in zip(earlier, saved, strict=True):
        a, b = (entry.children('Part') for entry in (old, new))
        if len(a) < 2 or len(a) != len(b):
            continue
        if any((first.values, first.scalar('PartName')) != (last.values, last.scalar('PartName'))
               for first, last in zip(a, b, strict=True)):
            continue
        primary, written = (tuple(part.children(field) for field in fields) for part in (a[0], b[0]))
        if any(len(nodes) != 1 for nodes in (*primary, *written)):
            continue
        signature = tuple(_xml_contents(nodes[0]) for nodes in primary)
        if signature != tuple(_xml_contents(nodes[0]) for nodes in written):
            continue
        for first, last in zip(a[1:], b[1:], strict=True):
            copies, defaults = (tuple(part.children(field) for field in fields) for part in (first, last))
            if any(len(nodes) != 1 for nodes in (*copies, *defaults)):
                continue
            if (signature == tuple(_xml_contents(nodes[0]) for nodes in copies)
                    and all(nodes[0].values == (value,) and len(nodes[0].items) == 1
                            for nodes, value in zip(defaults, ('', -1, 0), strict=True))):
                yield from (nodes[0] for nodes in copies)


def _saved_classifications(data, family, positions, *, capture_catalogue=False):
    component = family == 'component'
    owner_path = ['Library', 'Components', 'Component'] if component else ['Library', 'Patterns', 'Pattern']
    symbol_path = owner_path + ['Part'] if component else owner_path
    found = {}
    path, stack = [], []
    ordinal = -1
    selected = None
    retained = None
    catalogue = None
    parts = 0
    for event, node in ET.iterparse(BytesIO(data), events=('start', 'end')):
        if event == 'start':
            path.append(node.tag)
            stack.append(node)
            if len(path) == 1 and (node.tag != 'Library' or node.get('Version') != '5.3.5.1'):
                return {}, None
            if capture_catalogue and path == ['Library', 'Categories']:
                if catalogue is not None:
                    return {}, None
                retained = node
            if path == owner_path:
                ordinal += 1
                selected = {} if ordinal in positions else None
                parts = 0
            if component and path == symbol_path:
                parts += 1
            if (selected is not None and (not component or parts == 1) and len(path) == len(symbol_path)+1
                    and node.tag in ('Name', 'Name_Unique', 'Category') and path[:-1] == symbol_path):
                retained = node
            continue

        if node is retained:
            if node.tag == 'Categories':
                catalogue = node
            else:
                if node.tag in selected:
                    return {}, None
                selected[node.tag] = node
            retained = None
        if path == owner_path and selected is not None:
            found[ordinal] = selected
            if len(found) == len(positions) and not capture_catalogue:
                return found, None
            selected = None
        stack.pop()
        path.pop()
        if stack and retained is None:
            stack[-1].remove(node)
    return found, catalogue


def _one_named(scope, kind, label):
    matches = [record for record in scope.children(kind) if record['Name'] == label]
    return matches[0] if len(matches) == 1 else None


def _component_part_index_rules(owner, old_key, new_key, left, right, rule):
    rules = {}
    for part in owner.select('Parts/Part'):
        path = part.path+'/Component_CategoryIndex'
        if left.get(path) == ('integer', '', old_key) and right.get(path) == ('integer', '', new_key):
            rules[path] = rule
    return rules


def _verified_target(original, reopened, scopes, wire, kind, fields, label, left, right, rules,
                     created=None, reordered=False):
    old_scope, new_scope = scopes
    if not label or wire is None or new_scope is None:
        return None, None
    name, index, relation = fields
    raw_key = wire.get('Index', '-1')
    if (reopened[name] != label or raw_key != str(original[index])
            or (wire.findtext('Name') if kind == 'Category' else wire.text) != label):
        return None, None

    first = _one_named(old_scope, kind, label) if old_scope is not None else None
    last = _one_named(new_scope, kind, label)
    if last is None:
        return None, None
    if first is None:
        if created is None or (old_scope is not None and any(row['Name'] == label for row in old_scope.children(kind))):
            return None, None
    elif not reordered and (first.path != last.path or first['Index'] != last['Index']):
        return None, None
    selected = reopened[relation]
    if not isinstance(selected, Record) or selected.path != last.path or reopened[index] != last['Index']:
        return None, None

    previous = original[relation]
    if isinstance(previous, UnresolvedReference):
        reference_path = original.path+'/'+relation
        old_key, new_key = original[index], reopened[index]
        selector = {'Name': ('text', '', label), 'Index': ('integer', '', old_key)}
        if (left.get(reference_path) != ('unresolved', '', selector)
                or right.get(reference_path) != ('reference', '', last.path)):
            return None, None
        rule = _CREATED_RULE if first is None else _RULE
        if old_key != new_key:
            key_path = original.path+'/'+index
            if (left.get(key_path), right.get(key_path)) != (('integer', '', old_key), ('integer', '', new_key)):
                return None, None
            rules[key_path] = rule
            if index == 'Component_CategoryIndex':
                rules.update(_component_part_index_rules(reopened, old_key, new_key, left, right, rule))
        rules[reference_path] = rule
        if first is None:
            created[last.path] = last
    else:
        if (first is None or not isinstance(previous, Record)
                or previous.path != first.path or original[index] != first['Index']):
            return None, None
        if reordered:
            path = original.path+'/'+relation
            old_key, new_key = first['Index'], last['Index']
            if first.path != last.path and (left.get(path), right.get(path)) == (
                    ('reference', '', first.path), ('reference', '', last.path)):
                rules[path] = CATALOGUE_ORDER_NOTICE
            path = original.path+'/'+index
            if old_key != new_key and (left.get(path), right.get(path)) == (
                    ('integer', '', old_key), ('integer', '', new_key)):
                rules[path] = CATALOGUE_ORDER_NOTICE
                if index == 'Component_CategoryIndex':
                    rules.update(_component_part_index_rules(reopened, old_key, new_key, left, right, CATALOGUE_ORDER_NOTICE))

    return first, last


_CATALOGUE_LEVELS = (('Category', 'Category', 'Types'), ('Type', 'Type', 'SubTypes'),
                     ('Subtype', 'SubType', None))


def catalogue_models_agree(changes, format):
    """Check the standalone catalogue, its owners and their selected definitions."""
    if changes is None or format not in CATALOGUE_RESOLUTION_NOTICES:
        return False
    owner = 'Component' if format == 'elixml' else 'Pattern'
    owner_table = f'/Library[1]/{owner}s[1]'
    catalogue = '/Library[1]/Categories[1]'
    fields = {'@record', '@order', 'Name', 'Name_Unique', 'Category',
              f'{owner}_CategoryIndex', f'{owner}_CategoryName', f'{owner}_CategoryTypes'}
    before, after = changes
    for path in before.keys() | after.keys():
        if before.get(path) == after.get(path):
            continue
        if path == catalogue or path.startswith(catalogue + '/') or path == owner_table:
            return False
        if path.startswith(owner_table + '/'):
            member, _, field = path[len(owner_table)+1:].partition('/')
            if member.startswith('@') or not field or field.split('/', 1)[0].split('[', 1)[0] in fields:
                return False
    return True


def _wire_catalogue_matches(scope, wire, key_name, level=0):
    kind, tag, nested = _CATALOGUE_LEVELS[level]
    definitions = scope.children(kind)
    if wire is None:
        return not definitions
    if wire.attrib or len(wire) != len(definitions):
        return False
    for saved, definition in zip(wire, definitions, strict=True):
        children = ['Name', nested] if nested else ['Name']
        if (saved.tag != tag or saved.attrib != {key_name: str(definition['Index'])}
                or saved.findtext('Name') != definition['Name'] or [node.tag for node in saved] != children):
            return False
        if saved[0].attrib or len(saved[0]):
            return False
        if nested and not _wire_catalogue_matches(definition, saved.find(nested), key_name, level+1):
            return False
    return True


def _catalogue_sort_key(name):
    label = name.lower().replace(' ', '')
    prefix = label.rstrip('0123456789')
    suffix = label[len(prefix):].lstrip('0')
    return prefix, len(suffix), suffix


def _normalized_catalogue_fields(before, after, wire, key_name, left, right, created):
    if not _wire_catalogue_matches(before, wire, key_name):
        return None
    generated_by_scope = defaultdict(list)
    for row in created.values():
        generated_by_scope[row.parent.path].append(row)

    def verified_scope(old, new, level):
        kind, _, _ = _CATALOGUE_LEVELS[level]
        existing = [] if old is None else old.children(kind)
        generated = generated_by_scope.get(new.path, ())
        actual = new.children(kind)
        names = [entry['Name'] for entry in existing]
        renumber = all(names) and len(set(names)) == len(names)
        choices = [(row, False) for row in existing] + [(row, True) for row in generated]
        if renumber:
            choices.sort(key=lambda pair: _catalogue_sort_key(pair[0]['Name']))
        if len(choices) != len(actual):
            return False
        for index, ((source, added), target) in enumerate(zip(choices, actual, strict=True)):
            if ((target['Name'], target['Index']) != (source['Name'], index if renumber else source['Index'])
                    or (added and source.path != target.path)):
                return False
            if level+1 < len(_CATALOGUE_LEVELS) and not verified_scope(None if added else source, target, level+1):
                return False
        return True

    if not verified_scope(before, after, 0):
        return None
    prefix = before.path+'/'
    rules = {path: CATALOGUE_ORDER_NOTICE for path in left.keys() | right.keys()
             if path.startswith(prefix) and left.get(path) != right.get(path)}
    for path in created:
        for field in ('@record', 'Name', 'Index'):
            fact = path+'/'+field
            if fact in rules and fact not in left:
                rules[fact] = _CREATED_RULE
    return rules


def _created_catalogue_fields(scope, wire, family, left, right, created):
    # Account for the entire catalogue delta. Any extra, reordered, removed
    # or edited declaration leaves the generated selections in review.
    prefix = scope.path+'/'
    if any(path.startswith(prefix) for path in left):
        return {}
    expected = {}
    scopes = defaultdict(list)
    for path, target in created.items():
        expected[path+'/@record'] = ('record', '', target.type)
        expected[path+'/Name'] = ('text', '', target['Name'])
        expected[path+'/Index'] = ('integer', '', target['Index'])
        scopes[target.parent.path, target.type.removeprefix('Catalog')].append(target)
    if (expected != {path: fact for path, fact in right.items() if path.startswith(prefix)}
            or not _wire_catalogue_matches(scope, wire, 'Index' if family == 'component' else 'Number')):
        return {}
    for (_, kind), generated in scopes.items():
        siblings = generated[0].parent.children(kind)
        declared = [row for row in siblings if row.path not in created]
        if [row.path for row in siblings] != [row.path for row in (*declared, *generated)]:
            return {}
        used = {row['Index'] for row in declared}
        index = 0
        for row in generated:
            while index in used:
                index += 1
            if row['Index'] != index:
                return {}
            index += 1
    return dict.fromkeys(expected, _CREATED_RULE)


def _wire_selector(node, index, label):
    return node is not None and node.attrib == {'Index': str(index)} and not len(node) and (node.text or '') == label


def _unnamed_selection(original, reopened, fields, table, wire, left, right):
    name, index, relation = fields
    key = original[index]
    expected_attributes = ({'Index': '-1'}, {}) if key == -1 else ({'Index': str(key)},)
    if (wire is None or wire.attrib not in expected_attributes
            or [child.tag for child in wire] not in ([], ['CategoryTypes'])
            or (wire.text or '').strip() or reopened[name] or reopened[index] != -1 or reopened[relation] is not None):
        return {}
    reference = original[relation]
    verified = {}
    if isinstance(reference, UnresolvedReference) and key >= 0:
        ref_path, key_path = (original.path+'/'+field for field in (relation, index))
        selector = {'Name': ('text', '', ''), 'Index': ('integer', '', key)}
        if (left.get(ref_path) != ('unresolved', '', selector) or right.get(ref_path) != ('null', '', None)
                or left.get(key_path) != ('integer', '', key) or right.get(key_path) != ('integer', '', -1)):
            return {}
        verified.update({ref_path: UNNAMED_CATALOGUE_RULE, key_path: UNNAMED_CATALOGUE_RULE})
        # Component parts expose their owner's category index as an alias.
        if index == 'Component_CategoryIndex':
            verified.update(_component_part_index_rules(reopened, key, -1, left, right, UNNAMED_CATALOGUE_RULE))
    elif reference is not None or key != -1:
        return {}

    original_rows = original.select(table)
    saved_rows = wire.find('CategoryTypes')
    if saved_rows is None:
        return verified if not original_rows else {}
    if (saved_rows.attrib or (saved_rows.text or '').strip() or len(saved_rows) != len(original_rows)
            or reopened.select(table)):
        return {}
    for row, saved in zip(original_rows, saved_rows, strict=True):
        subtype = row['SubType'] or row['SubTypeIndex'] >= 0
        if (saved.tag != 'CategoryType' or saved.attrib or (saved.text or '').strip()
                or [child.tag for child in saved] != (['Type', 'SubType'] if subtype else ['Type'])
                or not _wire_selector(saved[0], row['TypeIndex'], row['Type'])
                or subtype and not _wire_selector(saved[1], row['SubTypeIndex'], row['SubType'])):
            return {}
        for field in ('@record', 'Type', 'TypeIndex', 'TypeDefinition', 'SubType', 'SubTypeIndex', 'SubTypeDefinition'):
            path = row.path+'/'+field
            if path in left and path not in right:
                verified[path] = UNNAMED_CATALOGUE_RULE
    return verified


def projected_catalogue_selections(before, after, left, right, data, family, owners, reordered=()):
    """Account for verified name binding and unnamed omission, keeping their notices."""
    if not hasattr(before, 'select') or not hasattr(after, 'select') or not (owners or reordered):
        return {}
    prefix = 'Component' if family == 'component' else 'Pattern'
    collection = 'Components' if family == 'component' else 'Patterns'
    path_prefix = f'/Library[1]/{collection}[1]/{prefix}['
    collection_path = f'/Library/{collection}/{prefix}'
    if reordered:
        originals = before.select(collection_path)
    else:
        pending = {key[:key.index('/', len(path_prefix))] for key, fact in left.items()
                   if fact[0] == 'unresolved' and key.startswith(path_prefix)}
        originals = sorted((before.one(path) for path in pending.intersection(owners)), key=lambda row: row.ordinal)
    if not originals and not reordered:
        return {}
    categories = tuple(doc.select('/Library/Categories') for doc in (before, after))
    if any(len(rows) != 1 for rows in categories):
        return {}
    scopes = tuple(rows[0] for rows in categories)

    catalogue_prefix = scopes[1].path+'/'
    has_additions = bool(reordered) or any(path.startswith(catalogue_prefix) and path not in left for path in right)
    wire, declared = _saved_classifications(data, family, {owner.ordinal for owner in originals},
                                           capture_catalogue=has_additions)
    def owner_identity(owner):
        return owner['Name'], owner.get('Name_Unique', '') or ''

    identities = (tuple(Counter(map(owner_identity, doc.select(collection_path)))
                        for doc in (before, after)) if has_additions else ())
    rules = {}
    created = {}
    for original in originals:
        written = wire.get(original.ordinal, {})
        name, category = written.get('Name'), written.get('Category')
        targets = after.select(original.path)
        if len(targets) != 1 or name is None or original['Name'] != (name.text or '') or targets[0]['Name'] != (name.text or ''):
            continue
        reopened = targets[0]
        fields = (prefix+'_CategoryName', prefix+'_CategoryIndex', 'Category')
        table = prefix+'_CategoryTypes/CategoryType'
        if not original[fields[0]]:
            if original.path not in owners:
                continue
            if not name.text:
                unique = written.get('Name_Unique')
                if family != 'pattern' or (unique is not None and unique.text):
                    continue
                rosters = [tuple((row['Name'], row['Name_Unique']) for row in doc.select('/Library/Patterns/Pattern'))
                           for doc in (before, after)]
                identity = ('', '')
                if rosters[0] != rosters[1] or rosters[0].count(identity) != 1 or rosters[0][original.ordinal] != identity:
                    continue
            rules.update(_unnamed_selection(original, reopened, fields, table, category, left, right))
            continue
        if not name.text:
            continue
        identity = owner_identity(original)
        unique_name = written.get('Name_Unique')
        saved_identity = name.text, ((unique_name.text or '') if unique_name is not None else '')
        if reordered and (identity != owner_identity(reopened) or identity != saved_identity
                          or any(counts[identity] != 1 for counts in identities)):
            continue
        generated = created if (original.path in owners and has_additions and identity == owner_identity(reopened) == saved_identity
                                and all(counts[identity] == 1 for counts in identities)) else None
        categories = _verified_target(original, reopened, scopes, category, 'Category', fields, original[fields[0]],
                                      left, right, rules, generated, reordered)
        if categories[1] is None:
            continue
        first, last = (row.select(table) for row in (original, reopened))
        entries = category.findall('CategoryTypes/CategoryType')
        if len(first) != len(last) or len(first) != len(entries):
            continue
        for a, b, entry in zip(first, last, entries, strict=True):
            types = _verified_target(a, b, categories, entry.find('Type'), 'Type', ('Type', 'TypeIndex', 'TypeDefinition'),
                                     a['Type'], left, right, rules, generated, reordered)
            _verified_target(a, b, types, entry.find('SubType'), 'Subtype', ('SubType', 'SubTypeIndex', 'SubTypeDefinition'),
                             a['SubType'], left, right, rules, generated, reordered)
    if reordered:
        declarations = _normalized_catalogue_fields(*scopes, declared, 'Index' if family == 'component' else 'Number',
                                                    left, right, created)
        if declarations is None:
            return {path: rule for path, rule in rules.items() if rule == UNNAMED_CATALOGUE_RULE}
        rules.update(declarations)
        return rules
    if created:
        declarations = _created_catalogue_fields(scopes[0], declared, family, left, right, created)
        if not declarations:
            return {path: rule for path, rule in rules.items() if rule != _CREATED_RULE}
        rules.update(declarations)
    return rules


def _named_declarations(table, path):
    rows = [(row, row.scalar('Name'), _xml_key(row, 'Number')) for row in table.select(path)]
    names, keys = Counter(name for _, name, _ in rows), Counter(key for _, _, key in rows)
    return {(name, key): row for row, name, key in rows
            if name and type(key) is int and key >= 0 and names[name] == keys[key] == 1}


def explicit_empty_catalogue_rows(before, after, models, format):
    """Find empty catalogue declarations written with their implicit fields."""
    earlier, saved = (tree.select('/Library/Categories') for tree in (before, after))
    if len(earlier) != 1 or len(saved) != 1:
        return
    source, reopened = (model.one('/Library/Categories') for model in models)
    key_name = 'Index' if format == 'elixml' else 'Number'

    def visit(a, b, first, last, level):
        kind, tag, nested = _CATALOGUE_LEVELS[level]
        original, written = a.children(tag), b.children(tag)
        old, new = first.children(kind), last.children(kind)
        if (len(original) > len(old) or len(written) > len(new)
                or _xml_contents(a, omit_elements=(tag,)) != _xml_contents(b, omit_elements=(tag,))):
            return
        for index, (left, right, authored, returned) in enumerate(zip(original, written, old, new)):
            source_key = _xml_key(left, 'Number')
            if source_key is None:
                source_key = _xml_key(left, 'Index')
            if source_key is None:
                source_key = index
            identity = (left.scalar('Name') or '', source_key)
            if (identity != (right.scalar('Name') or '', _xml_key(right, key_name))
                    or any(identity != (row['Name'], row['Index']) for row in (authored, returned))):
                continue
            if nested is not None and left.child(nested) is not None and right.child(nested) is not None:
                yield from visit(left.child(nested), right.child(nested), authored, returned, level+1)
            if identity != ('', index) or _xml_contents(left) != (tag, (), ()):
                continue
            fields = ((key_name, (('number', '', index),)),)
            children = tuple((name, (), ()) for name in (('Name', nested) if nested is not None else ('Name',)))
            if (_xml_contents(right) == (tag, fields, children)
                    and (nested is None or all(not row.children(_CATALOGUE_LEVELS[level+1][0])
                                               for row in (authored, returned)))):
                yield left, right

    yield from visit(earlier[0], saved[0], source, reopened, 0)


def _ordered_xml_table(before, after, scope, key_name, selected_by_scope, level=0):
    kind, tag, nested = _CATALOGUE_LEVELS[level]
    expected = scope.children(kind)
    if after is None:
        return before is None and not expected
    former_table = ((after.kind, (), ()) if before is None else _xml_contents(before, omit_elements=(tag,)))
    if _xml_contents(after, omit_elements=(tag,)) != former_table:
        return False
    old = () if before is None else before.children(tag)
    new = after.children(tag)
    names = [row.scalar('Name') or '' for row in old]
    keys = [_xml_key(row, key_name) for row in old]
    if (any(not isinstance(name, str) for name in names) or any(type(key) is not int for key in keys)
            or len(keys) != len(set(keys))):
        return False
    renumber = all(names) and len(set(names)) == len(names)
    old_names = set(names)
    wanted = list(zip(names, old, strict=True))
    added = dict.fromkeys(name for name in selected_by_scope.get(scope.path, ()) if name and name not in old_names)
    wanted.extend((name, None) for name in added)
    if renumber:
        wanted.sort(key=lambda pair: _catalogue_sort_key(pair[0]))
        keys = range(len(wanted))
    else:
        used = set(keys)
        next_key = 0
        for _ in wanted[len(old):]:
            while next_key in used:
                next_key += 1
            keys.append(next_key)
            next_key += 1
    if len(wanted) != len(new) or len(new) != len(expected):
        return False
    # An ambiguous scope keeps its original order and keys. Its descendants
    # can still be checked independently for normalization.
    for (name, former), saved, definition, key in zip(wanted, new, expected, keys, strict=True):
        if (name != (saved.scalar('Name') or '') or name != definition['Name']
                or _xml_key(saved, key_name) != key or definition['Index'] != key):
            return False
        omitted = (nested,) if nested else ()
        if former is None:
            literal = saved.child('Name')
            if (literal is None or _xml_contents(literal) != ('Name', (), (('string', '', name),))
                    or _xml_contents(saved, omit=(key_name,), omit_elements=(*omitted, 'Name')) != (tag, (), ())):
                return False
        elif (_xml_contents(former, omit=(key_name,), omit_elements=omitted)
              != _xml_contents(saved, omit=(key_name,), omit_elements=omitted)):
            return False
        prior = former.child(nested) if nested and former is not None else None
        if nested and not _ordered_xml_table(prior, saved.child(nested), definition, key_name, selected_by_scope, level+1):
            return False
    return True


def _ordered_xml_selection(before, after, target, *, category=False):
    if before is None or after is None or not isinstance(target, Record):
        return False, None
    name = after.scalar('Name') if category else (after.values or (None,))[0]
    omitted = ('CategoryTypes',) if category else ()
    first, last = (_xml_attribute(row, 'Index') for row in (before, after))
    if (first is None or last is None or type(first.values[0]) is not int
            or (name, last.values[0]) != (target['Name'], target['Index'])
            or _xml_contents(before, omit=('Index',), omit_elements=omitted)
               != _xml_contents(after, omit=('Index',), omit_elements=omitted)):
        return False, None
    return True, last.path+'/@0' if first.values != last.values else None


def reopened_catalogue_order(before, after, reopened, format):
    """Prove structural catalogue changes and corresponding saved selector keys."""
    if any(tree.metadata.get('source_version') != '5.3.5.1' for tree in (before, after)):
        return None, {}
    earlier, later = (tree.select('/Library/Categories') for tree in (before, after))
    if len(earlier) > 1 or len(later) != 1:
        return None, {}
    first_table, last_table = (earlier[0] if earlier else None), later[0]
    if first_table is not None and _xml_contents(first_table) == _xml_contents(last_table):
        return None, {}
    component = format == 'elixml'
    key_name = 'Index' if component else 'Number'
    scope = reopened.one('/Library/Categories')
    pairs = paired_elixml_parts(before, after) if component else paired_standalone_xml_patterns(before, after, format)
    prefix = 'Component' if component else 'Pattern'
    rules, targets = {}, {}

    def selection(earlier, saved, target, *, category=False):
        valid, key = _ordered_xml_selection(earlier, saved, target, category=category)
        if valid:
            if key:
                siblings = target.parent.children(target.type.removeprefix('Catalog'))
                if sum(row['Name'] == target['Name'] for row in siblings) != 1:
                    return False
                rules[key] = CATALOGUE_ORDER_NOTICE
            targets[target.path] = target
        return valid

    for original, written in pairs:
        if original.path != written.path or (component and not written.path.endswith('/Part[1]')):
            continue
        path = written.path.removesuffix('/Part[1]') if component else written.path
        matched = reopened.select(path)
        if len(matched) != 1 or matched[0]['Name'] != written.scalar('Name'):
            continue
        owner = matched[0]
        a, b = (row.child('Category') for row in (original, written))
        if not selection(a, b, owner['Category'], category=True):
            continue
        first, last = (row.select('CategoryTypes/CategoryType') for row in (a, b))
        selected = owner.select(prefix+'_CategoryTypes/CategoryType')
        if len(first) != len(last) or len(last) != len(selected):
            continue
        for earlier, saved, definition in zip(first, last, selected, strict=True):
            if selection(earlier.child('Type'), saved.child('Type'), definition['TypeDefinition']):
                selection(earlier.child('SubType'), saved.child('SubType'), definition['SubTypeDefinition'])
    selected_by_scope = defaultdict(list)
    for row in targets.values():
        selected_by_scope[row.parent.path].append(row['Name'])
    if not _ordered_xml_table(first_table, last_table, scope, key_name, selected_by_scope):
        return None, {}
    return (first_table, last_table), rules


def reopened_pattern_selection_keys(before, after, reopened):
    """Verify a 5.3 pattern selector corrected within an unchanged catalogue."""
    if any(tree.metadata.get('source_version') != '5.3.5.1' for tree in (before, after)):
        return {}
    old_catalogue, new_catalogue = (tree.select('/Library/Categories') for tree in (before, after))
    if (len(old_catalogue) != 1 or len(new_catalogue) != 1
            or _xml_contents(old_catalogue[0]) != _xml_contents(new_catalogue[0])):
        return {}
    catalogue = reopened.one('/Library/Categories')
    declarations = {}
    owners = {pattern.path: pattern for pattern in reopened.select('/Library/Patterns/Pattern')}
    rules = {}

    def selection(earlier, saved, target, scope, table, path, *, category=False):
        valid, changed = _ordered_xml_selection(earlier, saved, target, category=category)
        if not valid or target.parent != scope or _xml_key(earlier, 'Index') < 0:
            return None
        key = table.path, path
        if key not in declarations:
            declarations[key] = _named_declarations(table, path)
        declaration = declarations[key].get((target['Name'], target['Index']))
        if declaration is not None and changed:
            rules[changed] = REOPENED_PATTERN_KEY_RULE
        return declaration

    for first, last in paired_standalone_xml_patterns(before, after, 'libxml'):
        owner = owners.get(last.path)
        if (owner is None or first.path != last.path or owner['Name'] != last.scalar('Name')
                or owner.get('Name_Unique', '') != last.scalar('Name_Unique', '')):
            continue
        a, b = (pattern.child('Category') for pattern in (first, last))
        selected = owner.get('Category')
        category = selection(a, b, selected, catalogue, new_catalogue[0], 'Category', category=True)
        if category is None:
            continue
        prior, written = (row.select('CategoryTypes/CategoryType') for row in (a, b))
        current = owner.select('Pattern_CategoryTypes/CategoryType')
        if not len(prior) == len(written) == len(current):
            continue
        for old, new, model in zip(prior, written, current, strict=True):
            choices = ('Type', 'SubType')
            if _xml_contents(old, omit_elements=choices) != _xml_contents(new, omit_elements=choices):
                continue
            old_types, new_types = (row.children('Type') for row in (old, new))
            if len(old_types) != 1 or len(new_types) != 1:
                continue
            target = model.get('TypeDefinition')
            kind = selection(old_types[0], new_types[0], target, selected, category, 'Types/Type')
            old_subtypes, new_subtypes = (row.children('SubType') for row in (old, new))
            if kind is not None and len(old_subtypes) == len(new_subtypes) == 1:
                selection(old_subtypes[0], new_subtypes[0], model.get('SubTypeDefinition'),
                          target, kind, 'SubTypes/SubType')
    return rules
