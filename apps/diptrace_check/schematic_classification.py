"""Verify catalogue declarations and selectors in schematic XML saves."""

from collections import defaultdict
import re

from .acceptance import (
    _DCHXML_CACHED_OWNER, _DCHXML_PLACEMENT_OWNER, _dchxml_cached_patterns, _dchxml_placed_patterns,
    _xml_attribute, _xml_contents, _xml_wire_pair,
)
from .project_catalogues import (
    _catalogue_trails, catalogue_declarations, classification_fields, classification_selection, inline_catalogue_changes,
    matching_owners, resolves_selection, unique_owners, wire_classification_selection,
)


NORMAL_SHEET_ID_NOTICE = 'normal-sheet-id'
FOOTPRINT_CLASSIFICATION_KEY = 'dchxml-footprint-classification-key'
PATTERN_CATALOGUE_KEYS = 'dchxml-pattern-catalogue-keys'
_PATTERN_CATALOGUE = '/Schematic/CacheLib/PatternCategories/Category'
_PATTERN_OWNERS = ('/Schematic/CacheLib/Slots/Slot/Definition/Pattern',
                   '/Schematic/CacheLib/ComponentStyles/Slot/Definition/Pattern',
                   '/Schematic/Components/Part/Pattern')
_FOOTPRINT_CLASSIFICATION = re.compile(
    rf'(?P<owner>{_DCHXML_PLACEMENT_OWNER}|{_DCHXML_CACHED_OWNER})/Pattern\[1\]/'
    r'(?:Pattern_CategoryIndex|Pattern_CategoryTypes\[1\]/CategoryType\[\d+\]/(?:TypeIndex|SubTypeIndex))'
)


def _placed_identity(part, omitted_sheets):
    sheet = part.target('Sheet')
    page = None if sheet is None else (
        sheet.path, sheet['Name'], sheet['PageType'], 0 if sheet.path in omitted_sheets else sheet['PageHiddenId'])
    return (part['RefDes'], part['Name'], part['HiddenId'], part['PartNumber'], part['PartType'],
            page)


def _unit_identity(part):
    return part['PartName'], part['PartDescriptor']


def _cached_identity(part):
    return tuple(part[field] for field in ('Name', 'PartName', 'RefDes', 'PartType', 'Type', 'Number2'))


def _cached_pattern_identity(part):
    identity = _cached_identity(part)
    if identity[0] or part.parent.child_count('Pattern') != 1:
        return identity
    pattern = part.parent.one('Pattern')
    return (pattern['Name'], pattern['Name_Unique'], *identity)


def _symbol_pairs(source, saved, omitted_sheets, *, placed, patterns):
    if placed:
        before, after = (unique_owners(doc, '/Schematic/Components/Part',
                                      lambda part: _placed_identity(part, omitted_sheets), variant=_unit_identity)
                         for doc in (source, saved))
        return matching_owners(before, after)
    # A reusable definition may move to another slot while retaining the
    # same unique labels. Cache order and links have separate comparisons.
    scope = '/Schematic/CacheLib/Slots/Slot/Definition/Part'
    identity = _cached_pattern_identity if patterns else _cached_identity
    first, last = ({key: row for row, key in unique_owners(doc, scope, identity).values()}
                   for doc in (source, saved))
    return ((first[key], last[key]) for key in first.keys() & last.keys())


def _classification_owners(source, saved, prefix, omitted_sheets, *, scopes=(True, False)):
    for placed in scopes:
        for first, last in _symbol_pairs(source, saved, omitted_sheets, placed=placed, patterns=prefix == 'Pattern'):
            if prefix == 'Component':
                yield first, last
                continue
            old, new = ((part if placed else part.parent).children('Pattern') for part in (first, last))
            if len(old) != 1 or len(new) != 1:
                continue
            if all(old[0][field] == new[0][field] for field in ('Name', 'Name_Unique')):
                yield old[0], new[0]


def _normal_sheets_without_ids(source, saved, owners):
    for path in owners:
        first, last = (doc.select(path) for doc in (source, saved))
        if len(first) != 1 or len(last) != 1:
            continue
        old, new = first[0], last[0]
        if (old.type == new.type == 'Page' and old['PageType'] == new['PageType'] == 0 and old['Name'] == new['Name']
                and old['PageHiddenId'] != 0 and new['PageHiddenId'] == 0):
            yield path


def schematic_xml_normal_sheet_ids(source, saved, left, right, owners):
    """Verify a reported loss of the identifier on an unchanged normal sheet."""
    rules = {}
    for path in _normal_sheets_without_ids(source, saved, owners):
        field = path+'/PageHiddenId'
        before = left.get(field)
        if before is not None and before[:2] == ('integer', '') and before[2] != 0 and right.get(field) == ('integer', '', 0):
            rules[field] = NORMAL_SHEET_ID_NOTICE
    return rules


def reference_schematic_pattern_classifications(source, reference, generated, left, right, *, sheet_id_notices=()):
    """Follow renumbered footprint selections back to the same authored names."""
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if left[path] != right[path] and (match := _FOOTPRINT_CLASSIFICATION.fullmatch(path)) is not None:
            candidates[match['owner']].add(path)
    if not candidates or source is None or source.select(_PATTERN_CATALOGUE):
        return {}, {}

    tables = [catalogue_declarations(doc.select(_PATTERN_CATALOGUE)) for doc in (reference, generated)]
    omitted_sheets = (set(_normal_sheets_without_ids(source, reference, sheet_id_notices))
                      & set(_normal_sheets_without_ids(source, generated, sheet_id_notices)))
    scopes = tuple(dict.fromkeys('/CacheLib[1]/' not in owner for owner in candidates))
    first, last = ({saved.path: (old, saved) for old, saved in _classification_owners(
                      source, doc, 'Pattern', omitted_sheets, scopes=scopes)} for doc in (reference, generated))
    modeled, displayed = {}, {}
    for owner, fields in candidates.items():
        path = owner+'/Pattern[1]'
        if path not in first or path not in last:
            continue
        authored, earlier = first[path]
        original, written = last[path]
        if authored.path != original.path:
            continue
        selections = [classification_selection(row, 'Pattern') for row in (authored, earlier, written)]
        if not all(resolves_selection(selection, catalogue)
                   for selection, catalogue in zip(selections[1:], tables, strict=True)):
            continue
        supplied, old, new = map(classification_fields, selections)
        # A cache slot can move while the ordered selections within its footprint stay the same.
        if len({tuple((field.removeprefix(record.path), name) for field, _, name in side)
                for record, side in ((authored, supplied), (earlier, old), (written, new))}) != 1:
            continue
        matched = {field for (field, old_key, name), (_, new_key, _) in zip(old, new, strict=True)
                   if name and field in fields and old_key != new_key
                   and left[field] == ('integer', '', old_key) and right[field] == ('integer', '', new_key)}
        if matched:
            modeled.update(dict.fromkeys(matched, FOOTPRINT_CLASSIFICATION_KEY))
            displayed[owner] = (old, new, matched)
    return modeled, displayed


def schematic_pattern_classification_wire(before, after, proofs):
    """Corroborate only exact printed selector changes on the proved owners."""
    cached = {owner for owner in proofs if '/CacheLib[1]/' in owner}
    placed = proofs.keys() - cached
    first, last = (((_dchxml_placed_patterns(doc, placed) if placed else {})
                    | (_dchxml_cached_patterns(doc, cached) if cached else {})) for doc in (before, after))
    rules = {}
    for owner in first.keys() & last.keys():
        (a, old), (b, new) = first[owner], last[owner]
        if a != b:
            continue
        selections = wire_classification_selection(old), wire_classification_selection(new)
        if None in selections:
            continue
        old_fields, new_fields = map(classification_fields, selections)
        earlier, saved, matched = proofs[owner]
        if any(tuple(item[1:] for item in raw) != tuple(item[1:] for item in model)
               for raw, model in ((old_fields, earlier), (new_fields, saved))):
            continue
        rules.update((_xml_wire_pair(a[0], b[0]), FOOTPRINT_CLASSIFICATION_KEY)
                     for a, b, (field, _, _) in zip(old_fields, new_fields, earlier, strict=True) if field in matched)
    return rules


def _named_footprint_selections(document, catalogue):
    owners = {}
    for scope in _PATTERN_OWNERS:
        for footprint in document.select(scope):
            selection = classification_selection(footprint, 'Pattern')
            category, types = selection
            if not category[2] and not types:
                continue
            if not resolves_selection(selection, catalogue):
                return None
            owners[footprint.path] = classification_fields(selection)
    return owners


def reference_schematic_pattern_catalogue(source, reference, generated, left, right, verified_selectors):
    """Prove declaration rekeying across the complete ordered catalogue and its users."""
    if source is None or source.select(_PATTERN_CATALOGUE):
        return None
    tables = [doc.select(_PATTERN_CATALOGUE) for doc in (reference, generated)]
    records = [tuple(row for category in table for row in category.walk(include_self=True)) for table in tables]
    first, last = records
    catalogues = [catalogue_declarations(table) for table in tables]
    if not first or any(len(rows) != len(tuple(_catalogue_trails(catalogue)))
                        for rows, catalogue in zip(records, catalogues, strict=True)):
        return None

    def identity(rows):
        return tuple((row.path, row.type, row['Name']) for row in rows)

    if identity(first) != identity(last):
        return None
    pairs = [(old, new) for old, new in zip(first, last, strict=True) if old['Index'] != new['Index']]
    if not pairs:
        return None
    earlier, saved = (_named_footprint_selections(doc, table)
                      for doc, table in zip((reference, generated), catalogues, strict=True))
    if earlier is None or saved is None or earlier.keys() != saved.keys():
        return None
    for owner, old in earlier.items():
        new = saved[owner]
        if tuple((path, label) for path, _, label in old) != tuple((path, label) for path, _, label in new):
            return None
        if any(before != after and verified_selectors.get(path) != FOOTPRINT_CLASSIFICATION_KEY
               for (path, before, _), (_, after, _) in zip(old, new, strict=True)):
            return None

    modeled = {}
    for old, new in pairs:
        path = old.path+'/Index'
        if (left.get(path), right.get(path)) != (('integer', '', old['Index']), ('integer', '', new['Index'])):
            return None
        modeled[path] = PATTERN_CATALOGUE_KEYS

    tags = {'CatalogCategory': 'Category', 'CatalogType': 'Type', 'CatalogSubtype': 'SubType'}
    declarations = [tuple((tags[row.type], row['Name'], row['Index']) for row in rows) for rows in records]
    return declarations, modeled


def schematic_pattern_catalogue_wire(before, after, declarations):
    tables = [tree.select('/Source/Library/Library/Categories') for tree in (before, after)]
    if any(len(side) != 1 for side in tables):
        return {}
    first, last = (side[0] for side in tables)
    tags = {'Category', 'Type', 'SubType'}
    numbers = []
    for tree, expected in zip((first, last), declarations, strict=True):
        entries = [row for row in tree.walk() if row.kind in tags]
        tokens = [_xml_attribute(row, 'Number') for row in entries]
        if any(token is None or type(token.values[0]) is not int for token in tokens):
            return {}
        actual = tuple((row.kind, row.scalar('Name'), token.values[0])
                       for row, token in zip(entries, tokens, strict=True))
        if actual != expected:
            return {}
        numbers.append(tokens)
    earlier, saved = numbers
    if _xml_contents(first, omit_paths={token.path for token in earlier}) != _xml_contents(
            last, omit_paths={token.path for token in saved}):
        return {}
    return {_xml_wire_pair(old.path+'/@0', new.path+'/@0'): PATTERN_CATALOGUE_KEYS
            for old, new in zip(earlier, saved, strict=True) if old.values != new.values}


def schematic_xml_inline_catalogues(source, saved, left, right, omitted_sheets=()):
    rules = {}
    for kind, prefix in (('Categories', 'Component'), ('PatternCategories', 'Pattern')):
        path = f'/Schematic[1]/CacheLib[1]/{kind}[1]'
        first = path+'/Category[1]/@record'
        if first in left or right.get(first) != ('record', '', 'CatalogCategory') or source.select(path+'/Category'):
            continue
        owners = _classification_owners(source, saved, prefix, omitted_sheets)
        rules.update(inline_catalogue_changes(saved.one(path), owners, prefix, left, right,
                                              'schematic-xml-inline-catalogue'))
    return rules
