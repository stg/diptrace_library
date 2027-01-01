"""Recognize the decimal XML spelling of schematic quarter turns."""

from bisect import bisect_left
from collections import Counter, defaultdict
from decimal import Decimal
import math
import re

from diptracelib.common.measurements import LengthUnits

from .acceptance import (
    LEGACY_DCHXML_LENGTH_PLACES, _number_equals, _placement_quarter_turn, _same_xml_id, _wire_grid, _xml_attribute,
    _xml_contents, _xml_key, _xml_wire_pair,
    reference_dchxml_length_print,
)
from .project_xml_positions import project_xml_part_identity
from .schematic_xml_styles import _placement_identity, schematic_xml_non_block_ids


_RULE = 'schematic-xml-marking-angle-print'
_PLACEMENT_RULE = 'schematic-xml-placement-angle-print'
_PLACEMENT_MM_RULE = 'dchxml-placement-mm-precision'
_MARKING_MM_RULE = 'dchxml-marking-mm-precision'
_PLACEMENT_DISPLAY_RULE = 'dchxml-placement-display-precision'
_MARKING_DISPLAY_RULE = 'dchxml-marking-display-precision'
_DRAWING_RULE = 'schematic-xml-text-drawing-angle-print'
_DCH_MARKING_GRID = 'schematic-dch-placed-marking-grid'
DCHXML_MARKING_GRID = 'schematic-dchxml-placed-marking-grid'
SCHEMATIC_ANGLE_NORMALIZATION = 'schematic-angle-normalization'
_MARKINGS = ('RefDes', 'Name', 'Value')
_PLACED_PART = r'(?P<part>/Schematic\[1\]/Components\[1\]/Part\[\d+\])'
_MODEL_ANGLE = re.compile(rf'{_PLACED_PART}/Show(?:RefDes|Name|Value)\.Angle')
_MODEL_MARKING = re.compile(
    rf'{_PLACED_PART}/Show(?P<mark>RefDes|Name|Value|Manufacturer|Datasheet)\.(?P<field>.+)')
_MARKING_IDENTITY = (
    '@record', 'Enabled', 'Type', 'PartType', 'Name', 'RefDes', 'PartName', 'PartDescriptor', 'AllowParts',
    'PartNumber', 'Sheet', 'HiddenId', 'PageHiddenId', 'GroupRef', 'HorzFlip', 'VertFlip', 'CustomMarkingFont',
    'MarkingFontSize', 'MarkingFontAll',
)
_QUARTERS = tuple(Decimal(str(turn * (math.pi / 2))) for turn in (1, 2, 3))
_PRINTS = {angle: {round(angle, places) for places in (4, 5, 6)} for angle in _QUARTERS}
_PLACEMENT_AXIS = re.compile(rf'{_PLACED_PART}/[XY]')
_MARKING_LAYOUT = ('Show', 'ShowPart', 'Align', 'Horz', 'Vert')
_MARKING_FRAME = ('X', 'Y', 'Angle')
_LENGTH = ('number', 'shared length')


def _same_quarter_turn(before, after):
    return is_printed_quarter_turn(before, after) or is_printed_quarter_turn(after, before)


def is_printed_quarter_turn(printed, exact):
    return printed in _PRINTS.get(exact, ())


def _placement_turn(before, after, authored, reopened):
    if reopened not in (0., 90., 180., 270.):
        return None
    turn = int(reopened // 90.)
    if authored != reopened and _placement_quarter_turn(authored, reopened) != turn:
        return None
    exact = Decimal(str(turn * (math.pi / 2)))
    for row in (before, after):
        token = _xml_attribute(row, 'Angle')
        if token is None:
            if turn != 0 or row.child('Angle') is not None:
                return None
        elif (token.arguments[0].kind != 'number' or token.arguments[0].unit
              or not (token.values[0] == exact or is_printed_quarter_turn(token.values[0], exact))):
            return None
    return turn


def reference_schematic_placement_frame(before, after, owner, authored, reopened, left, right, input_delta, units):
    """Verify the placement common to the local drawings and marking fields."""
    if left.get(owner+'/Angle') != right.get(owner+'/Angle'):
        return None
    turn = _placement_turn(before, after, authored['Angle'], reopened['Angle'])
    if turn is None:
        return None
    points = tuple(reference_dchxml_length_print(before, after, axis, sign, owner, axis, authored[axis], reopened[axis],
                                                left, right, input_delta, units) for axis, sign in (('X', 1), ('Y', -1)))
    return (turn, points) if None not in points else None


def _legacy_marking_angle(before, after, path, authored, reopened, left, right):
    old, new = (_xml_attribute(row, 'Angle') for row in (before, after))
    if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit for token in (old, new)):
        return None
    written = ('number', 'radians', reopened)
    if ((path in left) != (path in right) or left.get(path, written) != ('number', 'radians', float(old.values[0]))
            or right.get(path, written) != written
            or float(new.values[0]) != reopened):
        return None
    if old.values == new.values and authored == reopened:
        return ''
    exact = new.values[0]
    if ((authored == reopened or is_printed_quarter_turn(Decimal(str(authored)), exact))
            and (old.values[0] == exact or is_printed_quarter_turn(old.values[0], exact))):
        return _xml_wire_pair(old.path+'/@0', new.path+'/@0')
    return None


def reference_schematic_marking_fields(before, after, left, right, input_delta, *, source_model, actual):
    """Verify each legacy display print on an unchanged placement and marking."""
    display = before.metadata.get('units')
    if (source_model is None or display not in LEGACY_DCHXML_LENGTH_PLACES
            or any((tree.metadata.get('source_version'), tree.metadata.get('units')) != ('4.3.0.5', display)
                   for tree in (before, after))):
        return {}, {}
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if left[path] == right[path]:
            continue
        if (match := _MODEL_MARKING.fullmatch(path)) is not None and match['field'] in _MARKING_FRAME:
            candidates[match['part']].add(match['mark'])
        elif (match := _PLACEMENT_AXIS.fullmatch(path)) is not None:
            candidates.setdefault(match['part'], set())
    if not candidates:
        return {}, {}

    earlier, saved = ({row.path.removeprefix('/Source[1]'): row for row in doc.select('/Source/Schematic/Components/Part')}
                      for doc in (before, after))
    source, output = input_delta
    units = LengthUnits(display)
    placement_rule = _PLACEMENT_MM_RULE if display == 'mm' else _PLACEMENT_DISPLAY_RULE
    marking_rule = _MARKING_MM_RULE if display == 'mm' else _MARKING_DISPLAY_RULE
    modeled, serialized = {}, {}
    unset_blocks = schematic_xml_non_block_ids(source_model, actual, source, output, lambda: after)

    def unchanged(owner, fields):
        return all(left.get(path) == right.get(path) and source.get(path) == output.get(path)
                   for path in (owner+'/'+field for field in fields))

    def record(path, print_key, rule):
        if print_key:
            if path in left and left.get(path) != right.get(path):
                modeled[path] = rule
            serialized[print_key] = rule

    for owner in candidates.keys() & earlier.keys() & saved.keys():
        a, b = earlier[owner], saved[owner]
        identity = _MARKING_IDENTITY
        if owner+'/PageHiddenId' in unset_blocks and not a.children('BlockId'):
            identity = tuple(field for field in identity if field != 'PageHiddenId')
        if (not a.scalar('RefDes') or _placement_identity(a, include_index=False) != _placement_identity(b, include_index=False)
                or not unchanged(owner, identity)):
            continue
        original, written = source_model.select(owner), actual.select(owner)
        if len(original) != 1 or len(written) != 1:
            continue
        authored, reopened = original[0], written[0]
        frame = reference_schematic_placement_frame(a, b, owner, authored, reopened, left, right, input_delta, units)
        if frame is None:
            continue
        for axis, proof in zip(('X', 'Y'), frame[1], strict=True):
            record(owner+'/'+axis, proof, placement_rule)
        if angle := _quarter_turn_field(a, b):
            serialized[angle.path+'/@0'] = _PLACEMENT_RULE

        for mark in candidates[owner]:
            key = 'Show'+mark
            old, new = (row.child(mark+'Marking') for row in (a, b))
            if (old is None or new is None or _xml_contents(old, _MARKING_FRAME) != _xml_contents(new, _MARKING_FRAME)
                    or not unchanged(owner, (mark, *(key+'.'+field for field in _MARKING_LAYOUT)))):
                continue
            original_marking, saved_marking = authored[key], reopened[key]
            angle = _legacy_marking_angle(old, new, owner+'/'+key+'.Angle', original_marking[-1], saved_marking[-1], left, right)
            if angle is None:
                continue
            coordinates = tuple(reference_dchxml_length_print(old, new, axis, sign, owner, key+'.'+axis,
                                                              original_marking[index], saved_marking[index],
                                                              left, right, input_delta, units)
                                for axis, sign, index in (('X', 1, -3), ('Y', -1, -2)))
            if None in coordinates:
                continue
            for field, proof in zip(('X', 'Y', 'Angle'), (*coordinates, angle), strict=True):
                record(owner+'/'+key+'.'+field, proof, _RULE if field == 'Angle' else marking_rule)
    return modeled, serialized


def initial_dch_marking_grid(left, right, placement_grid, placement_angles):
    """Verify rounding of the same stored label, alignment and placement frame."""
    markings = defaultdict(list)
    global_choices = set()
    for path in left.keys() | right.keys():
        if left.get(path) == right.get(path):
            continue
        if match := _MODEL_MARKING.fullmatch(path):
            markings[match['part'], match['mark']].append((path, match['field']))
        elif path.startswith('/Schematic[1]/Show') and '_Global.' in path:
            global_choices.add(path.split('_Global.', 1)[0].removeprefix('/Schematic[1]/Show'))
    rules = {}
    placement = placement_grid.keys() | placement_angles.keys()
    for (part, text), changes in markings.items():
        if text in global_choices:
            continue
        if any(left.get(part+'/'+key) != right.get(part+'/'+key) for key in (*_MARKING_IDENTITY, text)):
            continue
        frame = (part+'/'+field for field in ('X', 'Y', 'Angle'))
        if any(left.get(path) != right.get(path) and path not in placement for path in frame):
            continue
        for path, field in changes:
            old, new = left.get(path), right.get(path)
            if not old or not new or old[:2] != new[:2]:
                break
            if field in ('X', 'Y') and old[:2] == ('number', 'shared length') and _wire_grid(old[2]) == new[2]:
                continue
            if (field == 'Angle' and old[:2] == ('number', 'radians')
                    and is_printed_quarter_turn(Decimal(str(old[2])), Decimal(str(new[2])))):
                continue
            break
        else:
            rules.update((path, _DCH_MARKING_GRID) for path, _ in changes)
    return rules


def initial_xml_marking_offsets(left, right, placement_grid, placement_angles, reopen):
    offsets = {}
    for path in initial_dch_marking_grid(left, right, placement_grid, placement_angles):
        match = _MODEL_MARKING.fullmatch(path)
        if match['mark'] in _MARKINGS and match['field'] in ('X', 'Y'):
            binary = right[path]
            offsets[path] = left[path], binary, (*_LENGTH, reopen(binary[2]))
    return offsets


def repeated_xml_marking_grid(left, right, offsets):
    """Follow proved DCH offsets back to the same marking in the XML model."""
    rules = {}
    for path, (first, _, returned) in offsets.items():
        match = _MODEL_MARKING.fullmatch(path)
        part, mark = match['part'], match['mark']
        if first == returned or left.get(path) != first or right.get(path) != returned:
            continue
        placement = (part+'/'+field for field in (*_MARKING_IDENTITY, mark, 'X', 'Y', 'Angle'))
        if any(left.get(field) != right.get(field) for field in placement):
            continue
        fields = (f'{part}/Show{mark}.{name}' for name in (*_MARKING_LAYOUT, *_MARKING_FRAME))
        if all(left.get(field) == right.get(field) or (field in offsets
               and (left.get(field), right.get(field)) == offsets[field][::2]) for field in fields):
            rules[path] = DCHXML_MARKING_GRID
    return rules


def dchxml_serialized_marking_grid(before, after, offsets):
    """Verify the XML declarations against both readbacks and the exact DCH print."""
    unit = before.metadata.get('units')
    if not offsets or unit is None or after.metadata.get('units') != unit:
        return {}
    placements = ({row.path.removeprefix('/Source[1]'): row
                   for row in tree.select('/Source/Schematic/Components/Part')} for tree in (before, after))
    earlier, saved = placements
    groups = defaultdict(dict)
    for path, proof in offsets.items():
        match = _MODEL_MARKING.fullmatch(path)
        groups[match['part'], match['mark']][match['field']] = proof
    units = LengthUnits(unit)
    rules = {}
    for (owner, mark), fields in groups.items():
        a, b = earlier.get(owner), saved.get(owner)
        if (a is None or b is None or not a.scalar('RefDes')
                or _placement_identity(a) != _placement_identity(b)
                or any(_xml_key(a, axis) != _xml_key(b, axis) for axis in _MARKING_FRAME)):
            continue
        old, new = (node.child(mark+'Marking') for node in (a, b))
        if old is None or new is None or _xml_contents(old, fields) != _xml_contents(new, fields):
            continue
        for axis, (first, binary, returned) in fields.items():
            initial, final = (_xml_attribute(node, axis) for node in (old, new))
            if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
                   for token in (initial, final)):
                continue
            sign = 1 if axis == 'X' else -1
            if (sign * units.to_shared(initial.values[0]) == first[2]
                    and sign * units.to_shared(final.values[0]) == returned[2]
                    and _number_equals(final.values[0], units.from_shared(sign * binary[2]))):
                rules[_xml_wire_pair(initial.path+'/@0', final.path+'/@0')] = DCHXML_MARKING_GRID
    return rules


def schematic_xml_marking_model_angles(left, right):
    accepted = {}
    for path in left.keys() & right.keys():
        if not path.endswith('.Angle') or (match := _MODEL_ANGLE.fullmatch(path)) is None:
            continue
        first, last = left[path], right[path]
        if (first[:2] != ('number', 'radians') or last[:2] != first[:2]
                or not _same_quarter_turn(Decimal(str(first[2])), Decimal(str(last[2])))):
            continue
        part = match['part']
        prefix = path.removesuffix('Angle')
        identity = [part+'/'+key for key in ('@record', 'RefDes', 'Sheet', 'PartNumber', 'HiddenId', 'X', 'Y', 'Angle')]
        identity += [prefix+key for key in ('Show', 'ShowPart', 'Align', 'Horz', 'Vert', 'X', 'Y')]
        if all(left.get(key) == right.get(key) for key in identity):
            accepted[path] = _RULE
    return accepted


def schematic_xml_text_drawing_model_angles(before, after, left, right, owners=None):
    """Compare the angle of a sheet or cached text drawing with unchanged contents."""
    angles = {path for path in left.keys() & right.keys()
              if path.endswith('/TextAngle') and left[path] != right[path]}
    if not angles or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    if owners is not None:
        angles.intersection_update(path+'/TextAngle' for path in owners)
    if not angles:
        return {}
    changed = sorted(path for path in left.keys() | right.keys() if left.get(path) != right.get(path))
    accepted = {}
    for path in angles:
        first, last = left[path], right[path]
        if (first[:2] != ('number', 'radians') or last[:2] != first[:2]
                or not _same_quarter_turn(Decimal(str(first[2])), Decimal(str(last[2])))):
            continue
        prefix = path.removesuffix('TextAngle')
        # A change in the drawing body is reviewed even if its angle also changed.
        index = bisect_left(changed, prefix)
        if changed[index] != path or (index+1 < len(changed) and changed[index+1].startswith(prefix)):
            continue
        matches = [doc.select(prefix[:-1]) for doc in (before, after)]
        if any(len(side) != 1 for side in matches):
            continue
        old, saved = (side[0] for side in matches)
        if old.get('Type') != 10 or saved.get('Type') != 10 or old.type != saved.type:
            continue
        if old.type == 'SymbolDrawing':
            parts = (row.parent.parent for row in (old, saved))
            earlier, written = (tuple(part.get(key) for key in ('Name', 'PartName', 'RefDes', 'PartType', 'Type'))
                                for part in parts)
            if not any(earlier[:3]) or earlier != written:
                continue
        elif old.type != 'SheetDrawing':
            continue
        accepted[path] = _DRAWING_RULE
    return accepted


def _quarter_turn_field(before, after):
    a, b = (_xml_attribute(row, 'Angle') for row in (before, after))
    if (a is not None and b is not None
            and all(row.arguments[0].kind == 'number' and not row.arguments[0].unit for row in (a, b))
            and _same_quarter_turn(a.values[0], b.values[0])):
        return b
    return None


def schematic_xml_angle_fields(before, after):
    scope = '/Source/Schematic/Components/Part'
    previous = {part.path: part for part in before.select(scope)}
    accepted = {}
    for part in after.select(scope):
        old = previous.get(part.path)
        refdes = part.scalar('RefDes')
        if (old is None or not refdes or old.scalar('RefDes') != refdes or not _same_xml_id(old, part)
                or any(_xml_key(old, key) != _xml_key(part, key)
                       for key in ('Sheet', 'PartNumber', 'UpdateId', 'X', 'Y', 'HorzFlip', 'VertFlip'))):
            continue
        if angle := _quarter_turn_field(old, part):
            accepted[angle.path+'/@0'] = _PLACEMENT_RULE
        elif _xml_key(old, 'Angle') != _xml_key(part, 'Angle'):
            continue
        for field in _MARKINGS:
            rows = tuple(owner.children(field+'Marking') for owner in (old, part))
            if any(len(side) != 1 for side in rows):
                continue
            first, last = (side[0] for side in rows)
            if (angle := _quarter_turn_field(first, last)) and _xml_contents(first, ('Angle',)) == _xml_contents(last, ('Angle',)):
                accepted[angle.path+'/@0'] = _RULE
    return accepted


def _sheet_text_drawing_body(old, saved, units):
    omit = ['Angle']
    mono = [_xml_key(row, 'FontMono') for row in (old, saved)]
    if any(value is False for value in mono) and None in mono:
        omit.append('FontMono')
    for name in ('TextWidth', 'TextHeight'):
        values = [_xml_key(row, name) for row in (old, saved)]
        if None in values and any(type(value) in (Decimal, int) and value >= 0 for value in values):
            omit.append(name)

    # These fields still have their own serialized comparison. The angle
    # only needs to match the text body and the same underlying anchor.
    omitted_paths = set()
    first, last = (row.select('Points/Point') for row in (old, saved))
    if len(first) == len(last) == 1:
        for axis in ('X', 'Y'):
            a, b = (_xml_attribute(row, axis) for row in (first[0], last[0]))
            if not all(token is not None and token.arguments[0].kind == 'number' and not token.arguments[0].unit
                       for token in (a, b)):
                continue
            earlier, written = (units.to_shared(token.values[0]) for token in (a, b))
            if earlier == written:
                omitted_paths.update((a.path, b.path))
    return _xml_contents(old, omit, omit_paths=omitted_paths) == _xml_contents(saved, omit, omit_paths=omitted_paths)


def _text_drawing_angles(earlier, written, *, sheet_units=None):
    first, last = (owner.select('Shapes/Shape') for owner in (earlier, written))
    if len(first) != len(last):
        return
    for old, saved in zip(first, last):
        if _xml_key(old, 'Type') != 'Text' or _xml_key(saved, 'Type') != 'Text':
            continue
        if not (_same_xml_id(old, saved)
                or (sheet_units is None and old.child('Id') is None and saved.child('Id') is None)):
            continue
        if (angle := _quarter_turn_field(old, saved)) is None:
            continue
        same_body = (_sheet_text_drawing_body(old, saved, sheet_units) if sheet_units is not None
                     else _xml_contents(old, ('Angle',)) == _xml_contents(saved, ('Angle',)))
        if same_body:
            before_path, after_path = _xml_attribute(old, 'Angle').path+'/@0', angle.path+'/@0'
            yield (before_path if before_path == after_path else (before_path, after_path)), _DRAWING_RULE


def schematic_xml_text_drawing_angles(before, after, component_pairs=None):
    """Verify the printed angle on the same text shape in both XML files."""
    display = before.metadata.get('units')
    if display is None or display != after.metadata.get('units'):
        return {}
    units = LengthUnits(display)
    sheets = (doc.select('/Source/Schematic') for doc in (before, after))
    first, last = sheets
    accepted = dict(_text_drawing_angles(first[0], last[0], sheet_units=units)) if len(first) == len(last) == 1 else {}
    if component_pairs is None:
        scope = '/Source/Library/Components/Component'
        earlier, written = (doc.select(scope) for doc in (before, after))
        old_styles, new_styles = (Counter(_xml_key(row, 'ComponentStyle') for row in side)
                                  for side in (earlier, written))
        previous = {row.path: row for row in earlier}
        component_pairs = []
        for row in written:
            style = _xml_key(row, 'ComponentStyle')
            old = previous.get(row.path)
            if style and old is not None and _xml_key(old, 'ComponentStyle') == style and old_styles[style] == new_styles[style] == 1:
                component_pairs.append((old, row))
    for old, saved in component_pairs:
        first, last = (row.children('Part') for row in (old, saved))
        roster, saved_roster = (tuple(map(project_xml_part_identity, parts)) for parts in (first, last))
        if roster != saved_roster:
            continue
        for original, rebuilt, part in zip(first, last, roster, strict=True):
            if any(part[:3]):
                accepted.update(_text_drawing_angles(original, rebuilt))
    return accepted
