"""Match ELIXML footprint declarations through their component attachments."""

from collections import Counter
from dataclasses import dataclass
import re

from diptracelib.common.source_tree import SourceElement

from .acceptance import (
    _elixml_attachments, _elixml_component_pad_users, _elixml_footprint_pad_projection, _exact_xml_length,
    _order_with_insertions, _xml_attribute, _xml_contents, _xml_display_units, _xml_key,
    _xml_local_selector_changes, _xml_pad_styles, _xml_subtree_rules, elixml_unassigned_pad_spelling,
)
from .xml_inactive_drawings import retained_inactive_footprint_vertices


REMOVED_FOOTPRINT_RULE = 'elixml-redundant-footprint-declaration'
FOOTPRINT_KEY_RULE = 'elixml-footprint-attachment-key'
FOOTPRINT_POSITION_RULE = 'elixml-footprint-declaration-position'
RETAINED_PADLESS_RULE = 'elixml-retained-padless-footprint'
_SCOPE = '/Library/Library/Patterns'
_PREFIX = '/Library[1]/Library[1]/Patterns[1]/Pattern['
_GENERATED_KEY = re.compile(r'PatType[0-9]+')


def footprint_declaration(path):
    if path.startswith(_PREFIX):
        return path[:path.index(']', len(_PREFIX))+1]
    return None


def named_primary_footprints(document):
    """Resolve each component's single named footprint in its own XML catalogue."""
    names = {}
    for definition, owners in _elixml_attachments(document).values():
        name = definition.scalar('Name')
        if not isinstance(name, str) or not name or len(definition.children('Name')) != 1:
            continue
        for owner in owners:
            attachments = owner.select('Part/Pattern')
            if len(attachments) == 1 and _xml_key(attachments[0], 'Style'):
                names[owner.path] = name
    return names


@dataclass(frozen=True, slots=True)
class FootprintDeclarations:
    before: SourceElement
    after: SourceElement
    matches: tuple[tuple[SourceElement, SourceElement], ...]
    omitted: frozenset[str]
    rules: dict[str, str]
    verified_pad_keys: frozenset[str | tuple[str, str]]


def _catalogue(document):
    tables = document.select(_SCOPE)
    if len(tables) != 1 or tables[0].arguments or len(tables[0].items) != len(tables[0].children('Pattern')):
        return None
    table, = tables
    groups = _elixml_attachments(document)
    attached = {component.path: (owners, row, component) for owners, (row, components) in groups.items()
                for component in components}
    # Reject dangling or secondary attachments before using a group as
    # the complete set of users of its definition.
    all_attachments = document.select('/Library/Components/Component/Part/Pattern')
    if {row.path for row in all_attachments} != {component.child('Part').child('Pattern').path
                                                for _, _, component in attached.values()}:
        return None
    return table, groups, attached


def _attachment_rules(source_components, target_components, keys):
    rules = {}
    targets_agree = keys is not None
    for before, after in zip(source_components, target_components, strict=True):
        first, old_pins = _elixml_component_pad_users(before)
        last, new_pins = _elixml_component_pad_users(after)
        if first is None or first != last or old_pins.keys() != new_pins.keys():
            return None
        if targets_agree:
            old, new = (row.child('Part').child('Pattern') for row in (before, after))
            selectors = _xml_local_selector_changes(old_pins, new_pins, *keys, rule='elixml-local-pad-keys')
            if selectors is None or _xml_contents(old, omit=('Style',)) != _xml_contents(new, omit=('Style',)):
                targets_agree = False
            else:
                rules.update(selectors)
                rules[_xml_attribute(old, 'Style').path+'/@0'] = FOOTPRINT_KEY_RULE
    return rules if targets_agree else {}


def _retained_padless_lengths(root, definition, styles, units, earlier, reopened):
    default_pad = definition.child('DefPad')
    style = styles.get(_xml_key(default_pad, 'Style')) if default_pad is not None else None
    stack = style.child('MainStack') if style is not None else None
    origin = definition.child('Origin')
    verified = set()
    for field, row, attribute, sign in (('PadWidth', stack, 'Width', 1), ('PadHeight', stack, 'Height', 1),
                                        ('PadHole', style, 'Hole', 1), ('PadHoleH', style, 'HoleH', 1),
                                        ('OriginX', origin, 'X', 1), ('OriginY', origin, 'Y', -1)):
        path = root+'/'+field
        old, new = earlier.get(path), reopened.get(path)
        if (row is not None and old is not None and new is not None and old[:2] == new[:2] == ('number', 'shared length')
                and _exact_xml_length(_xml_attribute(row, attribute), old[2], new[2], units, sign)):
            verified.add(path)
    return verified


def _retained_padless_catalogue(before, after, definitions, styles, wire):
    scope = '/Library/Library'
    uses = {}
    for row in after.select(_SCOPE+'/Pattern'):
        for pad in (*row.children('DefPad'), *row.select('Pads/Pad')):
            uses.setdefault(_xml_key(pad, 'Style'), set()).add(row.path)
    original_rows = before.select(scope+'/PadStyles/PadStyle')
    original_paths = {row.path for row in original_rows}
    original_keys = {_xml_key(row, 'Name') for row in original_rows}
    added = set()
    for key, style in styles.items():
        if style.path not in original_paths and key not in original_keys and key in uses and uses[key] <= definitions:
            wire.update(_xml_subtree_rules(style, RETAINED_PADLESS_RULE))
            added.add(style.path)
    for section, kind, proved in (('Patterns', 'Pattern', definitions), ('PadStyles', 'PadStyle', added)):
        if not proved:
            continue
        old, new = (tree.select(scope+'/'+section) for tree in (before, after))
        if len(new) != 1:
            continue
        table, = new
        if len(old) == 1 and _order_with_insertions(old[0], table, wire):
            wire[table.path+'/@content'] = RETAINED_PADLESS_RULE
        elif not old and not table.arguments and len(table.items) == len(proved) and {
                row.path for row in table.children(kind)} == proved:
            wire[table.path] = wire[table.path+'/@content'] = RETAINED_PADLESS_RULE
            previous = before.select(scope)
            if len(previous) == 1 and _order_with_insertions(previous[0], table.parent, wire):
                wire[table.parent.path+'/@content'] = RETAINED_PADLESS_RULE


def reference_elixml_retained_padless(before, after, left, right, input_delta, *, source, actual):
    """Verify unnamed padless ELI attachments omitted from a canonical XML export."""
    profile = before.metadata.get('source_version')
    if source is None or profile not in ('4.3.0.5', '5.3.5.1') or after.metadata.get('source_version') != profile:
        return {}, {}
    catalogue = _catalogue(after)
    units = _xml_display_units(before, after)
    if catalogue is None or units is None:
        return {}, {}
    scope = '/Library/Components/Component'
    canonical = {component.path: component for component in before.select(scope)}
    authored = {pattern.parent.path: pattern for pattern in source.select(scope+'/Pattern')}
    styles = _xml_pad_styles(after, '/Library/Library')
    earlier, reopened = input_delta
    changed = {path for path in earlier.keys() | reopened.keys()
               if '/Pattern[1]/' in path and earlier.get(path) != reopened.get(path)}
    model, wire, retained = {}, {}, set()
    for owner, (_, definition, saved) in catalogue[2].items():
        old, pattern = canonical.get(owner), authored.get(owner)
        if (old is None or pattern is None or pattern['Name'] or old.select('Part/Pattern')
                or pattern.select('Pads/Pad') or definition.select('Pads/Pad')
                or any(row['Enabled'] for row in pattern.select('Holes/Hole'))
                or pattern.select('Dimensions/Dimension') or pattern.select('InternalConnections/IntCon')):
            continue
        identity, old_pins = _elixml_component_pad_users(old)
        other, saved_pins = _elixml_component_pad_users(saved)
        if identity is None or identity != other or old_pins.keys() != saved_pins.keys():
            continue
        selectors = ((old_pins[path][0], saved_pins[path][0]) for path in old_pins)
        if any(_xml_key(a, 'PadId') != _xml_key(b, 'PadId') and not elixml_unassigned_pad_spelling(a, b)
               for a, b in selectors):
            continue
        root = owner+'/Pattern[1]'
        if left.get(root+'/@record') is not None or right.get(root+'/@record') != ('record', '', 'Pattern'):
            continue
        if pattern.select('Shapes/Shape') or definition.select('Shapes/Shape'):
            readback = actual.select(root)
            if len(readback) != 1:
                continue
            vertices = retained_inactive_footprint_vertices(pattern, readback[0], definition, units[1])
            if vertices is None:
                continue
            changed.difference_update(vertices)
        retained.add(owner)
        changed.difference_update(_retained_padless_lengths(root, definition, styles, units[1], earlier, reopened))
        primary = saved.child('Part')
        link = primary.child('Pattern')
        wire.update(_xml_subtree_rules(link, RETAINED_PADLESS_RULE))
        if _order_with_insertions(old.child('Part'), primary, wire):
            wire[primary.path+'/@content'] = RETAINED_PADLESS_RULE
    for path in right.keys() - left.keys():
        owner, marker, _ = path.partition('/Pattern[1]/')
        if marker and owner in retained and path not in changed:
            model[path] = RETAINED_PADLESS_RULE
    changed_owners = {path.split('/Pattern[1]/', 1)[0] for path in changed}
    definitions = set()
    for owners, (definition, _) in catalogue[1].items():
        if all(owner in retained and owner not in changed_owners for owner in owners):
            # The comparison aligns declaration rows before expanding this proof.
            wire[definition.path] = RETAINED_PADLESS_RULE
            definitions.add(definition.path)
    if definitions:
        _retained_padless_catalogue(before, after, definitions, styles, wire)
    return model, wire


def elixml_frame_pad_key_projection(before, after):
    """Prepare complete attachment groups for a verified footprint translation."""
    catalogues = tuple(_catalogue(tree) for tree in (before, after))
    if None in catalogues:
        return None
    owners = tuple({pattern.path: components for pattern, components in catalogue[1].values()}
                   for catalogue in catalogues)
    compact = after.metadata.get('source_version') != '5.3.5.1'

    def project(old, new, units):
        first, last = (table.get(row.path, ()) for table, row in zip(owners, (old, new), strict=True))
        if not first or tuple(row.path for row in first) != tuple(row.path for row in last):
            return {}
        # The caller has proved a single translation for all physical anchors.
        proof = _elixml_footprint_pad_projection(old, new, compact=compact, match_unchanged=False,
                                                 anchor_units=units, grid_axis=lambda *_: True)
        if proof is None:
            return {}
        old_keys, new_keys, _, local = proof
        attached = _attachment_rules(first, last, (old_keys, new_keys))
        if not attached:
            return {}
        return local | {path: rule for path, rule in attached.items() if rule != FOOTPRINT_KEY_RULE}

    return project


def _unused_definitions(table, attached):
    used = {definition.path for _, definition, _ in attached.values()}
    keyed = [(_xml_key(row, 'PatternStyle'), row) for row in table.children('Pattern')]
    counts = Counter(key for key, _ in keyed)
    return {key: row for key, row in keyed if key and counts[key] == 1 and row.path not in used}


def elixml_footprint_declarations(before, after):
    """Align independently owned definitions and report unmatched declarations."""
    original, written = map(_catalogue, (before, after))
    if original is None or written is None:
        return None
    first, _, attached = original
    last, new_groups, new_attached = written
    if first.path != last.path:
        return None

    old_positions = {row.path: index for index, row in enumerate(first.children('Pattern'), 1)}
    new_positions = {row.path: index for index, row in enumerate(last.children('Pattern'), 1)}
    if len(old_positions) == len(new_positions) and attached.keys() == new_attached.keys() and all(
            attached[owner][0] == new_attached[owner][0] and attached[owner][1].path == new_attached[owner][1].path
            and _xml_key(attached[owner][1], 'PatternStyle') == _xml_key(new_attached[owner][1], 'PatternStyle')
            for owner in attached):
        return None

    units = _xml_display_units(before, after)
    matches, omitted, rules, matched_owners = [], set(), {}, set()
    verified_pad_keys = set()
    renamed = False
    for users, (saved, components) in new_groups.items():
        if any(owner not in attached for owner in users):
            continue
        groups = {attached[owner][0]: attached[owner][1] for owner in users}
        if set().union(*groups) != set(users):
            continue
        old = min(groups.values(), key=lambda row: old_positions[row.path])
        merged = len(groups) > 1
        if merged:
            body = _xml_contents(old, omit=('PatternStyle',))
            if any(row is not old and _xml_contents(row, omit=('PatternStyle',)) != body for row in groups.values()):
                continue
        if (any(old.scalar(key, '') != saved.scalar(key, '') for key in ('Name', 'Name_Unique'))
                or _xml_key(old, 'Type') != _xml_key(saved, 'Type')
                or not old.scalar('Name') and _xml_contents(old) != _xml_contents(saved)):
            continue
        proof = _elixml_footprint_pad_projection(old, saved, compact=False, match_unchanged=True, anchor_units=units)
        source_components = (attached[owner][2] for owner in users)
        owner_rules = _attachment_rules(source_components, components, proof[:2] if proof else None)
        if owner_rules is None or merged and not owner_rules:
            continue
        if owner_rules:
            old_key, new_key = (_xml_key(row, 'PatternStyle') for row in (old, saved))
            changed_key = old_key != new_key and all(_GENERATED_KEY.fullmatch(key) for key in (old_key, new_key))
            if merged or changed_key:
                rules.update(owner_rules)
                rules[_xml_attribute(old, 'PatternStyle').path+'/@0'] = FOOTPRINT_KEY_RULE
                renamed |= changed_key
            for path, rule in proof[3].items():
                previous, current = (path, path) if isinstance(path, str) else path
                if previous == old.path+current.removeprefix(saved.path):
                    rules[previous] = rule
                    # The frame proof needs both addresses before the catalogue is aligned for reporting.
                    verified_pad_keys.add(path)
        matches.append((old, saved))
        matched_owners.update(users)
        omitted.update(row.path for row in groups.values() if row is not old)

    if not renamed and not omitted and not any(old.path != saved.path for old, saved in matches):
        return None
    original_unused, saved_unused = _unused_definitions(first, attached), _unused_definitions(last, new_attached)
    for key in original_unused.keys() & saved_unused.keys():
        old, saved = original_unused[key], saved_unused[key]
        if _xml_contents(old) == _xml_contents(saved):
            matches.append((old, saved))
    if omitted and len(matches)+len(omitted) == len(old_positions) and len(matches) == len(new_positions):
        rules[first.path+'/@content'] = REMOVED_FOOTPRINT_RULE
    matches.sort(key=lambda pair: new_positions[pair[1].path])
    positions = [old_positions[row.path] for row, _ in matches]
    if not ((attached.keys() & new_attached.keys()) - matched_owners) and positions == sorted(positions):
        rules.update((row.path+'/@position', FOOTPRINT_POSITION_RULE) for row, _ in matches)
    return FootprintDeclarations(first, last, tuple(matches), frozenset(omitted), rules, frozenset(verified_pad_keys))
