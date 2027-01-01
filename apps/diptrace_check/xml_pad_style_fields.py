"""Verify equivalent pad-style fields across standalone XML versions and units."""

from decimal import Decimal
from functools import cache

from diptracelib import pattern

from .acceptance import (
    LIBRARY_XML_STYLE_SIDE, _STANDALONE_DRILL_DEFAULTS, _XML_PASTE_DIMENSIONS, _number_equals, _xml_attribute,
    _xml_key, _xml_records, _xml_same_length,
)
from .xml_drawing_vertices import _matched_vertices


_STACK_UNITS = 'standalone-xml-pad-stack-units'
_MASK_UNITS = 'standalone-xml-mask-units'
_MASK_SEGMENT_DEFAULTS = 'xml-pad-style-segment-defaults'
PAD_VERTEX_RULE = 'standalone-xml-pad-vertex-projection'
EMPTY_TERMINAL_SHAPE_RULE = 'xml-empty-pad-terminal-shape'


def empty_terminal_shape_labels(before, after, library_scope):
    scope = library_scope + '/PadStyles/PadStyle/Terminals/Terminal'
    saved = {row.path: row for row in after.select(scope)}
    fields = {}
    for row in before.select(scope):
        other = saved.get(row.path)
        name = _xml_key(row.parent.parent, 'Name')
        if other is None or not name or name != _xml_key(other.parent.parent, 'Name'):
            continue
        old, new = (_xml_attribute(terminal, 'Shape') for terminal in (row, other))
        if (old is not None and new is not None and old.values != new.values
                and all(field.values[0] in ('', 'None', '-1', -1) for field in (old, new))):
            fields[old.path+'/@0'] = EMPTY_TERMINAL_SHAPE_RULE
    return fields


def _lengths(before, after, names, units, fields, rule):
    for name in names:
        if _xml_same_length(before, after, name, units) and _xml_key(before, name) != _xml_key(after, name):
            fields[_xml_attribute(before, name).path+'/@0'] = rule


def _record_default(before, after, field, rules, rule):
    if (before.child(field) is None) != (after.child(field) is None):
        path = before.path+'/'+field+'[1]'
        rules.update(dict.fromkeys((path, path+'/@0', path+'/@content'), rule))


def _drill_defaults(before, after, units, fields):
    names = ('Hole', 'HoleH', 'HoleType')
    if any(row.child(name) is not None and _xml_attribute(row, name) is None
           for row in (before, after) for name in names):
        return
    old, new = tuple(tuple(_xml_key(row, name) for name in names) for row in (before, after))
    old_type, new_type = ('Round' if values[2] is None else values[2] for values in (old, new))
    if old_type not in ('Round', 'Obround') or old_type != new_type:
        return
    _record_default(before, after, 'HoleType', fields, _STANDALONE_DRILL_DEFAULTS)
    _lengths(before, after, ('Hole', 'HoleH'), units, fields, _STACK_UNITS)

    for index, name in enumerate(names[:2]):
        if (old[index] is None) == (new[index] is None):
            continue
        if index and old_type != 'Round':
            continue
        values = tuple(values[index] if values[index] is not None else (values[0] or 0) for values in (old, new))
        if all(type(value) in (int, float, Decimal) for value in values):
            if units[1].from_shared(units[0].to_shared(values[0])) == float(values[1]):
                _record_default(before, after, name, fields, _STANDALONE_DRILL_DEFAULTS)


def schematic_xml_round_drill_default(before, after):
    """Verify an omitted versus explicit round drill mode on a surface pad."""
    if any(_xml_key(row, 'Type') != 'Surface' for row in (before, after)):
        return {}
    old, new = (row.children('HoleType') for row in (before, after))
    if len(old) + len(new) != 1:
        return {}
    explicit = _xml_attribute(before if old else after, 'HoleType')
    if explicit is None or explicit.values != ('Round',):
        return {}
    rules = {}
    _record_default(before, after, 'HoleType', rules, 'dchxml-pad-style-round-drill-default')
    return rules


def _contour(before, after, tags, units, contours):
    if (path := _matched_vertices(before, after, tags, units)) is not None:
        contours[path] = tags[0] != tags[1]


def _matching_masks(before, after):
    a, b = before.child('MaskPaste'), after.child('MaskPaste')
    if a is not None and b is not None and all(_xml_key(a, face+mode) == _xml_key(b, face+mode)
                                               for face in ('Top', 'Bot') for mode in ('Mask', 'Paste')):
        return a, b
    return None


@cache
def _segment_defaults():
    document = pattern.new_library()
    owner = document.one('/Library/Patterns').add('Pattern', pattern.new_pattern())
    return {'Segment_Percent': owner['PadMask_Percent'],
            **{name: owner[field] for name, field in _XML_PASTE_DIMENSIONS.items()}}


def xml_pad_style_segment_defaults(before, after, units):
    """Verify implicit segmentation dimensions within a saved pad style."""
    masks = _matching_masks(before, after)
    if masks is None or any((_xml_key(before, name) or default) != (_xml_key(after, name) or default)
                            for name, default in (('Side', 'Top'), ('Type', 'Through'))):
        return {}
    a, b = masks
    fields = {}
    for name, value in _segment_defaults().items():
        old, new = (row.children(name) for row in masks)
        if bool(old) == bool(new):
            continue
        present, scale = (a, units[0]) if old else (b, units[1])
        attr = _xml_attribute(present, name)
        shown = value if name == 'Segment_Percent' else scale.from_shared(value)
        if (attr is not None and attr.arguments[0].kind == 'number' and not attr.arguments[0].unit
                and _number_equals(attr.values[0], shown)):
            _record_default(a, b, name, fields, _MASK_SEGMENT_DEFAULTS)
    return fields


def _paired_masks(before, after, units, fields):
    masks = _matching_masks(before, after)
    if masks is None:
        return
    a, b = masks
    _lengths(a, b, ('Segment_EdgeGap', 'Segment_Gap', 'Segment_Side', 'CustomSwell', 'CustomShrink'),
             units, fields, _MASK_UNITS)
    names = ('X1', 'Y1', 'X2', 'Y2')
    for side in ('TopSegments', 'BotSegments'):
        first, last = (_xml_records(row, side, 'Item') for row in (a, b))
        if len(first) != len(last):
            continue
        for old, new in zip(first, last, strict=True):
            if all(_xml_same_length(old, new, name, units) for name in names):
                _lengths(old, new, names, units, fields, _MASK_UNITS)


def standalone_pad_style_field_projections(before, after, tags, units):
    """Check lengths, defaults and contours for one proven style pair."""
    fields, contours = {}, {}
    if any(row.child('Side') is not None and _xml_attribute(row, 'Side') is None for row in (before, after)):
        return fields, contours
    old_side, new_side = (_xml_key(row, 'Side') if row.child('Side') is not None else 'Top' for row in (before, after))
    kind = _xml_key(before, 'Type')
    if old_side not in ('Top', 'Bottom') or old_side != new_side or kind not in ('Surface', 'Through') or kind != _xml_key(after, 'Type'):
        return fields, contours

    if old_side == 'Top':
        _record_default(before, after, 'Side', fields, LIBRARY_XML_STYLE_SIDE)
    _drill_defaults(before, after, units, fields)

    a, b = before.child('MainStack'), after.child('MainStack')
    if a is not None and b is not None and _xml_key(a, 'Shape') == _xml_key(b, 'Shape'):
        _lengths(a, b, ('Width', 'Height', 'XOff', 'YOff'), units, fields, _STACK_UNITS)
        if all((a.child(axis) is None and b.child(axis) is None) or _xml_same_length(a, b, axis, units)
               for axis in ('XOff', 'YOff')):
            _contour(a, b, tags, units, contours)

    first, last = (_xml_records(style, 'Terminals', 'Terminal') for style in (before, after))
    if len(first) == len(last):
        for a, b in zip(first, last, strict=True):
            if (any(_xml_key(a, name) != _xml_key(b, name) for name in ('Shape', 'Angle'))
                    or not all(_xml_same_length(a, b, axis, units) for axis in 'XY')):
                continue
            _lengths(a, b, ('X', 'Y', 'Width', 'Height'), units, fields, _STACK_UNITS)
            _contour(a, b, tags, units, contours)

    _paired_masks(before, after, units, fields)
    return fields, contours
