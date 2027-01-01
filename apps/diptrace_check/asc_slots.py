"""Align standalone ASC footprint records and verify saved slot references."""

from collections import Counter
from dataclasses import dataclass, replace
from decimal import Decimal
import re


DRAWING_SLOT_RULE = 'standalone-asc-inactive-drawing-slot'
CLEARED_DRAWING_SLOT_RULE = 'standalone-asc-cleared-drawing-slot'
PAD_SLOT_RULE = 'standalone-asc-pad-slot-renumbering'
RETIRED_PAD_RULE = 'standalone-asc-retired-pad-slot'
BOUNDARY_PAD_DEFAULTS_RULE = 'component-asc-boundary-pad-defaults'
RESERVED_PAD_CONTENT_RULE = 'component-asc-reserved-pad-content'
DORMANT_PAD_VACANCY_RULE = 'standalone-asc-dormant-pad-vacancy'
EMPTY_HOLE_BOUNDARY_RULE = 'standalone-asc-empty-hole-boundary'
HOLE_SLOT_RULE = 'standalone-asc-hole-slot-renumbering'
DORMANT_HOLE_VACANCY_RULE = 'standalone-asc-dormant-hole-vacancy'
UNATTACHED_PAD_BOUNDARIES_RULE = 'component-asc-unattached-pad-boundaries'
DETACHED_DIMENSION_RULE = 'standalone-asc-detached-dimension-selectors'
OMITTED_DIMENSION_RULE = 'standalone-asc-disabled-dimension-omission'
SYMBOL_SLOT_RULE = 'component-asc-symbol-slot-renumbering'
EMPTY_SYMBOL_DRAWING_RULE = 'component-asc-empty-symbol-drawing-slot'
OMITTED_SYMBOL_MEMBER_RULE = 'component-asc-disabled-symbol-omission'
RETAINED_DISABLED_MEMBER_RULE = 'standalone-asc-retained-disabled-member'
PCB_ASC_EMPTY_SHAPE_ROW = (0, 'N', 0, 0, 0, 0, 0, 0, 0, '', '', 'Y', 0, 0, 0, 0, 0, 0)
_SCALAR_FIELDS = frozenset(('Width', 'Layer', 'AllLayers', 'Group',
                            'TextHorz', 'TextVert', 'TextAlign', 'TextAngle', 'LineSpacing'))
_ASC_COMPONENT_PART = re.compile(r'(/Component\[\d+\])/Part\[')
_DIMENSION_PAD_FIELDS = {0: 'SubObject', 3: 'Object'}


def asc_component_model_path(path):
    return _ASC_COMPONENT_PART.sub(r'\1/Parts[1]/Part[', path, count=1)


def live_asc_group_zero(groups):
    return [group.values[:2] for group in groups if group.values[1:2] == (0,)] == [('Y', 0)]


def asc_cleared_slot_group_zero(groups):
    if live_asc_group_zero(groups):
        return True
    return (len(groups) == 1 and groups[0].values[:2] in (('N', -1), ('N', 0))
            and len(groups[0].items) == len(groups[0].arguments) == 4
            and all(atom.kind == 'number' and not atom.unit for atom in groups[0].arguments[1:]))


def asc_empty_hole_slot(row):
    return (row.kind == 'Hole' and not row.children() and row.values[:6] == ('N', 'N', 0, 0, 0, 0)
            and len(row.arguments) == 7 and row.values[6] in (-1, 0) and not any(atom.unit for atom in row.arguments))


def pcb_asc_empty_shape_slot(row):
    return (row.kind == 'Shape' and not row.children() and row.values == PCB_ASC_EMPTY_SHAPE_ROW
            and not any(atom.unit for atom in row.arguments))


@dataclass(frozen=True, slots=True)
class AscSlot:
    position: int
    active: bool
    path: str
    nodes: tuple


@dataclass(frozen=True, slots=True)
class DisabledAscSlots:
    count: int
    omitted: frozenset[int]
    compacted_first: bool = False


def _drawing_slots(table, *, tag='Shape', opening_boundary=False):
    rows = table.children()
    if len(rows) != len(table.items) or (rows and rows[0].kind != tag):
        return None
    starts = [i for i, row in enumerate(rows) if row.kind == tag]
    slots, ignored = [], Counter()
    active_count = 0
    for at, until in zip(starts, [*starts[1:], len(rows)]):
        header = rows[at]
        if (len(header.arguments) != 18 or header.children()
                or type(header.values[0]) is not int or header.values[0] < -1):
            return None
        kind = header.values[0]
        if opening_boundary and not slots:
            path = table.path+'/OpeningBoundary'
        elif kind > 0:
            active_count += 1
            path = f'{table.path}/{tag}[{active_count}]'
        else:
            key = active_count, kind
            ignored[key] += 1
            name = 'DeletedShape' if kind == -1 else 'BoundaryShape'
            path = f'{table.path}/InactiveSlots[{active_count+1}]/{name}[{ignored[key]}]'
        slots.append(AscSlot(len(slots), kind > 0, path, tuple(rows[at:until])))
    return slots


def _position(node):
    if node is not None and len(node.items) == len(node.arguments) == 1:
        token, = node.arguments
        if type(token.value) is int and token.kind == 'number' and not token.unit:
            return token.value
    return None


def _detached_dimension_end(dimension, side):
    modes = dimension.children('Connected'+side)
    return len(modes) == 1 and _position(modes[0]) == -1


def dimension_target_fields(dimension, *, include_pad_keys=True, include_drawing_keys=True):
    yield 'Enabled'
    for side in ('1', '2'):
        yield 'Connected'+side
        if not _detached_dimension_end(dimension, side):
            mode = _position(dimension.child('Connected'+side))
            pad_key = None if include_pad_keys else _DIMENSION_PAD_FIELDS.get(mode)
            drawing_key = 'SubObject' if not include_drawing_keys and mode == 1 else None
            for name in ('Object', 'SubObject', 'Point'):
                if name not in (pad_key, drawing_key):
                    yield name+side


def detached_dimension_selectors(first, last):
    if any(first.scalar(name) != last.scalar(name) for name in ('Enabled', 'Type', 'Layer', 'Locked')):
        return
    for side in ('1', '2'):
        if not (_detached_dimension_end(first, side) and _detached_dimension_end(last, side)):
            continue
        for name in ('Object', 'SubObject', 'Point'):
            old, new = (node.children(name+side) for node in (first, last))
            if len(old) != 1 or len(new) != 1:
                continue
            x, y = _position(old[0]), _position(new[0])
            if x is not None and y is not None and x != y:
                yield old[0].path+'/@0', new[0].path+'/@0'


def _pad_slots(table, attached, *, vacant_positions=()):
    rows = table.children()
    if len(rows) != len(table.items) or (attached and len(rows) == 1):
        return None
    active_count = 0
    inactive = Counter()
    slots = []
    for i, row in enumerate(rows):
        position = i if attached else i+1
        number = row.children('Number_New')
        if (row.kind != 'Pad' or len(row.arguments) != 5 or type(row.values[0]) is not int
                or row.values[0] != position or row.arguments[0].unit or len(number) != 1
                or _position(number[0]) is None):
            return None
        boundary = attached and i in (0, len(rows)-1)
        active = not boundary and _position(number[0]) == position
        if boundary:
            path = f'{table.path}/PadBoundary[{"first" if i == 0 else "last"}]'
        elif active:
            active_count += 1
            path = f'{table.path}/Pad[{active_count}]'
        elif position in vacant_positions:
            path = f'{table.path}/InactivePadSlots[{active_count+1}]/VacantPad[{position}]'
        else:
            gap = active_count+1
            inactive[gap] += 1
            path = f'{table.path}/InactivePadSlots[{gap}]/Pad[{inactive[gap]}]'
        slots.append(AscSlot(position, active, path, (row,)))
    return slots


def _pad_selectors(pattern, slots, attached, *, include_disabled_dimensions=False, dimensions=None):
    active = {slot.position: slot.path for slot in slots if slot.active}
    selections = []

    def add(owner, node, key, index=0):
        selections.append(((owner, active.get(key, ('unresolved', key))), node, index))

    if attached:
        for table in pattern.parent.select('Part/Pins'):
            pins = _enabled_slots(table, 'Pin', arguments=3)
            if pins is None:
                return None
            for slot in pins:
                number = slot.nodes[0].child('Number')
                key = _position(number)
                if key is None:
                    return None
                if key > 0:
                    add(('Pin', slot.path), number, key)
    rows = pattern.select('Dimensions/Dimension') if dimensions is None else dimensions
    for i, dim in enumerate(dim for dim in rows if include_disabled_dimensions or dim.scalar('Enabled') != 'N'):
        if dim.scalar('Enabled') not in ('Y', 'N'):
            return None
        for side in ('1', '2'):
            connected = dim.child('Connected'+side)
            mode = _position(connected)
            if connected is not None and mode is None:
                return None
            field = _DIMENSION_PAD_FIELDS.get(mode)
            if field is None:
                continue
            other = 'Object' if field == 'SubObject' else 'SubObject'
            selector = dim.child(field+side)
            key = _position(selector)
            if key is None:
                return None
            add(('Dimension', i, side, mode, dim.scalar(other+side), dim.scalar('Point'+side)), selector, key)
    for i, row in enumerate(pattern.select('InternalConnections/IntCon')):
        if (len(row.arguments) != len(row.items) or len(row.arguments) != 2
                or any(type(arg.value) is not int or arg.unit for arg in row.arguments)):
            return None
        for j, key in enumerate(row.values):
            add(('IntCon', i, j), row, key, j)
    return selections


def _unassigned_pad_keys(row, *, allow_empty_group_zero=False):
    if _position(row.child('Number')) != -1 or _position(row.child('Number_New')) != -1:
        return False
    group = _position(row.child('Group'))
    if group == 0 and allow_empty_group_zero:
        table = row.parent.parent.child('Pattern_Groups')
        return table is not None and not table.items
    return group == -1


def _unassigned_pad(slot):
    row, = slot.nodes
    return _unassigned_pad_keys(row) and _position(row.child('PadTerminalCount')) == 0


def _retired_pad(slot):
    row, = slot.nodes
    block = row.child('PadTerminalCount')
    if not _unassigned_pad_keys(row, allow_empty_group_zero=True) or block is None or len(block.arguments) != 1:
        return False
    count = block.arguments[0]
    terminals = block.children()
    return (type(count.value) is int and count.kind == 'number' and not count.unit
            and count.value == len(terminals) == len(block.items)-1
            and all(terminal.kind == 'PadTerminal' and not terminal.arguments for terminal in terminals))


def _protected_retired_pad_targets(before, after):
    if after is None or [row[0] for row in before] != [row[0] for row in after]:
        return {target for (_, target), _, _ in before}
    protected = set()
    for selectors in (before, after):
        for (owner, target), key, _ in selectors:
            if owner[0] == 'Dimension' and key.parent.scalar('Enabled') == 'N':
                _, _, _, mode, object_key, anchor = owner
                # The verified pad anchors retain the unavailable position
                # independently of the retired pad's geometry.
                if mode == object_key == 0 and anchor in (0, 3, 4, 5, 6, 7, 8, 34):
                    continue
            protected.add(target)
    return protected


def _blank_reserved_pad(slot):
    row, = slot.nodes
    return (row.values[1:] == ('', '', 0, 0) and row.scalar('PadShape_New') == 0
            and all(row.scalar(name) in (-1, 0) for name in ('PadWidth_New', 'PadHeight_New'))
            and not any(contour.items for name in ('Point', 'PadPoints_New') for contour in row.children(name)))


_EMPTY_ATTACHMENT_PAD_FIELDS = {
    **dict.fromkeys(('Number', 'Number_New', 'CustomSwell', 'CustomShrink', 'CustomSwell_New', 'CustomShrink_New',
                     'PadWidth', 'PadHeight', 'PadHole', 'PadHoleH', 'PadHoleType', 'PadShape', 'PadShape_New',
                     'PadAngle', 'PadShape_X', 'PadShape_Y', 'PadCorner', 'PadWidth_New', 'PadHeight_New',
                     'PadTerminalCount', 'PadMask_TopSegments', 'PadMask_BotSegments'), (0,)),
    **dict.fromkeys(('Inverted', 'Locked', 'Sided', 'SurfacePad', 'Standard'), ('N',)),
    **dict.fromkeys(('DisableTopMask', 'DisableBottomMask', 'DisableTopPaste', 'DisableBottomPaste'), ('N', 0, 0)),
    'Group': (-1,), 'Point': (), 'PadMask_Percent': (50,), 'PadMask_EdgeGap': (Decimal('.9'),),
    'PadMask_SegmentGap': (Decimal('.6'),), 'PadMask_SegmentSide': (3,),
}
_BOUNDARY_MASK_FIELDS = ('CustomSwell', 'CustomShrink', 'CustomSwell_New', 'CustomShrink_New')
_BOUNDARY_PASTE_FIELDS = ('PadMask_Percent', 'PadMask_EdgeGap', 'PadMask_SegmentGap', 'PadMask_SegmentSide')
_BOUNDARY_DIMENSION_FIELDS = ('PadWidth', 'PadHeight', 'PadWidth_New', 'PadHeight_New', 'PadHole', 'PadHoleH')
_RETIRED_BOUNDARY_PAD_FIELDS = {**_EMPTY_ATTACHMENT_PAD_FIELDS, 'Number': (-1,), 'Number_New': (-1,)}
_INHERITED_BOUNDARY_PAD_FIELDS = {**_EMPTY_ATTACHMENT_PAD_FIELDS, 'Number': (-1,), 'Number_New': (-1,),
                                  **dict.fromkeys(_BOUNDARY_MASK_FIELDS, (-1000,))}
_STANDARD_BOUNDARY_PAD_FIELDS = {**_INHERITED_BOUNDARY_PAD_FIELDS, 'Group': (0,), 'Standard': ('Y',),
                                 **dict.fromkeys(_BOUNDARY_DIMENSION_FIELDS, (-1,))}
_ZEROED_BOUNDARY_PAD_FIELDS = {**_INHERITED_BOUNDARY_PAD_FIELDS, 'Group': (0,),
                               **dict.fromkeys((*_BOUNDARY_MASK_FIELDS, *_BOUNDARY_PASTE_FIELDS), (0,))}
_FULLY_ZEROED_BOUNDARY_PAD_FIELDS = {**_ZEROED_BOUNDARY_PAD_FIELDS, 'Number': (0,), 'Number_New': (0,)}


def _boundary_pad_fields(slot, *, allow_padded_number=False):
    row, = slot.nodes
    header = row.values
    if allow_padded_number and isinstance(header[2], str) and not header[2].strip(' '):
        header = (*header[:2], '', *header[3:])
    fields = row.children()
    if (header != (slot.position, '', '', 0, 0) or any(value.unit for value in row.arguments)
            or len(row.items) != len(fields) + 5 or len({field.kind for field in fields}) != len(fields)
            or any(field.children() or any(value.unit for value in field.arguments) for field in fields)):
        return None
    return {field.kind: field.values for field in fields}


def _unselected_pad_positions(pattern, slots, positions, *, vacant_pin_slot=None):
    # Pin key zero is unassigned. Positive pin keys and both live and dormant
    # dimension selectors can still identify an unavailable pad position.
    selectors = _pad_selectors(pattern, slots, True, include_disabled_dimensions=True)
    targets = {('unresolved', position) for position in positions}
    return selectors is not None and all(
        target not in targets or (owner[0] == 'Pin' and target == ('unresolved', vacant_pin_slot))
        for (owner, target), _, _ in selectors)


def _boundary_default_pairs(first, last):
    a, b = (slot.nodes[0] for slot in (first, last))
    if {_position(a.child('Group')), _position(b.child('Group'))} != {-1, 0}:
        return ()
    groups = tuple(tuple(row.values for row in pad.parent.parent.select('Pattern_Groups/pt')) for pad in (a, b))
    if groups[0] != groups[1]:
        return ()
    old, new = map(_boundary_pad_fields, (first, last))
    cleared = (_FULLY_ZEROED_BOUNDARY_PAD_FIELDS,) if groups[0] else (
        _ZEROED_BOUNDARY_PAD_FIELDS, _FULLY_ZEROED_BOUNDARY_PAD_FIELDS)

    def cleared_boundary(fields):
        if fields in cleared:
            return True
        if fields is None or fields.get('Inverted') not in (('N',), ('Y',)):
            return False
        angle = fields.get('PadAngle', ())
        # A completely cleared row can carry the empty slot's old transform.
        return (len(angle) == 1 and type(angle[0]) in (int, Decimal)
                and fields | {'Inverted': ('N',), 'PadAngle': (0,)} == _FULLY_ZEROED_BOUNDARY_PAD_FIELDS)

    profiles = (old, new), (new, old)
    if not groups[0] and (_STANDARD_BOUNDARY_PAD_FIELDS, _INHERITED_BOUNDARY_PAD_FIELDS) in profiles:
        fields = ('Group', 'Standard', *_BOUNDARY_DIMENSION_FIELDS)
    elif any(earlier == _INHERITED_BOUNDARY_PAD_FIELDS and cleared_boundary(saved) for earlier, saved in profiles):
        fields = ('Number', 'Number_New', 'Group', 'Inverted', 'PadAngle', *_BOUNDARY_MASK_FIELDS, *_BOUNDARY_PASTE_FIELDS)
    else:
        return ()
    return tuple((a.one(field).path+'/@0', b.one(field).path+'/@0')
                 for field in fields if old[field] != new[field])


def _closing_pad_replaces_dormant_slot(before, after, old_slots, new_slots):
    closing = new_slots[-1]
    if (closing.position >= old_slots[-1].position or not _retired_pad(old_slots[closing.position])
            or not _blank_dormant_pad(closing, attached=True)):
        return False
    original = _pad_selectors(before, old_slots, True, include_disabled_dimensions=True)
    saved = _pad_selectors(after, new_slots, True, include_disabled_dimensions=True)
    target = ('unresolved', closing.position)
    # Compaction can put the closing row at a position still written by a
    # disabled pad-level endpoint. The old payload is unavailable on both sides.
    return (original is not None and saved is not None
            and any(key == target for (_, key), _, _ in original)
            and target not in _protected_retired_pad_targets(original, saved))


def _padless_boundary_default_pairs(before, after, a, b):
    """Compare the two vacant pad rows of a retained footprint."""
    if len(a) != 2 or len(b) != 2:
        return ()
    preset = (_EMPTY_ATTACHMENT_PAD_FIELDS, _RETIRED_BOUNDARY_PAD_FIELDS)
    inherited = (_INHERITED_BOUNDARY_PAD_FIELDS,) * 2
    for left, right in ((a, b), (b, a)):
        if (tuple(_boundary_pad_fields(slot, allow_padded_number=True) for slot in left) == preset
                and tuple(map(_boundary_pad_fields, right)) == inherited):
            break
    else:
        return ()
    if not all(_unselected_pad_positions(owner, slots, (0, 1), vacant_pin_slot=1)
               for owner, slots in ((before, a), (after, b))):
        return ()
    pairs = []
    for earlier, written in zip(a, b, strict=True):
        old, = earlier.nodes
        new, = written.nodes
        if old.values[2] != new.values[2]:
            pairs.append((old.path+'/@2', new.path+'/@2'))
        pairs.extend((old.one(field).path+'/@0', new.one(field).path+'/@0')
                     for field in ('Number', 'Number_New', *_BOUNDARY_MASK_FIELDS)
                     if old.scalar(field) != new.scalar(field))
    return pairs


def _unattached_pad_boundaries(table, current, a, b):
    if (len(a), len(b)) not in ((0, 2), (2, 0)) or table.parent.values != ('',):
        return set()
    pads = a or b
    first, last = map(_boundary_pad_fields, pads)
    empty = _EMPTY_ATTACHMENT_PAD_FIELDS
    standard = first == empty and last in (empty, _RETIRED_BOUNDARY_PAD_FIELDS)
    cleared = first == last == _FULLY_ZEROED_BOUNDARY_PAD_FIELDS and not any(
        owner.parent.select('Pattern_Groups/pt') for owner in (table, current))
    if not (standard or cleared):
        return set()
    # Either verified empty layout can share its closing position with a
    # dangling pin key. The selector comparison verifies that the same key
    # stays unresolved when the row disappears.
    pin_slot = pads[-1].position
    positions = [slot.position for slot in pads]
    for owner, slots in ((table, a), (current, b)):
        if not _unselected_pad_positions(owner.parent, slots, positions, vacant_pin_slot=pin_slot):
            return set()
    return {slot.path for slot in pads}


def matching_pad_references(before, after, slots, attached, *, require_dormant=False, dimensions=(None, None)):
    footprints = tuple(zip((before, after), slots, strict=True))
    layers = [_layer_targets(pattern, pads, field='Pads') for pattern, pads in footprints]
    selectors = [_pad_selectors(pattern, pads, attached, include_disabled_dimensions=require_dormant, dimensions=rows)
                 for (pattern, pads), rows in zip(footprints, dimensions, strict=True)]
    if (None not in layers and layers[0][0] == layers[1][0] and None not in selectors
            and [ref[0] for ref in selectors[0]] == [ref[0] for ref in selectors[1]]):
        if not require_dormant and any(row.scalar('Enabled') == 'N' for row in before.select('Dimensions/Dimension')):
            complete = [_pad_selectors(pattern, pads, attached, include_disabled_dimensions=True, dimensions=rows)
                        for (pattern, pads), rows in zip(footprints, dimensions, strict=True)]
            if None not in complete and [ref[0] for ref in complete[0]] == [ref[0] for ref in complete[1]]:
                selectors = complete
        return layers, selectors
    return None


def _blank_dormant_pad(slot, attached):
    blank = _INHERITED_BOUNDARY_PAD_FIELDS
    if not attached:
        blank = {('Points' if name == 'Point' else name): value for name, value in blank.items()}
    return _boundary_pad_fields(slot) == blank


def _dormant_pad_vacancies(before, after, old_slots, new_slots, attached):
    original = {slot.path: slot.position for slot in old_slots}
    candidates = [slot for slot in new_slots if not slot.active and '/InactivePadSlots[' in slot.path
                  and original.get(slot.path) != slot.position]
    if not candidates:
        return set()
    unavailable = []
    for pattern, slots in ((before, old_slots), (after, new_slots)):
        selectors = _pad_selectors(pattern, slots, attached, include_disabled_dimensions=True)
        if selectors is None:
            return set()
        unavailable.append({(owner, target) for (owner, target), field, _ in selectors
                            if owner[0] == 'Dimension' and field.parent.scalar('Enabled') == 'N'
                            and isinstance(target, tuple) and target[0] == 'unresolved'})
    matched = {key for _, (_, key) in unavailable[0] & unavailable[1]}
    if not matched:
        return set()
    return {slot.position for slot in candidates if slot.position in matched and _blank_dormant_pad(slot, attached)}


def _replaced_dormant_pads(old, new, attached):
    inactive = {slot.path: slot for slot in new if '/InactivePadSlots[' in slot.path}
    return {slot.path for slot in old if (peer := inactive.get(slot.path)) is not None
            and slot.position == peer.position and _blank_dormant_pad(peer, attached)
            and not _blank_dormant_pad(slot, attached)}


def pad_slot_projections(before, after, scope, family, *, model_equal, model_agrees, unattached=(),
                         omitted_asc_slots=None):
    """Pair surviving pads and verify selectors before accepting slot compaction."""
    attached = family == 'component'
    saved = {table.path: table for table in after.select(scope+'/Pads')}
    for table in before.select(scope+'/Pads'):
        current = saved.get(table.path)
        if current is None or current.parent.values != table.parent.values:
            continue
        a, b = _pad_slots(table, attached), _pad_slots(current, attached)
        if a is None or b is None:
            continue
        boundary_pairs, default_pairs = [], []
        padless_defaults = ()
        if attached and a and b:
            boundary_pairs = [(first, last) for first, last in ((a[0], b[0]), (a[-1], b[-1]))
                              if _unassigned_pad(first) and _unassigned_pad(last)
                              and not _blank_reserved_pad(first) and _blank_reserved_pad(last)]
            default_pairs = [(first, last, pairs) for first, last in ((a[0], b[0]), (a[-1], b[-1]))
                             if (pairs := _boundary_default_pairs(first, last))]
            padless_defaults = _padless_boundary_default_pairs(table.parent, current.parent, a, b)
        replaced = _replaced_dormant_pads(a, b, attached)
        if (not (boundary_pairs or default_pairs or padless_defaults or replaced)
                and [slot.active for slot in a] == [slot.active for slot in b]):
            continue
        old, new = ([slot for slot in rows if slot.active] for rows in (a, b))
        names = [[(slot.nodes[0].values[1:3], slot.nodes[0].scalar('PadShape_New')) for slot in rows]
                 for rows in (old, new)]
        if names[0] != names[1]:
            continue

        links, defaults, omitted, reserved, vacancies = [], [], set(), set(), set()
        verified = False
        # Check the physical pads here and their layer and attachment targets below.
        # A drawing coordinate elsewhere in the footprint has its own comparison.
        if model_equal or (model_agrees is not None and model_agrees(table.path)):
            if matches := matching_pad_references(
                table.parent, current.parent, (a, b), attached, require_dormant=bool(padless_defaults)
            ):
                verified = True
                layers, selectors = matches
                if attached and table.parent.path in unattached:
                    omitted = _unattached_pad_boundaries(table, current, a, b)
                    if omitted:
                        yield (table, current, a, b, omitted, reserved, links, defaults, vacancies,
                               UNATTACHED_PAD_BOUNDARIES_RULE, verified)
                        continue
                for first, last, pairs in default_pairs:
                    if not _unselected_pad_positions(table.parent, a, (first.position,)):
                        continue
                    if (_unselected_pad_positions(current.parent, b, (last.position,))
                            or (first is a[-1] and last is b[-1]
                                and (model_equal or (model_agrees is not None
                                                     and model_agrees(table.parent.path+'/Dimensions[1]')))
                                and _closing_pad_replaces_dormant_slot(table.parent, current.parent, a, b))):
                        defaults.extend(pairs)
                defaults.extend(padless_defaults)
                links = [(x.path+'/@0', y.path+'/@0')
                         for x, y in zip(layers[0][1], layers[1][1]) if x.values != y.values]
                links.extend((f'{x.path}/@{i}', f'{y.path}/@{j}')
                             for (_, x, i), (_, y, j) in zip(*selectors) if x.values[i] != y.values[j])
                for first, last in zip(old, new):
                    if first.position == last.position:
                        continue
                    x, = first.nodes
                    y, = last.nodes
                    links.append((x.path+'/@0', y.path+'/@0'))
                    for field in ('Number_New', 'Number'):
                        left, right = x.child(field), y.child(field)
                        if _position(left) == first.position and _position(right) == last.position:
                            links.append((left.path+'/@0', right.path+'/@0'))
                vacant_positions = _dormant_pad_vacancies(table.parent, current.parent, a, b, attached)
                vacancies = set()
                if vacant_positions:
                    old_paths = {slot.path for slot in a}
                    collisions = {slot.position for slot in b
                                  if slot.position in vacant_positions and slot.path in old_paths}
                    if collisions:
                        # The saved selector owns the vacancy independently
                        # of any retired pad previously in that gap.
                        b = _pad_slots(current, attached, vacant_positions=collisions)
                        replaced = _replaced_dormant_pads(a, b, attached)
                    vacancies = {slot.path for slot in b if slot.position in vacant_positions}
                if attached and a and b and a[-1].position != b[-1].position:
                    links.append((a[-1].nodes[0].path+'/@0', b[-1].nodes[0].path+'/@0'))
                retained = {slot.path for slot in b}
                candidates = [slot for slot in a if (slot.path not in retained or slot.path in replaced)
                              and '/InactivePadSlots[' in slot.path and _retired_pad(slot)]
                if candidates or boundary_pairs:
                    # Check all surviving selectors. A verified binary omission can remove
                    # the only disabled dimension that still named a retired pad position.
                    dimensions = (None, None)
                    if omitted_asc_slots and (model_equal or
                            (model_agrees is not None and model_agrees(table.parent.path))):
                        dimensions = _retained_dimension_rows(table.parent, current.parent, omitted_asc_slots,
                                                              compacted_first=False)
                    saved_selectors = None if dimensions is None else _pad_selectors(
                        table.parent, a, attached, include_disabled_dimensions=True, dimensions=dimensions[0])
                    if saved_selectors is not None:
                        targets = {owner_target[1] for owner_target, _, _ in saved_selectors}
                        reopened_selectors = _pad_selectors(current.parent, b, attached, include_disabled_dimensions=True,
                                                            dimensions=dimensions[1])
                        protected = _protected_retired_pad_targets(saved_selectors, reopened_selectors)
                        dimensions_agree = model_equal or (bool(targets - protected) and model_agrees is not None
                                                          and model_agrees(table.parent.path+'/Dimensions[1]'))
                        remaining = {slot.position: slot for slot in b}
                        for slot in candidates:
                            key = ('unresolved', slot.position)
                            if key in targets:
                                peer = remaining.get(slot.position)
                                if key in protected or (peer is not None and not _blank_dormant_pad(peer, attached)):
                                    continue
                                # A dormant pad-level endpoint does not select a former terminal.
                                # Require the dimension data to agree before omitting that payload.
                                if not _unassigned_pad(slot) and not dimensions_agree:
                                    continue
                            elif slot.path in replaced:
                                continue
                            omitted.add(slot.path)
                        for first, last in boundary_pairs:
                            selected = targets.intersection((('unresolved', first.position), ('unresolved', last.position)))
                            if not selected or (first is a[-1] and last is b[-1] and first.position == last.position
                                    and dimensions_agree and selected.isdisjoint(protected) and _retired_pad(first)
                                    and _blank_dormant_pad(last, attached)):
                                reserved.add(first.path)
        yield table, current, a, b, omitted, reserved, links, defaults, vacancies, RETIRED_PAD_RULE, verified


def _hole_slots(table, vacant_positions=(), *, paired_boundaries=()):
    rows = table.children()
    if len(rows) != len(table.items) or any(row.kind != 'Hole' or len(row.values) != 7 or row.children()
                                           for row in rows):
        return None
    blank = ('N', 'N', 0, 0, 0, 0)
    groups = table.parent.select('Pattern_Groups/pt')
    live_zero_group = live_asc_group_zero(groups)
    last = len(rows)-1
    slots, boundaries, vacancies = [], {}, {}
    stored = 0
    for i, row in enumerate(rows):
        values = row.values
        grouped_tail = i > 0 and i == last and live_zero_group
        if (i in (0, last) and values[:6] == blank
                and (values[6] == -1 or values[6] == 0 and (not groups or grouped_tail or i in paired_boundaries))):
            path = f'{table.path}/HoleBoundary[{"first" if i == 0 else "last"}]'
            boundaries[path] = row
        elif i in vacant_positions and values == (*blank, -1):
            path = f'{table.path}/VacantHoleSlot[{i}]'
            vacancies[i] = path
        else:
            stored += 1
            path = f'{table.path}/Hole[{stored}]'
        slots.append(AscSlot(i, values[0] == 'Y', path, (row,)))
    return slots, boundaries, vacancies


def _retained_dimension_rows(first, last, omitted_asc_slots, *, compacted_first=None):
    tables = first.child('Dimensions'), last.child('Dimensions')
    rows = tuple(table.children('Dimension') if table is not None else () for table in tables)
    if any(table is None for table in tables):
        return rows
    expected = omitted_asc_slots.get(tables[0].path)
    if expected is None or (compacted_first is not None and expected.compacted_first != compacted_first):
        return rows
    a, b = (_enabled_slots(table, 'Dimension') for table in tables)
    if a is None or b is None or not (omitted := _omitted_disabled_slots(a, b, expected)):
        return None
    if expected.compacted_first:
        return rows[0], [slot.nodes[0] for slot in b if slot.path not in omitted]
    return [slot.nodes[0] for slot in a if slot.path not in omitted], rows[1]


def _align_retained_holes(retained, slots, expected, table_path):
    """Give surviving holes the same address on both sides of the comparison."""
    first, last = retained
    if expected is None or not expected.compacted_first:
        return first, last, slots, set()
    disabled = {index for index, slot in enumerate(last, 1) if not slot.active}
    if len(last) != expected.count or disabled != expected.omitted or any(not slot.active for slot in first):
        return None
    live = [slot for slot in last if slot.active]
    if len(first) != len(live):
        return None
    by_position = {new.position: replace(new, path=old.path) for old, new in zip(first, live, strict=True)}
    omitted = {slot.position: replace(slot, path=f'{table_path}/DisabledHole[{index}]')
               for index, slot in enumerate(last, 1) if index in disabled}
    by_position.update(omitted)
    aligned_live = [by_position[slot.position] for slot in live]
    aligned_slots = [by_position.get(slot.position, slot) for slot in slots]
    return first, aligned_live, aligned_slots, {slot.path for slot in omitted.values()}


def _same_hole_position(first, last, coordinate_agrees):
    a, b = first.nodes[0], last.nodes[0]
    if a.values == b.values:
        return True
    if a.values[:2] != b.values[:2] or a.values[4:] != b.values[4:]:
        return False
    return all(x.kind == y.kind == 'number' and not x.unit and not y.unit
               and (x.value == y.value or coordinate_agrees(a.path+f'/@{index}', b.path+f'/@{index}')
                    or (not first.active and not last.active and abs(x.value-y.value) <= Decimal('.0001')))
               for index, (x, y) in enumerate(zip(a.arguments[2:4], b.arguments[2:4], strict=True), 2))


def _paired_cleared_hole_boundaries(first, last, dimensions):
    before, after = first.children(), last.children()
    if not before or len(before) != len(after):
        return ()
    owners = first.parent, last.parent
    candidates = {i for i in {0, len(before)-1}
                  if all(map(asc_empty_hole_slot, (before[i], after[i]))) and before[i].values[6] != after[i].values[6]
                  and all(row.values[6] == -1 or asc_cleared_slot_group_zero(owner.select('Pattern_Groups/pt'))
                          for row, owner in zip((before[i], after[i]), owners, strict=True))}
    if not candidates:
        return candidates
    selected = {point.values[0] for owner in owners for point in owner.select('Layers/Layer/Holes/pt')
                if len(point.values) == 1}
    selected.update(row.scalar('SubObject'+side) for rows in dimensions for row in rows for side in ('1', '2')
                    if row.scalar('Connected'+side) == 2)
    return candidates - selected


def hole_boundary_projections(before, after, scope, *, model_equal, model_agrees, coordinate_agrees,
                              omitted_asc_slots=None):
    """Match stored holes and their selectors through changes to saved slots."""
    omitted_asc_slots = omitted_asc_slots or {}
    saved = {table.path: table for table in after.select(scope+'/Holes')}
    for table in before.select(scope+'/Holes'):
        current = saved.get(table.path)
        if current is None or table.parent.values != current.parent.values:
            continue
        if [row.values for row in table.children()] == [row.values for row in current.children()]:
            continue
        same_pattern = model_equal or model_agrees is not None and model_agrees(table.parent.path)
        if not (same_pattern or model_agrees is not None and model_agrees(table.path)):
            continue
        dimension_rows = _retained_dimension_rows(table.parent, current.parent, omitted_asc_slots)
        if dimension_rows is None:
            continue
        paired = _paired_cleared_hole_boundaries(table, current, dimension_rows)
        old, new = (_hole_slots(node, paired_boundaries=paired) for node in (table, current))
        if old is None or new is None:
            continue
        selectors = [_dimension_targets(node.parent, roster[0], mode=2, preserve_dormant=True,
                                        include_inactive_storage=False, dimensions=rows)
                     for node, roster, rows in zip((table, current), (old, new), dimension_rows, strict=True)]
        if None in selectors:
            continue
        unavailable = [{(ordinal, side, target[1], point, obj)
                        for ordinal, side, _, target, point, obj in targets if isinstance(target, tuple)}
                       for targets, _ in selectors]
        keys = {key for _, _, key, _, _ in unavailable[0] & unavailable[1]}
        if keys:
            old, new = (_hole_slots(node, keys, paired_boundaries=paired) for node in (table, current))
        a, old_boundaries, old_vacancies = old
        b, new_boundaries, new_vacancies = new
        retained = [[slot for slot in slots if slot.path not in boundaries and slot.position not in vacancies]
                    for slots, boundaries, vacancies in (old, new)]
        aligned = _align_retained_holes(retained, b, omitted_asc_slots.get(table.path), current.path)
        if aligned is None:
            continue
        first, last, b, disabled = aligned
        boundaries = old_boundaries.keys() ^ new_boundaries.keys()
        if not same_pattern or [slot.nodes[0].values for slot in first] != [slot.nodes[0].values for slot in last]:
            # The trailing placeholder leaves the retained row addresses fixed.
            # Keep their independently printed positions in the comparison.
            if (boundaries != {table.path+'/HoleBoundary[last]'} or disabled or old_vacancies != new_vacancies
                    or len(first) != len(last)
                    or any(old.position != new.position or not _same_hole_position(old, new, coordinate_agrees)
                           for old, new in zip(first, last, strict=True))):
                continue
        layers = (_layer_targets(table.parent, a, field='Holes'), _layer_targets(current.parent, b, field='Holes'))
        changed_vacancies = old_vacancies.keys() ^ new_vacancies.keys()
        dimensions = [_dimension_targets(pattern, slots, mode=2, preserve_dormant=True, vacant_keys=changed_vacancies,
                                         dimensions=rows)
                      for pattern, slots, rows in zip((table.parent, current.parent), (a, b), dimension_rows, strict=True)]
        if any(x is None or y is None or x[0] != y[0] for x, y in (layers, dimensions)):
            continue
        links = [(x.path+'/@0', y.path+'/@0') for first, last in (layers, dimensions)
                 for x, y in zip(first[1], last[1], strict=True) if x.values != y.values]
        shared = old_boundaries.keys() & new_boundaries.keys()
        groups = [(old_boundaries[p].path+'/@6', new_boundaries[p].path+'/@6') for p in sorted(shared)
                  if old_boundaries[p].values != new_boundaries[p].values]
        moved = any(old.position != new.position for old, new in zip(first, last, strict=True))
        vacancies = {old_vacancies.get(key) or new_vacancies[key] for key in changed_vacancies}
        yield table, current, a, b, boundaries, disabled, vacancies, groups, links, moved


def _layer_targets(pattern, slots, *, field='Shapes'):
    active = {slot.position: slot.path for slot in slots if slot.active}
    targets, rows = [], []
    for layer in pattern.select('Layers/Layer'):
        collection = layer.children(field)
        number = _position(layer.child('Number'))
        enabled = layer.scalar('Enabled')
        if len(collection) > 1 or number is None or enabled not in ('Y', 'N'):
            return None
        points = collection[0].children() if collection else ()
        if collection and len(collection[0].items) != len(points):
            return None
        selected = []
        for point in points:
            at = _position(point)
            if point.kind != 'pt' or at not in active:
                return None
            selected.append(active[at])
            rows.append(point)
        targets.append((number, enabled, bool(collection), tuple(selected)))
    return targets, rows


def _dimension_targets(pattern, slots, *, mode=1, preserve_dormant=False, include_inactive_storage=True, dimensions=None,
                       vacant_keys=()):
    targets, rows = [], []
    dimensions = pattern.select('Dimensions/Dimension') if dimensions is None else dimensions
    for ordinal, dimension in enumerate(dimensions):
        enabled = dimension.scalar('Enabled')
        if enabled == 'N' and not preserve_dormant:
            continue
        if enabled not in ('Y', 'N'):
            return None
        for side in ('1', '2'):
            if dimension.scalar('Connected'+side) != mode:
                continue
            field = dimension.child('SubObject'+side)
            at = _position(field)
            if at is None:
                return None
            target = slots[at] if 0 <= at < len(slots) else None
            owner = (ordinal, side, enabled) if preserve_dormant else (side,)
            if target is None or not target.active:
                if enabled != 'N':
                    return None
                # An unavailable dormant key still owns its saved selector.
                saved = None
                if target and include_inactive_storage and at not in vacant_keys:
                    saved = target.path, target.nodes[0].values
                selection = ('unavailable', at, saved)
            else:
                selection = target.path
                rows.append(field)
            targets.append((*owner, selection, dimension.scalar('Point'+side), dimension.scalar('Object'+side)))
    return targets, rows


def drawing_frame_references_match(before, after, dimensions):
    """Verify every drawing selector used by the footprint coordinate proof."""
    patterns = before, after
    if not any(dimension.scalar('Connected'+side) == 1 for rows in dimensions
               for dimension in rows for side in ('1', '2')):
        return True
    slots = tuple(_drawing_slots(pattern.one('Shapes')) for pattern in patterns)
    if None in slots:
        return False
    # An unchanged unavailable selector identifies no physical point in either
    # frame. Comparison of the inactive slot's saved content is separate.
    references = [(_layer_targets(pattern, drawings),
                   _dimension_targets(pattern, drawings, preserve_dormant=True, include_inactive_storage=False,
                                      dimensions=rows))
                  for pattern, drawings, rows in zip(patterns, slots, dimensions, strict=True)]
    return all(old is not None and new is not None and old[0] == new[0] for old, new in zip(*references))


def _enabled_slots(table, kind, *, arguments=0):
    rows = table.children()
    if len(rows) != len(table.items):
        return None
    active_count = 0
    inactive = Counter()
    slots = []
    for position, row in enumerate(rows):
        enabled = row.scalar('Enabled')
        if row.kind != kind or len(row.arguments) != arguments or enabled not in ('Y', 'N'):
            return None
        if arguments and (type(row.values[0]) is not int or row.values[0] != position or row.arguments[0].unit):
            return None
        if enabled == 'Y':
            active_count += 1
            path = f'{table.path}/{kind}[{active_count}]'
        else:
            gap = active_count + 1
            inactive[gap] += 1
            path = f'{table.path}/Disabled{table.kind}[{gap}]/{kind}[{inactive[gap]}]'
        slots.append(AscSlot(position, enabled == 'Y', path, (row,)))
    return slots


def dimension_slot_projections(before, after, scope, *, omitted_asc_slots=None):
    """Align surviving dimensions and identify disabled slots named by an omission."""
    saved = {table.path: table for table in after.select(scope+'/Dimensions')}
    for table in before.select(scope+'/Dimensions'):
        current = saved.get(table.path)
        if current is None or table.parent.values != current.parent.values:
            continue
        a, b = (_enabled_slots(node, 'Dimension') for node in (table, current))
        if a is None or b is None:
            continue
        order = tuple(tuple(slot.active for slot in side) for side in (a, b))
        if order[0] == order[1]:
            continue
        identity = tuple(tuple((row.scalar('Type'), row.scalar('Layer'))
                               for slot in side if slot.active for row in slot.nodes) for side in (a, b))
        if identity[0] == identity[1]:
            omitted = set()
            if omitted_asc_slots and (expected := omitted_asc_slots.get(table.path)):
                omitted = _omitted_disabled_slots(a, b, expected)
            yield table, current, a, b, omitted


def _symbol_layer_slots(part, field, layer_number, slots):
    layers = part.select('Layers/Layer')
    if (len(layers) != 2 or [_position(row.child('Number')) for row in layers] != [0, 1]
            or any(row.scalar('Enabled') != 'Y' for row in layers)):
        return None
    own = layers[layer_number].children(field)
    other = layers[1-layer_number].children(field)
    if len(own) != 1 or len(other) != 1 or other[0].items:
        return None
    table, = own
    points = table.children()
    members = []
    for slot in slots[1:-1]:
        if not slot.active:
            continue
        if field == 'Shapes':
            kind = _position(slot.nodes[0].child('Type'))
            if kind is None:
                return None
            if kind <= 0:
                continue
        members.append(slot)
    if (len(points) != len(table.items) or any(row.kind != 'pt' for row in points)
            or [_position(row) for row in points] != [slot.position for slot in members]):
        return None
    ordinals = {slot.path: i for i, slot in enumerate((slot for slot in slots if slot.active), 1)}
    return table, [AscSlot(member.position, True, f'{table.path}/pt[{ordinals[member.path]}]', (point,))
                   for member, point in zip(members, points)]


def _empty_symbol_drawing(slot):
    row, = slot.nodes
    if (slot.active or row.scalar('Type') != 0 or row.scalar('Locked', 'N') != 'N'
            or row.scalar('Group') != -1 or row.scalar('Name', '') != ''):
        return False
    if any(field.items for name in ('Points', 'Points_New') for field in row.children(name)):
        return False
    return all(not field.arguments and all(line.kind == 'pt' and len(line.items) == 1 and line.values == ('',)
                                          for line in field.children())
               for name in ('TextLines', 'TextLine') for field in row.children(name))


def _same_secondary_part(first, last):
    a, b = (part.parent.child('Part') for part in (first, last))
    name = first.scalar('PartName')
    return (first is not a and last is not b and a.values == b.values
            and isinstance(name, str) and name != '' and name == last.scalar('PartName'))


def _omitted_disabled_slots(earlier, saved, expected, *, ignore_empty_drawings=False):
    full, compact = (saved, earlier) if expected.compacted_first else (earlier, saved)
    old, new = ([slot for slot in pair if not _empty_symbol_drawing(slot)] if ignore_empty_drawings else pair
                for pair in (full, compact))
    disabled = {index: slot.path for index, slot in enumerate(old, 1) if not slot.active}
    if len(old) == expected.count and disabled.keys() == expected.omitted and all(slot.active for slot in new):
        omitted = set(disabled.values())
        if omitted.isdisjoint(slot.path for slot in compact):
            return omitted
    return set()


def _inactive_symbol_pin_positions(first, last):
    tables = first.child('Pins'), last.child('Pins')
    if None in tables:
        return ()
    before, after = (_enabled_slots(table, 'Pin', arguments=3) for table in tables)
    if before is None or after is None or len(before) != len(after):
        return ()
    identity = ('Type', 'Name', 'StringNumber', 'Orientation', 'Number', 'Group')
    independent = set()
    for old, new in zip(before, after, strict=True):
        a, b = old.nodes[0], new.nodes[0]
        if not old.active and not new.active and all(a.scalar(name) == b.scalar(name) for name in identity):
            independent.update(f'Pins[1]/Pin[{old.position+1}]/{axis}' for axis in 'XY')
    return independent


def symbol_slot_projections(before, after, *, model_equal, model_agrees=None, omitted_asc_slots=None):
    """Pair active symbol records and verify layer lists against their saved body."""
    scope = '/Library/Components/Component/Part'
    saved = {part.path: part for part in after.select(scope)}
    for part in before.select(scope):
        destination = saved.get(part.path)
        if destination is None:
            continue
        # A secondary header can retain a different component name and
        # prefix. Only the matching modeled symbol can justify aligning its
        # slots. The header itself still enters the raw comparison.
        if part.values != destination.values and not (
                (model_equal or (model_agrees is not None and model_agrees(part.path)))
                and _same_secondary_part(part, destination)):
            continue
        for field, kind, arguments, layer, identity in (
                ('Pins', 'Pin', 3, 0, ('Type', 'StringNumber', 'Name')),
                ('Shapes', 'Shape', 1, 1, ('Type', 'Locked'))):
            first, last = (owner.child(field) for owner in (part, destination))
            if first is None or last is None:
                continue
            a, b = (_enabled_slots(node, kind, arguments=arguments) for node in (first, last))
            if a is None or b is None or [slot.active for slot in a] == [slot.active for slot in b]:
                continue
            active = [[slot for slot in rows if slot.active] for rows in (a, b)]
            signatures = [[tuple(slot.nodes[0].scalar(name) for name in identity) for slot in rows] for rows in active]
            if signatures[0] != signatures[1]:
                continue
            same_symbol = model_equal
            if not same_symbol and model_agrees is not None:
                independent = _inactive_symbol_pin_positions(part, destination) if field == 'Shapes' else ()
                same_symbol = model_agrees(part.path, independent_fields=independent)
            old, new = (_symbol_layer_slots(owner, field, layer, rows)
                        for owner, rows in ((part, a), (destination, b))) if same_symbol else (None, None)
            layer_tables = None if old is None or new is None else (old, new)
            changed = [one.path+'/@0' for one, two in zip(*active)
                       if layer_tables is not None and one.position != two.position]
            omitted = set()
            if field == 'Shapes' and layer_tables is not None:
                written_paths = {slot.path for slot in b}
                omitted = {slot.path for slot in a if slot.path not in written_paths and _empty_symbol_drawing(slot)}
            binary_omitted = set()
            if omitted_asc_slots and (expected := omitted_asc_slots.get(asc_component_model_path(first.path))):
                if same_symbol or expected.compacted_first:
                    binary_omitted = _omitted_disabled_slots(a, b, expected, ignore_empty_drawings=kind == 'Shape')
            yield first, last, a, b, layer_tables, changed, omitted, binary_omitted


def _known_deleted_slot(slot, legacy_point_tag):
    fields = slot.nodes[1:]
    if len({node.kind for node in fields}) != len(fields):
        return False
    for node in fields:
        if node.kind in _SCALAR_FIELDS:
            if len(node.items) != len(node.arguments) or len(node.arguments) != 1:
                return False
        elif node.kind in (legacy_point_tag, 'Points_New'):
            points = node.children()
            if (len(points) != len(node.items) or any(row.kind != 'pt' or len(row.items) != 2 or
                len(row.arguments) != 2 or any(arg.kind != 'number' or arg.unit for arg in row.arguments)
                for row in points)):
                return False
        elif node.kind == 'TextLines':
            lines = node.children()
            if (node.values != (len(lines),) or len(node.items) != 1+len(lines) or
                any(line.kind != 'pt' or len(line.items) != 1 or len(line.arguments) != 1 or
                    line.arguments[0].kind != 'string' for line in lines)):
                return False
        else:
            return False
    return True


def _cleared_deleted_drawing(slot):
    header, *fields = slot.nodes
    values = header.values
    if (values[:16] != (-1, 'N', 0, 0, 0, 0, 0, 0, 0, '', '', 'N', 0, 0, 0, 0)
            or values[17] != 0 or any(arg.unit for arg in header.arguments)):
        return False
    saved = {node.kind: node.values for node in fields}
    width = saved.get('Width')
    return ((values[16], width) in ((Decimal('.36'), (-1,)), (0, (0,)))
            and len(fields) == len(saved)
            and all(len(node.items) == len(node.arguments) == 1 and not node.arguments[0].unit for node in fields)
            and saved == {'Width': width, 'Layer': (0,), 'Group': (-1,), 'AllLayers': ('N',),
                          'TextHorz': (0,), 'TextVert': (0,), 'TextAlign': (-1,),
                          'LineSpacing': (Decimal('1.2'),), 'TextAngle': (0,)})


def _same_live_drawing_targets(first, last, before, after):
    layers = (_layer_targets(first, before), _layer_targets(last, after))
    dimensions = (_dimension_targets(first, before, preserve_dormant=True),
                  _dimension_targets(last, after, preserve_dormant=True))
    return all(old is not None and new is not None and old[0] == new[0] for old, new in (layers, dimensions))


def drawing_boundary_selected(pattern, position):
    return (any(row.values == (position,) for row in pattern.select('Layers/Layer/Shapes/pt'))
            or any(row.scalar('Connected'+side) == 1 and row.scalar('SubObject'+side) == position
                   for row in pattern.select('Dimensions/Dimension') for side in ('1', '2')))


def matched_dormant_drawing_positions(before, after):
    """Find interior vacant drawing keys with identical saved dimension targets."""
    patterns = before.parent, after.parent
    layouts = tuple(_drawing_slots(table) for table in (before, after))
    if None in layouts or [slot.path for slot in layouts[0]] != [slot.path for slot in layouts[1]]:
        return set()
    layers = tuple(_layer_targets(pattern, slots) for pattern, slots in zip(patterns, layouts, strict=True))
    dimensions = tuple(_dimension_targets(pattern, slots, preserve_dormant=True, include_inactive_storage=False)
                       for pattern, slots in zip(patterns, layouts, strict=True))
    if any(first is None or last is None or first[0] != last[0] for first, last in (layers, dimensions)):
        return set()
    positions, protected = set(), set()
    for _, _, _, target, point, object_key in dimensions[0][0]:
        if not isinstance(target, tuple) or target[0] != 'unavailable':
            continue
        key = target[1]
        if type(point) is int and point >= 0 and object_key == 0:
            positions.add(key)
        else:
            protected.add(key)
    return {key for key in positions-protected if 0 < key < len(layouts[0])-1}


def _changed_text_line_owners(before, after):
    """Detect changes to the drawings that own flattened text tables."""
    earlier, saved = ([slot.path for slot in slots for node in slot.nodes[1:] if node.kind == 'TextLines']
                      for slots in (before, after))
    return earlier != saved


def _inserted_opening_boundary(before, after, owner, point_tags, empty_boundary, same_geometry):
    if not before or len(after) < 2:
        return False
    boundary, retained = after[:2]
    head, *fields = boundary.nodes
    return (head.values[0] == 0 and empty_boundary(head, fields, point_tags)
            and not drawing_boundary_selected(owner, boundary.position)
            and same_geometry(before[0].nodes, retained.nodes))


def drawing_slot_projections(before, after, scope, family, *, model_equal, model_agrees, empty_boundary,
                             inactive_style, same_inactive_geometry):
    """Pair drawings and verify the bookkeeping around their saved positions."""
    saved = {table.path: table for table in after.select(scope+'/Shapes')}
    point_tag = 'Point' if family == 'component' else 'Points'
    point_tags = {point_tag, 'Points_New'}
    for table in before.select(scope+'/Shapes'):
        current = saved.get(table.path)
        if current is None or current.parent.values != table.parent.values:
            continue
        a, b = _drawing_slots(table), _drawing_slots(current)
        if a is None or b is None:
            continue
        # A generated opening boundary is separate from the retained dormant drawing.
        if _inserted_opening_boundary(a, b, current.parent, point_tags, empty_boundary, same_inactive_geometry):
            b = _drawing_slots(current, opening_boundary=True)
        elif _inserted_opening_boundary(b, a, table.parent, point_tags, empty_boundary, same_inactive_geometry):
            a = _drawing_slots(table, opening_boundary=True)
        # A closing boundary follows the live drawings and any deleted rows.
        # Pair the two closing rows even when their ordinal within the gap differs.
        if (len(a) > 1 and len(b) > 1 and a[-1].path != b[-1].path
                and all(slot.nodes[0].values[0] == 0
                        and empty_boundary(slot.nodes[0], slot.nodes[1:], point_tags, unselected=True)
                        and not drawing_boundary_selected(owner, slot.position)
                        for owner, slot in ((table.parent, a[-1]), (current.parent, b[-1])))):
            path = table.path+'/ClosingBoundary'
            a[-1], b[-1] = replace(a[-1], path=path), replace(b[-1], path=path)
        # A deleted slot can be replaced by an empty boundary without
        # changing the table length. Compare which drawings occupy the slots.
        same_length = len(a) == len(b)
        same_positions = same_length and all(old.path == new.path for old, new in zip(a, b))
        if same_positions:
            if not a:
                continue
            boundary_points = any(
                {node.kind for node in first.nodes[1:]} & point_tags !=
                {node.kind for node in last.nodes[1:]} & point_tags
                and all(empty_boundary(slot.nodes[0], slot.nodes[1:], point_tags) for slot in (first, last))
                for first, last in ((a[0], b[0]), (a[-1], b[-1]))
            )
            if not boundary_points:
                if (table.child('TextLines') is None or current.child('TextLines') is None
                        or not _changed_text_line_owners(a, b)):
                    continue
        active = [[slot.nodes[0].values[:3] for slot in side if slot.active] for side in (a, b)]
        if active[0] != active[1]:
            continue

        absent = {slot.path for slot in a} ^ {slot.path for slot in b}
        # IPC placement has its own comparison and does not address a drawing slot.
        same_footprint = model_equal or (model_agrees is not None and model_agrees(
            table.parent.path, independent_fields=('Model3D[1]/IPC_XOff', 'Model3D[1]/IPC_YOff')))
        known_slots = {slot.path for side in (a, b) for slot in side
            if slot.path in absent and not slot.active and (_known_deleted_slot(slot, point_tag)
                if slot.nodes[0].values[0] == -1
                else empty_boundary(slot.nodes[0], slot.nodes[1:], point_tags))}
        unverified = absent - known_slots
        style_slots = {slot.path for side in (a, b) for slot in side
                       if slot.path in unverified and inactive_style(slot.nodes[0], slot.nodes[1:])}
        verified, omitted, omission_rule = False, set(), DRAWING_SLOT_RULE
        links = []
        if same_footprint:
            layers = (_layer_targets(table.parent, a), _layer_targets(current.parent, b))
            dimensions = (_dimension_targets(table.parent, a), _dimension_targets(current.parent, b))
            same_targets = all(x is not None and y is not None and x[0] == y[0] for x, y in (layers, dimensions))
            if same_targets:
                # The layer selectors address the same live drawings even if
                # some unselected storage still requires review.
                links = [(x.path+'/@0', y.path+'/@0')
                         for x, y in zip(layers[0][1], layers[1][1], strict=True) if x.values != y.values]
                same_dormant_targets = False
                dormant_dimensions = any(row.scalar('Enabled') == 'N' for row in table.parent.select('Dimensions/Dimension'))
                if known_slots != absent or dormant_dimensions:
                    complete = (_dimension_targets(table.parent, a, preserve_dormant=True),
                                _dimension_targets(current.parent, b, preserve_dormant=True))
                    same_dormant_targets = None not in complete and complete[0][0] == complete[1][0]
                    if same_dormant_targets:
                        dimensions = complete
                        known_slots.update(style_slots)
                verified = known_slots == absent
                # A partially verified table can account for individual deleted
                # rows, but must leave table positions and unverified selectors visible.
                if verified or same_dormant_targets:
                    omitted = known_slots
                if verified:
                    if dormant_dimensions and not same_dormant_targets:
                        matched = (_dimension_targets(table.parent, a, preserve_dormant=True, include_inactive_storage=False),
                                   _dimension_targets(current.parent, b, preserve_dormant=True, include_inactive_storage=False))
                        if None not in matched and matched[0][0] == matched[1][0]:
                            dimensions = matched
                    links.extend((x.path+'/@0', y.path+'/@0')
                                 for x, y in zip(dimensions[0][1], dimensions[1][1], strict=True) if x.values != y.values)
        elif (family == 'pattern' and model_agrees is not None and absent and known_slots == absent
                and all(_cleared_deleted_drawing(slot) for side in (a, b) for slot in side if slot.path in absent)
                and _same_live_drawing_targets(table.parent, current.parent, a, b)):
            # The fully cleared rows carry no drawing data. Differences on
            # retained geometry still prevent acceptance of its saved selectors.
            omitted, omission_rule = known_slots, CLEARED_DRAWING_SLOT_RULE
        if same_length and not same_positions and not (verified or omitted or links):
            continue
        yield table, current, a, b, omitted, links, verified, omission_rule
