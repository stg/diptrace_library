"""Verify XML pad-style lengths against the models on either side of a binary save."""

from dataclasses import dataclass

from .acceptance import (
    _STANDALONE_BINARY_GRID, _STANDALONE_CONTOUR_COORDINATE, _STANDALONE_CUSTOM_MASK, _STANDALONE_DRILL, _STANDALONE_DRILL_DEFAULTS,
    _STANDALONE_MASK_LENGTH, _STANDALONE_PAD, _STANDALONE_STACK_LENGTH, _STANDALONE_TERMINAL_ANGLE, _TERMINAL_CONTOUR,
    _XML_PASTE_DIMENSIONS,
    _number_equals, _standalone_xml_patterns, _xml_attribute, _xml_contour_vertices, _xml_key, _xml_records,
    _xml_same_length,
)
from .xml_binary_grid import matching_xml_vertex_tables, xml_vertex_aliases
from .xml_pad_style_fields import PAD_VERTEX_RULE, _MASK_UNITS, _STACK_UNITS, _record_default


@dataclass(frozen=True, slots=True)
class _StyleUse:
    records: tuple
    x_signs: tuple[int, int]
    placed: bool


def binary_style_grid_owners(grid):
    owners = set()
    for path, rule in grid.items():
        if rule != _STANDALONE_BINARY_GRID:
            continue
        if match := (_STANDALONE_DRILL.fullmatch(path) or _STANDALONE_CONTOUR_COORDINATE.fullmatch(path)
                     or _TERMINAL_CONTOUR.match(path) or _STANDALONE_MASK_LENGTH.fullmatch(path)
                     or _STANDALONE_CUSTOM_MASK.fullmatch(path)):
            owners.add(match['owner'])
        elif match := _STANDALONE_TERMINAL_ANGLE.fullmatch(path):
            owners.add(match['stack'])
        elif (match := _STANDALONE_STACK_LENGTH.fullmatch(path)) and (match['terminal'] or match['field'].startswith('Pad')):
            owners.add(match['stack'])
    return owners


def _style_uses(pair, patterns, models):
    styles = pair.before, pair.after
    uses = []
    for owner in sorted(pair.owners):
        pad = _STANDALONE_PAD.fullmatch(owner)
        footprint = pad['pattern'] if pad else owner
        selectors = []
        for side, style in zip(patterns, styles, strict=True):
            wire = side.get(footprint)
            if wire is None:
                return ()
            selected = wire.select(owner[len(footprint)+1:]) if pad else wire.children('DefPad')
            if len(selected) != 1 or _xml_key(selected[0], 'Style') != _xml_key(style, 'Name'):
                return ()
            selectors.append(selected[0])
        first, saved = (model.select(owner) for model in models)
        if len(first) != 1 or len(saved) != 1:
            return ()
        records = first[0], saved[0]
        if pad and any(record.get('StringNumber') != selector.scalar('Number', '')
                       for record, selector in zip(records, selectors, strict=True)):
            return ()
        signs = []
        for selector, style in zip(selectors, styles, strict=True):
            nominal = _xml_key(style, 'Side') or 'Top'
            side = _xml_key(selector, 'Side') or nominal
            if side not in ('Top', 'Bottom') or nominal not in ('Top', 'Bottom'):
                return ()
            signs.append(-1 if pad and side != nominal else 1)
        uses.append(_StyleUse(records, tuple(signs), pad is not None))
    return uses


def _binary_length(tokens, uses, fields, units, grid, *, axis=None, default=None, unchanged_rule=None):
    if not uses or all(token is None for token in tokens):
        return None
    if any(token is not None and (token.arguments[0].kind != 'number' or token.arguments[0].unit) for token in tokens):
        return None
    if default is None and None in tokens:
        return None
    values = tuple(default[i] if token is None else token.values[0] for i, token in enumerate(tokens))
    changed = False
    for use, field in zip(uses, fields, strict=True):
        earlier, saved = (row.get(field) for row in use.records)
        if earlier is None or saved is None:
            return None
        if earlier != saved:
            if grid.get(use.records[0].path+'/'+field) != _STANDALONE_BINARY_GRID:
                return None
            changed = True
        signs = use.x_signs if axis == 'X' else (-1, -1) if axis == 'Y' else (1, 1)
        if (signs[0]*units[0].to_shared(values[0]) != earlier
                or not _number_equals(values[1], signs[1]*units[1].from_shared(saved))):
            return None
    return _STANDALONE_BINARY_GRID if changed else unchanged_rule


def _length_rules(before, after, uses, units, grid, *, fields, output, unchanged_rule=None):
    for wire, model, axis in fields:
        tokens = tuple(_xml_attribute(row, wire) for row in (before, after))
        if None in tokens or tokens[0].values == tokens[1].values:
            continue
        names = [model + ('_New' if use.placed and model in ('PadWidth', 'PadHeight') else '') for use in uses]
        if rule := _binary_length(tokens, uses, names, units, grid, axis=axis, unchanged_rule=unchanged_rule):
            output[tokens[0].path+'/@0'] = rule


def _drill_rules(before, after, uses, units, grid, rules):
    kinds = tuple(_xml_key(row, 'HoleType') or 'Round' for row in (before, after))
    if kinds[0] != kinds[1] or kinds[0] not in ('Round', 'Obround'):
        return
    for field in ('Hole', 'HoleH'):
        tokens = tuple(_xml_attribute(row, field) for row in (before, after))
        if any(row.child(field) is not None and token is None for row, token in zip((before, after), tokens, strict=True)):
            continue
        if None not in tokens and tokens[0].values == tokens[1].values:
            continue
        defaults = tuple((_xml_key(row, 'Hole') or 0) if field == 'HoleH' else 0 for row in (before, after))
        if (field == 'HoleH' and kinds[0] != 'Round' and None in tokens
                or not _binary_length(tokens, uses, ['Pad'+field]*len(uses), units, grid, default=defaults)):
            continue
        _record_default(before, after, field, rules, _STANDALONE_DRILL_DEFAULTS)
        if None not in tokens:
            rules[tokens[0].path+'/@0'] = _STANDALONE_BINARY_GRID


def _child_uses(uses, collections, total):
    children = []
    for use, names in zip(uses, collections, strict=True):
        first, saved = (row.select(name) for row, name in zip(use.records, names, strict=True))
        if len(first) != total or len(saved) != total:
            return ()
        children.append([_StyleUse(pair, use.x_signs, use.placed) for pair in zip(first, saved, strict=True)])
    return zip(*children, strict=True)


def _contour_rules(before, after, uses, units, grid, rules, contours, aliases, *, terminal=False):
    old, new = (_xml_contour_vertices(row) for row in (before, after))
    if not old or new is None or len(old) != len(new):
        return
    collections = [('ShapePoints/pt',)*2 if terminal else ('PadPoints_New/pt',)*2 if use.placed else ('PadPoints/pt',)*2
                   for use in uses]
    child_uses = tuple(_child_uses(uses, collections, len(old)))
    if not child_uses:
        return
    first_table, last_table = (row.child('Points') for row in (before, after))
    if aliases and matching_xml_vertex_tables(first_table, last_table, aliases):
        anchors = ('X', 'Y') if terminal else ('XOff', 'YOff')
        if not all(_xml_same_length(before, after, name, units)
                   or all(row.child(name) is None for row in (before, after))
                   or (token := _xml_attribute(before, name)) is not None and token.path+'/@0' in rules
                   for name in anchors):
            return
        point_pairs = {tuple(tuple(token.values[0] for token in point) for point in pair)
                       for pair in zip(old, new, strict=True)}
        if any(len({pair[side] for pair in point_pairs}) != len(point_pairs) for side in (0, 1)):
            return
        if all(_binary_length((a, b), vertices, [axis]*len(vertices), units, grid, axis=axis, unchanged_rule=PAD_VERTEX_RULE)
               for earlier, saved, vertices in zip(old, new, child_uses, strict=True)
               for axis, a, b in zip('XY', earlier, saved, strict=True)):
            contours[first_table.path] = True
        return
    for earlier, saved, vertices in zip(old, new, child_uses, strict=True):
        if earlier[0].parent.kind != saved[0].parent.kind:
            continue
        for axis, first, last in zip('XY', earlier, saved, strict=True):
            if first.values != last.values and (rule := _binary_length((first, last), vertices, [axis]*len(vertices),
                                                                       units, grid, axis=axis, unchanged_rule=PAD_VERTEX_RULE)):
                rules[first.path+'/@0'] = rule


def _terminal_angle_matches(before, after, uses, grid, rules):
    if _xml_key(before, 'Angle') == _xml_key(after, 'Angle'):
        return True
    old, new = (_xml_attribute(row, 'Angle') for row in (before, after))
    if None in (old, new) or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (old, new)):
        return False
    for use in uses:
        a, b = use.records
        first, last = use.x_signs
        if (grid.get(a.path+'/Angle') != _STANDALONE_BINARY_GRID
                or not _number_equals(old.values[0], first*a['Angle'])
                or not _number_equals(new.values[0], last*b['Angle'])):
            return False
    rules[old.path+'/@0'] = _STANDALONE_BINARY_GRID
    return True


def _terminal_stack_projection(before, after, uses, units, grid):
    if _xml_key(before, 'Corner') != _xml_key(after, 'Corner'):
        return None
    for axis in ('X', 'Y'):
        tokens = tuple(_xml_attribute(row, axis) for row in (before, after))
        if not _binary_length(tokens, uses, [axis]*len(uses), units, grid, axis=axis, unchanged_rule=_STACK_UNITS):
            return None
    return _STACK_UNITS


def _mask_rules(before, after, uses, units, grid, rules):
    old, new = (style.child('MaskPaste') for style in (before, after))
    if old is None or new is None or any(_xml_key(old, key) != _xml_key(new, key)
                                        for key in ('TopMask', 'BotMask', 'TopPaste', 'BotPaste')):
        return
    fields = [(wire, model, None) for wire, model in _XML_PASTE_DIMENSIONS.items()]
    fields.extend((field, field+'_New', None) for field in ('CustomSwell', 'CustomShrink'))
    _length_rules(old, new, uses, units, grid, fields=fields, output=rules)

    # A reflected use of a style swaps both sides and reverses the X endpoints.
    # Verify a stable native selection before comparing the two wire endpoints.
    if any(use.x_signs[0] != use.x_signs[1] for use in uses):
        return
    for side, opposite in (('Top', 'Bot'), ('Bot', 'Top')):
        first, last = (_xml_records(row, side+'Segments', 'Item') for row in (old, new))
        if len(first) != len(last) or not first:
            continue
        paths = [(f'PadMask_{side if use.x_signs[0] == 1 else opposite}Segments/pt',)*2 for use in uses]
        for a, b, segments in zip(first, last, _child_uses(uses, paths, len(first))):
            for name in ('X1', 'X2', 'Y1', 'Y2'):
                tokens = tuple(_xml_attribute(row, name) for row in (a, b))
                if None in tokens or tokens[0].values == tokens[1].values:
                    continue
                fields = [('X2' if name == 'X1' else 'X1') if name[0] == 'X' and use.x_signs[0] == -1 else name
                          for use in segments]
                if rule := _binary_length(tokens, segments, fields, units, grid, axis=name[0], unchanged_rule=_MASK_UNITS):
                    rules[tokens[0].path+'/@0'] = rule


def standalone_binary_style_fields(before, after, pairs, units, *, models, grid, affected):
    """Account for per-field grid changes only when all users confirm the same style body."""
    patterns = tuple(_standalone_xml_patterns(tree) for tree in (before, after))
    rules, contours = {}, {}
    aliases = xml_vertex_aliases(tuple(tree.metadata.get('source_version') for tree in (before, after)))
    for pair in pairs:
        if pair.owners.isdisjoint(affected):
            continue
        old, new = pair.before, pair.after
        if _xml_key(old, 'Type') != _xml_key(new, 'Type') or not (uses := _style_uses(pair, patterns, models)):
            continue
        _drill_rules(old, new, uses, units, grid, rules)
        _mask_rules(old, new, uses, units, grid, rules)
        a, b = old.child('MainStack'), new.child('MainStack')
        if a is not None and b is not None and _xml_key(a, 'Shape') == _xml_key(b, 'Shape'):
            fields = (('Width', 'PadWidth', None), ('Height', 'PadHeight', None),
                      ('XOff', 'PadShape_X', 'X'), ('YOff', 'PadShape_Y', 'Y'))
            _length_rules(a, b, uses, units, grid, fields=fields, output=rules)
            _contour_rules(a, b, uses, units, grid, rules, contours, aliases)
        first, last = (_xml_records(row, 'Terminals', 'Terminal') for row in (old, new))
        if len(first) != len(last) or not first:
            continue
        terminals = _child_uses(uses, [('PadTerminal',)*2]*len(uses), len(first))
        for a, b, owners in zip(first, last, terminals):
            if _xml_key(a, 'Shape') != _xml_key(b, 'Shape') or not _terminal_angle_matches(a, b, owners, grid, rules):
                continue
            fields = (('Width', 'ShapeWidth', None), ('Height', 'ShapeHeight', None), ('X', 'X', 'X'), ('Y', 'Y', 'Y'))
            unchanged = _terminal_stack_projection(a, b, owners, units, grid)
            _length_rules(a, b, owners, units, grid, fields=fields, output=rules, unchanged_rule=unchanged)
            _contour_rules(a, b, owners, units, grid, rules, contours, aliases, terminal=True)
    return rules, contours
