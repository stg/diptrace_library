"""Verify retained pad settings and via defaults in older PCB XML."""
from collections import Counter, defaultdict
from decimal import Decimal
from fractions import Fraction
import re

from diptracelib import Record
from diptracelib.common import xml
from diptracelib.common.measurements import LengthUnits, SHARED_PER_UNIT
from .acceptance import (
    _PAD_ORDINAL, _PCB_PLACED_PATH, _PCB_XML_CACHED_PAD_NOTE, _PCB_XML_PATTERN_OWNER, _added_contours, _exact_xml_length, _number_equals,
    _order_with_insertions, _pcb_owner_unchanged,
    _pcb_xml_pad_pair, _pcb_xml_pattern_pair, _pcb_xml_patterns, _pcb_xml_placement_rows,
    _retained_contour_syntax, _same_pcb_pad, _same_pcb_xml_placement_units,
    _same_xml_id, _verified_inactive_contour, _xml_attribute, _xml_contents, _xml_contour_vertices, _xml_key, _xml_pad_styles, _xml_unique_keys,
    reference_xml_retained_length,
)
from .pcb_xml_placement_members import (
    _EMPTY_LIBRARY_PATH, _MARKING_OFFSETS, _VIA_BODY_DIMENSIONS, _VIA_PAD_DIMENSIONS, _XML_VIA_EMPTY, _xml_pivot_matches,
)
from .xml_style_keys import _style_users


_LENGTHS = {
    'PadMask_EdgeGap': ('Segment_EdgeGap', .9),
    'PadMask_SegmentGap': ('Segment_Gap', .6),
    'PadMask_SegmentSide': ('Segment_Side', 3.),
}
_STYLE_FIELD = re.compile(rf'(?P<owner>{_PCB_XML_PATTERN_OWNER}(?:{_PAD_ORDINAL})?)/(?P<field>PadCorner|{"|".join(_LENGTHS)})')
_LENGTH = ('number', 'shared length')
_CORNER_RULE = 'pcb-xml-reference-inactive-pad-corner'
_INACTIVE_CORNER_SHAPES = {'Ellipse': 0, 'Obround': 1}
_DEFAULT_RULE = 'pcb-xml-reference-default-pad-mask'
_PRECISION_RULE = 'pcb-xml-reference-pad-mask-length-units'
_VIA_RULE = 'pcb-xml-reference-static-via-mask-default'
_VIA_MARKING_RULE = 'pcb-xml-reference-static-via-hidden-marking-default'
_VIA_EMPTY_FIELDS_RULE = 'pcb-xml-reference-static-via-empty-fields'
_VIA_STYLE_PRINT_RULE = 'pcb-xml-reference-via-style-length-print'
_VIA_TEMPLATE_DRILL_RULE = 'pcb-xml-reference-static-via-template-drill'
_VIA_TEMPLATE_DRILL_PATH = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})/Pattern\[1\]/PadHoleH?')
_VIA_EMPTY_FIELDS_PATH = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})/(?:LibPath(?:_Variable)?|Pattern\[1\]/[^/]+/@record)')
_VIA_MARKING_LABELS = ('RefDes', 'Name', 'Value', 'Pattern', 'Manufacturer', 'Datasheet')
_VIA_MARKING_PATH = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})/(?P<label>{"|".join(_VIA_MARKING_LABELS)})_'
                               rf'(?:Silk|Assy)(?:{"|".join(_MARKING_OFFSETS)})')
_VIA_MASK_MODES = {
    'TopMask': 'DisableTopMask', 'BotMask': 'DisableBottomMask',
    'TopPaste': 'DisableTopPaste', 'BotPaste': 'DisableBottomPaste',
}
_INACTIVE_CONTOUR_RULE = 'pcb-xml-reference-retained-inactive-contour'
_INACTIVE_CONTOUR = re.compile(rf'(?P<owner>{_PCB_XML_PATTERN_OWNER}{_PAD_ORDINAL})/PadPoints_New\[1\]/')
_RECTANGULAR_PAD = 2
_CONTOUR_LOCAL_FIELDS = {'X': 'X', 'Y': 'Y', 'Angle': 'PadAngle'}
_CONTOUR_STACK_FIELDS = {'Width': 'PadWidth_New', 'Height': 'PadHeight_New', 'Corner': 'PadCorner',
                         'XOff': 'PadShape_X', 'YOff': 'PadShape_Y'}


def _fact_is(facts, opposite, path, expected):
    return facts.get(path, None if path in opposite else expected) == expected


def _same_footprint_owner(owner, match, left, right, source, output):
    pattern, _, _ = owner.partition('/Pads[1]')
    prefix = pattern.removesuffix('/Pattern[1]')
    if match['placed'] is None:
        prefix += '/Part[1]'
    fields = (pattern+'/Name', *(prefix+'/'+name for name in ('@record', 'Name', 'RefDes', 'PartName', 'HiddenId')))
    return all(left.get(p) == right.get(p) and source.get(p) == output.get(p) for p in fields)


def _same_styled_pad(owner, left, right, source, output, verified_labels):
    pad_name = owner+'/Name'
    ignored = ('Name',) if verified_labels.get(pad_name) == _PCB_XML_CACHED_PAD_NOTE else ()
    return (_same_pcb_pad(pad_name, left, right, ignore=ignored)
            and _same_pcb_pad(pad_name, source, output))


def _pad_styles(match, patterns, tables):
    if match['pad']:
        pair = _pcb_xml_pad_pair(match, patterns)
        if pair is None:
            return None
        a, b, _ = pair
        if not _same_xml_id(a, b) or a.scalar('Number') != b.scalar('Number'):
            return None
    else:
        pair = _pcb_xml_pattern_pair(match, patterns)
        if pair is None:
            return None
        old, new, _ = pair
        a, b = old.child('DefPad'), new.child('DefPad')
    if a is None or b is None:
        return None
    first, last = (table.get(_xml_key(row, 'Style')) for row, table in zip((a, b), tables, strict=True))
    if first is None or last is None or _xml_key(first, 'Type') != _xml_key(last, 'Type'):
        return None
    return first, last


def _contour_fields_agree(first, last, owner, fields, left, right, verified):
    for attr, field in fields.items():
        path = owner+'/'+field
        if path not in verified and (_xml_key(first, attr) != _xml_key(last, attr) or left.get(path) != right.get(path)):
            return False
    return True


def _unique_pad_id(row, counts):
    if row.parent not in counts:
        counts[row.parent] = Counter(_xml_key(item, 'Id') for item in row.parent.children('Pad'))
    return counts[row.parent][_xml_key(row, 'Id')] == 1


def _pcb_retained_contour(pad, styles, table, facts, input_delta, units, reflected):
    earlier, saved = styles
    stack = earlier.child('MainStack')
    if stack is None or pad.get('PadShape_New') != _RECTANGULAR_PAD or _xml_key(stack, 'Shape') != 'Rectangle':
        return None
    sign = -1 if reflected else 1
    points = _verified_inactive_contour(earlier, saved, table, facts, input_delta, units,
                                        shapes=('Rectangle',), x_sign=sign)
    if points is None:
        return None
    wire = _xml_contour_vertices(points.parent)
    source = pad.select('PadPoints_New/pt')
    if wire is None or len(source) != len(wire) or not all(
            _number_equals(x.values[0], units.from_shared(sign*p['X']))
            and _number_equals(y.values[0], -units.from_shared(p['Y']))
            for p, (x, y) in zip(source, wire, strict=True)):
        return None
    return points


def reference_pcb_inactive_pad_contours(before, after, left, right, input_delta, *, original, verified):
    """Follow saved inactive contour vertices back to the original native pad."""
    profile, display = _same_pcb_xml_placement_units(before, after)
    if profile not in ('4.3.0.5', '4.9.5.0', '5.3.5.1') or display is None or not hasattr(original, 'select'):
        return {}, {}
    candidates = _added_contours(_INACTIVE_CONTOUR, left, right, input_delta)
    if not candidates:
        return {}, {}
    scope = '/Source/Library/Library'
    patterns = tuple(_pcb_xml_patterns(tree) for tree in (before, after))
    styles = tuple(_xml_pad_styles(tree, scope) for tree in (before, after))
    units = LengthUnits(display)
    model, syntax, style_uses, retained = {}, {}, defaultdict(set), {}
    pad_ids = {}
    for table, (match, facts) in candidates.items():
        owner = match['owner']
        if (any(path in verified for path in facts)
                or not _same_footprint_owner(owner, match, left, right, *input_delta)
                or not _same_styled_pad(owner, left, right, *input_delta, verified)
                or (pair := _pcb_xml_pad_pair(match, patterns)) is None):
            continue
        old, new, reflected = pair
        if (not _same_xml_id(old, new) or old.scalar('Number') != new.scalar('Number')
                or not all(_unique_pad_id(row, pad_ids) for row in (old, new))
                or any(_xml_key(old, field) != _xml_key(new, field) for field in ('Side', 'Group'))
                or not _contour_fields_agree(old, new, owner, _CONTOUR_LOCAL_FIELDS, left, right, verified)):
            continue
        fields = tuple(_xml_attribute(row, 'Style') for row in (old, new))
        if any(field is None for field in fields):
            continue
        names = tuple(field.values[0] for field in fields)
        first, last = (table.get(name) for table, name in zip(styles, names, strict=True))
        if first is None or last is None or _xml_key(first, 'Type') != _xml_key(last, 'Type'):
            continue
        stacks = tuple(style.child('MainStack') for style in (first, last))
        source = original.select(owner)
        if (None in stacks or not _contour_fields_agree(*stacks, owner, _CONTOUR_STACK_FIELDS, left, right, verified)
                or len(source) != 1 or (points := _pcb_retained_contour(
                   source[0], (first, last), table, facts, input_delta, units, reflected)) is None):
            continue
        model.update(dict.fromkeys(facts, _INACTIVE_CONTOUR_RULE))
        style_uses[names].add(tuple(field.path for field in fields))
        retained[names] = first, last, points

    if retained:
        selectors = tuple(_style_users(tree, scope) for tree in (before, after))
        for names, uses in style_uses.items():
            if all(set(verified_paths) == table[name]
                   for verified_paths, table, name in zip(zip(*uses), selectors, names, strict=True)):
                syntax.update(_retained_contour_syntax(*retained[names], _INACTIVE_CONTOUR_RULE, paired=True))
    return model, syntax


def _uses_only_style_mask(match, trees):
    if match['pad'] is None or match['placed'] is None:
        return True
    scope = f"/Source/Board/Components/Component[{match['placed']}]/Pads[1]/Pad[{match['pad']}]"
    return all(len(rows := tree.select(scope)) == 1 and rows[0].child('MaskPaste') is None for tree in trees)


def _verified_length(path, value, attr, units, left, right, source, output, canonical, default):
    shown = units.from_shared(value)
    if attr is None or not _number_equals(attr.values[0], shown):
        return False
    decoded = units.to_shared(shown, current=default)
    return (units.from_shared(decoded) == shown
            and _fact_is(left, right, path, (*_LENGTH, canonical))
            and _fact_is(right, left, path, (*_LENGTH, decoded))
            and _fact_is(source, output, path, (*_LENGTH, value))
            and _fact_is(output, source, path, (*_LENGTH, decoded)))


def _attribute_rules(result, attribute, rule):
    result.update(dict.fromkeys((attribute.path, attribute.path+'/@0', attribute.path+'/@content'), rule))


def _default_mask_attributes(owner, saved, units, left, right, source, output):
    percent = _xml_attribute(saved, 'Segment_Percent')
    if percent is None or not _number_equals(percent.values[0], 50):
        return ()
    deltas = ((left, right), (right, left), (source, output), (output, source))
    if not all(_fact_is(a, b, owner+'/PadMask_Percent', ('number', 'percent', 50.)) for a, b in deltas):
        return ()
    lengths = []
    for field, (name, value) in _LENGTHS.items():
        length = _xml_attribute(saved, name)
        if not _verified_length(owner+'/'+field, value, length, units, left, right, source, output, value, value):
            return ()
        lengths.append(length)
    return percent, *lengths


def _verified_corner(path, match, styles, left, right, source, output):
    percent = ('number', 'percent')
    if (left[path] != (*percent, 0.) or right[path][:2] != percent
            or not _fact_is(source, output, path, right[path])
            or not _fact_is(output, source, path, right[path])):
        return None
    old, new = (style.child('MainStack') for style in styles)
    if old is None or new is None or old.child('Corner') is not None:
        return None
    shape = _xml_key(old, 'Shape')
    if shape not in _INACTIVE_CORNER_SHAPES or shape != _xml_key(new, 'Shape'):
        return None
    shape_path = match['owner']+('/PadShape_New' if match['pad'] else '/PadShape')
    shape_fact = ('integer', '', _INACTIVE_CORNER_SHAPES[shape])
    if not all(_fact_is(a, b, shape_path, shape_fact)
               for a, b in ((left, right), (right, left), (source, output), (output, source))):
        return None
    corner = _xml_attribute(new, 'Corner')
    return corner if corner is not None and _number_equals(corner.values[0], right[path][2]) else None


def _static_via_index(tree):
    placements, labels, _ = _pcb_xml_placement_rows(tree)
    styles = {_xml_key(style, 'Id'): style for style in tree.select('/Source/Board/ViaStyles/ViaStyle')}
    return placements, labels, styles


def _same_static_pad(owner, left, right, source, output):
    if not _same_pcb_pad(owner+'/Name', left, right):
        return False
    if _same_pcb_pad(owner+'/Name', source, output):
        return True
    if not _same_pcb_pad(owner+'/Name', source, output, ignore=('Name', 'StringNumber')):
        return False
    return all((source.get(path), output.get(path)) == (('text', '', a), ('text', '', b))
               for path, a, b in ((owner+'/Name', '1', ''), (owner+'/StringNumber', '', '1')))


def _static_via_pair(placement, index, context, left, right, source, output):
    first, last = (placements.get(index, (None, '')) for placements, _, _ in context)
    old, label = first
    new, written_label = last
    if (not label or label != written_label or not _same_xml_id(old, new)
            or any(labels[label.casefold()] != 1 for _, labels, _ in context)
            or any(_xml_key(row, 'Type') != 'Via' or _xml_key(row, 'Side') not in (None, 'Top')
                   for row in (old, new))
            or _xml_key(old, 'PatternStyle') not in (None, '')):
        return None
    via = _xml_key(old, 'ViaStyle')
    if type(via) is not int or via < 0 or via != _xml_key(new, 'ViaStyle'):
        return None
    a, b = (styles.get(via) for _, _, styles in context)
    if (a is None or b is None or a.scalar('Name') != b.scalar('Name')
            or any(_xml_key(a, k) != _xml_key(b, k) for k in ('Lay1', 'Lay2'))):
        return None
    prefix = placement+'/'
    if any(left.get(prefix+k) != right.get(prefix+k) or source.get(prefix+k) != output.get(prefix+k)
           for k in ('Type', 'Via', 'BottomSide', 'Flipped', 'HorizontalFlip')):
        return None
    earlier, saved = (row.select('Pads[1]/Pad') for row in (old, new))
    if len(earlier) != 1 or len(saved) != 1:
        return None
    p, q = earlier[0], saved[0]
    pad_owner = placement+'/Pattern[1]/Pads[1]/Pad[1]'
    if (not _same_xml_id(p, q) or _xml_key(p, 'NetId') != _xml_key(q, 'NetId')
            or not _same_static_pad(pad_owner, left, right, source, output)):
        return None
    return old, new, p, q


def reference_pcb_via_style_lengths(before, after, left, right, input_delta, *, original, actual):
    """Follow the same via style from its printed dimensions to each selected pad."""
    profile, display = _same_pcb_xml_placement_units(before, after)
    if (profile != '4.3.0.5' or display not in ('mm', 'mil') or input_delta is None
            or original is None or actual is None):
        return {}, {}
    units = LengthUnits(display)
    context = tuple(_static_via_index(tree) for tree in (before, after))
    source, output = input_delta
    style_proofs, model, syntax = {}, {}, {}
    for key, old in context[0][2].items():
        new = context[1][2].get(key)
        if (type(key) is not int or new is None or new.path != old.path
                or _xml_contents(old, omit=('Size', 'HoleSize')) != _xml_contents(new, omit=('Size', 'HoleSize'))):
            continue
        owner = old.path.removeprefix('/Source[1]')
        if not _pcb_owner_unchanged(left, right, input_delta, owner, ('@record', 'Name', 'SpanFrom', 'SpanTo')):
            continue
        a, b = (doc.select(owner) for doc in (original, actual))
        if (len(a) != 1 or len(b) != 1 or a[0].ordinal != key or b[0].ordinal != key
                or not a[0]['Name'] == b[0]['Name'] == old.scalar('Name', '')):
            continue
        lengths = {}
        for field in ('Size', 'HoleSize'):
            proof = reference_xml_retained_length(old, new, field, 1, owner, units, 4, left, right, input_delta,
                                                  positive=True, authored=(*_LENGTH, a[0][field]))
            if proof is not None and proof[2]:
                path, wire, _ = proof
                model[path] = syntax[wire] = _VIA_STYLE_PRINT_RULE
                lengths[field] = left[path], right[path]
        if lengths:
            style_proofs[key] = owner, lengths

    if not style_proofs:
        return model, syntax
    for index, (candidate, _) in context[0][0].items():
        style = style_proofs.get(_xml_key(candidate, 'ViaStyle'))
        if style is None:
            continue
        owner = f'/Board[1]/Components[1]/Component[{index}]'
        if (_static_via_pair(owner, index, context, left, right, source, output) is None
                or not _pcb_owner_unchanged(left, right, input_delta, owner,
                                            ('@record', 'Name', 'RefDes', 'HiddenId', 'Group', 'Enabled'))):
            continue
        style_path, lengths = style
        a, b = (doc.select(owner) for doc in (original, actual))
        if len(a) != 1 or len(b) != 1 or not a[0]['Enabled'] or not b[0]['Enabled']:
            continue
        selections = [part.target('Via') for part in (a[0], b[0])]
        if any(target is None or target.path != style_path for target in selections):
            continue
        pattern = owner+'/Pattern[1]'
        fields = {pattern+'/'+field: 'Size' for field in _VIA_BODY_DIMENSIONS}
        fields.update((pattern+'/Pads[1]/Pad[1]/'+field, selector) for field, selector in _VIA_PAD_DIMENSIONS.items())
        model.update((path, _VIA_STYLE_PRINT_RULE) for path, selector in fields.items()
                     if selector in lengths and (left.get(path), right.get(path)) == lengths[selector])
    return model, syntax


def _static_via_masks(owner, match, context, patterns, tables, left, right, source, output):
    if match['pad'] not in (None, '1'):
        return None
    index = int(match['placed'])
    placement = owner.partition('/Pattern[1]')[0]
    pair = _static_via_pair(placement, index, context, left, right, source, output)
    if pair is None:
        return None
    _, _, p, q = pair
    if match['pad']:
        return p, q, p.child('MaskPaste'), q.child('MaskPaste')
    pattern, reflected = patterns[1][1].get(index, (None, False))
    default = pattern.child('DefPad') if pattern is not None and not reflected else None
    style = tables[1].get(_xml_key(default, 'Style')) if default is not None else None
    return (None, None, None, style.child('MaskPaste')) if style is not None else None


def _static_via_mask_defaults(owner, match, fields, context, patterns, tables, units, left, right, source, output):
    records = _static_via_masks(owner, match, context, patterns, tables, left, right, source, output)
    if records is None:
        return {}, {}
    old, new, prior, saved = records
    if saved is None or not (attrs := _default_mask_attributes(owner, saved, units, left, right, source, output)):
        return {}, {}
    mask_modes = []
    if new is not None:
        for name, field in _VIA_MASK_MODES.items():
            mode = _xml_attribute(saved, name)
            if (mode is None or mode.values[0] != 'Common'
                    or not all(_fact_is(a, b, owner+'/'+field, ('integer', '', 0))
                               for a, b in ((left, right), (right, left), (source, output), (output, source)))):
                return {}, {}
            mask_modes.append(mode)
    custom = []
    for field in ('CustomSwell', 'CustomShrink'):
        a = _xml_attribute(prior, field) if prior is not None else None
        b = _xml_attribute(saved, field)
        if a is None and b is None:
            continue
        if a is None or b is None or not all(_number_equals(f.values[0], 0) for f in (a, b)):
            return {}, {}
        custom.append(b)
    if (len(saved.items) != len(attrs)+len(mask_modes)+len(custom)
            or prior is not None and len(prior.items) != len(custom)):
        return {}, {}
    model = dict.fromkeys((owner+'/'+field for field in fields), _VIA_RULE)
    syntax = {}
    if old is not None and old.path == new.path:
        for attr in (*attrs, *mask_modes):
            _attribute_rules(syntax, attr, _VIA_RULE)
        if prior is None:
            syntax.update(dict.fromkeys((saved.path, saved.path+'/@content'), _VIA_RULE))
            if _order_with_insertions(old, new, {saved.path}):
                syntax[new.path+'/@content'] = _VIA_RULE
    return model, syntax


def _same_static_via_drill_and_size(owner, units, left, right, source, output, verified):
    pad = owner+'/Pattern[1]/Pads[1]/Pad[1]/'
    for field in ('PadWidth_New', 'PadHeight_New', 'PadHole', 'PadHoleH'):
        path = pad+field
        if left.get(path) != right.get(path) and verified.get(path) != _VIA_STYLE_PRINT_RULE:
            return False
        old, new = source.get(path), output.get(path)
        if old is None and new is None:
            continue
        if (old is None or new is None or old[:2] != _LENGTH or new[:2] != _LENGTH
                or units.to_shared(units.from_shared(old[2])) != new[2]):
            return False
    return True


def reference_pcb_static_via_template_drills(before, after, left, right, input_delta, *, original, actual):
    """Verify duplicate drill settings on a via whose pad takes its drill from the via style."""
    profile, display = _same_pcb_xml_placement_units(before, after)
    if profile != '4.3.0.5' or display not in SHARED_PER_UNIT or input_delta is None or original is None or actual is None:
        return {}, {}
    owners = {match['owner'] for path in left.keys() & right.keys()
              if left[path] == (*_LENGTH, 0.) and (match := _VIA_TEMPLATE_DRILL_PATH.fullmatch(path)) is not None}
    if not owners:
        return {}, {}
    source, output = input_delta
    units = LengthUnits(display)
    places = 6 if display == 'inch' else 4
    context = tuple(_static_via_index(tree) for tree in (before, after))
    scope = '/Source/Library/Library'
    templates = _xml_unique_keys(after, scope+'/Patterns/Pattern', 'PatternStyle')
    styles = _xml_pad_styles(after, scope)
    rules = {}
    for owner in owners:
        index = int(owner.rsplit('[', 1)[1][:-1])
        if not (pair := _static_via_pair(owner, index, context, left, right, source, output)):
            continue
        old, new, _, _ = pair
        if (not _pcb_owner_unchanged(left, right, input_delta, owner,
                                     ('Name', 'RefDes', 'HiddenId', 'Group', 'Enabled', 'Angle'))
                or not _same_static_via_drill_and_size(owner, units, left, right, source, output, {})):
            continue
        placements = tuple(document.select(owner) for document in (original, actual))
        if any(len(rows) != 1 for rows in placements):
            continue
        first, last = (rows[0] for rows in placements)
        if (not first['Enabled'] or not last['Enabled'] or not _xml_pivot_matches(first, last, new, units)
                or not all(reference_xml_retained_length(old, new, axis, sign, owner, units, places,
                            left, right, input_delta, allow_equal=True, authored=(*_LENGTH, first[axis])) is not None
                           for axis, sign in (('X', 1), ('Y', -1)))):
            continue
        selected = tuple(row.get('Via') for row in (first, last))
        if not all(isinstance(via, Record) and via['Through'] and via['HoleSize'] > 0 for via in selected):
            continue
        original_via, saved_via = selected
        if original_via.path != saved_via.path:
            continue
        drills = (original_via['HoleSize'], saved_via['HoleSize'])
        key = _xml_key(new, 'ViaStyle')
        earlier_style, saved_style = (via_styles[key] for _, _, via_styles in context)
        if any(_xml_key(earlier_style, field) != _xml_key(saved_style, field)
               or not _exact_xml_length(_xml_attribute(saved_style, field), original_via[field], saved_via[field], units)
               for field in ('Size', 'HoleSize')):
            continue
        patterns = tuple(row.one('Pattern') for row in (first, last))
        if any(pattern['Type'] != 16 or pattern['SurfacePad'] or pattern['PadHoleType'] != 0 for pattern in patterns):
            continue
        pads = tuple(pattern.select('Pads/Pad') for pattern in patterns)
        if not all(len(rows) == 1 and not rows[0]['SurfacePad'] and rows[0]['PadHoleType'] == 0
                   and rows[0]['PadHole'] == rows[0]['PadHoleH'] == drill
                   and rows[0]['X'] == rows[0]['Y'] == 0 for rows, drill in zip(pads, drills, strict=True)):
            continue
        template = templates.get(_xml_key(new, 'PatternStyle'))
        default = template.child('DefPad') if template is not None else None
        style = styles.get(_xml_key(default, 'Style')) if default is not None else None
        if (style is None or _xml_key(style, 'Type') != 'Through' or _xml_key(style, 'HoleType') != 'Round'
                or any(not _exact_xml_length(_xml_attribute(style, field), *drills, units) for field in ('Hole', 'HoleH'))):
            continue
        fields = ('PadHole', 'PadHoleH')
        paths = tuple(owner+'/Pattern[1]/'+field for field in fields)
        if (all(pattern[field] == drill for pattern, drill in zip(patterns, drills, strict=True) for field in fields)
                and all(left.get(path) == (*_LENGTH, 0.) and right.get(path) == (*_LENGTH, drills[1]) for path in paths)):
            rules.update(dict.fromkeys(paths, _VIA_TEMPLATE_DRILL_RULE))
    return rules, {}


def _static_via_marking_block(row, label):
    blocks = row.children(label+'Marking')
    if len(blocks) != 1:
        return None
    block, = blocks
    sides = block.children()
    if len(block.items) != 2 or [side.kind for side in sides] != ['Silk', 'Assy']:
        return None
    choices = {'Show': 'Hide', 'Align': 'Common', 'Horz': 'Center', 'Vert': 'Center'}
    for side in sides:
        if len(side.items) != 7 or any(_xml_key(side, name) != value for name, value in choices.items()):
            return None
        if any((attr := _xml_attribute(side, name)) is None or attr.arguments[0].kind != 'number'
               or attr.arguments[0].unit or not _number_equals(attr.values[0], 0) for name in ('X', 'Y', 'Angle')):
            return None
    return block


def _static_via_empty_fields(owner, old, new, left, right, original, actual):
    authored, reopened = (doc.select(owner) for doc in (original, actual))
    if len(authored) != 1 or len(reopened) != 1:
        return {}, None
    first, last = authored[0], reopened[0]
    footprints = (first.child('Pattern'), last.child('Pattern'))
    if None in footprints:
        return {}, None
    model = {}
    for field, fact in _XML_VIA_EMPTY.items():
        if not field.endswith('/@record'):
            continue
        path = owner+'/'+field
        name = field.split('/')[1].removesuffix('[1]')
        if (path not in left and right.get(path) == fact
                and all((table := pattern.child(name)) is not None
                        and not table.child_count() and not table.field_names() for pattern in footprints)):
            model[path] = _VIA_EMPTY_FIELDS_RULE
    blocks = new.children('LibPath')
    if old.children('LibPath') or len(blocks) != 1:
        return model, None
    block, = blocks
    paths = block.children()
    if (len(block.items) != 2 or [row.kind for row in paths] != ['Path', 'Var']
            or any(xml.syntax_role(row) != 'element' or row.children() or row.values not in ((), ('',))
                   for row in paths)
            or not all(first.get(name) == last.get(name) == '' and owner+'/'+name not in left
                       and right.get(owner+'/'+name) == fact for name, fact in _EMPTY_LIBRARY_PATH.items())):
        return model, None
    model.update((owner+'/'+name, _VIA_EMPTY_FIELDS_RULE) for name in _EMPTY_LIBRARY_PATH)
    return model, block


def reference_pcb_static_via_defaults(before, after, left, right, input_delta, *, original, actual, verified):
    """Verify empty fields and zero markings on the same legacy static via."""
    profile, display = _same_pcb_xml_placement_units(before, after)
    if input_delta is None or profile != '4.3.0.5' or display not in ('mm', 'mil'):
        return {}, {}
    candidates = defaultdict(set)
    for path in right.keys() - left.keys():
        if (match := _VIA_MARKING_PATH.fullmatch(path)) is not None:
            candidates[match['owner']].add(match['label'])
        elif (match := _VIA_EMPTY_FIELDS_PATH.fullmatch(path)) is not None:
            candidates.setdefault(match['owner'], set())
    if not candidates:
        return {}, {}
    source, output = input_delta
    units = LengthUnits(display)
    context = tuple(_static_via_index(tree) for tree in (before, after))
    comparisons = ((left, right), (right, left), (source, output), (output, source))
    model, syntax = {}, {}
    for owner, labels in candidates.items():
        index = int(owner.rsplit('[', 1)[1][:-1])
        pair = _static_via_pair(owner, index, context, left, right, source, output)
        if pair is None:
            continue
        old, new, _, _ = pair
        if (old.path != new.path or _xml_key(old, 'UpdateId') != _xml_key(new, 'UpdateId')
                or not _pcb_owner_unchanged(left, right, input_delta, owner,
                                            ('@record', 'Name', 'RefDes', 'HiddenId', 'Group', 'Enabled', 'Angle'))
                or not _same_static_via_drill_and_size(owner, units, left, right, source, output, verified)
                or not all(reference_xml_retained_length(old, new, axis, sign, owner, units, 4,
                           left, right, input_delta, allow_equal=True) is not None for axis, sign in (('X', 1), ('Y', -1)))):
            continue
        approved = set()
        blank_path = None
        if original is not None and actual is not None:
            empty_fields, blank_path = _static_via_empty_fields(owner, old, new, left, right, original, actual)
            model.update(empty_fields)
            if blank_path is not None:
                approved.add(blank_path.path)
                for node in blank_path.walk(include_self=True):
                    _attribute_rules(syntax, node, _VIA_EMPTY_FIELDS_RULE)
        for label in labels:
            if old.children(label+'Marking') or (block := _static_via_marking_block(new, label)) is None:
                continue
            prefixes = tuple(f'{owner}/{label}_{side}' for side in ('Silk', 'Assy'))
            if not all(_fact_is(a, b, prefix+'Show', ('integer', '', 2)) for prefix in prefixes for a, b in comparisons):
                continue
            fields = {prefix+name: fact for prefix in prefixes for name, fact in _MARKING_OFFSETS.items()}
            if not all(_fact_is(source, output, path, fact) and _fact_is(right, left, path, fact)
                       and path not in left for path, fact in fields.items()):
                continue
            model.update((path, _VIA_MARKING_RULE) for path in fields if path in right)
            approved.add(block.path)
            for node in block.walk(include_self=True):
                syntax[node.path] = syntax[node.path+'/@content'] = _VIA_MARKING_RULE
                if node.arguments:
                    syntax[node.path+'/@0'] = _VIA_MARKING_RULE
        if approved and _order_with_insertions(old, new, approved):
            syntax[new.path+'/@content'] = (_VIA_EMPTY_FIELDS_RULE if blank_path is not None and len(approved) == 1
                                            else _VIA_MARKING_RULE)
    return model, syntax


def reference_pcb_legacy_pad_styles(before, after, left, right, input_delta, *, verified_labels):
    """Verify individual legacy pad-style differences against the saved design."""
    candidates = defaultdict(dict)
    for path in left.keys() & right.keys():
        if (match := _STYLE_FIELD.fullmatch(path)) is not None and left[path] != right[path]:
            candidates[match['owner']][match['field']] = match
    if not candidates:
        return {}, {}
    version, unit = _same_pcb_xml_placement_units(before, after)
    if version != '4.3.0.5' or unit is None:
        return {}, {}
    units = LengthUnits(unit)
    source, output = input_delta
    trees = before, after
    patterns = tuple(_pcb_xml_patterns(tree) for tree in trees)
    tables = tuple(_xml_pad_styles(tree, '/Source/Library/Library') for tree in trees)
    via_context = None
    model, serialized = {}, {}
    for owner, fields in candidates.items():
        match = next(iter(fields.values()))
        if not _same_footprint_owner(owner, match, left, right, source, output):
            continue
        corner = fields.pop('PadCorner', None)
        if (styles := _pad_styles(match, patterns, tables)) is None:
            if fields and match['placed'] is not None:
                if via_context is None:
                    via_context = tuple(_static_via_index(tree) for tree in trees)
                via_model, via_syntax = _static_via_mask_defaults(
                    owner, match, fields, via_context, patterns, tables, units, left, right, source, output)
                model.update(via_model)
                serialized.update(via_syntax)
            continue
        if match['pad'] and not _same_styled_pad(owner, left, right, source, output, verified_labels):
            continue
        old_style, new_style = styles
        if corner is not None and (saved := _verified_corner(corner[0], corner, styles, left, right, source, output)):
            model[corner[0]] = _CORNER_RULE
            if old_style.path == new_style.path:
                _attribute_rules(serialized, saved, _CORNER_RULE)
        if not fields or not _uses_only_style_mask(match, trees):
            continue
        prior, saved = (style.child('MaskPaste') for style in styles)
        if saved is None:
            continue
        if prior is None:
            if len(saved.items) != 4 or not (attributes := _default_mask_attributes(
                    owner, saved, units, left, right, source, output)):
                continue
            model.update((owner+'/'+field, _DEFAULT_RULE) for field in fields)
            if old_style.path == new_style.path:
                serialized.update(dict.fromkeys((saved.path, saved.path+'/@content'), _DEFAULT_RULE))
                for attr in attributes:
                    _attribute_rules(serialized, attr, _DEFAULT_RULE)
                if _order_with_insertions(old_style, new_style, {saved.path}):
                    serialized[new_style.path+'/@content'] = _DEFAULT_RULE
            continue
        for field in fields:
            name, default = _LENGTHS[field]
            old, new = (_xml_attribute(mask, name) for mask in (prior, saved))
            path = owner+'/'+field
            original = source.get(path)
            if original is None:
                original = right[path] if path not in output else None
            if (old is None or new is None or original is None or original[:2] != _LENGTH
                    or left[path][:2] != _LENGTH or right[path][:2] != _LENGTH
                    or not all(type(attr.values[0]) in (int, float, Decimal)
                               for attr in (old, new))):
                continue
            value = original[2]
            if value <= 0 or Fraction(str(old.values[0]))*Fraction(str(SHARED_PER_UNIT[unit])) != Fraction(str(value)):
                continue
            # Saved paste rectangles are separate geometry and keep their own comparisons.
            geometry = ('TopSegments', 'BotSegments')
            if _xml_contents(prior, omit=(name,), omit_elements=geometry) != _xml_contents(
                    saved, omit=(name,), omit_elements=geometry):
                continue
            canonical = units.to_shared(old.values[0], current=default)
            if _verified_length(path, value, new, units, left, right, source, output, canonical, default):
                model[path] = _PRECISION_RULE
                if old.path == new.path:
                    serialized[new.path+'/@0'] = _PRECISION_RULE
    return model, serialized
