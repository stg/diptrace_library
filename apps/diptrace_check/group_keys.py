"""Verify group selectors and the owners of stored group positions."""

from functools import partial
import re

from .acceptance import (
    _STANDALONE_PATTERN, _standalone_xml_patterns, _xml_attribute, _xml_key, _xml_records, disabled_library_projection,
)
from .asc_frames import asc_flat_shapes
from .asc_slots import asc_empty_hole_slot
from .comparison import compare_omitted_members


_LEGACY_XML = ('4.3.0.5', '4.9.5.0')
_ASC_UNUSED_GROUP_KEY = 'standalone-asc-unused-group-key'
_GROUP = re.compile(rf'{_STANDALONE_PATTERN}/Pattern_Groups\[1\]/pt\[[1-9]\d*\]')
_STORED_GROUP_COORDINATE = re.compile(
    rf'(?P<group>{_STANDALONE_PATTERN}/Pattern_Groups\[1\]/pt\[[1-9]\d*\])/Position\.[XY]')
PCB_XML_GROUP_ANCHOR = 'group-attributes'
_PCB_BOARD_GROUP = re.compile(r'/Board\[1\]/Groups\[1\]/Group\[[1-9]\d*\]')


def pcb_xml_group_anchors(before, after, left, right, owners, load_wire):
    """Verify the reported omission of a board group's anchor in DIPXML."""
    rules = {}
    length = ('number', 'shared length')
    syntax = load_wire()
    for path in owners:
        if not _PCB_BOARD_GROUP.fullmatch(path):
            continue
        earlier, saved = (doc.select(path) for doc in (before, after))
        wire = syntax.select('/Source[1]'+path)
        if len(earlier) != 1 or len(saved) != 1 or len(wire) != 1:
            continue
        first, last, raw = earlier[0], saved[0], wire[0]
        key = _xml_key(raw, 'Id')
        if (first.type != last.type or type(key) is not int or key != last.ordinal
                or any(raw.children(axis) for axis in 'XY')):
            continue
        if any(type(last.get(field)) is not bool or first.get(field) is not last.get(field)
               or last.get(field) is not _xml_key(raw, field)
               for field in ('Enabled', 'Selected')):
            continue
        if any(last.get(axis) != 0. for axis in 'XY'):
            continue
        old_members, new_members = ({(use.source.path, use.source.type, use.name) for use in group.incoming()}
                                    for group in (first, last))
        if old_members != new_members:
            continue
        for axis in 'XY':
            field = path+'/'+axis
            anchor = first.get(axis, 0.)
            if anchor != 0. and left.get(field) == (*length, anchor) and right.get(field) == (*length, 0.):
                rules[field] = PCB_XML_GROUP_ANCHOR
    return rules


def footprint_disabled_group_omissions(before, after, left, right, owners):
    """Account for reported disabled groups while comparing surviving selections."""
    surviving = {}
    projected = disabled_library_projection(before, owners, _GROUP, source_paths=surviving)
    if projected is None:
        return {}, {}, {}
    omitted = before._comparison_delta(projected)
    aligned = projected._comparison_delta(after)
    rule = 'standalone-disabled-group-omission'
    accepted, exposed = compare_omitted_members(left, right, omitted, aligned, {}, omission_rule=rule, compound_rule=rule)
    locations = {}
    for path, (fact, _) in exposed.items():
        group, _, field = path.rpartition('/')
        if group in surviving:
            locations[path] = surviving[group]+'/'+field
        if fact and fact[0] == 'reference' and fact[2] in surviving:
            locations[path, fact[2]] = surviving[fact[2]]
    return accepted, exposed, locations


def _key_field(row, argument=None):
    if row is None:
        return -1, None
    if argument is None:
        if len(row.arguments) != 1 or row.children():
            raise ValueError('expected a scalar group key')
        argument = 0
    atom = row.arguments[argument]
    if atom.kind != 'number' or atom.unit or type(atom.value) is not int:
        raise ValueError('expected an integer group key')
    return atom.value, row.path + f'/@{argument}'


def _asc_member(footprint, row, identity, field, argument=None):
    return (row.path[len(footprint.path):], identity), _key_field(field, argument)


def _asc_groups(owner, *, symbol=False):
    table = owner.child('Groups' if symbol else 'Pattern_Groups')
    if table is None:
        return None
    groups = table.children()
    flags = ('Y',) if symbol else ('Y', 'N')
    if not groups or any(row.kind != 'pt' or len(row.arguments) != 4 or row.children()
                         or row.values[0] not in flags for row in groups):
        return None
    return owner.values, [(*_key_field(row, 1), row.values[0] == 'Y') for row in groups]


def _asc_group_field(row):
    fields = row.children('Group')
    if len(fields) > 1:
        raise ValueError('duplicate group selector')
    return fields[0] if fields else None


def _asc_members(footprint):
    members = []
    for row in footprint.select('Pads/Pad'):
        identity = (*row.values[:3], row.scalar('Number_New'))
        members.append(_asc_member(footprint, row, identity, _asc_group_field(row)))
    for row in footprint.select('Holes/Hole'):
        if not asc_empty_hole_slot(row):
            members.append(_asc_member(footprint, row, row.values[:2], row, 6))
    if (shapes := footprint.child('Shapes')) is not None:
        for row, fields in asc_flat_shapes(shapes):
            if type(row.values[0]) is not int:
                raise ValueError('expected an integer drawing type')
            if row.values[0] <= 0:
                continue
            selection = fields.get('Group', ())
            if len(selection) > 1:
                raise ValueError('duplicate drawing group selection')
            members.append(_asc_member(footprint, row, row.values[:3], selection[0] if selection else None))
    for row in footprint.select('Dimensions/Dimension'):
        identity = (row.scalar('Enabled'), row.scalar('Type'), row.scalar('Connected1'), row.scalar('Connected2'))
        members.append(_asc_member(footprint, row, identity, _asc_group_field(row)))
    return dict(members)


def _asc_symbol_members(symbol):
    members = []
    for collection, fields in (('Pins/Pin', ('Name', 'StringNumber')), ('Shapes/Shape', ('Type',))):
        for row in symbol.select(collection):
            identity = (*row.values[:1], *(row.scalar(field) for field in fields))
            members.append(_asc_member(symbol, row, identity, _asc_group_field(row)))
    return dict(members)


def _xml_groups(owner, *, symbol=False):
    table = owner.child('Groups')
    if table is None:
        return None
    groups = table.children()
    if not groups or any(row.kind not in ('Group', 'Item') or row.scalar('Enabled', True) is not True for row in groups):
        return None
    keys = []
    for row in groups:
        identity, number = _xml_attribute(row, 'Id'), _xml_attribute(row, 'Number')
        if (identity is None) == (number is None):
            raise ValueError('expected one group key attribute')
        keys.append((*_key_field(identity or number), True))
    if symbol:
        name, part, refdes = (owner.scalar(field, '') for field in ('Name', 'PartName', 'RefDes'))
        return (name, part, refdes) if name or part else None, keys
    return owner.scalar('Name', ''), keys


def _xml_members(owner, categories):
    members = {}
    for collection, tag, fields in categories:
        for row in _xml_records(owner, collection, tag):
            identity = tuple(row.scalar(field) for field in fields)
            selection = _xml_attribute(row, 'Group')
            if selection is None and row.child('Group') is not None:
                raise ValueError('group selection needs an attribute address')
            members[(row.path[len(owner.path):], identity)] = _key_field(selection)
    return members


_xml_footprint_members = partial(_xml_members, categories=(
    ('Pads', 'Pad', ('Number', 'Id', 'Side')), ('Shapes', 'Shape', ('Type', 'Layer', 'Id')),
    ('Holes', 'Hole', ('Id', 'Locked')), ('Dimensions', 'Dimension', ('Type', 'Connected1', 'Connected2'))))
_xml_symbol_members = partial(_xml_members, categories=(
    ('Pins', 'Pin', ('Name', 'PadNumber', 'Type')), ('Shapes', 'Shape', ('Type', 'Id'))))


def _account_for_keys(before, after, groups, members, rule, *, compact_input, compact_output):
    first, last = groups(before), groups(after)
    if first is None or last is None:
        return {}
    old_name, old_groups = first
    new_name, new_groups = last
    if not old_name or old_name != new_name:
        return {}
    old_keys, new_keys = ([number for number, _, _ in rows] for rows in (old_groups, new_groups))
    old_flags, new_flags = ([enabled for _, _, enabled in rows] for rows in (old_groups, new_groups))
    if old_keys == new_keys or old_flags != new_flags:
        return {}
    for rows in (old_groups, new_groups):
        # A nonnegative key must be unambiguous. Only an inactive ASC row
        # can use the unassigned key -1, which never identifies a target.
        keys = [number for number, _, _ in rows if number >= 0]
        if (len(set(keys)) != len(keys)
                or any(number < 0 and (enabled or number != -1) for number, _, enabled in rows)):
            return {}
    if compact_input and set(old_keys) != set(range(len(old_keys))):
        return {}
    if compact_output and set(new_keys) != set(range(len(new_keys))):
        return {}
    old_members, new_members = members(before), members(after)
    if old_members.keys() != new_members.keys():
        return {}
    old_positions, new_positions = ({key: index for index, (key, _, enabled) in enumerate(rows) if enabled}
                                    for rows in (old_groups, new_groups))
    accepted = {}
    for owner, (old_key, old_path) in old_members.items():
        new_key, new_path = new_members[owner]
        old_target, new_target = old_positions.get(old_key), new_positions.get(new_key)
        if (old_target != new_target or (old_key >= 0 and old_target is None)
                or (new_key >= 0 and new_target is None)):
            return {}
        if old_target is not None and old_key != new_key and old_path == new_path:
            accepted[new_path] = rule
    for (old_key, old_path, enabled), (new_key, new_path, _) in zip(old_groups, new_groups, strict=True):
        if old_key != new_key and old_path == new_path:
            accepted[new_path] = rule if enabled else _ASC_UNUSED_GROUP_KEY
    return accepted


def _matched_scopes(earlier, later, groups, members, rule, *, compact_input=False, compact_output=False):
    accepted = {}
    for path in earlier.keys() & later.keys():
        try:
            accepted.update(_account_for_keys(earlier[path], later[path], groups, members, rule,
                                              compact_input=compact_input, compact_output=compact_output))
        except (IndexError, ValueError):
            # Leave partial or invalid syntax visible in the ordinary comparison.
            continue
    return accepted


def standalone_group_keys(before, after, *, format, family):
    """Keep lexical differences and account for keys with unchanged targets."""
    earlier_legacy, later_legacy = (tree.metadata.get('source_version') in _LEGACY_XML for tree in (before, after))
    if format == 'asc':
        scope = '/Library/Patterns/Pattern' if family == 'pattern' else '/Library/Components/Component/Pattern'
        earlier, later = ({row.path: row for row in tree.select(scope)} for tree in (before, after))
        groups, members = _asc_groups, _asc_members
    else:
        earlier, later = (_standalone_xml_patterns(tree) for tree in (before, after))
        groups, members = _xml_groups, _xml_footprint_members
    accepted = _matched_scopes(earlier, later, groups, members, 'standalone-footprint-group-keys',
                               compact_output=format == 'libxml' and later_legacy)
    if family == 'component':
        scope = '/Library/Components/Component/Part'
        earlier, later = ({row.path: row for row in tree.select(scope)} for tree in (before, after))
        groups, members = (_asc_groups, _asc_symbol_members) if format == 'asc' else (_xml_groups, _xml_symbol_members)
        accepted.update(_matched_scopes(earlier, later, partial(groups, symbol=True), members,
            'component-symbol-group-keys', compact_input=format == 'elixml' and earlier_legacy,
            compact_output=format == 'elixml' and later_legacy))
    return accepted


def footprint_group_members(reference, generated, left, right):
    """Capture the resolved members of groups with changed positions."""
    documents = tuple(getattr(doc, 'model', doc) for doc in (reference, generated))
    if any(not hasattr(doc, 'one') for doc in documents):
        return {}
    owners = {match['group'] for path in left.keys() & right.keys()
              if left[path] != right[path] and (match := _STORED_GROUP_COORDINATE.fullmatch(path)) is not None}
    result = {}
    for path in owners:
        try:
            groups = tuple(doc.one(path) for doc in documents)
            if not all(row['Enabled'] and row.has('Position') for row in groups):
                continue
            old, new = (tuple(use.source for use in row.incoming() if use.name == 'Group') for row in groups)
            members = {row.path for row in old}
            if members == {row.path for row in new}:
                result[path] = members
        except (ValueError, KeyError, LookupError):
            continue
    return result
