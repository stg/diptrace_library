"""Follow standalone XML pad-style keys to their physical users."""

from collections import Counter, defaultdict
from dataclasses import dataclass
import re

from diptracelib.common import xml
from diptracelib.common.source_tree import SourceElement

from .acceptance import (
    _DCHXML_PAD_KEY, _LEGACY_FOOTPRINT_XML_PROFILES, _elixml_pad_projections, _legacy_elixml_pad_anchor_axis,
    _libxml_pad_selector_rules, _same_xml_id, _standalone_pattern_identity,
    _standalone_pattern_identity_matches, _standalone_unnamed_path, _standalone_xml_patterns, _xml_attribute, _xml_display_units, _xml_key,
    _verified_xml_pad_axis, _xml_numbered_pad_keys, _xml_records, _xml_unique_keys, _xml_wire_pair,
)
from .xml_pad_style_fields import xml_pad_style_segment_defaults


_STYLE_KEY = re.compile(r'PadT(?:0|[1-9]\d*)')
_PROFILES = {'4.3.0.5', '4.9.5.0', '5.3.5.1'}
STYLE_KEY_RULE = 'standalone-xml-pad-style-keys'
STYLE_SPLIT_RULE = 'standalone-xml-retained-pad-style-split'
UNUSED_STYLE_RULE = 'standalone-xml-unused-reference-pad-style'
STYLE_MEMBERSHIP_RULE = 'standalone-xml-pad-style-table-membership'


@dataclass(frozen=True)
class StylePair:
    before: SourceElement
    after: SourceElement
    uses: tuple[tuple[str, str], ...]
    owners: frozenset[str]
    complete_uses: bool = True


def _selectors(pattern):
    default = pattern.child('DefPad')
    return (default, *_xml_records(pattern, 'Pads', 'Pad'))


def _style_table(document, scope):
    tables = document.select(scope + '/PadStyles')
    if len(tables) != 1:
        return None
    table, = tables
    rows = table.children('PadStyle')
    styles = {_xml_key(row, 'Name'): row for row in rows}
    if None in styles or len(rows) != len(styles) or len(table.children()) != len(rows):
        return None
    return table, styles


def _style_users(document, scope):
    users = defaultdict(set)
    for pattern in document.select(scope + '/Patterns/Pattern'):
        for row in _selectors(pattern):
            if row is not None and (style := _xml_attribute(row, 'Style')) is not None:
                users[style.values[0]].add(style.path)
    return users


def _project_pad_selectors(old, new, verified_keys=None):
    if _xml_key(old, 'Type') != _xml_key(new, 'Type'):
        return
    earlier, saved = _selectors(old), _selectors(new)
    if len(earlier) != len(saved):
        return
    ids = tuple(Counter(_xml_key(row, 'Id') for row in rows[1:]) for rows in (earlier, saved))
    for index, (a, b) in enumerate(zip(earlier, saved, strict=True)):
        if a is None or b is None or _xml_key(a, 'Side') != _xml_key(b, 'Side'):
            continue
        if index:
            if (any(counts[_xml_key(row, 'Id')] != 1 for row, counts in zip((a, b), ids, strict=True))
                    or a.scalar('Number', '') != b.scalar('Number', '')):
                continue
            if not _same_xml_id(a, b):
                first, last = (_xml_attribute(row, 'Id') for row in (a, b))
                if (verified_keys is None or first is None or last is None
                        or verified_keys.get(_xml_wire_pair(first.path+'/@0', last.path+'/@0')) != _DCHXML_PAD_KEY):
                    continue
        yield a, b


def project_xml_pad_style_matches(before, after, patterns, *, complete_only=False, verified_keys=None):
    """Follow project pad selectors through matched footprint declarations."""
    if not patterns:
        return None
    scope = '/Source/Library/Library'
    documents = before, after
    first, last = (_style_table(document, scope) for document in documents)
    if first is None or last is None or first[0].path != last[0].path:
        return None
    profiles = tuple((doc.metadata.get('source_version'), doc.metadata.get('units')) for doc in documents)
    if (_xml_display_units(before, after) is None
            or any(version not in _PROFILES or _xml_key(table.parent, 'Version') != version
                   or _xml_key(table.parent, 'Units') != unit
                   for (version, unit), (table, _) in zip(profiles, (first, last), strict=True))):
        return None
    tables = first[1], last[1]
    links = defaultdict(set)
    for old, new in patterns:
        for a, b in _project_pad_selectors(old, new, verified_keys):
            fields = _xml_attribute(a, 'Style'), _xml_attribute(b, 'Style')
            if None in fields:
                continue
            names = tuple(field.values[0] for field in fields)
            if all(isinstance(name, str) and _STYLE_KEY.fullmatch(name) and name in table
                   for name, table in zip(names, tables, strict=True)):
                links[names].add(tuple(field.path for field in fields))
    if not links:
        return None
    old_links, new_links = (Counter(names) for names in zip(*links))
    old_users, new_users = (_style_users(document, scope) for document in documents)
    pairs = []
    for (a, b), uses in links.items():
        if old_links[a] != 1 or new_links[b] != 1:
            continue
        left, right = map(set, zip(*uses))
        complete = left == old_users[a] and right == new_users[b]
        if complete or not complete_only:
            pairs.append(StylePair(tables[0][a], tables[1][b], tuple(sorted(uses)), frozenset(), complete))
    if pairs:
        return first[0], last[0], pairs, (), set()
    return None


def pcb_project_pad_settings(before, after, patterns, *, models=None):
    """Verify explicit membership and notes inherited from legacy footprints."""
    profiles = tuple(tree.metadata.get('source_version') for tree in (before, after))
    if (not patterns or '5.3.5.1' not in profiles or profiles[0] == profiles[1]
            or any(profile not in _PROFILES for profile in profiles)):
        return {}
    documents = before, after
    style_tables = tuple(_style_table(document, '/Source/Library/Library') for document in documents)
    if (None in style_tables or any(_xml_key(table[0].parent, 'Version') != profile
                                    for table, profile in zip(style_tables, profiles, strict=True))):
        return {}
    definitions = tuple(_xml_unique_keys(document, '/Source/Library/Library/Patterns/Pattern', 'PatternStyle')
                        for document in documents)
    legacy = 1 - profiles.index('5.3.5.1')
    modern = 1 - legacy
    inherited = {}
    verified = {}

    def account(rows, field, rule):
        path = rows[0].path+f'/{field}[1]'
        for suffix in ('', '/@0', '/@content'):
            verified[path+suffix] = rule

    def membership(rows, expected):
        if rows[legacy].child('DefStyle') is None and _xml_key(rows[modern], 'DefStyle') is expected:
            account(rows, 'DefStyle', 'pcb-xml-explicit-pad-membership')

    def pad_note(row):
        notes = row.children('Note')
        if len(notes) == 1 and xml.syntax_role(notes[0]) == 'element' and len(notes[0].items) == 1:
            value = notes[0].values
            if len(value) == 1 and isinstance(value[0], str) and value[0]:
                return value[0]
        return None

    def ordinary_elements(row, omit_note=False):
        return tuple(child.kind for child in row.children() if xml.syntax_role(child) == 'element'
                     and (not omit_note or child.kind != 'Note'))

    for pair in patterns:
        keys = tuple(_xml_key(row, 'PatternStyle') for row in pair)
        if any(table.get(key) is not row for key, row, table in zip(keys, pair, definitions, strict=True)):
            continue
        defaults = tuple(_xml_key(default, 'Style') if (default := row.child('DefPad')) is not None else None
                         for row in pair)
        if not all(key in table[1] for key, table in zip(defaults, style_tables, strict=True)):
            continue
        for pads in _project_pad_selectors(*pair):
            style = tuple(_xml_key(pad, 'Style') for pad in pads)
            if pads[0].kind != 'Pad' or not all(key in table[1] for key, table in zip(style, style_tables, strict=True)):
                continue
            flag = _xml_key(pads[legacy], 'DefStyle') if pads[legacy].child('DefStyle') is not None else (
                style[legacy] == defaults[legacy])
            if type(flag) is bool:
                membership(pads, flag)
                if _xml_key(pair[legacy], 'Type') != 'Via':
                    early_note, later_note = map(pad_note, pads)
                    inherited[keys, _xml_key(pads[0], 'Id')] = early_note if early_note == later_note else None

    if models is None:
        return verified
    placements = tuple(document.select('/Source/Board/Components/Component') for document in documents)
    component_keys = tuple(Counter(_xml_key(row, 'Id') for row in side) for side in placements)
    for a, b in zip(*placements):
        if (a.path != b.path or not _same_xml_id(a, b) or a.scalar('RefDes') != b.scalar('RefDes')
                or any(counts[_xml_key(a, 'Id')] != 1 for counts in component_keys)
                or any(_xml_key(row, 'Type') == 'Via' or _xml_key(row, 'ViaStyle') not in (None, -1) for row in (a, b))
                or any(_xml_key(a, name) != _xml_key(b, name) for name in ('UpdateId', 'Side'))):
            continue
        keys = _xml_key(a, 'PatternStyle'), _xml_key(b, 'PatternStyle')
        old, new = (_xml_records(row, 'Pads', 'Pad') for row in (a, b))
        if len(old) != len(new):
            continue
        placed = tuple(document.select(row.path.removeprefix('/Source[1]'))
                       for document, row in zip(models, (a, b), strict=True))
        if any(len(side) != 1 or side[0]['RefDes'] != row.scalar('RefDes', '')
               for side, row in zip(placed, (a, b), strict=True)):
            continue
        model_pads = []
        for side in placed:
            members = side[0].select('Pattern/Pads/Pad')
            ids = Counter(pad.get('Id') for pad in members)
            model_pads.append({pad['Id']: pad for pad in members
                               if type(pad.get('Id')) is int and ids[pad['Id']] == 1})
        pad_keys = tuple(Counter(_xml_key(row, 'Id') for row in side) for side in (old, new))
        for p, q in zip(old, new, strict=True):
            key = _xml_key(p, 'Id')
            if (_same_xml_id(p, q) and all(counts[key] == 1 for counts in pad_keys)
                    and (keys, key) in inherited and all(key in table for table in model_pads)):
                pads = p, q
                original, saved = (table[key] for table in model_pads)
                if original['Standard'] is saved['Standard']:
                    membership(pads, original['Standard'])
                note = inherited[keys, key]
                if (note is not None and original['Name'] == saved['Name'] == note
                        and pads[legacy].child('Note') is None and pad_note(pads[modern]) == note):
                    rule = 'pcb-xml-inherited-pad-note'
                    account(pads, 'Note', rule)
                    if (not p.arguments and not q.arguments
                            and ordinary_elements(pads[legacy]) == ordinary_elements(pads[modern], omit_note=True)):
                        verified[p.path+'/@content'] = rule
    return verified


def _pad_owner(pattern, ordinal):
    return pattern + (f'/Pads[1]/Pad[{ordinal}]' if ordinal else '')


def _logical_style_users(patterns):
    users = defaultdict(set)
    for owner, pattern in patterns.items():
        for ordinal, selector in enumerate(_selectors(pattern)):
            if selector is not None and (style := _xml_key(selector, 'Style')) is not None:
                users[style].add(_pad_owner(owner, ordinal))
    return users


def _matched_patterns(before, after, format, patterns, coordinate_rules, geometry_source):
    first, last = patterns
    anchor_units = _xml_display_units(before, after)
    unnamed = _standalone_unnamed_path(first, last) if format == 'libxml' else None
    grid_axis = _verified_xml_pad_axis(format, anchor_units, coordinate_rules)
    if geometry_source is not None and all(doc.metadata.get('source_version') == '4.3.0.5' for doc in (before, after)):
        # A matched style can use the older printed anchors even when the
        # coordinate comparison supplied no separate frame rule.
        grid_axis = _legacy_elixml_pad_anchor_axis(anchor_units, grid_axis)
    verified = (_elixml_pad_projections(before, after, match_unchanged=True, grid_axis=grid_axis,
                                        geometry_source=geometry_source)[0]
                if format == 'elixml' else None)

    for owner in sorted(first.keys() & last.keys()):
        a, b = first[owner], last[owner]
        if verified is not None and owner not in verified:
            continue
        identities = tuple(map(_standalone_pattern_identity, (a, b)))
        if (a.scalar('Type') != b.scalar('Type')
                or not _standalone_pattern_identity_matches(*identities, allow_unnamed=owner == unnamed)):
            continue
        old, new = _selectors(a), _selectors(b)
        if len(old) != len(new):
            continue
        if verified is None:
            keys = _xml_numbered_pad_keys(old[1:], new[1:], compact=True, match_unchanged=True,
                                          anchor_units=anchor_units, grid_axis=grid_axis)
            if keys is None or (keys[0] != keys[1] and not _libxml_pad_selector_rules(a, b, new[1:], keys)):
                continue
        yield owner, old, new


def standalone_pad_style_matches(before, after, *, accept_unused_reference_styles=False, coordinate_rules=None,
                                  include_stationary=False, merged_footprints=False, geometry_source=None):
    """Find style pairs and splits with complete, disjoint sets of uses."""
    fmt, version, units = (before.metadata.get(key) for key in ('source_format', 'source_version', 'units'))
    output_format, output_version, output_units = (after.metadata.get(key) for key in ('source_format', 'source_version', 'units'))
    display_units = _xml_display_units(before, after)
    if (fmt not in ('elixml', 'libxml') or output_format != fmt or version not in _PROFILES
            or output_version not in _PROFILES or display_units is None):
        return None
    same_profile = (version, units) == (output_version, output_units)
    if fmt != 'elixml' or not same_profile or version not in _LEGACY_FOOTPRINT_XML_PROFILES or units != 'inch':
        geometry_source = None
    one_to_one = same_profile and not (fmt == 'elixml' and merged_footprints)
    scope = '/Library/Library' if fmt == 'elixml' else '/Library'
    first, last = (_style_table(document, scope) for document in (before, after))
    if first is None or last is None or first[0].path != last[0].path:
        return None
    old_table, old_styles = first
    new_table, new_styles = last
    if any(_xml_key(table.parent, 'Units') not in (None, unit)
           for table, unit in ((old_table, units), (new_table, output_units))):
        return None
    patterns = tuple(_standalone_xml_patterns(doc) for doc in (before, after))
    links, owners = defaultdict(set), defaultdict(set)
    for owner, old, new in _matched_patterns(before, after, fmt, patterns, coordinate_rules, geometry_source):
        for ordinal, (a, b) in enumerate(zip(old, new)):
            if a is None or b is None or _xml_key(a, 'Side') != _xml_key(b, 'Side'):
                continue
            first_key, last_key = (_xml_attribute(row, 'Style') for row in (a, b))
            if first_key is None or last_key is None:
                continue
            keys = first_key.values[0], last_key.values[0]
            if not all(isinstance(key, str) and _STYLE_KEY.fullmatch(key) for key in keys):
                continue
            if keys[0] in old_styles and keys[1] in new_styles:
                links[keys].add((first_key.path, last_key.path))
                owners[keys].add(_pad_owner(owner, ordinal))
    if not links:
        return None
    old_users, new_users = (_style_users(doc, scope) for doc in (before, after))
    old_owners, new_owners = map(_logical_style_users, patterns)
    old_links, new_links = (Counter(names) for names in zip(*links))
    candidates = defaultdict(list)
    for (a, b), uses in links.items():
        old, new = map(set, zip(*uses))
        logical = owners[a, b]
        if (new_links[b] == 1 and (not one_to_one or len(old) == len(new) == len(uses)) and new == new_users[b]
                and logical == new_owners[b]):
            candidates[a].append(StylePair(old_styles[a], new_styles[b], tuple(sorted(uses)), frozenset(logical)))
    pairs, splits = [], []
    for label, group in candidates.items():
        old = [path for pair in group for path, _ in pair.uses]
        logical = set().union(*(pair.owners for pair in group))
        if (len(group) != old_links[label] or (one_to_one and len(old) != len(old_users[label])) or set(old) != old_users[label]
                or logical != old_owners[label]):
            continue
        if len(group) == 1:
            pairs.extend(group)
        elif same_profile:
            splits.append(tuple(group))
    unused = set()
    if accept_unused_reference_styles and (same_profile or len(pairs) == len(old_users) == len(new_styles)):
        # A change of profile can regenerate the whole table. Before accounting
        # for removals, match every source use and every output declaration.
        unused = {row.path for index, (key, row) in enumerate(old_styles.items())
                  if key == f'PadT{index}' and key not in old_users}
    if not pairs and not splits and not unused:
        return None
    if (same_profile and not include_stationary and not unused and not splits and not any(
            pair.before.path != pair.after.path or _xml_key(pair.before, 'Name') != _xml_key(pair.after, 'Name')
            or xml_pad_style_segment_defaults(pair.before, pair.after, display_units) for pair in pairs)):
        return None
    return old_table, new_table, pairs, splits, unused
