"""Verify schematic drawing projections and defaults across formats."""
from collections import defaultdict
from decimal import Decimal
from fractions import Fraction
from io import BytesIO
from math import pi
import re
from xml.etree import ElementTree

from diptracelib import Record
from diptracelib.common.measurements import LengthUnits, SHARED_PER_UNIT

from .acceptance import (
    NON_TEXT_DRAWING_CONTENT, _dchxml_cached_patterns, _dchxml_placed_patterns, _exact_xml_length, _wire_grid,
    _xml_element_scalar, _xml_key, _xml_records, _xml_wire_pair,
    schematic_placement_angle_grid,
)
from .schematic_marking_precision import is_printed_quarter_turn


_DRAWING = re.compile(
    r'(?P<shape>/Schematic\[1\](?:/Components\[1\]/Part\[\d+\](?:/Pattern\[1\])?'
    r'|/CacheLib\[1\]/Slots\[1\]/Slot\[\d+\]/Definition\[\d+\]/(?:Part|Pattern)\[1\])?'
    r'/Shapes\[1\]/Shape\[\d+\])/(?P<field>.+)'
)
_TEXT_FIELDS = ('FontName', 'FontSize', 'FontWidth', 'VectorFont', 'FontScale', 'FontMono',
                'TextVert', 'TextHorz', 'TextAlign', 'LineSpacing')
_LIBRARY_DEFAULT = ('', 6., -1., True, 1., False, 0, 0, 0, 1.2)
_DCH_TAHOMA_SYMBOL_PRESET = ('Tahoma', 10., -2., True, 1., False, -1, -1, -1, 1.2)
_SYMBOL_DEFAULTS = {('', 10., -2., True, 1., False, -1, -1, -1, 1.2), _DCH_TAHOMA_SYMBOL_PRESET}
_CLEARED_FOOTPRINT_DEFAULT = ('', 0., 0., False, 0., False, 0, 0, 0, 0.)
_LEGACY_FOOTPRINT_DEFAULT = ('Tahoma', 4., -2., True, 1., False, 0, 0, -1, 1.2)
_CLEARED_FOOTPRINT_ALIGNMENT = ('', 0., 0., False, 0., False, 0, 0, -1, 1.2)
_FOOTPRINT_DEFAULTS = {_CLEARED_FOOTPRINT_DEFAULT, _LEGACY_FOOTPRINT_DEFAULT}
_DCH_BOUNDARY_PRESETS = {(0., _CLEARED_FOOTPRINT_DEFAULT), (0., _CLEARED_FOOTPRINT_ALIGNMENT),
                         (-1., _CLEARED_FOOTPRINT_ALIGNMENT), (-1., _LEGACY_FOOTPRINT_DEFAULT)}
_RULE = 'schematic-dch-geometric-text-default'
_BOUNDARY_RULE = 'schematic-dch-empty-boundary-drawing-default'
_XML_BOUNDARY_RULE = 'schematic-xml-empty-boundary-drawing-default'
_XML_BOUNDARY_VERTICES_RULE = 'schematic-xml-inactive-footprint-drawing-vertices'
_XML_BOUNDARY_TEXT_RULE = 'schematic-xml-inactive-footprint-drawing-text'
_SHEET_DEFAULT_RULE = 'schematic-dch-unused-sheet-drawing-default'
_XML_SHEET_PICTURE_DEFAULT_RULE = 'schematic-xml-unused-sheet-picture-default'
_SHEET_GRID_RULE = 'schematic-dch-sheet-drawing-grid'
_SYMBOL_GRID_RULE = 'schematic-dch-symbol-drawing-grid'
_TEXT_ANGLE_GRID = 'schematic-text-angle-grid'
_BOUNDARY_APPEARANCE = frozenset((*_TEXT_FIELDS, 'Width'))
_BOUNDARY_ZERO_POINT = re.compile(r'Points_New\[1\]/pt\[[12]\]/(?:@record|X|Y)')
_SHEET = '/Schematic[1]/Shapes[1]/Shape['
_SHEET_SHAPES = ['Source', 'Schematic', 'Shapes']
_XML_TEXT_OPTIONS = frozenset(('FontName', 'FontSize', 'FontSizeFloat', 'FontWidth', 'FontVector', 'FontScale',
                              'FontMono', 'FontColor', 'TextWidth', 'TextHeight', 'VertAlign', 'HorzAlign',
                              'TextAlign', 'LineSpacing', 'Angle', 'TextLines', 'Lines'))
_XML_PICTURE_OPTIONS = frozenset(('PictureWidth', 'PictureHeight', 'PictureProportions', 'PictureTransparent',
                                 'PictureFlipped', 'PictureFile'))
_XML_STROKE_OPTIONS = frozenset(('Color', 'BrushColor', 'LineWidth'))
_PICTURE_DEFAULTS = {'Picture_Width': (1., 0.), 'Picture_Height': (1., 0.), 'Picture_Proportions': (True, False)}
_TEXT_STROKE_DEFAULTS = {'Color': (0x8A8A8A, 0), 'BrushColor': (0x8A8A8A, 0), 'PenWidth': (1., -1.)}
_DCH_GEOMETRIC_TEXT = {('', 0., 0., False, 0., False, -1, -1, -1, 1.2),
                       ('', 0., 0., False, 0., False, -1, -1, -1, 0.),
                       ('', 0., -2., False, 1., False, -1, -1, -1, 1.2),
                       _DCH_TAHOMA_SYMBOL_PRESET}
_DCH_FOOTPRINT_GEOMETRIC_TEXT = _FOOTPRINT_DEFAULTS | {_CLEARED_FOOTPRINT_ALIGNMENT}
_GEOMETRIC_TEXT_FIELDS = frozenset((*_TEXT_FIELDS, 'ShowPart',
    'TextLine[1]/pt[1]/@record', 'TextLine[1]/pt[1]/Text'))
_QUARTER_TURNS = {turn * 90.: turn * (pi / 2.) for turn in range(4)}
_VERTEX = re.compile(r'Points_New\[1\]/pt\[\d+\]/[XY]')
_PART_FRAME = ('@record', 'Enabled', 'Type', 'Name', 'RefDes', 'PartName', 'PartNumber', 'PartType', 'HiddenId',
               'Sheet', 'PageHiddenId', 'GroupRef', 'Angle', 'HorzFlip', 'VertFlip')
_PATTERN_FRAME = ('@record', 'Name', 'Name_Unique', 'Type', 'PatternOrientation')
_SETTING_WIDTH_RULE = 'schematic-xml-setting-width-units'
_SETTING_WIDTHS = {'WireLineWidth': 'Wire', 'NodeSize': 'NodeSize', 'BusLineWidth': 'Bus',
                   'TableLineWidth': 'Table', 'TitlesLineWidth': 'Titles'}
_SETTINGS = '/Schematic[1]/Settings[1]'
_XML_LINE_WIDTHS = '/Source/Schematic/Settings/LineWidth'
_LENGTH = ('number', 'shared length')


def schematic_xml_setting_widths(left, right, load_wire):
    """Verify setting widths against the exact declared units and saved numeric tokens."""
    candidates = {}
    for field, tag in _SETTING_WIDTHS.items():
        path = _SETTINGS+'/'+field
        first, saved = left.get(path, ()), right.get(path, ())
        if first[:2] == saved[:2] == _LENGTH and first != saved and first[2] >= 0:
            candidates[path] = tag, first[2], saved[2]
    if not candidates:
        return {}
    wire = load_wire()
    widths = wire.select(_XML_LINE_WIDTHS)
    display = wire.metadata.get('units')
    if len(widths) != 1 or display not in SHARED_PER_UNIT:
        return {}
    units = LengthUnits(display)
    return {path: _SETTING_WIDTH_RULE for path, (tag, first, saved) in candidates.items()
            if _exact_xml_length(_xml_element_scalar(widths[0], tag), first, saved, units)}


def reference_schematic_xml_setting_widths(before, after, left, right, input_delta, *, original):
    """Verify an editor print that expresses the exact authored width in display units."""
    display = before.metadata.get('units')
    if (original is None or input_delta is None or display not in SHARED_PER_UNIT
            or after.metadata.get('units') != display):
        return {}, {}
    earlier, saved = (wire.select(_XML_LINE_WIDTHS) for wire in (before, after))
    if len(earlier) != 1 or len(saved) != 1:
        return {}, {}
    settings = original.one(_SETTINGS)
    units = LengthUnits(display)
    scale = Fraction(str(SHARED_PER_UNIT[display]))
    modeled, serialized = {}, {}
    for field, tag in _SETTING_WIDTHS.items():
        old, new = (_xml_element_scalar(rows[0], tag) for rows in (earlier, saved))
        if (old is None or new is None or old.values == new.values
                or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (old, new))):
            continue
        width = settings[field]
        old_fact, new_fact = ((*_LENGTH, units.to_shared(row.values[0])) for row in (old, new))
        if (width < 0 or Fraction(old.values[0])*scale != Fraction(str(width))
                or not _exact_xml_length(new, width, new_fact[2], units)):
            continue
        path = settings.path+'/'+field
        if old_fact != new_fact:
            if (left.get(path), right.get(path)) != (old_fact, new_fact):
                continue
            modeled[path] = _SETTING_WIDTH_RULE
        elif path in left or path in right:
            continue
        serialized[_xml_wire_pair(old.path+'/@0', new.path+'/@0')] = _SETTING_WIDTH_RULE
    return modeled, serialized


def _drawing_fields(paths):
    shapes = defaultdict(set)
    for path in paths:
        if (match := _DRAWING.fullmatch(path)) is not None:
            shapes[match['shape']].add(match['field'])
    return shapes


def _owner_identity(shape, verified_text=()):
    owner = shape.parent.parent
    fields = ('Name', 'PartName', 'RefDes', 'PartType')

    def values(row, keys):
        if not verified_text:
            return tuple(row.get(key) for key in keys)
        prefix = row.path+'/'
        return tuple(None if prefix+key in verified_text else row.get(key) for key in keys)

    if owner.type == 'Pattern':
        part = owner.parent
        if part.type == 'LibraryDefinition':
            part = part.one('Part')
        return owner.type, *values(owner, ('Name',)), *values(part, fields)
    return owner.type, *values(owner, fields)


def xml_geometric_drawing_projection(before, after, left, right, data, *, source, load_wire,
                                    verified_fields=(), announced_inactive_drawings=()):
    """Verify lengths and inactive text slots on geometric schematic drawings."""
    if not (left or right) or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    drawings = _drawing_fields(left.keys() | right.keys())
    if not drawings:
        return {}
    try:
        _, root = next(ElementTree.iterparse(BytesIO(data), events=('start',)))
        units = LengthUnits(root.attrib['Units'])
    except (ElementTree.ParseError, KeyError, ValueError, StopIteration):
        return {}

    def convert(value):
        return units.to_shared(units.from_shared(value))

    def matches_length(old, new):
        return (old and new and old[:2] == new[:2] == ('number', 'shared length')
                and convert(old[2]) == new[2] == convert(new[2]))

    rules = {}
    boundaries = []
    for owner, fields in drawings.items():
        vertices = {field for field in fields if _VERTEX.fullmatch(field)}
        text = fields & _GEOMETRIC_TEXT_FIELDS if source == 'dch' else set()
        footprint = '/Pattern[1]/' in owner
        width_field = 'Width' if footprint else 'PenWidth'
        width = fields & {width_field}
        if (not (vertices or text or width or owner in announced_inactive_drawings)
                or fields & {'@record', 'Type', 'Enabled', 'Index', 'GroupRef', 'Pad'}):
            continue
        old, new = before.select(owner), after.select(owner)
        if len(old) != 1 or len(new) != 1:
            continue
        original, saved = old[0], new[0]
        kind = 'PatternDrawing' if footprint else 'SymbolDrawing'
        if original.type == saved.type == 'PatternDrawing' and original['Type'] == saved['Type'] == 0:
            padding = set()
            if source == 'dch' and 'Layer' not in fields:
                padding = fields & _BOUNDARY_APPEARANCE
                padding.update(field for field in fields if _BOUNDARY_ZERO_POINT.fullmatch(field))
            if padding or owner in announced_inactive_drawings:
                boundaries.append((original, saved, padding))
            continue
        if ('Layer' in fields or original.type != kind or saved.type != kind or not 1 <= original['Type'] < 10
                or (footprint and original['Type'] == 7)):
            continue
        if _owner_identity(original) != _owner_identity(saved):
            continue
        if footprint and not _matches_drawing_frame(saved, (left, right), verified_fields,
                                                      length_projection=matches_length):
            continue
        if len(original.select('Points_New/pt')) != len(saved.select('Points_New/pt')):
            continue
        if not all(matches_length(left.get(owner+'/'+field), right.get(owner+'/'+field)) for field in vertices):
            continue
        scope = 'footprint' if footprint else 'symbol'
        rules.update((owner+'/'+field, f'schematic-xml-{scope}-vertex-units') for field in vertices)
        if width:
            path = owner+'/'+width_field
            if not matches_length(left.get(path), right.get(path)):
                continue
            rules[path] = f'schematic-xml-{scope}-stroke-units'
        if source == 'dch' and not footprint and 'TextAngle' in fields:
            placement = saved.parent.parent
            default_angle = _QUARTER_TURNS.get(placement.get('Angle', 0.))
            if (default_angle is not None and saved.get('TextAngle') == default_angle
                    and original.get('TextAngle') in _QUARTER_TURNS.values()
                    and _matches_drawing_frame(saved, (left, right), verified_fields,
                                               length_projection=matches_length)):
                text.add('TextAngle')
        if not text or fields.difference(vertices, width, text) or original.get('MarkingGenerated'):
            continue
        presets = _DCH_FOOTPRINT_GEOMETRIC_TEXT if footprint else _DCH_GEOMETRIC_TEXT
        if (tuple(original.get(field) for field in _TEXT_FIELDS) not in presets
                or tuple(saved.get(field) for field in _TEXT_FIELDS) != _LIBRARY_DEFAULT or saved.get('ShowPart')):
            continue
        if tuple(line['Text'] for line in original.select('TextLine/pt')) not in ((), ('',)) or saved.select('TextLine/pt'):
            continue
        rules.update((owner+'/'+field, f'schematic-xml-geometric-{scope}-text-default') for field in text)
    if boundaries:
        rules.update(_xml_footprint_boundaries(boundaries, load_wire, (left, right), verified_fields,
                                               matches_length, announced_inactive_drawings))
    return rules


def _sheet_declarations(source):
    shapes = {}
    stack = []
    for event, node in ElementTree.iterparse(BytesIO(source), events=('start', 'end')):
        if event == 'start':
            stack.append(node.tag)
            if len(stack) == 4 and stack[:3] == _SHEET_SHAPES and node.tag == 'Shape':
                declared = set(node.attrib)
                shapes[f'{_SHEET}{len(shapes) + 1}]'] = declared
            elif len(stack) == 5 and stack[:3] == _SHEET_SHAPES and stack[3] == 'Shape':
                declared.add(node.tag)
        else:
            if stack == _SHEET_SHAPES:
                return shapes
            node.clear()
            stack.pop()
    return shapes


def _wire_distance(first, last):
    length = ('number', 'shared length')
    return bool(first and last and first[:2] == last[:2] == length and _wire_grid(first[2]) == last[2])


def _printed_sheet_angle(first, last):
    radians = ('number', 'radians')
    return bool(first and last and first[:2] == last[:2] == radians
                and is_printed_quarter_turn(Decimal(str(first[2])), Decimal(str(last[2]))))


def _sheet_save_matches(kind, owner, fields, original, written, *, length_projection=_wire_distance):
    for field in fields:
        path = owner+'/'+field
        first, last = original.get(path), written.get(path)
        if kind == 10 and field == 'TextAngle' and _printed_sheet_angle(first, last):
            continue
        if (_VERTEX.fullmatch(field) or field == 'PenWidth') and length_projection(first, last):
            continue
        return False
    return True


def _same_distinct_vertices(before, after):
    original, saved = (shape.select('Points_New/pt') for shape in (before, after))
    if len(original) != len(saved):
        return False
    return len({(point['X'], point['Y']) for point in original}) == len({(point['X'], point['Y']) for point in saved})


def initial_dch_sheet_drawing_grid(before, after, left, right, *, length_projection=_wire_distance):
    """Verify rounding on the same saved sheet drawings and reference targets."""
    if not hasattr(before, 'one') or not hasattr(after, 'one'):
        return {}
    rules = {}
    paths = (path for path in left.keys() | right.keys() if path.startswith(_SHEET))
    for owner, fields in _drawing_fields(paths).items():
        if '@record' in fields:
            continue
        drawing = after.one(owner)
        if (not 1 <= drawing['Type'] <= 10
                or not _sheet_save_matches(drawing['Type'], owner, fields, left, right, length_projection=length_projection)):
            continue
        if any(_VERTEX.fullmatch(field) for field in fields) and not _same_distinct_vertices(before.one(owner), drawing):
            continue
        rules.update((owner+'/'+field, _SHEET_GRID_RULE) for field in fields)
    return rules


def initial_dch_symbol_drawing_grid(before, after, left, right, *, length_projection=_wire_distance):
    """Verify binary rounding of geometry on the same cached or placed symbol."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    paths = (path for path in left.keys() | right.keys() if '/Shapes[1]/Shape[' in path
             and '/Pattern[1]/' not in path and not path.startswith(_SHEET))
    drawings = _drawing_fields(paths)
    if not drawings:
        return {}
    rules = {}
    angles = schematic_placement_angle_grid(left, right)
    for owner, fields in drawings.items():
        if not all((field == 'PenWidth' or _VERTEX.fullmatch(field))
                   and length_projection(left.get(owner+'/'+field), right.get(owner+'/'+field)) for field in fields):
            continue
        old, new = before.select(owner), after.select(owner)
        if len(old) != 1 or len(new) != 1:
            continue
        original, saved = old[0], new[0]
        if (original.type != 'SymbolDrawing' or saved.type != original.type or not 1 <= original['Type'] <= 10
                or _owner_identity(original) != _owner_identity(saved)
                or not _matches_drawing_frame(saved, (left, right), angles, length_projection=length_projection)):
            continue
        if original['Type'] == 10 and ('PenWidth' in fields or original.get('MarkingGenerated')
                or saved.get('MarkingGenerated') or len(original.select('Points_New/pt')) != 1
                or len(saved.select('Points_New/pt')) != 1):
            continue
        if fields != {'PenWidth'} and not _same_distinct_vertices(original, saved):
            continue
        rules.update((owner+'/'+field, _SYMBOL_GRID_RULE) for field in fields)
    return rules


def schematic_text_angle_grid(before, after, left, right, destination, placement_angles, projected_text):
    """Verify exact quarter-turn rounding on drawings with unchanged contents."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    changes = _drawing_fields(path for path in left.keys() | right.keys() if left.get(path) != right.get(path))
    rules = {}
    frame = placement_angles.keys() | projected_text.keys()
    for owner, fields in changes.items():
        if fields != {'TextAngle'}:
            continue
        path = owner+'/TextAngle'
        printed, exact = (right.get(path), left.get(path)) if destination == 'asc' else (left.get(path), right.get(path))
        if not _printed_sheet_angle(printed, exact) or printed[2] != _wire_grid(exact[2]):
            continue
        earlier, written = before.select(owner), after.select(owner)
        if len(earlier) != 1 or len(written) != 1:
            continue
        old, = earlier
        saved, = written
        if old.type != saved.type or _owner_identity(old, projected_text) != _owner_identity(saved, projected_text):
            continue
        if _matches_drawing_frame(saved, (left, right), frame):
            rules[path] = _TEXT_ANGLE_GRID
    return rules


def _sheet_drawing_defaults(saved, generated, fields, declared, input_delta, input_changes):
    kind = saved['Type']
    owner = generated.path
    if kind != generated['Type'] or not 1 <= kind <= 10:
        return {}
    if not _sheet_save_matches(kind, owner, input_changes, *input_delta):
        return {}

    candidates = {}
    if _XML_PICTURE_OPTIONS.isdisjoint(declared):
        candidates.update((field, _SHEET_DEFAULT_RULE) for field, values in _PICTURE_DEFAULTS.items()
                          if (saved[field], generated[field]) == values)
    if kind == 10 and _XML_STROKE_OPTIONS.isdisjoint(declared):
        candidates.update((field, _SHEET_DEFAULT_RULE) for field, values in _TEXT_STROKE_DEFAULTS.items()
                          if (saved[field], generated[field]) == values)
    if kind < 10 and _XML_TEXT_OPTIONS.isdisjoint(declared):
        if (tuple(saved.get(field) for field in _TEXT_FIELDS) in _SYMBOL_DEFAULTS
                and tuple(generated.get(field) for field in _TEXT_FIELDS) == _LIBRARY_DEFAULT):
            candidates.update((field, _RULE) for field in _TEXT_FIELDS)
        if (saved['FontColor'], generated['FontColor']) == (0xC0C0C0, 0):
            candidates['FontColor'] = _RULE
    if not fields <= candidates.keys():
        return {}
    return {owner+'/'+field: candidates[field] for field in fields}


def xml_sheet_drawing_projections(before, after, left, right, *, load_wire, omitted_text, binary_input):
    """Verify omitted picture defaults and reported stored text on a surviving sheet drawing."""
    picture_defaults = {path.rsplit('/', 1)[0] for path in left.keys() & right.keys()
                        if path.startswith(_SHEET) and path.rsplit('/', 1)[1] in _PICTURE_DEFAULTS} if binary_input else set()
    candidates = picture_defaults | {path for path in omitted_text if path.startswith(_SHEET)}
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    tree = load_wire()
    scope = '/Schematic/Shapes/Shape'
    earlier, reopened = (doc.select(scope) for doc in (before, after))
    declarations = tree.select('/Source'+scope)
    if len(earlier) != len(reopened) or len(earlier) != len(declarations):
        return {}
    units = LengthUnits(tree.metadata['units'])

    def identity(drawing):
        return tuple(getattr(value, 'path', value) for value in (
            drawing['Type'], drawing['Enabled'], drawing.get('Sheet'), drawing.get('GroupRef'),
            drawing.get('NetLabelTarget'), drawing.get('BusLabelTarget')))

    rules = {}
    for original, saved, wire in zip(earlier, reopened, declarations, strict=True):
        owner = saved.path
        if (owner not in candidates or not 1 <= original['Type'] <= 11 or identity(original) != identity(saved)
                or _xml_key(wire, 'Id') != saved.ordinal):
            continue
        old_points, new_points = (row.select('Points_New/pt') for row in (original, saved))
        if len(old_points) != len(new_points) or any(
                x[axis] != y[axis] and units.to_shared(units.from_shared(x[axis])) != y[axis]
                for x, y in zip(old_points, new_points, strict=True) for axis in 'XY'):
            continue
        old_lines, new_lines = (row.select('TextLine/pt') for row in (original, saved))
        omitted = (owner in omitted_text and original['Type'] != 10 and not new_lines
                   and any(line['Text'] for line in old_lines)
                   and all(wire.child(name) is None for name in ('TextLines', 'Lines')))
        if omitted:
            expected = {line.path+suffix: fact for line in old_lines for suffix, fact in (
                ('/@record', ('record', '', 'TextLine')), ('/Text', ('text', '', line['Text'])))}
            table = owner+'/TextLine[1]/@record'
            if left.get(table) == ('record', '', 'TextLines'):
                expected[table] = left[table]
            omitted = all(left.get(path) == fact and path not in right for path, fact in expected.items())
            if omitted:
                rules.update(dict.fromkeys(expected, NON_TEXT_DRAWING_CONTENT))
        if (owner not in picture_defaults or original['Type'] == 11
                or any(wire.child(field) is not None for field in _XML_PICTURE_OPTIONS)
                or (not omitted and [line['Text'] for line in old_lines] != [line['Text'] for line in new_lines])):
            continue
        if any((row['Picture_Width'], row['Picture_Height']) != dimensions or row['Picture_File']
               or row['Picture_File_Variable'] or row['Picture_Transparent']
               or row['BitmapIndex'] != -1 or row.get('PictureFlipped')
               for row, dimensions in ((original, (1., 1.)), (saved, (0., 0.)))):
            continue
        rules.update((owner+'/'+field, _XML_SHEET_PICTURE_DEFAULT_RULE) for field, values in _PICTURE_DEFAULTS.items()
                     if (original[field], saved[field]) == values)
    return rules


def _matches_drawing_frame(drawing, input_delta, verified_fields, reference_delta=None, *, length_projection=_wire_distance):
    """Verify the placement and footprint frame against the input and any reference."""
    owner = drawing.parent.parent
    frames = []
    if owner.type == 'Pattern':
        frames.append((owner.path, _PATTERN_FRAME, ('OriginX', 'OriginY')))
        owner = owner.parent
        if owner.type == 'LibraryDefinition':
            owner = owner.one('Part')
    frames.append((owner.path, _PART_FRAME, ('X', 'Y', 'Origin_X', 'Origin_Y')))
    for row in (drawing, owner):
        if isinstance(group := row.get('GroupRef'), Record):
            # A sheet group has its own pivot. Its placed members store
            # their positions independently in the sheet coordinate frame.
            lengths = () if group.type == 'SchematicGroup' else ('X', 'Y')
            frames.append((group.path, ('@record', 'Enabled', 'Id'), lengths))
    original, written = input_delta
    for path, fixed, lengths in frames:
        for field in fixed + lengths:
            name = path+'/'+field
            if reference_delta is not None and reference_delta[0].get(name) != reference_delta[1].get(name):
                return False
            first, last = original.get(name), written.get(name)
            if (first != last and name not in verified_fields
                    and (field not in lengths or not length_projection(first, last))):
                return False
    return True


def _unbound_boundary_drawing(row):
    return (row.ordinal in (0, row.parent.child_count('Shape')-1)
            and row.get('GroupRef') is None
            and row.get('Pad') is None and row.get('PadId') in (None, -1))


def _empty_boundary_drawing(row, width, font, *, allow_zero_points=False):
    points = row.select('Points_New/pt')
    return (_unbound_boundary_drawing(row)
            and (not points or (allow_zero_points and len(points) == 2
                               and all(point['X'] == point['Y'] == 0 and not point.incoming() for point in points)))
            and not any(line['Text'] for line in row.select('TextLine/pt'))
            and row['Width'] == width and tuple(row.get(field) for field in _TEXT_FIELDS) == font)


def _omitted_boundary_content(original, saved, input_delta):
    if not _unbound_boundary_drawing(original):
        return {}
    for old_shape, saved_shape in zip(original.parent.children('Shape')[1:-1],
                                       saved.parent.children('Shape')[1:-1], strict=True):
        if old_shape['Type'] <= 0 or old_shape['Type'] != saved_shape['Type']:
            return {}
    left, right = input_delta
    rules = {}

    def account(expected, rule):
        if all(left.get(path) == fact and path not in right for path, fact in expected.items()):
            rules.update(dict.fromkeys(expected, rule))

    points = original.select('Points_New/pt')
    if any(point['X'] or point['Y'] for point in points) and not any(point.incoming() for point in points):
        account({point.path+suffix: fact for point in points for suffix, fact in (
            ('/@record', ('record', '', 'Point')), ('/X', ('number', 'shared length', point['X'])),
            ('/Y', ('number', 'shared length', point['Y'])))}, _XML_BOUNDARY_VERTICES_RULE)

    lines = original.select('TextLine/pt')
    if (any(line['Text'] for line in lines) and not saved.select('TextLine/pt')
            and not any(line.incoming() for line in lines)):
        account({line.path+suffix: fact for line in lines for suffix, fact in (
            ('/@record', ('record', '', 'TextLine')), ('/Text', ('text', '', line['Text'])))}, _XML_BOUNDARY_TEXT_RULE)
    return rules


def _xml_footprint_boundaries(boundaries, load_wire, input_delta, verified_fields, matches_length,
                              announced_inactive_drawings):
    """Verify unused settings and points on regenerated DCHXML footprint slots."""
    owners = {row.parent.parent.parent.path for _, row, _ in boundaries}
    placements = {path for path in owners if path.startswith('/Schematic[1]/Components[1]/')}
    wire = load_wire()
    patterns = _dchxml_placed_patterns(wire, placements) | _dchxml_cached_patterns(wire, owners - placements)
    rules = {}
    for original, saved, padding in boundaries:
        pattern = saved.parent.parent
        owner = pattern.parent
        binding = patterns.get(owner.path)
        if (binding is None or _owner_identity(original) != _owner_identity(saved)
                or not _matches_drawing_frame(saved, input_delta, verified_fields, length_projection=matches_length)):
            continue
        identity, wire_pattern = binding
        if wire_pattern.scalar('Name') != pattern['Name']:
            continue
        if owner.path in placements:
            if identity[0][0] != owner['RefDes']:
                continue
        else:
            name, part_name, refdes = identity[2][:3]
            part = owner.one('Part')
            if (name, part_name or '', refdes or '') != (part['Name'], part['PartName'], part['RefDes']):
                continue
        old_count = original.parent.child_count('Shape')
        new_count = saved.parent.child_count('Shape')
        if old_count != new_count or new_count < 2:
            continue
        written = _xml_records(wire_pattern, 'Shapes', 'Shape')
        if len(written) != new_count - 2 or any(_xml_key(row, 'Type') in (None, 'None') for row in written):
            continue
        if (not _empty_boundary_drawing(saved, .3, _LIBRARY_DEFAULT)
                or any(row.incoming() or row.get('Locked') or row.get('AllLayers') for row in (original, saved))):
            continue
        if original.path in announced_inactive_drawings:
            rules.update(_omitted_boundary_content(original, saved, input_delta))
        preset = original['Width'], tuple(original.get(field) for field in _TEXT_FIELDS)
        if padding and preset in _DCH_BOUNDARY_PRESETS and _empty_boundary_drawing(original, *preset, allow_zero_points=True):
            rules.update((saved.path+'/'+field, _XML_BOUNDARY_RULE) for field in padding)
    return rules


def reference_geometric_text_defaults(reference, actual, left, right, input_delta, source_data=None):
    """Account for observed initialization of unused drawing fields."""
    if input_delta is None:
        return {}
    changes = _drawing_fields(left.keys() | right.keys())
    owners = {owner: fields for owner, fields in changes.items()
              if fields <= _BOUNDARY_APPEARANCE or owner.startswith(_SHEET)}
    if not owners:
        return {}
    # Sheet defaults require checking the corresponding declarations in the source.
    sheet_shapes = {}
    if source_data is not None and any(owner.startswith(_SHEET) for owner in owners):
        sheet_shapes = _sheet_declarations(source_data)
    input_changes = _drawing_fields(input_delta[0].keys() | input_delta[1].keys())
    projected_angles = schematic_placement_angle_grid(*input_delta)
    original, written = input_delta
    rules = {}
    for owner, fields in owners.items():
        if owner.startswith(_SHEET):
            if owner in sheet_shapes and '@record' not in fields:
                saved, generated = reference.one(owner), actual.one(owner)
                rules.update(_sheet_drawing_defaults(saved, generated, fields, sheet_shapes[owner],
                                                      input_delta, input_changes.get(owner, ())))
            continue
        saved, generated = reference.one(owner), actual.one(owner)
        footprint = saved.type == 'PatternDrawing'
        text_kind = 7 if footprint else 10
        if saved.type != generated.type or _owner_identity(saved) != _owner_identity(generated):
            continue
        if footprint and saved['Type'] == generated['Type'] == 0:
            if (owner not in input_changes and saved.parent.child_count('Shape') == generated.parent.child_count('Shape')
                    and _empty_boundary_drawing(saved, 0., _CLEARED_FOOTPRINT_DEFAULT)
                    and _empty_boundary_drawing(generated, .3, _LIBRARY_DEFAULT)
                    and _matches_drawing_frame(generated, input_delta, projected_angles, (left, right))):
                rules.update((owner+'/'+field, _BOUNDARY_RULE) for field in fields)
            continue
        if 'Width' in fields or saved['Type'] <= 0 or saved['Type'] == text_kind:
            continue
        expected = _FOOTPRINT_DEFAULTS if footprint else _SYMBOL_DEFAULTS
        if tuple(saved.get(field) for field in _TEXT_FIELDS) not in expected:
            continue
        if tuple(generated.get(field) for field in _TEXT_FIELDS) != _LIBRARY_DEFAULT:
            continue
        if changes := input_changes.get(owner):
            if generated['Type'] > 9:
                continue
            stroke = 'Width' if footprint else 'PenWidth'
            if any(not ((_VERTEX.fullmatch(field) or field == stroke)
                        and _wire_distance(original.get(owner+'/'+field), written.get(owner+'/'+field)))
                   for field in changes):
                continue
        if not _matches_drawing_frame(generated, input_delta, projected_angles, (left, right)):
            continue
        for field in fields:
            rules[owner+'/'+field] = _RULE
    return rules


_BOUNDARY_ZERO_FIELDS = ('X', 'Y', 'PadShape_New', 'PadShape_X', 'PadShape_Y', 'PadTerminalCount')
_BOUNDARY_SIZE_FIELDS = ('PadWidth_New', 'PadHeight_New', 'PadHole', 'PadHoleH')


def _empty_boundary(pad):
    return (pad.get('Number_New') in (-1, 0) and pad.get('StringNumber') == pad.get('Name') == ''
            and all(pad.get(field) == 0 for field in _BOUNDARY_ZERO_FIELDS)
            and tuple(pad.get(field) for field in _BOUNDARY_SIZE_FIELDS) in ((0,)*4, (-1,)*4)
            and all(not row.child_count() for row in pad.children()))
