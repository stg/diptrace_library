"""Verify catalogue declarations rebuilt from the classifications in a project."""

from collections import Counter

from diptracelib.common import xml

from .acceptance import _xml_attribute


def unique_owners(document, scope, identity, *, variant=None):
    records = {row.path: (row, identity(row)) for row in document.select(scope)}
    counts = Counter(key for _, key in records.values())
    if variant is not None:
        records = {path: (row, (*key, *variant(row)) if counts[key] > 1 else key)
                   for path, (row, key) in records.items()}
        counts = Counter(key for _, key in records.values())
    return {path: (row, key) for path, (row, key) in records.items() if key and key[0] and counts[key] == 1}


def matching_owners(before, after):
    for path in before.keys() & after.keys():
        original, old_key = before[path]
        saved, new_key = after[path]
        if old_key == new_key:
            yield original, saved


def catalogue_declarations(rows, children=('Type', 'Subtype')):
    keys, names = (Counter(row[field] for row in rows) for field in ('Index', 'Name'))
    return {
        row['Index']: (row['Name'], catalogue_declarations(row.children(children[0]), children[1:]) if children else {})
        for row in rows if row['Index'] >= 0 and keys[row['Index']] == names[row['Name']] == 1
    }


def classification_selection(owner, prefix):
    def field(row, index, name):
        return row.path+'/'+index, row.get(index), row.get(name)

    category = field(owner, prefix+'_CategoryIndex', prefix+'_CategoryName')
    rows = owner.select(prefix+'_CategoryTypes/CategoryType')
    return category, [(field(row, 'TypeIndex', 'Type'), field(row, 'SubTypeIndex', 'SubType')) for row in rows]


def classification_fields(selection):
    category, rows = selection
    return (category, *(item for pair in rows for item in pair))


def _wire_selector(row, name, item_count):
    key = _xml_attribute(row, 'Index')
    if (key is None or type(key.values[0]) is not int or len(row.items) != item_count
            or xml.syntax_role(row) != 'element' or not isinstance(name, str) or not name):
        return None
    return key.path+'/@0', key.values[0], name


def wire_classification_selection(owner):
    """Read the ordered category, type and subtype selectors on an XML owner."""
    rows = owner.children('Category')
    if len(rows) != 1:
        return None
    category, = rows
    names = category.children('Name')
    types = category.children('CategoryTypes')
    if len(names) != 1 or len(types) > 1:
        return None
    name, = names
    if xml.syntax_role(name) != 'element' or len(name.items) != 1 or len(name.arguments) != 1:
        return None
    first = _wire_selector(category, name.values[0], 2+len(types))
    if first is None:
        return None
    if not types:
        return first, ()
    selections = types[0].children('CategoryType')
    if len(selections) != len(types[0].items):
        return None
    children = []
    for selection in selections:
        kinds = selection.children('Type')
        subtypes = selection.children('SubType')
        if len(kinds) != 1 or len(subtypes) > 1 or len(selection.items) != 1+len(subtypes):
            return None
        kind, = kinds
        if any(len(row.arguments) != 1 for row in kinds+subtypes):
            return None
        type_key = _wire_selector(kind, kind.values[0], 2)
        subtype_key = _wire_selector(subtypes[0], subtypes[0].values[0], 2) if subtypes else ('', -1, '')
        if type_key is None or subtype_key is None:
            return None
        children.append((type_key, subtype_key))
    return first, children


def wire_catalogue_declarations(container, member, levels, *, key_name):
    rows = container.children(member)
    if len(rows) != len(container.items) or any(xml.syntax_role(row) != 'element' for row in rows):
        return None
    entries = []
    for row in rows:
        key = _xml_attribute(row, key_name)
        names = row.children('Name')
        groups = row.children(levels[0][0]) if levels else ()
        if (key is None or type(key.values[0]) is not int or len(names) != 1
                or len(names[0].items) != 1 or len(names[0].arguments) != 1
                or not isinstance(names[0].values[0], str) or xml.syntax_role(names[0]) != 'element'
                or len(groups) > 1 or len(row.items) != 2+len(groups)):
            return None
        children = wire_catalogue_declarations(groups[0], levels[0][1], levels[1:], key_name=key_name) if groups else ()
        if children is None:
            return None
        entries.append((key.values[0], names[0].values[0], children))
    return tuple(entries)


def resolves_selection(selection, catalogue):
    (_, key, name), rows = selection
    category, types = catalogue.get(key, (None, {}))
    if not name or name != category:
        return False
    for (_, type_key, type_name), (_, subtype_key, subtype_name) in rows:
        declared_type, subtypes = types.get(type_key, (None, {}))
        if not type_name or declared_type != type_name:
            return False
        if subtype_key == -1 and not subtype_name:
            continue
        if not subtype_name or subtypes.get(subtype_key, (None, {}))[0] != subtype_name:
            return False
    return True


def _named_trails(selection):
    (_, _, category), types = selection
    yield (category,)
    for (_, _, kind), (_, _, subtype) in types:
        yield category, kind
        if subtype:
            yield category, kind, subtype


def _catalogue_trails(catalogue, parents=()):
    for name, children in catalogue.values():
        trail = (*parents, name)
        yield trail
        yield from _catalogue_trails(children, trail)


def inline_catalogue_changes(table, owners, prefix, left, right, rule):
    """Account for a table composed entirely of existing named assignments."""
    rows = table.children('Category')
    if not rows:
        return {}
    catalogue = catalogue_declarations(rows)
    declared = set(_catalogue_trails(catalogue))
    entries = [*rows, *table.select('Category/Type'), *table.select('Category/Type/Subtype')]
    if len(declared) != len(entries):
        return {}

    authored = set()
    for original, saved in owners:
        first, last = (classification_selection(row, prefix) for row in (original, saved))
        if not resolves_selection(last, catalogue):
            continue
        trails = tuple(_named_trails(last))
        if trails == tuple(_named_trails(first)):
            authored.update(trails)
    if not declared <= authored:
        return {}
    paths = {table.path+'/@record', *(row.path+'/'+field for row in entries for field in ('@record', 'Index', 'Name'))}
    return {path: rule for path in paths if path not in left and path in right}
