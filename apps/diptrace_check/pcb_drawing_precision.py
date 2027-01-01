"""Check PCB drawing coordinates and line widths against the saved geometry."""
from collections import ChainMap, Counter, defaultdict
from fractions import Fraction
import math
import re

from diptracelib import pattern_bounds
from diptracelib.common.measurements import LengthUnits, UNIT_NAMES
from .acceptance import (
    PCB_BOARD_TEXT_ANGLE_GRID, PCB_DIP_FILL_UNAVAILABLE, PCB_PLACEMENT_ANGLE_GRID,
    _asc_scalar, _exact_xml_length, _pcb_asc_paired_rows, _pcb_asc_printed_length,
    _BINARY_COORDINATE_LIMIT, _PCB_ASC_LENGTH_STEP, _PCB_BOARD_PATH, _PCB_DISABLED, _PCB_FOOTPRINT_GEOMETRIC_DRAWINGS,
    _PCB_FOOTPRINT_XML_DRAWING_TYPES,
    _PCB_PLACED_PATH, _PCB_POUR_FIELD, _PCB_POUR_IDENTITY, _PCB_POUR_POINT, _PCB_XML_PATTERN_OWNER,
    _PCB_UNASSIGNED,
    _pcb_changed_teardrop_targets, _pcb_owner_unchanged, _pcb_rotation,
    _pcb_xml_patterns, _pcb_xml_placed_pattern_pairs,
    _pcb_xml_printed_positive_length, _same_pcb_world_anchor, _same_pcb_xml_placement_units,
    _number_equals, _wire_grid, _xml_attribute, _xml_contents, _xml_key, _xml_measured_rounding, _xml_unique_keys, _xml_wire_pair,
    _xml_measurement_prints_as, reference_xml_retained_length,
)
from .asc_frames import asc_drawing_points as _asc_drawing_points
from .asc_frames import asc_fields, asc_live_placed_drawings as _asc_live_placed_drawings, asc_placement_frame, asc_shape_groups
from .cache_order import remap_sibling_path
from .comparison import compare_omitted_members, model_changes
from .pcb_generated_markings import (
    ASC_PLACED_DRAWING_PROPORTIONAL_FONT, EMPTY_GENERATED_MARKING, OMITTED, _SIDES, _anchor, _label_key, asc_saved_caption,
    can_compact_caption, omitted_pcb_marking_paths, pcb_xml_reconstructed_marking_facts, pcb_xml_reconstructed_markings,
)
from .pcb_placement_precision import (
    _asc_placements, _asc_print, _asc_record_contents, _asc_reference_placement_frames, _cross, _hides_fiducials,
    _placement_identity, _projected_placement_anchors, _reference_length, _same_footprint_owner, _same_relative_position,
    _wire_number as _grid_number,
    positional_placement_frame, positional_placement_point, preserves_polygon_winding, same_drawing_vertex_topology,
    unverified_pcb_placement_bodies, xml_length_after_dip,
)
from .pcb_trace_precision import _paired_rows, asc_positional_net
from .project_xml_cached_pins import PCB_XML_CACHED_SYMBOL_LENGTH_UNITS


_PLACED_DRAWING = rf'(?P<placement>{_PCB_PLACED_PATH})/Pattern\[1\]/Shapes\[1\]/Shape\[(?P<draw>\d+)\]'
_POINT = re.compile(_PLACED_DRAWING + r'/Points_New\[1\]/pt\[\d+\]/[XY]')
_PLACED_DRAWING_WIDTH = re.compile(_PLACED_DRAWING + r'/Width')
_PLACED_XML_DRAWING_FIELDS = ('@record', 'Type', 'Layer', 'AllLayers', 'Locked', 'Group', 'Pad')
_IDENTITY = (*_PLACED_XML_DRAWING_FIELDS, 'Width')
_LENGTH = ('number', 'shared length')
_RULE = 'pcb-xml-reference-drawing-vertex-print'
_BOX_CORNERS_RULE = 'pcb-xml-reference-drawing-box-corners'
_PLACED_STROKE_RULE = 'pcb-xml-reference-drawing-stroke-print'
PCB_XML_UNASSIGNED_DRAWING_SHIELD = 'pcb-xml-unassigned-footprint-drawing-shield'
_BOARD_SHAPES = '/Board[1]/Shapes[1]/'
_BOARD_IDENTITY = ('@record', 'Type', 'Layer', 'LayerTarget', 'Group', 'Net', 'Enabled', 'AllLayers')
_BOARD_XML_KINDS = ('Line', 'Arc', 'Rectangle', 'FillRect', 'Obround', 'FillObround', 'Polyline', 'Polygon')
_BOARD_ASC_KINDS = (0, 1, 2, 3, 4, 5, 8, 9)
_BOARD_XML_TYPES = dict(zip(_BOARD_XML_KINDS, _BOARD_ASC_KINDS, strict=True))
_BOARD_XML_BOXES = ('Rectangle', 'FillRect', 'Obround', 'FillObround')
_BOARD_ASC_BOXES = (2, 3, 4, 5)
PCB_FILLED_BOARD_DRAWINGS = {3: 'FillRect', 5: 'FillObround', 9: 'Polygon'}
PCB_FILLED_DRAWING_STROKE = 'pcb-filled-drawing-stroke'
PCB_XML_BOARD_DRAWING_OPTIONS = 'board-drawing-options'
_BOARD_XML_COLOR_FIELDS = frozenset(('Color', 'BrushColor', 'FontColor'))
_BOARD_XML_OMITTED_COLORS = 'pcb-xml-omitted-board-drawing-colors'
_BOARD_ASC_RULE = 'pcb-asc-board-drawing-precision'
_BOARD_ASC_TEXT_ANCHOR = 'pcb-asc-board-text-anchor-print'
PCB_ASC_INACTIVE_DRAWING_LAYER = 'pcb-asc-inactive-drawing-layer-index'
PCB_XML_BOARD_DRAWING_PRECISION = 'pcb-xml-board-drawing-precision'
_BOARD_POSITIONAL_GRID = 'pcb-positional-board-drawing-grid'
PCB_ASC_BOARD_BOX_CORNERS = 'pcb-asc-board-box-corners'
_BOARD_NEUTRAL_OPTIONS = 'pcb-board-drawing-neutral-options'
_BOARD_XML_UNITS = 'pcb-xml-board-drawing-units'
PCB_XML_BOARD_BOX_CORNERS = 'pcb-xml-board-box-corners'
PCB_XML_BOARD_DRAWING_RETURN_GRID = 'pcb-xml-board-drawing-return-grid'
_BOARD_VERTEX_COUNTS = (2, 3, 2, 2, 2, 2, 1)
_BOARD_SOURCE_DRAWING = re.compile(rf'(?P<shape>{re.escape(_BOARD_SHAPES)}Shape\[(?P<index>\d+)\])/(?P<field>.+)')
_BOARD_VERTEX_FIELD = re.compile(r'Points\[1\]/pt\[\d+\]/[XY]')
_BOARD_OPTION_DEFAULTS = {'ShieldGroup': ('integer', '', -1), 'FontMono': _PCB_DISABLED, 'PictureFlipped': _PCB_DISABLED}
_BOARD_PICTURE_DIMENSIONS = ('PictureWidth', 'PictureHeight')
_BOARD_PICTURE_PRESET = ({('number', 'shared length', 1.)}, ('number', 'shared length', 0.))
_BOARD_INACTIVE_PRESENTATION = {
    'FontSize': ({('number', 'font size', size) for size in (0., 5., 10.)}, ('number', 'font size', 1.)),
    'FontScale': ({('number', 'ratio', 0.)}, ('number', 'ratio', 1.)),
    'FontWidth': ({('number', 'shared length', 0.)}, ('number', 'shared length', -2.)),
    'VectorFont': ({_PCB_DISABLED}, ('boolean', '', True)),
    'LineSpacing': ({('number', 'ratio', 0.)}, ('number', 'ratio', 1.2)),
    **dict.fromkeys(('TextHorz', 'TextVert', 'TextAlign'), ({('integer', '', 0)}, ('integer', '', -1))),
    'PictureProportions': ({_PCB_DISABLED}, ('boolean', '', True)),
    **dict.fromkeys(_BOARD_PICTURE_DIMENSIONS, _BOARD_PICTURE_PRESET),
}
_BOARD_XML_FONT_FIELDS = {'FontName': ('FontName',), 'FontSize': ('FontSize', 'FontSizeFloat'),
                          'FontScale': ('FontScale',), 'FontWidth': ('FontWidth',), 'VectorFont': ('FontVector',),
                          'TextHorz': ('HorzAlign',), 'TextVert': ('VertAlign',), 'TextAlign': ('TextAlign',),
                          'LineSpacing': ('LineSpacing',)}
_BOARD_XML_DEFAULT_FONT = ('text', '', 'Tahoma')
_BOARD_INACTIVE_PRESENTATION_RULE = 'pcb-xml-inactive-board-presentation'
_BOARD_TEXT_POSE = ('TextAngle', 'TextHorz', 'TextVert', 'TextAlign', 'FontName', 'VectorFont',
                   'FontSize', 'FontScale', 'FontWidth', 'LineSpacing')
_DIP_BOARD_POINTS = re.compile(rf'(?P<shape>{re.escape(_BOARD_SHAPES)}Shape\[\d+\])/Points\[1\](?=/)')
_DIP_BOARD_VERTEX = re.compile(r'/pt\[\d+\]/[XY]')
_CACHED_SYMBOL_SHAPE = re.compile(
    rf'(?P<part>{_PCB_BOARD_PATH}/CacheLib\[1\]/Slots\[1\]/Slot\[(?P<slot>\d+)\]'
    r'/Definition\[(?P<definition>\d+)\]/Part\[1\])/Shapes\[1\]/Shape\[(?P<drawing>\d+)\](?=/)')
_CACHED_DRAWING = re.compile(
    rf'(?P<part>{_PCB_BOARD_PATH}/CacheLib\[1\]/Slots\[1\]/Slot\[(?P<slot>\d+)\]'
    r'/Definition\[(?P<definition>\d+)\]/Part\[1\])/Shapes\[1\]/Shape\[(?P<drawing>\d+)\]'
    r'/(?P<field>PenWidth|TextAngle|Points_New\[1\]/pt\[\d+\]/[XY])')
_CACHED_PART_IDENTITY = ('@record', 'Name', 'PartName', 'PartType', 'RefDes')
_CACHED_STROKE_RULE = 'pcb-xml-cached-symbol-stroke-precision'
_CACHED_ASC_RULE = 'pcb-asc-cached-symbol-vertex-precision'
_CACHED_XML_RULE = 'pcb-xml-cached-symbol-vertex-precision'
_CACHED_SYMBOL_BOX_TYPES = (4, 5)
_CACHED_SYMBOL_BOX_GRID = 'pcb-asc-cached-symbol-box-grid'
_CACHED_SYMBOL_FONT_DEFAULT = 'pcb-asc-cached-symbol-proportional-font'
_CACHED_SYMBOL_INACTIVE_ANGLE_GRID = 'pcb-asc-cached-symbol-inactive-angle-grid'
_CACHED_SYMBOL_WIRE_TYPES = {1: 'Line', 2: 'Arc', 4: 'Rectangle'}
_CACHED_SYMBOL_XML_TYPES = _CACHED_SYMBOL_WIRE_TYPES | {
    3: 'Arrow', 5: 'FillRect', 6: 'Obround', 7: 'FillObround', 8: 'Polyline', 9: 'Polygon',
}
_CACHED_SYMBOL_DIP_GEOMETRY = 'pcb-dip-cached-symbol-drawing-grid'
_CACHED_SYMBOL_XML_GEOMETRY = 'pcb-xml-cached-symbol-drawing-units'
_CACHED_SYMBOL_XML_FONT_DEFAULTS = 'pcb-xml-inactive-cached-symbol-font'
_CACHED_SYMBOL_FONT_VALUES = {'FontMono': False, 'FontName': '', 'FontSize': 6., 'FontWidth': -1.,
                              'TextHorz': 0, 'TextVert': 0, 'TextAlign': 0}
_MM_DRAWING_XML_PLACES = {'4.3.0.5': 4, '4.9.5.0': 4, '5.3.5.1': 5}
_FOOTPRINT_VERTEX = re.compile(
    rf'(?P<owner>{_PCB_XML_PATTERN_OWNER})/Shapes\[1\]/Shape\[(?P<drawing>\d+)\]/Points_New\[1\]/pt\[\d+\]/[XY]')
_CACHED_FOOTPRINT_ASC = 'pcb-asc-cached-footprint-vertex-print'
_CACHED_FOOTPRINT_XML = 'pcb-xml-cached-footprint-vertex-print'
_CACHED_FOOTPRINT_IDENTITY = ('@record', 'Name', 'Type', 'PatternOrientation')
_CACHED_FOOTPRINT_ASC_KINDS = (1, 2, 3, 4, 5, 8, 9)
_CACHED_FOOTPRINT_DRAWING = re.compile(
    rf'(?P<shape>{_PCB_BOARD_PATH}/CacheLib\[1\]/Slots\[1\]/Slot\[(?P<slot>\d+)\]'
    r'/Definition\[1\]/Pattern\[1\]/Shapes\[1\]/Shape\[\d+\])/(?P<field>.+)')
_LOCAL_DRAWING_VERTEX = re.compile(r'Points_New\[1\]/pt\[\d+\]/[XY]')
_ASC_CACHED_DRAWING_GRID = 'pcb-asc-cached-drawing-grid'
_ASC_CACHED_DRAWING_PROPORTIONAL_FONT = 'pcb-asc-cached-drawing-proportional-font'
_ASC_CACHED_DRAWING_SHIELD = 'pcb-asc-cached-drawing-unassigned-shield'
_ASC_CACHED_DRAWING_DEFAULTS = {'FontMono': (False, _ASC_CACHED_DRAWING_PROPORTIONAL_FONT),
                                'ShieldGroup': (-1, _ASC_CACHED_DRAWING_SHIELD)}
_ASC_PLACED_DRAWING_DEFAULTS = {'FontMono': (_PCB_DISABLED, ASC_PLACED_DRAWING_PROPORTIONAL_FONT),
                                'ShieldGroup': (_PCB_UNASSIGNED, 'pcb-asc-placed-drawing-unassigned-shield')}
PCB_ASC_CACHED_DRAWING_ANGLE = 'cached-drawing-angle'
PCB_ASC_CACHED_TEXT_ANGLE = 'cached-text-angle'
_TEARDROP_RULE = 'pcb-xml-teardrop-geometry-precision'
_POSITIONAL_TEARDROP_GRID = 'pcb-positional-teardrop-grid'
_TEARDROP_GRID_OWNER = re.compile(
    rf'(?P<net>{_PCB_BOARD_PATH}/Nets\[1\]/Net\[\d+\])/Teardrops\[1\]/Teardrop\[\d+\](?=/)')
_TEARDROP_GRID_POINT = re.compile(r'/Points\[1\]/pt\[\d+\]/[XY]')
_ASC_POUR_OUTLINE_GRID = 'pcb-asc-pour-outline-grid'
_POUR_MEASUREMENTS = ('LineWidth', 'Clearance', 'LineSpacing', 'SpokeWidth', 'SMD_SpokeWidth', 'BoardClearance', 'MinimumArea')
_POUR_SHIELDS = ('ShieldGroup', 'TraceShieldGroup')
_POUR_AREA = ('number', 'shared length squared')
_POUR_CONTROLS = ('UseNetClearance', 'Spoke', 'SMD_Spoke', 'SMD_Separate', 'ViaDirect',
                  'IslandRegion', 'IslandInternal', 'IslandConnection')
_POUR_OWNER = tuple(field for field in _PCB_POUR_IDENTITY if field != 'Poured') + ('Group', 'Type', 'SnapToBoard')
_POUR_SCOPE = '/Board/CopperPours/CopperPour'
_BOARD_OUTLINE_GRID = 'pcb-positional-board-outline-grid'
_BOARD_OUTLINE_VERTEX = re.compile(rf'{_PCB_BOARD_PATH}/Points\[1\]/pt\[\d+\]/[XY]')
_BOARD_OUTLINE_UNITS = 'pcb-xml-board-outline-display-units'
PCB_XML_PLACED_DRAWING_VERTEX_UNITS = 'pcb-xml-placed-drawing-vertex-units'
_PLACED_FONT_DEFAULTS = 'pcb-xml-geometric-drawing-font-defaults'
_PLACED_MANUAL_DRAWING = 'pcb-xml-placed-explicit-drawing-default'
_GEOMETRIC_FONT_DEFAULTS = {'FontName': '', 'FontMono': False, 'FontScale': 1., 'FontSize': 6.,
                           'FontWidth': -1., 'TextAlign': 0, 'VectorFont': True, 'LineSpacing': 1.2}
_CAPTION_COMPACTION = 'pcb-xml-caption-compaction'
_XML_DRAWING_TEXT_FIELDS = (*_GEOMETRIC_FONT_DEFAULTS, 'FontVector', 'FontSizeFloat', 'TextWidth', 'TextHeight',
                            'TextShow', 'Angle', 'HorzAlign', 'VertAlign', 'LineSpacing', 'Lines', 'TextLines')
_PLACED_FONT_FIELD = re.compile(rf'{_PLACED_DRAWING}/(?:{"|".join(_GEOMETRIC_FONT_DEFAULTS)})')
_PLACED_MANUAL_FIELD = re.compile(rf'{_PLACED_DRAWING}/MarkingGenerated')
_PLACED_ASC_RULE = 'pcb-asc-placed-drawing-vertex-print'
_TEXT_ANGLE_RULE = 'pcb-asc-board-text-angle-print'
_GENERATED_ANGLE_RULE = 'pcb-asc-generated-marking-angle-print'
_REFDES_ANGLE_RULE = 'pcb-asc-refdes-angle-setting-print'
_REFDES_ANGLE_FIELDS = tuple(f'RefDes_{side}Angle' for side in _SIDES.values())
_GENERATED_POSITION_RULE = 'pcb-asc-generated-marking-position-print'
_FIXED_REFDES_RULE = 'pcb-asc-fixed-refdes-position-print'
_PLACED_ASC_KINDS = (1, 2, 3, 5, 6, 8)
_PLACED_ASC_IDENTITY = ('Type', 'Layer', 'AllLayers', 'Locked', 'Group', 'Pad')
_PLACED_INITIAL_FIELD = re.compile(rf'(?P<shape>{_PLACED_DRAWING})/(?P<field>MarkingGenerated|Points_New\[1\]/.+)')
_PLACED_COMPONENTS = '/Board[1]/Components[1]/'
_PLACED_DRAWING_MEMBER = re.compile(rf'(?P<shape>{_PLACED_DRAWING})/(?P<field>.+)')
_PLACED_DRAWING_KINDS = _PCB_FOOTPRINT_GEOMETRIC_DRAWINGS | {7}
_POSITIONAL_DRAWING_GRID = 'pcb-positional-placed-drawing-grid'
_POSITIONAL_DRAWING_FRAME = 'pcb-positional-placed-drawing-frame'
_POSITIONAL_DRAWING_STROKE = 'pcb-positional-placed-drawing-stroke-grid'
_REPEATED_DIP_DRAWING_GRID = 'pcb-xml-repeated-dip-drawing-grid'
_PLACED_FRAME = ('@record', 'RefDes', 'HiddenId', 'X', 'Y', 'Angle', 'Group',
                 'Pattern[1]/OriginX', 'Pattern[1]/OriginY')


def pcb_dip_board_drawing_grid(before, after, left, right):
    """Verify bounds and ordered closed paths on the DIP grid."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    vertices = defaultdict(list)
    blocked = set()
    for path in left.keys() | right.keys():
        if (match := _DIP_BOARD_POINTS.match(path)) is None or left.get(path) == right.get(path):
            continue
        shape = match['shape']
        a, b = left.get(path), right.get(path)
        if (not _DIP_BOARD_VERTEX.fullmatch(path[match.end():]) or a is None or b is None
                or a[:2] != _LENGTH or b[:2] != _LENGTH):
            blocked.add(shape)
        else:
            vertices[shape].append(path)
    rules = {}
    for shape in vertices:
        if any(left.get(shape+'/'+key) != right.get(shape+'/'+key) for key in _BOARD_IDENTITY if key != 'AllLayers'):
            continue
        old, new = (document.select(shape) for document in (before, after))
        if len(old) != 1 or len(new) != 1 or not old[0]['Enabled']:
            continue
        kind = old[0]['Type']
        if kind in _BOARD_ASC_BOXES:
            if any(old[0].get(key, False) != new[0].get(key, False) for key in ('AllLayers', 'Locked')):
                continue
            projected = _board_drawing_grid_points(old[0], new[0], ordered_bounds=True)
            if projected is not None:
                _, reordered = projected
                rules.update((path, 'pcb-dip-board-box-corners' if path.removeprefix(shape+'/') in reordered
                              else _BOARD_POSITIONAL_GRID) for path in vertices[shape])
            continue
        if shape in blocked or left.get(shape+'/AllLayers') != right.get(shape+'/AllLayers'):
            continue
        if kind == 8:
            points = old[0].select('Points/pt')
            if len(points) < 4 or _xy(points[0]) != _xy(points[-1]):
                continue
        if kind in (8, 9) and _ordered_polygon_grid(old[0], new[0], retained_coincidences=True) is not None:
            rule = 'pcb-dip-board-polygon-grid' if kind == 9 else 'pcb-dip-closed-board-polyline-grid'
            rules.update(dict.fromkeys(vertices[shape], rule))
    return rules


def _asc_teardrop_grid_net(tree, net):
    raw = asc_positional_net(tree, net)
    if raw is None:
        return None
    traces, lines = net.select('Traces/Trace'), raw.select('Lines/Line')
    if len(traces) != len(lines):
        return None
    for trace, line in zip(traces, lines, strict=True):
        numbers = tuple(row['Index'] for row in trace.select('ConnectedTeardrops/Item'))
        tables = line.children('Teardrops_Connected')
        if line.scalar('OldNumber') != trace.ordinal or len(tables) != 1 or tables[0].arguments:
            return None
        selectors = tables[0].children()
        if (len(selectors) != len(numbers)
                or any(row.kind != 'pt' or row.children() or row.values != (key,)
                       or type(row.values[0]) is not int or row.arguments[0].unit
                       for row, key in zip(selectors, numbers, strict=True))):
            return None
    return raw


def _ordered_polygon_grid(first, last, *, retained_coincidences=False, retained_segment=False):
    original, saved = (row.select('Points/pt') for row in (first, last))
    if len(original) != len(saved):
        return None
    if retained_segment and len(original) == 2:
        # A two-vertex fill contour has order and connectivity but no winding.
        if any(_xy(rows[0]) == _xy(rows[1]) for rows in (original, saved)):
            return None
    elif not preserves_polygon_winding(first, last, 'Points/pt', retained_coincidences=retained_coincidences):
        return None
    for a, b in zip((first, *original), (last, *saved), strict=True):
        if {(use.source.path, use.name) for use in a.incoming()} != {(use.source.path, use.name) for use in b.incoming()}:
            return None
    if any(not _grid_number(a[axis]) or b[axis] != _wire_grid(a[axis])
           for a, b in zip(original, saved, strict=True) for axis in 'XY'):
        return None
    return saved


def _teardrop_grid_points(first, last):
    for field in ('DrawX', 'DrawY'):
        a, b = first.get(field), last.get(field)
        if (a is not None or b is not None) and (not _grid_number(a) or b != _wire_grid(a)):
            return None
    return _ordered_polygon_grid(first, last)


def _asc_ordered_polygon_points(raw, vertices, tag, *, table='Points'):
    tables = raw.children(table)
    if len(tables) != 1 or tables[0].arguments:
        return False
    rows = tables[0].children()
    return len(rows) == len(vertices) and all(
        row.kind == tag and not row.children() and len(row.arguments) == 2
        and all(atom.kind == 'number' and not atom.unit for atom in row.arguments)
        and tuple(map(float, row.values)) == _xy(vertex) for row, vertex in zip(rows, vertices, strict=True))


def _asc_teardrop_grid_points(raw_net, polygon, vertices):
    raw_polygons = raw_net.select('Teardrops/Teardrop')
    if len(raw_polygons) != polygon.parent.child_count() or raw_polygons[polygon.ordinal].scalar('Layer') != polygon['Lay']:
        return False
    raw = raw_polygons[polygon.ordinal]
    for field in ('DrawX', 'DrawY'):
        scalar = _asc_scalar(raw, field)
        value = polygon.get(field)
        if value is None and not raw.children(field):
            continue
        if (scalar is None or scalar.arguments[0].kind != 'number' or scalar.arguments[0].unit
                or float(scalar.values[0]) != value):
            return False
    return _asc_ordered_polygon_points(raw, vertices, 'Point')


def pcb_positional_teardrop_grid(before, after, left, right, *, load_asc=None):
    """Verify the grid of the retained polygon, its anchor and its trace links."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(set)
    for path in left.keys() | right.keys():
        if '/Teardrops[1]/' not in path:
            continue
        if (owner := _TEARDROP_GRID_OWNER.match(path)) and left.get(path) != right.get(path):
            candidates[owner['net'], owner[0]].add(path[owner.end():])
    if not candidates:
        return {}
    tree = load_asc() if load_asc is not None else None
    raw_nets = {}
    rules = {}
    for (net, shape), fields in candidates.items():
        if (any(_TEARDROP_GRID_POINT.fullmatch(field) is None for field in fields - {'/DrawX', '/DrawY'})
                or any(left.get(net+'/'+key) != right.get(net+'/'+key) for key in ('@record', 'Name', 'Number'))):
            continue
        old, new = (doc.select(shape) for doc in (before, after))
        if len(old) != 1 or len(new) != 1:
            continue
        first, last = old[0], new[0]
        a, b = (polygon.target('Layer') for polygon in (first, last))
        if a is None or b is None or (a.path, a['Name']) != (b.path, b['Name']):
            continue
        vertices = _teardrop_grid_points(first, last)
        if vertices is None:
            continue
        if tree is not None:
            if net not in raw_nets:
                raw_nets[net] = _asc_teardrop_grid_net(tree, after.one(net))
            raw = raw_nets[net]
            if raw is None or not _asc_teardrop_grid_points(raw, last, vertices):
                continue
        rules.update((shape+field, _POSITIONAL_TEARDROP_GRID) for field in fields)
    return rules


def _positional_pour_measurement(field, before, after):
    value, saved = before[2], after[2]
    if field == 'MinimumArea':
        if before[:2] != _POUR_AREA or after[:2] != _POUR_AREA or not math.isfinite(value) or value <= 0:
            return None
        length = math.sqrt(value)
        if not _grid_number(length):
            return None
        threshold = _wire_grid(length)
        return (threshold, 'pcb-positional-pour-area-grid') if threshold > 0 and threshold*threshold == saved else None
    if (before[:2] == after[:2] == _LENGTH and _grid_number(value)
            and value > 0 and saved > 0 and _wire_grid(value) == saved):
        rule = 'pcb-positional-pour-clearance-grid' if field == 'Clearance' else 'pcb-positional-pour-length-grid'
        return saved, rule
    return None


def pcb_positional_pour_fields(before, after, left, right, verified, *, load_asc=None):
    """Verify saved pour settings against the same ordered pour boundary."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    absent = ('integer', '', -1)
    candidates = defaultdict(set)
    for path in left:
        if not path.startswith('/Board[1]/CopperPours[1]/') or left[path] == right.get(path):
            continue
        if (match := _PCB_POUR_FIELD.fullmatch(path)) is None:
            continue
        field = match['field']
        if (field in _POUR_MEASUREMENTS and path in right) or (load_asc is not None and (
                (field in _POUR_SHIELDS and left[path] == absent and path not in right)
                or (path in right and _PCB_POUR_POINT.fullmatch(field)))):
            candidates[match['pour']].add(field)
    if not candidates:
        return {}
    syntax = load_asc() if load_asc is not None else None
    rules = {}
    for owner, fields in candidates.items():
        poured = owner+'/Poured'
        if (any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in _POUR_OWNER)
                or (left.get(poured) != right.get(poured)
                    and (syntax is not None or verified.get(poured) != PCB_DIP_FILL_UNAVAILABLE))):
            continue
        old, new = (tree.select(owner) for tree in (before, after))
        if len(old) != 1 or len(new) != 1 or not new[0]['Enabled']:
            continue
        source, saved = old[0], new[0]
        points = _ordered_polygon_grid(source, saved)
        if points is None:
            continue
        wire = None
        if syntax is not None:
            raw = syntax.select(owner)
            if len(raw) != 1:
                continue
            wire = raw[0]
            if (wire.scalar('Enabled') != 'Y' or wire.scalar('OldNumber') != saved.ordinal
                    or wire.scalar('Layer') != saved['Lay'] or wire.scalar('NetNumber') != saved['NetId']
                    or wire.scalar('Poured', 'N') != ('Y' if saved['Poured'] else 'N')
                    or not _asc_ordered_polygon_points(wire, points, 'pt')):
                continue
            rules.update((owner+'/'+field, _ASC_POUR_OUTLINE_GRID) for field in fields if _PCB_POUR_POINT.fullmatch(field))
            for field in fields.intersection(_POUR_SHIELDS):
                if source.get(field) == -1 and not saved.has(field) and not wire.children(field):
                    rules[owner+'/'+field] = 'pcb-asc-pour-unassigned-shielding'
        if any(source.get(field) != saved.get(field) for field in _POUR_CONTROLS):
            continue
        for field in fields.intersection(_POUR_MEASUREMENTS):
            path = owner+'/'+field
            proof = _positional_pour_measurement(field, left[path], right[path])
            if proof is None:
                continue
            value, rule = proof
            if wire is not None:
                token = _asc_scalar(wire, field)
                if (token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
                        or not _number_equals(token.values[0], value)
                        or (field == 'Clearance' and wire.scalar('UseNetClearance', 'N')
                            != ('Y' if saved.get('UseNetClearance', False) else 'N'))):
                    continue
            rules[path] = rule
    return rules


def _xml_pour_setting_boundary(first, last, wire, units):
    old, new = (row.select('Points/pt') for row in (first, last))
    points = wire.child('Points')
    if points is None or points.arguments or not old:
        return False
    written = points.children()
    if not len(old) == len(new) == len(written) == len(points.items):
        return False
    moved = False
    for a, b, point in zip(old, new, written, strict=True):
        if (point.kind != 'Point' or point.arguments or len(point.items) != 2
                or {(use.source.path, use.name) for use in a.incoming()} != {(use.source.path, use.name) for use in b.incoming()}):
            return False
        for axis, sign in (('X', 1), ('Y', -1)):
            if not _exact_xml_length(_xml_attribute(point, axis), a[axis], b[axis], units, sign):
                return False
            moved |= a[axis] != b[axis]
    return not moved or preserves_polygon_winding(first, last, 'Points/pt', retained_coincidences=True)


def pcb_xml_pour_settings(before, after, left, right, load_wire):
    """Verify display units and unassigned shield selectors on the same pour."""
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if (match := _PCB_POUR_FIELD.fullmatch(path)) is not None and match['field'] in _POUR_MEASUREMENTS:
            candidates[match['pour']].add(match['field'])
    for path, fact in right.items():
        if (fact == _PCB_UNASSIGNED and path not in left and (match := _PCB_POUR_FIELD.fullmatch(path)) is not None
                and match['field'] in _POUR_SHIELDS):
            candidates[match['pour']].add(match['field'])
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    tree = load_wire()
    display = tree.metadata.get('units')
    if display not in UNIT_NAMES or after.root.get('Units') != display:
        return {}
    units = LengthUnits(display)
    earlier, saved = (doc.select(_POUR_SCOPE) for doc in (before, after))
    rows = tree.select('/Source'+_POUR_SCOPE)
    if not len(earlier) == len(saved) == len(rows):
        return {}
    rules = {}
    for first, last, wire in zip(earlier, saved, rows, strict=True):
        owner = last.path
        if (owner not in candidates or first.path != owner or not last['Enabled']
                or any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in (*_POUR_OWNER, 'Poured'))
                or any(first.get(field) != last.get(field) for field in _POUR_CONTROLS)):
            continue
        if (any(_xml_key(wire, raw) != last[model] for raw, model in (('Id', 'Id'), ('Lay', 'Lay'), ('NetId', 'NetId')))
                or (_xml_key(wire, 'Group') if wire.child('Group') is not None else -1) != last['GroupId']
                or _xml_key(wire, 'Poured') is not last['Poured']
                or not _xml_pour_setting_boundary(first, last, wire, units)):
            continue
        for field in candidates[owner]:
            path = owner+'/'+field
            if field in _POUR_SHIELDS:
                if wire.child(field) is None:
                    rules[path] = 'pcb-xml-pour-unassigned-shielding'
                continue
            area = field == 'MinimumArea'
            old, new = left[path], right[path]
            if (old[:2] == new[:2] == (_POUR_AREA if area else _LENGTH) and old[2] > 0 and new[2] > 0
                    and _exact_xml_length(_xml_attribute(wire, field), old[2], new[2], units, power=2 if area else 1)):
                rules[path] = 'pcb-xml-copper-pour-setting-units'
    return rules


def _outline_arc_turn(points, index):
    count = len(points)
    triplet = (points[index-1], points[index], points[(index+1) % count])
    turn = _cross(*(tuple(Fraction(str(row[axis])) for axis in 'XY') for row in triplet))
    return (turn > 0) - (turn < 0)


def _asc_board_outline_matches(wire, vertices):
    points = wire.select('/Board/Points')
    if len(points) != 1 or points[0].arguments:
        return False
    rows = points[0].children()
    return len(rows) == len(vertices) and all(
        row.kind == 'pt' and not row.children() and len(row.arguments) == 3
        and all(atom.kind == 'number' and not atom.unit for atom in row.arguments[:2])
        and tuple(map(float, row.values[:2])) == _xy(vertex)
        and row.values[2] == ('Y' if vertex.get('Arc', False) else 'N')
        for row, vertex in zip(rows, vertices, strict=True))


def pcb_positional_board_outline_grid(before, after, left, right, *, load_asc=None):
    """Verify rounding of the outline without changing its order or arc flags."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    prefix = '/Board[1]/Points[1]/'
    paths = {path for path in left.keys() & right.keys()
             if path.startswith(prefix) and left[path] != right[path] and _BOARD_OUTLINE_VERTEX.fullmatch(path)}
    if not paths:
        return {}
    first, last = (doc.one('/Board') for doc in (before, after))
    if first.get('Enabled', True) != last.get('Enabled', True):
        return {}
    vertices = _ordered_polygon_grid(first, last)
    if vertices is None:
        return {}
    source = first.select('Points/pt')
    for index, (old, saved) in enumerate(zip(source, vertices, strict=True)):
        arc = old.get('Arc', False)
        if arc != saved.get('Arc', False):
            return {}
        if arc:
            turn = _outline_arc_turn(source, index)
            if not turn or turn != _outline_arc_turn(vertices, index):
                return {}
    if load_asc is not None and not _asc_board_outline_matches(load_asc(), vertices):
        return {}
    return dict.fromkeys(paths, _BOARD_OUTLINE_GRID)


def _board_drawing_grid_points(before, after, *, ordered_bounds):
    kind = before['Type']
    earlier, saved = (row.select('Points/pt') for row in (before, after))
    first, last = (tuple(map(_xy, rows)) for rows in (earlier, saved))
    if len(first) != len(last):
        return None
    if (0 <= kind < len(_BOARD_VERTEX_COUNTS) and len(first) != _BOARD_VERTEX_COUNTS[kind]) or (kind == 8 and len(first) < 2):
        return None
    # A full circle uses an arc with equal start and end and a distinct
    # midpoint. Its ordered positions matter, but triangle winding is undefined.
    full_circle = kind == 1 and all(points[0] == points[2] != points[1] for points in (first, last))
    if not full_circle:
        if len(set(first)) != len(set(last)) or (
                kind in (1, 9) and not preserves_polygon_winding(before, after, 'Points/pt')):
            return None
    expected = first
    reordered = set()
    if kind in _BOARD_ASC_BOXES:
        if any(a == b for a, b in zip(*last, strict=True)):
            return None
        if ordered_bounds:
            expected = tuple(zip(*(sorted(axis) for axis in zip(*first, strict=True)), strict=True))
            if first != expected:
                if any(row.incoming() for row in (before, after, *earlier, *saved)):
                    return None
                reordered = {f'Points[1]/pt[{index}]/{axis}'
                             for index, (old, new) in enumerate(zip(first, expected, strict=True), 1)
                             for axis, a, b in zip('XY', old, new, strict=True) if a != b}
    for a, b, projected in zip(earlier, saved, expected, strict=True):
        if ({(use.source.path, use.name) for use in a.incoming()} != {(use.source.path, use.name) for use in b.incoming()}
                or any(not _grid_number(value) or b[axis] != _wire_grid(value)
                       for axis, value in zip('XY', projected, strict=True))):
            return None
    return saved, reordered


def _asc_board_drawing_identity(wire, drawing):
    return (wire.scalar('Enabled') == 'Y' and wire.scalar('OldNumber') == drawing.ordinal
            and wire.scalar('ShapeType') == drawing['Type'] and wire.scalar('Type') == drawing['Layer']
            and wire.scalar('Layer') == drawing['LayId'] and wire.scalar('NetNumber') == drawing['NetNumber']
            and wire.scalar('Group') == drawing['GroupId'])


def pcb_asc_reordered_board_boxes(wires, models, left, right, *, binary=None):
    """Verify equivalent box corners in the ASC files and any intervening DIP."""
    owners = set()
    for path in left.keys() & right.keys():
        if path.startswith(_BOARD_SHAPES) and left[path] != right[path]:
            match = _BOARD_SOURCE_DRAWING.fullmatch(path)
            if match is not None and _BOARD_VERTEX_FIELD.fullmatch(match['field']):
                owners.add(match['shape'])
    if not owners:
        return {}, {}

    scope = '/Board/Shapes/Shape'
    original, written, before, after = ({row.path: row for row in doc.select(scope) if row.path in owners}
                                       for doc in (*wires, *models))
    intermediate = ({row.path: row for row in binary.select(scope) if row.path in owners}
                    if binary is not None else None)
    modeled, serialized = {}, {}
    for owner in original.keys() & written.keys() & before.keys() & after.keys():
        first, last = before[owner], after[owner]
        old, new = original[owner], written[owner]
        if (first['Type'] not in _BOARD_ASC_BOXES
                or any(left.get(owner+'/'+field) != right.get(owner+'/'+field)
                       for field in _BOARD_IDENTITY if field != 'AllLayers')
                or any(first.get(flag, False) != last.get(flag, False) for flag in ('AllLayers', 'Locked'))
                or not _asc_board_drawing_identity(old, first) or not _asc_board_drawing_identity(new, last)):
            continue
        projected = _board_drawing_grid_points(first, last, ordered_bounds=True)
        if projected is None:
            continue
        saved, reordered = projected
        if (not reordered or not _asc_ordered_polygon_points(old, first.select('Points/pt'), 'pt')
                or not _asc_ordered_polygon_points(new, saved, 'pt')):
            continue
        if intermediate is not None:
            middle = intermediate.get(owner)
            fields = (*_BOARD_IDENTITY, 'Locked')
            if (middle is None or _shape_identity(middle, fields) != _shape_identity(last, fields)
                    or middle.incoming()):
                continue
            vertices = middle.select('Points/pt')
            if any(point.incoming() for point in vertices) or tuple(map(_xy, vertices)) != tuple(map(_xy, saved)):
                continue
        old_points, new_points = (tuple(row.select('Points/pt')) for row in (old, new))
        a, b = (row.values for row in old_points)
        extents = tuple(map(min, a, b)), tuple(map(max, a, b))
        if tuple(row.values for row in new_points) != extents:
            continue
        for field in reordered:
            modeled[owner+'/'+field] = PCB_ASC_BOARD_BOX_CORNERS
        for first_point, last_point in zip(old_points, new_points, strict=True):
            for index, (old_value, new_value) in enumerate(zip(first_point.values, last_point.values, strict=True)):
                if old_value != new_value:
                    serialized[last_point.path+f'/@{index}'] = PCB_ASC_BOARD_BOX_CORNERS
    return modeled, serialized


def _board_text_pose_unchanged(before, after, accepted):
    if before['Type'] != 6:
        return True
    if any(before.get(field) != after.get(field) and after.path+'/'+field not in accepted for field in _BOARD_TEXT_POSE):
        return False
    if before.get('FontMono', False) != after.get('FontMono', False):
        return False
    lines = [tuple(row['Text'] for row in drawing.select('TextLine/pt')) for drawing in (before, after)]
    return lines[0] == lines[1]


def pcb_positional_board_drawings(before, after, left, right, accepted, *, load_asc=None):
    """Verify projected board vertices and omitted disabled options separately."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    grid = defaultdict(set)
    optional = defaultdict(set)
    indices = {}
    option_defaults = _BOARD_OPTION_DEFAULTS if load_asc is not None else {'ShieldGroup': _BOARD_OPTION_DEFAULTS['ShieldGroup']}
    for path in (left.keys() | right.keys()) - accepted.keys():
        if not path.startswith(_BOARD_SHAPES) or left.get(path) == right.get(path):
            continue
        match = _BOARD_SOURCE_DRAWING.fullmatch(path)
        if match is None:
            continue
        shape, field = match['shape'], match['field']
        if field == 'PenWidth' or _BOARD_VERTEX_FIELD.fullmatch(field):
            grid[shape].add(field)
        elif field in option_defaults and left.get(path) == option_defaults[field] and path not in right:
            optional[shape].add(field)
        else:
            continue
        indices[shape] = int(match['index'])-1
    if not indices:
        return {}
    scope = _BOARD_SHAPES+'Shape'
    earlier, saved = (document.select(scope) for document in (before, after))
    syntax = load_asc().select(scope) if load_asc is not None else None
    limit = min(len(earlier), len(saved), len(syntax) if syntax is not None else len(saved))
    rules = {}
    for shape, index in indices.items():
        if index >= limit or any(left.get(shape+'/'+key) != right.get(shape+'/'+key)
                                 for key in _BOARD_IDENTITY if key != 'AllLayers'):
            continue
        first, last = earlier[index], saved[index]
        if not last['Enabled'] or any(first.get(key, False) != last.get(key, False) for key in ('AllLayers', 'Locked')):
            continue
        wire = syntax[index] if syntax is not None else None
        if wire is not None and not _asc_board_drawing_identity(wire, last):
            continue
        rules.update((shape+'/'+field, _BOARD_NEUTRAL_OPTIONS) for field in optional[shape]
                     if wire is None or not wire.children(field))

        changes = grid[shape]
        if not changes or last['Type'] not in (*_BOARD_ASC_KINDS, 6) or not _board_text_pose_unchanged(first, last, accepted):
            continue
        if {(use.source.path, use.name) for use in first.incoming()} != {(use.source.path, use.name) for use in last.incoming()}:
            continue
        projected = _board_drawing_grid_points(first, last, ordered_bounds=wire is not None)
        if projected is None:
            continue
        points, reordered = projected
        if wire is not None and not _asc_ordered_polygon_points(wire, points, 'pt'):
            continue
        if 'PenWidth' in changes:
            a, b = first.get('PenWidth'), last.get('PenWidth')
            inactive = last['Type'] in PCB_FILLED_BOARD_DRAWINGS and b == -1.
            if not inactive and (not _grid_number(a) or b is None or b <= 0 or _wire_grid(a) != b):
                continue
            if wire is not None:
                width = _asc_scalar(wire, 'PenWidth')
                if width is None or width.arguments[0].kind != 'number' or width.arguments[0].unit or float(width.values[0]) != b:
                    continue
            if inactive:
                rules[shape+'/PenWidth'] = PCB_FILLED_DRAWING_STROKE
                changes = changes - {'PenWidth'}
        rules.update((shape+'/'+field, PCB_ASC_BOARD_BOX_CORNERS if field in reordered else _BOARD_POSITIONAL_GRID)
                     for field in changes)
    return rules


def _board_xml_text_matches(first, last, wire):
    texts = tuple(tuple(line['Text'] for line in row.select('TextLine/pt')) for row in (first, last))
    tables = wire.children('TextLines')
    if not tables:
        return not any(text for lines in texts for text in lines)
    if len(tables) != 1 or tables[0].arguments or texts[0] != texts[1]:
        return False
    lines = tables[0].children()
    return (all(line.kind == 'TextLine' and not line.children() and len(line.arguments) <= 1 for line in lines)
            and texts[0] == tuple(line.values[0] if line.values else '' for line in lines))


def _board_presentation_inactive(first, last, wire, field):
    if field in _BOARD_XML_FONT_FIELDS:
        return (first['Type'] in _BOARD_ASC_KINDS
                and not any(wire.children(name) for name in (*_BOARD_XML_FONT_FIELDS[field], 'Lines'))
                and _board_xml_text_matches(first, last, wire))
    if (first['Type'] not in (*_BOARD_ASC_KINDS, 6)
            or not _board_text_pose_unchanged(first, last, {})
            or (first['Type'] == 6 and not _board_xml_text_matches(first, last, wire))
            or any(wire.children(name) for name in (*_BOARD_PICTURE_DIMENSIONS, 'PictureProportions', 'PictureFile',
                                                   'PictureVector', 'PictureRaster', 'PictureFlipped', 'PictureTransparent'))
            or any(row.child_count('PictureVector') or any(row.get(name) for name in (
                'Picture_File', 'Picture_File_Variable', 'PictureRaster', 'PictureFlipped', 'PictureTransparent'))
                   for row in (first, last))):
        return False
    dimensions = tuple(tuple(row.get(name, 0.) for name in _BOARD_PICTURE_DIMENSIONS) for row in (first, last))
    if field in _BOARD_PICTURE_DIMENSIONS:
        return dimensions == ((1., 1.), (0., 0.))
    return dimensions == ((0., 0.), (0., 0.))


def pcb_xml_board_drawing_projection(before, after, left, right, load_wire, *, verify_defaults=True,
                                     color_omissions=()):
    """Verify board drawing units and initialized options against the same saved row."""
    candidates = defaultdict(set)
    for path in left.keys() | right.keys():
        if not path.startswith(_BOARD_SHAPES) or left.get(path) == right.get(path):
            continue
        match = _BOARD_SOURCE_DRAWING.fullmatch(path)
        if match is None:
            continue
        field = match['field']
        inactive = _BOARD_INACTIVE_PRESENTATION.get(field)
        exact_geometry = _BOARD_VERTEX_FIELD.fullmatch(field) or field == 'PenWidth'
        earlier = left.get(path)
        color_loss = (field in _BOARD_XML_COLOR_FIELDS and match['shape'] in color_omissions
                      and earlier is not None and earlier[:2] == ('integer', '') and 0 <= earlier[2] <= 0xFFFFFF
                      and right.get(path) == _PCB_UNASSIGNED)
        default = verify_defaults and (
            (inactive is not None and left.get(path) in inactive[0] and right.get(path) == inactive[1])
            or (field == 'FontName' and left.get(path, ())[:2] == ('text', '') and right.get(path) == _BOARD_XML_DEFAULT_FONT)
            or (field in _BOARD_OPTION_DEFAULTS and path not in left and right.get(path) == _BOARD_OPTION_DEFAULTS[field])
        )
        if exact_geometry or default or color_loss:
            candidates[match['shape']].add(field)
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    syntax = load_wire()
    display = syntax.metadata.get('units')
    if display not in UNIT_NAMES or after.root.get('Units') != display:
        return {}
    units = LengthUnits(display)
    scope = '/Board/Shapes/Shape'
    original, reopened = (doc.select(scope) for doc in (before, after))
    written = syntax.select('/Source'+scope)
    if not len(original) == len(reopened) == len(written):
        return {}
    labels = dict(zip(_BOARD_ASC_KINDS, _BOARD_XML_KINDS, strict=True)) | {6: 'Text', 7: 'Picture'}
    rules = {}
    for first, last, raw in zip(original, reopened, written, strict=True):
        owner = last.path
        if owner not in candidates or first.path != owner or not last['Enabled']:
            continue
        if any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in _BOARD_IDENTITY if field != 'AllLayers'):
            continue
        if any(first.get(flag, False) != last.get(flag, False) for flag in ('AllLayers', 'Locked')):
            continue
        if (labels.get(last['Type']) is None or _xml_key(raw, 'Type') != labels[last['Type']]
                or _xml_key(raw, 'Id') != last.ordinal or _xml_key(raw, 'Enabled') is False
                or _xml_key(raw, 'LayId') != str(last['LayId']) or _xml_key(raw, 'AllLayers') != last['AllLayers']
                or (_xml_key(raw, 'Locked') if raw.children('Locked') else False) != last.get('Locked', False)):
            continue
        if any((_xml_key(raw, wire) if raw.children(wire) else -1) != last.get(field, -1)
               for wire, field in (('NetId', 'NetNumber'), ('Group', 'GroupId'))):
            continue
        stroke = _xml_attribute(raw, 'LineWidth')
        inactive = (last['Type'] in PCB_FILLED_BOARD_DRAWINGS and last['PenWidth'] == -1.
                    and not raw.children('LineWidth'))
        if stroke is None:
            if not inactive and (first['PenWidth'] != -1. or last['PenWidth'] != -1.):
                continue
        elif not _exact_xml_length(stroke, first['PenWidth'], last['PenWidth'], units):
            continue
        old_points, new_points = (row.select('Points/pt') for row in (first, last))
        table = raw.child('Points')
        points = table.children() if table is not None else ()
        if not points or not len(old_points) == len(new_points) == len(points):
            continue
        authored = tuple(map(_xy, old_points))
        expected = authored
        reordered = set()
        if last['Type'] in _BOARD_ASC_BOXES and len(authored) == 2:
            axes = tuple(tuple(sorted(axis)) for axis in zip(*authored, strict=True))
            ordered = tuple(zip(*axes, strict=True))
            if ordered != authored:
                if any(low == high for low, high in axes) or any(row.incoming() for row in (*old_points, *new_points)):
                    continue
                expected = ordered
                for index, (previous, corner) in enumerate(zip(authored, expected, strict=True), 1):
                    reordered.update(f'Points[1]/pt[{index}]/{axis}'
                                     for axis, a, b in zip('XY', previous, corner, strict=True) if a != b)
        for old, new, point, coordinates in zip(old_points, new_points, points, expected, strict=True):
            if (point.kind not in ('Item', 'Point') or
                    {(use.source.path, use.name) for use in old.incoming()} != {(use.source.path, use.name) for use in new.incoming()}
                    or any(not _exact_xml_length(_xml_attribute(point, axis), value, new[axis], units, sign)
                           for axis, value, sign in zip('XY', coordinates, (1, -1), strict=True))):
                break
        else:
            for field in candidates[owner]:
                path = owner+'/'+field
                if field in _BOARD_INACTIVE_PRESENTATION or field == 'FontName':
                    if _board_presentation_inactive(first, last, raw, field):
                        rules[path] = _BOARD_INACTIVE_PRESENTATION_RULE
                elif field in _BOARD_XML_COLOR_FIELDS:
                    if not raw.children(field):
                        rules[path] = _BOARD_XML_OMITTED_COLORS
                elif field == 'PenWidth' and inactive:
                    rules[path] = PCB_FILLED_DRAWING_STROKE
                elif field not in _BOARD_OPTION_DEFAULTS:
                    rules[path] = PCB_XML_BOARD_BOX_CORNERS if field in reordered else _BOARD_XML_UNITS
                elif not raw.children(field) or (field != 'ShieldGroup' and _xml_key(raw, field) is False):
                    rules[path] = _BOARD_NEUTRAL_OPTIONS
    return rules


def pcb_dip_cached_drawing_angle_grid(before, left, right, accepted):
    """Verify the stored text angle on an otherwise unchanged cached drawing."""
    if not hasattr(before, 'select'):
        return {}
    radians = ('number', 'radians')
    blocked = set()
    candidates = {}
    for path in (left.keys() | right.keys()) - accepted.keys():
        if left.get(path) == right.get(path):
            continue
        if (symbol := _CACHED_SYMBOL_SHAPE.match(path)) is not None:
            shape = symbol[0]
            owner, identity = symbol['part'], _CACHED_PART_IDENTITY
            part = owner
            footprint = False
        elif (physical := _CACHED_FOOTPRINT_DRAWING.fullmatch(path)) is not None:
            shape = physical['shape']
            owner, identity = shape.rsplit('/Shapes[1]', 1)[0], (*_CACHED_FOOTPRINT_IDENTITY, 'OriginX', 'OriginY')
            part = owner.removesuffix('/Pattern[1]')+'/Part[1]'
            footprint = True
        else:
            continue
        a, b = left.get(path), right.get(path)
        if (path == shape+'/TextAngle' and a is not None and b is not None
                and a[:2] == b[:2] == radians and _grid_number(a[2]) and b[2] == _wire_grid(a[2])):
            candidates[shape] = owner, identity, part, path, footprint
        else:
            blocked.add(shape)
    rules = {}
    for shape in candidates.keys() - blocked:
        owner, identity, part, path, footprint = candidates[shape]
        keys = [owner+'/'+field for field in identity]
        if footprint:
            keys.extend(part+'/'+field for field in _CACHED_PART_IDENTITY)
        if any(left.get(key) != right.get(key) for key in keys):
            continue
        rows = before.select(shape)
        if len(rows) != 1:
            continue
        row = rows[0]
        kind = row['Type']
        has_text = any(line['Text'] for line in row.select('TextLine/pt'))
        text_kind = 7 if footprint else 10
        text = kind == text_kind and has_text and len(row.select('Points_New/pt')) == 1
        symbol_geometry = not footprint and 0 <= kind < text_kind and not has_text
        if text or symbol_geometry:
            rules[path] = 'pcb-dip-cached-drawing-angle-grid'
    return rules


def pcb_placed_drawing_first_save(before, left, right, accepted, *, destination, version):
    """Verify geometric drawings on their original placement and vertex grid."""
    if not hasattr(before, 'select'):
        return {}
    drawings = defaultdict(list)
    for path in left.keys() | right.keys():
        if (match := _PLACED_INITIAL_FIELD.fullmatch(path)) is not None and left.get(path) != right.get(path):
            drawings[match['shape'], match['placement']].append((path, match['field']))
    rules = {}
    for (shape, placement), changes in drawings.items():
        rows = before.select(shape)
        if len(rows) != 1 or rows[0]['Type'] not in _PCB_FOOTPRINT_GEOMETRIC_DRAWINGS:
            continue
        if any(left.get(shape+'/'+key) != right.get(shape+'/'+key) for key in _PLACED_XML_DRAWING_FIELDS):
            continue
        default = shape+'/MarkingGenerated'
        if ((destination == 'asc' or version is not None and version >= 47) and default not in left
                and right.get(default) == ('boolean', '', False)):
            rules[default] = 'pcb-placed-geometric-marking-default'
        if any(left.get(placement+'/'+key) != right.get(placement+'/'+key)
               and (key != 'Angle' or accepted.get(placement+'/Angle') != PCB_PLACEMENT_ANGLE_GRID)
               for key in _PLACED_FRAME):
            continue
        if any(left.get(placement+'/'+key, _PCB_DISABLED) != right.get(placement+'/'+key, _PCB_DISABLED)
               for key in ('BottomSide', 'Flipped', 'HorizontalFlip')):
            continue
        vertices = [path for path, field in changes if field.startswith('Points_New[1]/')]
        for path in vertices:
            a, b = left.get(path), right.get(path)
            if (not _POINT.fullmatch(path) or a is None or b is None or a[:2] != _LENGTH or b[:2] != _LENGTH
                    or abs(a[2]) > _BINARY_COORDINATE_LIMIT or b[2] != _wire_grid(a[2])):
                break
        else:
            rules.update(dict.fromkeys(vertices, 'pcb-placed-drawing-grid'))
    return rules


def verified_dip_drawing_vertices(accepted):
    return {path for path, rule in accepted.items()
            if rule in ('pcb-placed-drawing-grid', _POSITIONAL_DRAWING_GRID) and _POINT.fullmatch(path)}


def verified_dip_board_drawing_fields(accepted):
    grid_rules = {_BOARD_POSITIONAL_GRID, 'pcb-dip-board-polygon-grid', 'pcb-dip-closed-board-polyline-grid'}
    return {path for path, rule in accepted.items() if (match := _BOARD_SOURCE_DRAWING.fullmatch(path)) is not None
            and ((rule == PCB_BOARD_TEXT_ANGLE_GRID and match['field'] == 'TextAngle')
                 or (rule in grid_rules and (match['field'] == 'PenWidth' or _BOARD_VERTEX_FIELD.fullmatch(match['field']))))}


def _board_box_input(owner, input_delta):
    # Both writers emit the lower and upper extents of the box in shared coordinates.
    source, output = input_delta
    ordered = {}
    for axis in 'XY':
        first, second = (f'{owner}/Points[1]/pt[{index}]/{axis}' for index in (1, 2))
        low, high = source.get(first), source.get(second)
        if low is not None and high is not None and low[:2] == high[:2] == _LENGTH and low[2] > high[2]:
            ordered[first], ordered[second] = high, low
    return (ChainMap(ordered, source), output) if ordered else input_delta


def pcb_asc_bottom_silk_layer_index(old, new):
    """Find the unused member index on the same Bottom Silk drawing."""
    layer, saved_layer = (_asc_scalar(row, 'Layer') for row in (old, new))
    for token in (layer, saved_layer):
        if token is None or token.arguments[0].unit or type(token.values[0]) is not int:
            return None
    low, high = sorted((layer.values[0], saved_layer.values[0]))
    if low != 0 or high <= 0 or old.path != new.path:
        return None
    for field in ('Type', 'OldNumber'):
        a, b = (_asc_scalar(row, field) for row in (old, new))
        if (a is None or b is None or a.values != b.values or any(
                node.arguments[0].unit or type(node.values[0]) is not int for node in (a, b))):
            return None
    if old.scalar('Type') != 4 or old.scalar('OldNumber') < 0:
        return None
    return saved_layer.path+'/@0'


def _reference_asc_box_bounds(points, drawings, reference_points):
    """Verify both saved bounds before accounting for different corner order."""
    old, new = zip(*points, strict=True)
    if any(row.children() or len(row.arguments) != 2 or any(
            atom.kind != 'number' or atom.unit for atom in row.arguments) for row in (*old, *new)):
        return False
    original, actual = (drawing.select('Points/pt') for drawing in drawings)
    if any(not drawing['Enabled'] or len(side) != 2 or any(row.incoming() for row in (drawing, *side))
           for drawing, side in zip(drawings, (original, actual), strict=True)):
        return False
    reordered = False
    for column, axis in enumerate('XY'):
        earlier, written = (tuple(Fraction(row.arguments[column].value) for row in side) for side in (old, new))
        canonical = tuple(point[column] for point in reference_points)
        authored, saved = (tuple(row[axis] for row in side) for side in (original, actual))
        if (any(low == high for low, high in (earlier, written, authored))
                or tuple(map(float, earlier)) != canonical or tuple(map(float, written)) != saved):
            return False
        for printed, retained, value in zip(sorted(earlier), sorted(written), sorted(authored), strict=True):
            if (retained != Fraction(str(value)) or (printed/_PCB_ASC_LENGTH_STEP).denominator != 1
                    or 2*abs(printed-retained) > _PCB_ASC_LENGTH_STEP):
                return False
        reordered |= (earlier[0] < earlier[1]) != (written[0] < written[1])
    return reordered


def pcb_asc_reference_board_polygons(original, reference, actual, left, right):
    """Retain the complete polygon vertices after checking their order and winding."""
    candidates = {match['shape'] for path in left if left[path] != right.get(path)
                  and (match := _BOARD_SOURCE_DRAWING.fullmatch(path)) is not None
                  and _BOARD_VERTEX_FIELD.fullmatch(match['field'])}
    if not candidates or not all(hasattr(doc, 'select') for doc in (original, reference, actual)):
        return {}
    proven = {}
    for row in reference.select('/Board/Shapes/Shape'):
        if row.path not in candidates or row['Type'] != 9 or not row['Enabled']:
            continue
        source, saved = (doc.select(row.path) for doc in (original, actual))
        if len(source) != 1 or len(saved) != 1:
            continue
        earlier, written = source[0], saved[0]
        shapes = earlier, row, written
        if any(shape['Type'] != 9 or not shape['Enabled'] for shape in shapes):
            continue
        vertices = tuple(shape.select('Points/pt') for shape in shapes)
        if (any(record.incoming() for shape, points in zip(shapes, vertices, strict=True)
                for record in (shape, *points))
                or not _board_drawing_grid_points(earlier, written, ordered_bounds=False)
                or not preserves_polygon_winding(earlier, row, 'Points/pt')):
            continue
        proven[row.path] = tuple(zip(*(map(_xy, points) for points in vertices), strict=True))
    return proven


def _reference_asc_polygon_print(points, vertices):
    if vertices is None or len(points) != len(vertices):
        return False
    for (old, new), (original, reference, written) in zip(points, vertices, strict=True):
        if (old.path != new.path or any(row.children() or len(row.arguments) != 2 for row in (old, new))
                or any(not _asc_print(a, Fraction(str(source)), _PCB_ASC_LENGTH_STEP)
                       or not _number_equals(a.value, printed)
                       or b.kind != 'number' or b.unit or not _number_equals(b.value, saved)
                       for a, b, source, printed, saved in zip(old.arguments, new.arguments,
                                                              original, reference, written, strict=True))):
            return False
    return True


def reference_pcb_asc_board_drawing_precision(before, after, left, right, input_delta, *,
                                             original, actual, reference_boxes, reference_polygons):
    if not any(path.startswith(_BOARD_SHAPES) for path in left):
        return {}, {}
    scope = '/Board/Shapes/Shape'
    old, new = (tree.select(scope) for tree in (before, after))
    first, last = (tuple(row.scalar('OldNumber') for row in rows) for rows in (old, new))
    if first != last or len(set(first)) != len(first) or any(type(key) is not int or key < 0 for key in first):
        return {}, {}
    modeled, serialized = {}, {}
    boxes = tuple({row.path: row for row in document.select(scope) if row.path in reference_boxes}
                  if reference_boxes and hasattr(document, 'select') else {} for document in (original, actual))
    for a, b in zip(old, new, strict=True):
        owner = b.path
        if (a.path != owner
                or any(a.scalar(field) != b.scalar(field) for field in ('Type', 'ShapeType', 'Group', 'NetNumber'))
                or not _pcb_owner_unchanged(left, right, input_delta, owner, _BOARD_IDENTITY)):
            continue
        if a.scalar('Layer') != b.scalar('Layer'):
            inactive = pcb_asc_bottom_silk_layer_index(a, b)
            if inactive is None:
                continue
            serialized[inactive] = PCB_ASC_INACTIVE_DRAWING_LAYER
        if a.scalar('ShapeType') not in _BOARD_ASC_KINDS:
            continue
        old_width, new_width = (_asc_scalar(row, 'PenWidth') for row in (a, b))
        width = owner+'/PenWidth'
        if old_width is not None and new_width is not None and _pcb_asc_printed_length(
                width, old_width.arguments[0], new_width.arguments[0], left, right, input_delta, positive=True):
            modeled[width] = _BOARD_ASC_RULE
            serialized[new_width.path+'/@0'] = _BOARD_ASC_RULE
        points = tuple(_pcb_asc_paired_rows(a.child('Points'), b.child('Points'), 'pt'))
        box = len(points) == 2 and a.scalar('ShapeType') in _BOARD_ASC_BOXES
        drawings = tuple(table.get(owner) for table in boxes) if box else ()
        reordered = (box and None not in drawings
                     and _reference_asc_box_bounds(points, drawings, reference_boxes[owner]))
        polygon_grid = _reference_asc_polygon_print(points, reference_polygons.get(owner))
        coordinates = _board_box_input(owner, input_delta) if box else input_delta
        for earlier, written in points:
            if earlier.path != written.path or any(row.children() or len(row.arguments) != 2 for row in (earlier, written)):
                continue
            for index, axis in enumerate('XY'):
                path = written.path+'/'+axis
                if reordered or polygon_grid:
                    if left.get(path) != right.get(path):
                        modeled[path] = _BOARD_ASC_RULE
                    if earlier.arguments[index].value != written.arguments[index].value:
                        serialized[written.path+f'/@{index}'] = _BOARD_ASC_RULE
                elif _pcb_asc_printed_length(path, earlier.arguments[index], written.arguments[index], left, right, coordinates):
                    modeled[path] = _BOARD_ASC_RULE
                    serialized[written.path+f'/@{index}'] = _BOARD_ASC_RULE
    return modeled, serialized


def _asc_board_text_anchor(before, after, source, left, right, input_delta):
    owner = after.path
    if not _pcb_owner_unchanged(left, right, input_delta, owner, (*_BOARD_TEXT_POSE[1:], 'FontMono')):
        return {}
    labels = tuple(row['Text'] for row in source.select('TextLine/pt'))
    for row in (before, after):
        lines = row.children('TextLines')
        if (len(lines) != 1 or lines[0].arguments or len(lines[0].items) != len(labels)
                or any(line.kind != 'TextLine' or line.children() or len(line.arguments) != 1
                       or line.arguments[0].kind != 'string' or line.arguments[0].unit or line.values != (value,)
                       for line, value in zip(lines[0].children(), labels, strict=True))):
            return {}
    points = tuple(row.select('Points/pt') for row in (before, after, source))
    if any(len(side) != 1 for side in points):
        return {}
    old, new, original = (side[0] for side in points)
    if old.path != new.path or any(row.children() or len(row.arguments) != 2 for row in (old, new)):
        return {}
    axes = {}
    for index, axis in enumerate('XY'):
        path = new.path+'/'+axis
        first, last = old.arguments[index], new.arguments[index]
        if left.get(path) == right.get(path):
            if (first.kind != 'number' or last.kind != 'number' or first.unit or last.unit
                    or first.value != last.value or not _grid_number(original[axis])
                    or float(last.value) != _wire_grid(original[axis])):
                return {}
        elif _pcb_asc_printed_length(path, first, last, left, right, input_delta, generated_grid=True):
            axes[path] = new.path+f'/@{index}'
        else:
            return {}
    return axes


def reference_pcb_asc_board_text_precision(before, after, left, right, input_delta, *, original):
    """Check the earlier editor's three-place anchor and angle of retained board text."""
    if not hasattr(original, 'select'):
        return {}, {}
    scope = '/Board/Shapes/Shape'
    old, new = (tree.select(scope) for tree in (before, after))
    keys, written = (tuple(row.scalar('OldNumber') for row in rows) for rows in (old, new))
    if keys != written or len(set(keys)) != len(keys) or any(type(key) is not int or key < 0 for key in keys):
        return {}, {}
    modeled, serialized = {}, {}
    for a, b in zip(old, new, strict=True):
        owner = b.path
        angle = owner+'/TextAngle'
        anchor = owner+'/Points[1]/pt[1]/'
        anchor_changed = any(path in left or path in right for path in (anchor+'X', anchor+'Y'))
        if ((angle not in left and not anchor_changed) or a.path != owner or a.scalar('ShapeType') != 6
                or any(a.scalar(field) != b.scalar(field)
                       for field in ('ShapeType', 'Type', 'NetNumber', 'Group', 'Name', 'Orientation'))
                or (a.scalar('Layer') != b.scalar('Layer') and pcb_asc_bottom_silk_layer_index(a, b) is None)
                or not _pcb_owner_unchanged(left, right, input_delta, owner, _BOARD_IDENTITY)):
            continue
        rows = original.select(owner)
        if len(rows) != 1 or rows[0]['Type'] != 6:
            continue
        first, last = _asc_scalar(a, 'TextAngle'), _asc_scalar(b, 'TextAngle')
        if (angle in left and angle in right and first is not None and last is not None
                and _asc_text_angle_print(first.arguments[0], last.arguments[0], rows[0]['TextAngle'], left[angle], right[angle])):
            modeled[angle] = serialized[last.path+'/@0'] = _TEXT_ANGLE_RULE
        if anchor_changed and (angle in modeled or _pcb_owner_unchanged(left, right, input_delta, owner, ('TextAngle',))):
            for path, wire in _asc_board_text_anchor(a, b, rows[0], left, right, input_delta).items():
                modeled[path] = serialized[wire] = _BOARD_ASC_TEXT_ANCHOR
    return modeled, serialized


def _asc_text_angle_print(first, last, source, before, after):
    radians = ('number', 'radians')
    return (abs(source) <= _BINARY_COORDINATE_LIMIT
            and _asc_print(first, Fraction(str(source)), _PCB_ASC_LENGTH_STEP)
            and last.kind == 'number' and not last.unit and float(last.value) == _wire_grid(source)
            and before == (*radians, float(first.value)) and after == (*radians, float(last.value)))


def _generated_marking_header(shape, fields):
    if len(shape.values) != 18 or shape.values[0] != 7 or shape.values[17] != 2 or shape.values[2] not in _SIDES:
        return False
    flags = asc_fields(fields).get('Marking_Generated', ())
    return len(flags) == 1 and flags[0].values == ('Y',)


def _authored_marking_angle(part, board, layer):
    saved = [shape for shape in part.select('Pattern/Shapes/Shape')
             if (shape['Type'], shape['Layer'], shape['TextShow']) == (7, layer, 2)]
    if saved:
        return saved[0]['TextAngle'] if len(saved) == 1 and saved[0].get('MarkingGenerated') is True else None
    anchor = _anchor(part, board, _SIDES[layer])
    return anchor[2] if anchor is not None else None


def reference_pcb_asc_refdes_angles(before, after, left, right, input_delta, *, original):
    """Verify stored reference marking settings and their generated drawing angles."""
    if not hasattr(original, 'select'):
        return {}, {}
    changed = left.keys() & right.keys()
    drawing_owners = {path.split('/Pattern[1]/', 1)[0] for path in changed
              if path.startswith('/Board[1]/Components[1]/') and '/Pattern[1]/Shapes[1]/' in path
              and path.endswith('/TextAngle')}
    settings = {path for path in changed if path.rpartition('/')[2] in _REFDES_ANGLE_FIELDS}
    owners = drawing_owners | {path.rpartition('/')[0] for path in settings}
    if not owners:
        return {}, {}
    board = original.one('/Board')
    modeled, serialized = {}, {}
    for first, last in _asc_placements(before, after):
        owner = last.path
        if owner not in owners or not _pcb_owner_unchanged(left, right, input_delta, owner, ('@record', 'RefDes', 'BottomSide')):
            continue
        parts = original.select(owner)
        if len(parts) != 1:
            continue
        part, = parts
        for field in _REFDES_ANGLE_FIELDS:
            path = owner+'/'+field
            if path not in settings:
                continue
            prefix = field.removesuffix('Angle')
            selection = tuple(prefix+name for name in ('Align', 'Show', 'Horz', 'Vert'))
            identity = ('HiddenId', 'Flipped', 'HorizontalFlip', 'Pattern[1]/Name', *selection)
            if (part[prefix+'Align'] != 8 or not _pcb_owner_unchanged(left, right, input_delta, owner, identity)
                    or any(first.scalar(name) != part[name] or last.scalar(name) != part[name] for name in selection)):
                continue
            a, b = (_asc_scalar(row, field) for row in (first, last))
            if a is not None and b is not None and _asc_text_angle_print(
                    a.arguments[0], b.arguments[0], part[field], left[path], right[path]):
                modeled[path] = serialized[b.path+'/@0'] = _REFDES_ANGLE_RULE
        if owner not in drawing_owners:
            continue
        a, b = (_asc_live_placed_drawings(row) for row in (first, last))
        if len(a) != len(b):
            continue
        for index, ((earlier, old_fields), (saved, new_fields)) in enumerate(zip(a, b, strict=True), 1):
            path = f'{owner}/Pattern[1]/Shapes[1]/Shape[{index}]/TextAngle'
            if (path not in left or path not in right or earlier.path != saved.path
                    or not _generated_marking_header(earlier, old_fields) or not _generated_marking_header(saved, new_fields)
                    or earlier.values[:15] != saved.values[:15] or earlier.values[16:] != saved.values[16:]
                    or saved.values[9] != part['RefDes']):
                continue
            source = _authored_marking_angle(part, board, saved.values[2])
            if source is not None and _asc_text_angle_print(earlier.arguments[15], saved.arguments[15], source,
                                                            left[path], right[path]):
                modeled[path] = _GENERATED_ANGLE_RULE
                serialized[saved.path+'/@15'] = _GENERATED_ANGLE_RULE
    return modeled, serialized


def _asc_manual_marking_points(placements, shapes, original, saved, board, drawing):
    a, b = (head for head, _ in shapes)
    if (a.path != b.path or any(not _generated_marking_header(*row) for row in shapes)
            or a.values[:15] != b.values[:15] or a.values[16:] != b.values[16:]
            or b.values[9] != original['RefDes'] or not asc_saved_caption(shapes[1], drawing, generated=True)):
        return None
    prefix = 'RefDes_'+_SIDES[b.values[2]]
    if (original.get(prefix+'Align') != 8 or any(row.scalar(prefix+'Align') != 8 for row in placements)
            or any(row.scalar(prefix+'Show') != original.get(prefix+'Show', 0) for row in placements)):
        return None
    anchor = _anchor(original, board, _SIDES[b.values[2]])
    if anchor is None:
        return None
    x, y, angle, horizontal, vertical = anchor
    if (not _grid_number(angle) or not _asc_print(a.arguments[15], Fraction(str(angle)), _PCB_ASC_LENGTH_STEP)
            or float(b.values[15]) != _wire_grid(angle)):
        return None
    for row, header in zip(placements, (a, b), strict=True):
        token = _asc_scalar(row, prefix+'Angle')
        if token is None or token.values != (header.values[15],) or token.arguments[0].unit:
            return None
    old_fields, new_fields = (asc_fields(fields) for _, fields in shapes)
    if (old_fields.keys() != new_fields.keys() or any(len(rows) != 1 for fields in (old_fields, new_fields)
                                                     for rows in fields.values())
            or any(_asc_record_contents(old_fields[key][0]) != _asc_record_contents(new_fields[key][0])
                   for key in old_fields.keys() - {'Points'})):
        return None
    if any(drawing.get('Text'+suffix) != value or saved.get(prefix+suffix) != value
           or any(wire.scalar(prefix+suffix) != value for wire in placements)
           for suffix, value in (('Horz', horizontal), ('Vert', vertical))):
        return None
    old_drawings = tuple(row for row in original.select('Pattern/Shapes/Shape') if _label_key(row) == _label_key(drawing))
    if len(old_drawings) > 1:
        return None
    if old_drawings:
        old, = old_drawings
        points = old.select('Points_New/pt')
        if (not old.get('MarkingGenerated') or len(points) != 1 or _xy(points[0]) != (x, y)
                or old['TextAngle'] not in (angle, _wire_grid(angle))):
            return None
    points = []
    for fields in (old_fields, new_fields):
        tables = fields.get('Points', ())
        if len(tables) != 1 or tables[0].arguments or len(tables[0].children()) != 1:
            return None
        point, = tables[0].children()
        if point.kind != 'pt' or point.children() or len(point.arguments) != 2:
            return None
        points.append(point)
    return prefix, (x, y), points


def reference_pcb_asc_generated_marking_positions(before, after, left, right, input_delta, *, original, actual):
    """Verify equivalent positions of explicit generated RefDes markings."""
    if not hasattr(original, 'select'):
        return {}, {}
    owners = defaultdict(set)
    for path in left.keys() & right.keys():
        if left[path] != right[path] and (match := _POINT.fullmatch(path)) is not None:
            owners[match['placement']].add(int(match['draw']) - 1)
    if not owners:
        return {}, {}
    board = original.one('/Board')
    modeled, serialized = {}, {}
    frames = _asc_reference_placement_frames(
        before, after, left, right, input_delta, original, actual, owners, allow_compensated=True)
    for first, last, source, saved, origins, frame in frames:
        if frame is None and any(tuple(map(float, tokens)) != (authored, authored)
                                 for tokens, _, _, authored in origins):
            continue
        shift = frame[0] if frame is not None else (0., 0.)
        old, new = (_asc_live_placed_drawings(row) for row in (first, last))
        rows = saved.select('Shapes/Shape')
        if len(old) != len(new) or len(new) != len(rows):
            continue
        for index in sorted(owners[last.path]):
            if not 0 <= index < len(rows):
                continue
            drawing = rows[index]
            positions = drawing.select('Points_New/pt')
            if (drawing.get('MarkingGenerated') is not True or len(positions) != 1
                    or sum(_label_key(row) == _label_key(drawing) for row in rows) != 1):
                continue
            proof = _asc_manual_marking_points((first, last), (old[index], new[index]), source.parent,
                                               saved.parent, board, drawing)
            if proof is None:
                continue
            prefix, coordinates, points = proof
            show = prefix.replace('RefDes_', 'RefDes_Global_')+'Show'
            if not _pcb_owner_unchanged(left, right, input_delta, board.path, (show,)):
                continue
            fields = []
            for column, (axis, coordinate) in enumerate(zip('XY', coordinates, strict=True)):
                setting, point_path = prefix+axis, positions[0].path+'/'+axis
                a, b = (point.arguments[column] for point in points)
                tokens = [_asc_scalar(row, setting) for row in (first, last)]
                if (not _grid_number(coordinate) or not _asc_print(a, Fraction(str(coordinate)), _PCB_ASC_LENGTH_STEP)
                        or b.kind != 'number' or b.unit or float(b.value) != _wire_grid(coordinate - shift[column])
                        or any(row is None or row.values != (token.value,) or row.arguments[0].unit
                               or row.arguments[0].kind != 'number' for row, token in zip(tokens, (a, b), strict=True))):
                    break
                model_path = last.path+'/'+setting
                old_origin, new_origin = origins[column][1:3]
                old_raw_origin, new_raw_origin = map(float, origins[column][0])
                earlier = _reference_length(positions[0], axis, left, right)
                old_setting = _reference_length(saved.parent, setting, left, right)
                current = positions[0][axis]
                if (earlier is None or old_setting != earlier or saved.parent[setting] != current
                        or not _same_relative_position(float(a.value), old_raw_origin, earlier, old_origin)
                        or not _same_relative_position(float(b.value), new_raw_origin, current, new_origin)):
                    break
                shape_wire = new[index][0].path+f'/Points[1]/pt[1]/@{column}'
                fields.extend(((point_path, shape_wire), (model_path, tokens[1].path+'/@0')))
            else:
                for path, wire in fields:
                    if left.get(path) != right.get(path):
                        modeled[path] = serialized[wire] = _GENERATED_POSITION_RULE
    return modeled, serialized


def _fixed_refdes_alignment(part, board, side):
    local, shared = 'RefDes_'+side, 'RefDes_Global_'+side
    if (part.get(local+'Show', 0) or board.get(shared+'Show', 1 if side == 'Silk' else 2)) != 1:
        return None
    edge = part.get(local+'Align', 0) or board.get(shared+'Align', 7)
    return edge if 1 <= edge <= 6 else None


def _fixed_refdes_point(bounds, edge, bottom_side):
    cx, cy = bounds.center
    half_width, half_height = bounds.width/2, bounds.height/2
    side = -1 if bottom_side else 1
    offset = ((0, 0), (0, -half_height), (0, half_height), (-side*half_width, 0),
              (side*half_width, 0), (side*half_width, -half_height))[edge-1]
    return cx+offset[0], cy+offset[1]


def pcb_asc_fixed_refdes_evidence(source, reference, actual, left, right):
    """Measure the same fixed label position in the source and both reopened bodies."""
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if left[path] != right[path] and (match := _POINT.fullmatch(path)) is not None:
            candidates[match['placement']].add(int(match['draw']) - 1)
    if not candidates:
        return {}
    models = source, reference, actual
    boards = [doc.one('/Board') for doc in models]
    evidence = {}
    for owner, indices in candidates.items():
        placements = [doc.select(owner) for doc in models]
        if any(len(part) != 1 for part in placements):
            continue
        parts = [part[0] for part in placements]
        patterns = [part.one('Pattern') for part in parts]
        if any(not _same_footprint_owner(patterns[0], pattern, cached=False) for pattern in patterns[1:]):
            continue
        rows = [pattern.select('Shapes/Shape') for pattern in patterns]
        if len(rows[1]) != len(rows[2]):
            continue
        bounds = None
        for index in indices:
            if not 0 <= index < len(rows[2]):
                continue
            old, new = rows[1][index], rows[2][index]
            role = _label_key(new)
            if (role[0] != 7 or role[1] not in _SIDES or role[2] != 2 or _label_key(old) != role
                    or not all(row.get('MarkingGenerated') is True for row in (old, new))):
                continue
            matching = [[row for row in drawings if _label_key(row) == role] for drawings in rows]
            if (len(matching[1]) != 1 or len(matching[2]) != 1
                    or len(matching[0]) > 1 or any(not row.get('MarkingGenerated') for row in matching[0])):
                continue
            settings = [_fixed_refdes_alignment(part, board, _SIDES[role[1]])
                        for part, board in zip(parts, boards, strict=True)]
            if settings[0] is None or any(edge != settings[0] for edge in settings[1:]):
                continue
            if bounds is None:
                if any(_hides_fiducials(doc, part, pattern)
                       for doc, part, pattern in zip(models, parts, patterns, strict=True)):
                    break
                try:
                    bounds = [pattern_bounds(pattern) for pattern in patterns]
                except ValueError:
                    break
                if None in bounds:
                    break
            anchors = [_fixed_refdes_point(box, settings[0], part.get('BottomSide', False))
                       for part, box in zip(parts, bounds, strict=True)]
            if not all(_grid_number(coordinate) for anchor in anchors for coordinate in anchor):
                continue
            points = [row.select('Points_New/pt') for row in (old, new)]
            if any(len(point) != 1 or _xy(point[0]) != anchor
                   for point, anchor in zip(points, anchors[1:], strict=True)):
                continue
            evidence.setdefault(owner, {})[index] = points[1][0].path, role, anchors[0]
    return evidence


def reference_pcb_asc_fixed_refdes_positions(before, after, left, right, input_delta, *, original, actual,
                                            evidence, verified):
    derived = {point+'/'+axis for captions in evidence.values() for point, _, _ in captions.values() for axis in 'XY'}
    blocked = unverified_pcb_placement_bodies(left, right, verified.keys() | derived)
    modeled, serialized = {}, {}
    for first, last, source, saved, origins, frame in _asc_reference_placement_frames(
            before, after, left, right, input_delta, original, actual, evidence.keys() - blocked, allow_compensated=True):
        if frame is None and any(not _grid_number(authored)
                                 or float(current) != _wire_grid(authored)
                                 or (old/_PCB_ASC_LENGTH_STEP).denominator != 1
                                 or 2*abs(old-Fraction(str(authored))) > _PCB_ASC_LENGTH_STEP
                                 for (old, current), _, _, authored in origins):
            continue
        old, new = (_asc_live_placed_drawings(row) for row in (first, last))
        rows = saved.select('Shapes/Shape')
        if len(old) != len(new) or len(new) != len(rows):
            continue
        shift = frame[0] if frame is not None else (0., 0.)
        for index, (point, role, authored) in evidence[last.path].items():
            a, b = old[index], new[index]
            if (a[0].path != b[0].path or any(not _generated_marking_header(*row) for row in (a, b))
                    or any(row[0].values[9] != source.parent['RefDes'] or row[0].values[2] != role[1] for row in (a, b))
                    or not asc_saved_caption(b, rows[index], generated=True)):
                continue
            groups = tuple(asc_fields(fields).get('Points', ()) for _, fields in (a, b))
            if any(len(group) != 1 or group[0].arguments or len(group[0].children()) != 1 for group in groups):
                continue
            previous, generated = (group[0].children()[0] for group in groups)
            if any(p.kind != 'pt' or p.children() or len(p.arguments) != 2 for p in (previous, generated)):
                continue
            if any(not _asc_print(old_token, Fraction(str(coordinate)), _PCB_ASC_LENGTH_STEP)
                   or new_token.kind != 'number' or new_token.unit or float(new_token.value) != _wire_grid(coordinate-offset)
                   for old_token, new_token, coordinate, offset in zip(previous.arguments, generated.arguments,
                                                                       authored, shift, strict=True)):
                continue
            for column, (axis, old_token, new_token) in enumerate(
                    zip('XY', previous.arguments, generated.arguments, strict=True)):
                path = point+'/'+axis
                if path in left and path in right and left[path] != right[path]:
                    modeled[path] = _FIXED_REFDES_RULE
                if old_token.value != new_token.value:
                    serialized[b[0].path+f'/Points[1]/pt[1]/@{column}'] = _FIXED_REFDES_RULE
    return modeled, serialized


def _cached_drawing_candidates(left, right, *, strokes, angles=False):
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if (match := _CACHED_DRAWING.fullmatch(path)) is None:
            continue
        if (match['field'] == 'PenWidth' and not strokes) or (match['field'] == 'TextAngle' and not angles):
            continue
        candidates[(match['part'], match['slot'], match['definition'])].add(int(match['drawing']))
    return candidates


def _asc_cached_vertices(tables, owner, left, right, input_delta, length_matches):
    if any(table is None for table in tables):
        return ()
    points = tuple(table.children('cl_pt') for table in tables)
    if len(points[0]) != len(points[1]) or len(points[0]) < 2:
        return ()
    measured = []
    for ordinal, (old, new) in enumerate(zip(*points, strict=True), 1):
        if any(len(row.arguments) != 2 or row.children() for row in (old, new)):
            return ()
        for column, axis in enumerate('XY'):
            a, b = old.arguments[column], new.arguments[column]
            if any(value.kind != 'number' or value.unit for value in (a, b)):
                return ()
            if a.value != b.value:
                path = f'{owner}/Points_New[1]/pt[{ordinal}]/{axis}'
                if not length_matches(path, a, b, left, right, input_delta):
                    return ()
                measured.append((path, old.path, new.path, column))
    return measured


def reference_pcb_asc_cached_symbol_drawings(before, after, left, right, input_delta, *, original=None):
    """Verify cached symbol vertices and inactive angles on their ASC print grids."""
    modeled, serialized = {}, {}
    measure_angles = hasattr(original, 'select')
    candidates = _cached_drawing_candidates(left, right, strokes=False, angles=measure_angles)
    for (part, slot, definition), drawings in candidates.items():
        scope = f'/Board/CacheLib/cl_Components/cl_Component[{slot}]/cl_Part[{definition}]'
        first, last = (tree.select(scope) for tree in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        a, b = first[0], last[0]
        if (a.values != b.values or any(a.scalar(field) != b.scalar(field)
                                       for field in ('cl_PartName', 'cl_PartType', 'cl_OriginX', 'cl_OriginY'))
                or not _pcb_owner_unchanged(left, right, input_delta, part, (*_CACHED_PART_IDENTITY, 'Origin_X', 'Origin_Y'))):
            continue
        old, new = (row.select('cl_Shapes/cl_Shape') for row in (a, b))
        if len(old) != len(new):
            continue
        for index in drawings:
            if not 1 <= index <= len(new):
                continue
            previous, written = old[index-1], new[index-1]
            drawing = f'{part}/Shapes[1]/Shape[{index}]'
            if (previous.values != written.values or written.values != (index-1,)
                    or any(previous.scalar(field) != written.scalar(field)
                           for field in ('cl_Type', 'cl_Enabled', 'cl_Locked', 'cl_Group'))
                    or not _pcb_owner_unchanged(left, right, input_delta, drawing,
                                                ('@record', 'Type', 'Enabled', 'Locked', 'Group'))):
                continue
            if previous.scalar('cl_Type') in range(1, 10):
                tables = tuple(row.child('cl_Points') for row in (previous, written))
                for path, first_point, last_point, column in _asc_cached_vertices(
                        tables, drawing, left, right, input_delta, _pcb_asc_printed_length):
                    modeled[path] = _CACHED_ASC_RULE
                    if first_point == last_point:
                        serialized[last_point+f'/@{column}'] = _CACHED_ASC_RULE
            path = drawing+'/TextAngle'
            if measure_angles and path in left and path in right:
                angles = _asc_inactive_cached_angle_tokens(original, drawing, previous, written, left[path], right[path])
                if angles is not None:
                    modeled[path] = _CACHED_SYMBOL_INACTIVE_ANGLE_GRID
                    serialized[_xml_wire_pair(*angles)] = _CACHED_SYMBOL_INACTIVE_ANGLE_GRID
    return modeled, serialized


def _asc_cached_footprint_length(path, old, new, left, right, input_delta):
    if any(atom.kind != 'number' or atom.unit for atom in (old, new)):
        return False
    canonical, generated = ((*_LENGTH, float(atom.value)) for atom in (old, new))
    if ((canonical != generated or path in left or path in right)
            and (left.get(path), right.get(path)) != (canonical, generated)):
        return False
    source, output = input_delta
    authored = source.get(path, None if path in output else generated)
    if authored is None or authored[:2] != _LENGTH:
        return False
    value = Fraction(str(authored[2]))
    return (_asc_print(old, value, _PCB_ASC_LENGTH_STEP)
            and Fraction(new.value) == Fraction(round(value * 10_000), 10_000))


def _cached_footprint_candidates(left, right):
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if (match := _FOOTPRINT_VERTEX.fullmatch(path)) is not None and match['slot'] is not None:
            candidates[(match['owner'], int(match['slot']), int(match['definition']))].add(int(match['drawing']))
    return candidates


def _asc_cached_footprint_drawing_groups(pattern):
    table = pattern.child('cl_Shapes')
    if table is None:
        return ()
    groups = asc_shape_groups(table, 'cl_Shape')
    if (len(groups) < 3 or groups[0][0] != table.children()[0]
            or any(len(head.arguments) != 18 or type(head.values[0]) is not int for head, _ in groups)
            or any(head.values[0] != 0 for head, _ in (groups[0], groups[-1]))):
        return ()
    return tuple((head, fields) for head, fields in groups[1:-1] if head.values[0] > 0)


def _asc_cached_footprint_shapes(pattern):
    drawings = []
    for head, fields in _asc_cached_footprint_drawing_groups(pattern):
        points = [field for field in fields if field.kind == 'cl_Point']
        drawings.append((head, points[0] if len(points) == 1 else None))
    return drawings


def reference_pcb_asc_cached_footprint_vertices(before, after, left, right, input_delta):
    """Verify three-place reference vertices against the authored footprint."""
    modeled, serialized = {}, {}
    for (owner, slot, definition), drawings in _cached_footprint_candidates(left, right).items():
        if definition != 1:
            continue
        scope = f'/Board/CacheLib/cl_Components/cl_Component[{slot}]'
        first, last = (tree.select(scope) for tree in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        parts = [row[0].child('cl_Part') for row in (first, last)]
        patterns = [row[0].child('cl_Pattern') for row in (first, last)]
        if any(row is None for row in (*parts, *patterns)):
            continue
        a, b = patterns
        if (a.values != b.values or parts[0].values != parts[1].values
                or not _pcb_owner_unchanged(left, right, input_delta, owner, _CACHED_FOOTPRINT_IDENTITY)
                or not _pcb_owner_unchanged(left, right, input_delta, owner.rsplit('/', 1)[0]+'/Part[1]', _CACHED_PART_IDENTITY)):
            continue
        origins = [(_asc_scalar(a, 'cl_Origin'+axis), _asc_scalar(b, 'cl_Origin'+axis)) for axis in 'XY']
        if any(x is None or y is None or not _asc_cached_footprint_length(
                owner+'/Origin'+axis, x.arguments[0], y.arguments[0], left, right, input_delta)
               for axis, (x, y) in zip('XY', origins, strict=True)):
            continue
        old, new = map(_asc_cached_footprint_shapes, patterns)
        if len(old) != len(new):
            continue
        for index in drawings:
            if not 1 <= index <= len(new):
                continue
            previous, written = old[index-1], new[index-1]
            drawing = f'{owner}/Shapes[1]/Shape[{index}]'
            if (previous[0].values[0] not in _CACHED_FOOTPRINT_ASC_KINDS or previous[0].values[:3] != written[0].values[:3]
                    or not _pcb_owner_unchanged(left, right, input_delta, drawing, _PLACED_ASC_IDENTITY)):
                continue
            for path, a_point, b_point, column in _asc_cached_vertices(
                    (previous[1], written[1]), drawing, left, right, input_delta, _asc_cached_footprint_length):
                modeled[path] = _CACHED_FOOTPRINT_ASC
                a_path, b_path = (f'{point}/@{column}' for point in (a_point, b_point))
                serialized[a_path if a_path == b_path else (a_path, b_path)] = _CACHED_FOOTPRINT_ASC
    return modeled, serialized


def _asc_placed_drawings(placement, *, include_generated=False):
    drawings = _asc_live_placed_drawings(placement)
    if include_generated:
        return drawings
    return tuple((head, fields) for head, fields in drawings
                 if not any(field.kind == 'Marking_Generated' and field.values in (('Y',), (True,))
                            for field in fields))


def _positional_drawing_changes(left, right, verified, *, asc):
    shapes = defaultdict(set)
    blocked = set()
    for path in left.keys() | right.keys():
        if not path.startswith(_PLACED_COMPONENTS) or '/Shapes[1]/' not in path or path in verified:
            continue
        match = _PLACED_DRAWING_MEMBER.fullmatch(path)
        if match is None or left.get(path) == right.get(path):
            continue
        key = match['placement'], match['shape']
        default = _ASC_PLACED_DRAWING_DEFAULTS.get(match['field']) if asc else None
        if ((match['field'] == 'Width' or _POINT.fullmatch(path)) and path in left and path in right
                or (default is not None and left.get(path) == default[0] and path not in right)):
            shapes[key].add(path)
        else:
            blocked.add(key)
    placements = defaultdict(dict)
    for owner, shape in shapes.keys() - blocked:
        placements[owner][shape] = shapes[owner, shape]
    return placements


def _cached_drawing_delta(left, right, verified):
    candidates = defaultdict(dict)
    for path in (left.keys() | right.keys()) - verified.keys():
        if not path.startswith('/Board[1]/CacheLib[1]/Slots[1]/') or '/Pattern[1]/Shapes[1]/' not in path:
            continue
        match = _CACHED_FOOTPRINT_DRAWING.fullmatch(path)
        if match is not None and left.get(path) != right.get(path):
            slot = int(match['slot'])-1
            candidates[slot].setdefault(match['shape'], set()).add(match['field'])
    return candidates


def _cached_frame_on_asc_grid(first, last, wire):
    for axis in 'XY':
        field = 'Origin'+axis
        a, b = first[field], last[field]
        raw = _asc_scalar(wire, 'cl_'+field)
        if (not _grid_number(a) or b != _wire_grid(a) or raw is None
                or raw.arguments[0].kind != 'number' or raw.arguments[0].unit or float(raw.values[0]) != b):
            return False
    return True


def _cached_drawing_local_grid(first, last, wire, changes):
    kind = first['Type']
    defaults = changes & _ASC_CACHED_DRAWING_DEFAULTS.keys()
    if kind == 7:
        if changes != defaults:
            return False
    elif kind not in _PCB_FOOTPRINT_GEOMETRIC_DRAWINGS:
        return False
    if any(_LOCAL_DRAWING_VERTEX.fullmatch(field) is None for field in changes - defaults - {'Width'}):
        return False
    fields = asc_fields(wire[1])
    if any(first.get(field) != _ASC_CACHED_DRAWING_DEFAULTS[field][0] or last.has(field) or 'cl_'+field in fields
           for field in defaults):
        return False
    if 'Width' in changes:
        width = first['Width']
        if not _grid_number(width) or not last['Width'] > 0 or last['Width'] != _wire_grid(width):
            return False
    source, saved = (row.select('Points_New/pt') for row in (first, last))
    old, new = (tuple(map(_xy, points)) for points in (source, saved))
    if (not old or len(old) != len(new) or len(set(old)) != len(set(new))
            or new != _asc_drawing_points(wire, last, cached=True)):
        return False
    if any(not _grid_number(a) or b != _wire_grid(a)
           for original, written in zip(old, new, strict=True) for a, b in zip(original, written, strict=True)):
        return False
    if kind == 7:
        text = tuple(tuple(line['Text'] for line in row.select('TextLine/pt')) for row in (first, last))
        tables = fields.get('cl_TextLines', ())
        if (len(old) != 1 or old != new or text[0] != text[1] or len(tables) != 1 or tables[0].arguments
                or not text[0] or wire[0].values[9] != text[0][0]):
            return False
        lines = tables[0].children()
        if (len(lines) != len(text[0])
                or any(row.kind != 'cl_TextLine' or row.children() or row.values != (value,)
                       for row, value in zip(lines, text[0], strict=True))):
            return False
    if kind in (2, 3, 4, 5) and any(len(set(a)) != len(set(b)) for a, b in zip(zip(*old), zip(*new), strict=True)):
        return False
    for a, b in zip((first, *source), (last, *saved), strict=True):
        if {(use.source.path, use.name) for use in a.incoming()} != {(use.source.path, use.name) for use in b.incoming()}:
            return False
    return kind != 9 or preserves_polygon_winding(first, last, 'Points_New/pt')


def _cached_drawing_asc_angle(first, last, wire, fields, owners):
    kind = first['Type']
    if kind == 7:
        rule = PCB_ASC_CACHED_TEXT_ANGLE
    elif kind in _PCB_FOOTPRINT_GEOMETRIC_DRAWINGS:
        rule = PCB_ASC_CACHED_DRAWING_ANGLE
    else:
        return None
    if first.path not in owners.get(rule, ()):
        return None
    header, children = wire
    raw_fields = asc_fields(children)
    omitted = {field: field_rule for field, (value, field_rule) in _ASC_CACHED_DRAWING_DEFAULTS.items()
               if field in fields and first.get(field) == value and not last.has(field) and 'cl_'+field not in raw_fields}
    anchor_fields = fields - {'TextAngle'} - omitted.keys()
    if kind == 7:
        if any(not _LOCAL_DRAWING_VERTEX.fullmatch(field) for field in anchor_fields):
            return None
    elif anchor_fields:
        return None
    token = header.arguments[15]
    angle = first['TextAngle']
    if (not math.isfinite(angle) or token.kind != 'number' or token.unit or type(token.value) is not int
            or token.value != last['TextAngle'] or token.value != round(angle)):
        return None
    a, b = (tuple(map(_xy, row.select('Points_New/pt'))) for row in (first, last))
    if not a or len(a) != len(b) or b != _asc_drawing_points(wire, last, cached=True):
        return None
    lines = tuple(line['Text'] for line in first.select('TextLine/pt'))
    if kind == 7:
        if len(a) != 1 or not any(lines) or any(not _grid_number(x) or y != _wire_grid(x)
                                               for x, y in zip(a[0], b[0], strict=True)):
            return None
    elif any(lines) or a != b:
        return None
    if header.values[9] != (lines[0] if lines else ''):
        return None
    return omitted | dict.fromkeys(anchor_fields, _ASC_CACHED_DRAWING_GRID) | {'TextAngle': rule}


def pcb_asc_cached_drawing_grid(before, after, left, right, verified, *, load_asc, angle_owners, measure_geometry):
    """Verify cached footprint drawings against the exact saved local grid."""
    if not measure_geometry and not any(angle_owners.get(rule) for rule in
                                       (PCB_ASC_CACHED_TEXT_ANGLE, PCB_ASC_CACHED_DRAWING_ANGLE)):
        return {}
    candidates = _cached_drawing_delta(left, right, verified)
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    slots = [doc.select('/Board/CacheLib/Slots/Slot') for doc in (before, after)]
    wire = load_asc().select('/Board/CacheLib/cl_Components/cl_Component')
    if not len(slots[0]) == len(slots[1]) == len(wire):
        return {}
    rules = {}
    for index, changes in candidates.items():
        source, saved = (table[index] for table in slots)
        parts = [slot.select('Definition/Part') for slot in (source, saved)]
        footprints = [slot.select('Definition/Pattern') for slot in (source, saved)]
        raw = wire[index].children('cl_Pattern')
        raw_parts = wire[index].children('cl_Part')
        if (len(raw) != 1 or len(raw_parts) != len(parts[0]) or len(parts[0]) != len(parts[1]) or not parts[0]
                or any(len(table) != 1 or table[0].parent.ordinal != 0 for table in footprints)):
            continue
        if (any(_shape_identity(a, _CACHED_PART_IDENTITY) != _shape_identity(b, _CACHED_PART_IDENTITY)
                for a, b in zip(*parts, strict=True))
                or any(row.values != (part['Name'], part['RefDes']) for row, part in zip(raw_parts, parts[1], strict=True))):
            continue
        first, last = (table[0] for table in footprints)
        if (raw[0].values != (last['Name'],) or _shape_identity(first, _CACHED_FOOTPRINT_IDENTITY)
                != _shape_identity(last, _CACHED_FOOTPRINT_IDENTITY) or not _cached_frame_on_asc_grid(first, last, raw[0])):
            continue
        drawings = [pattern.select('Shapes/Shape') for pattern in (first, last)]
        raw_drawings = _asc_cached_footprint_drawing_groups(raw[0])
        if (not len(drawings[0]) == len(drawings[1]) == len(raw_drawings)
                or any(_shape_identity(a, _PLACED_XML_DRAWING_FIELDS) != _shape_identity(b, _PLACED_XML_DRAWING_FIELDS)
                       for a, b in zip(*drawings, strict=True))):
            continue
        for a, b, raw_drawing in zip(*drawings, raw_drawings, strict=True):
            fields = changes.get(a.path)
            if not fields:
                continue
            if ('TextAngle' in fields
                    and (projected := _cached_drawing_asc_angle(a, b, raw_drawing, fields, angle_owners))):
                rules.update((b.path+'/'+field, rule) for field, rule in projected.items())
                continue
            if not measure_geometry or not _cached_drawing_local_grid(a, b, raw_drawing, fields):
                continue
            rules.update((b.path+'/'+field, _ASC_CACHED_DRAWING_DEFAULTS[field][1]
                          if field in _ASC_CACHED_DRAWING_DEFAULTS else _ASC_CACHED_DRAWING_GRID) for field in fields)
    return rules


def _asc_cached_symbol_drawing_matches(raw, drawing):
    flags = {'cl_Type': drawing['Type'], 'cl_Enabled': 'Y' if drawing['Enabled'] else 'N',
             'cl_Locked': 'Y' if drawing['Locked'] else 'N',
             'cl_Group': drawing['GroupId'], 'cl_FontName': drawing['FontName']}
    if raw.values != (drawing.ordinal,) or any(raw.scalar(name) != value for name, value in flags.items()):
        return False
    expected = tuple(row['Text'] for row in drawing.select('TextLine/pt'))
    text = raw.children('cl_TextLines')
    if len(text) != 1 or text[0].arguments or raw.scalar('cl_Name') != (expected[0] if expected else ''):
        return False
    lines = text[0].children()
    return len(lines) == len(expected) and all(line.kind == 'cl_TextLine' and not line.children()
                                               and line.values == (value,) for line, value in zip(lines, expected, strict=True))


def _cached_symbol_angle_inactive(drawing):
    return 0 <= drawing['Type'] < 10 and not any(line['Text'] for line in drawing.select('TextLine/pt'))


def _cached_symbol_points_on_asc_grid(first, last, wire, *, changed):
    earlier, saved = (drawing.select('Points_New/pt') for drawing in (first, last))
    if not _asc_ordered_polygon_points(wire, saved, 'cl_pt', table='cl_Points') or len(earlier) != len(saved):
        return False
    if any({(use.source.path, use.name) for use in old.incoming()} != {(use.source.path, use.name) for use in new.incoming()}
           for old, new in zip((first, *earlier), (last, *saved), strict=True)):
        return False
    if not changed:
        return tuple(map(_xy, earlier)) == tuple(map(_xy, saved))
    if first['Type'] not in _CACHED_SYMBOL_BOX_TYPES or len(saved) != 2:
        return False
    for axis in 'XY':
        (a, b), (x, y) = (tuple(row[axis] for row in points) for points in (earlier, saved))
        if (not all(map(_grid_number, (a, b, x, y))) or (_wire_grid(a), _wire_grid(b)) != (x, y)
                or a == b or (a < b) != (x < y) or x == y):
            return False
    return True


def _cached_symbol_drawing_changes(left, right, verified):
    changes = defaultdict(lambda: defaultdict(set))
    for path in (left.keys() | right.keys()) - verified.keys():
        if '/Part[1]/Shapes[1]/Shape[' not in path or left.get(path) == right.get(path):
            continue
        if (match := _CACHED_SYMBOL_SHAPE.match(path)) is not None:
            part = match['part'], match['slot'], match['definition']
            changes[part][int(match['drawing'])-1].add(path[match.end()+1:])
    return changes


def pcb_asc_cached_symbol_drawing_grid(before, after, left, right, verified, *, load_asc):
    """Verify ordered corners, neutral font options and inactive angles on cached symbols."""
    changes = _cached_symbol_drawing_changes(left, right, verified)
    if not changes or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    tree = load_asc()
    rules = {}
    for (part, slot, definition), drawings in changes.items():
        if any(left.get(part+'/'+field) != right.get(part+'/'+field)
               for field in (*_CACHED_PART_IDENTITY, 'Origin_X', 'Origin_Y')):
            continue
        old, new = (doc.select(part) for doc in (before, after))
        rows = tree.select(f'/Board/CacheLib/cl_Components/cl_Component[{slot}]/cl_Part[{definition}]')
        if len(old) != 1 or len(new) != 1 or len(rows) != 1:
            continue
        raw = rows[0]
        if (raw.values != (new[0]['Name'], new[0]['RefDes'])
                or raw.scalar('cl_PartName', '') != new[0].get('PartName', '')
                or raw.scalar('cl_PartType') != new[0]['PartType']
                or any(not _number_equals(raw.scalar('cl_Origin'+axis), new[0]['Origin_'+axis]) for axis in 'XY')):
            continue
        first, last = (record[0].select('Shapes/Shape') for record in (old, new))
        wire = raw.select('cl_Shapes/cl_Shape')
        if not len(first) == len(last) == len(wire):
            continue
        for index, fields in drawings.items():
            if not 0 <= index < len(wire):
                continue
            a, b = first[index], last[index]
            points = {field for field in fields if _LOCAL_DRAWING_VERTEX.fullmatch(field)}
            if fields - points - {'FontMono', 'TextAngle'} or a.path != b.path or a['Enabled'] != b['Enabled']:
                continue
            if not b['Enabled'] and (points or a['Type'] != 0 or b['Type'] != 0):
                continue
            if 'FontMono' in fields and (a.get('FontMono') is not False or b.has('FontMono')
                                         or wire[index].children('cl_FontMono')):
                continue
            if (not _asc_cached_symbol_drawing_matches(wire[index], b)
                    or not _cached_symbol_points_on_asc_grid(a, b, wire[index], changed=bool(points))):
                continue
            if 'TextAngle' in fields:
                angle = _asc_scalar(wire[index], 'cl_Orientation')
                old_angle, new_angle = a['TextAngle'], b['TextAngle']
                if (a['Type'] != b['Type'] or not all(map(_cached_symbol_angle_inactive, (a, b)))
                        or not _grid_number(old_angle) or new_angle != _wire_grid(old_angle)
                        or angle is None or angle.arguments[0].kind != 'number' or angle.arguments[0].unit
                        or not _number_equals(angle.values[0], new_angle)):
                    continue
                rules[b.path+'/TextAngle'] = _CACHED_SYMBOL_INACTIVE_ANGLE_GRID
            rules.update((b.path+'/'+field, _CACHED_SYMBOL_BOX_GRID) for field in points)
            if 'FontMono' in fields:
                rules[b.path+'/FontMono'] = _CACHED_SYMBOL_FONT_DEFAULT
    return rules


def _asc_inactive_cached_angle_tokens(original, path, old, new, before, after):
    rows = original.select(path)
    if len(rows) != 1 or not _cached_symbol_angle_inactive(rows[0]):
        return None
    drawing = rows[0]
    vertices = drawing.select('Points_New/pt')
    for raw in (old, new):
        part = raw.parent.parent
        authored = drawing.parent.parent
        if (part.values != (authored['Name'], authored['RefDes'])
                or not _asc_cached_symbol_drawing_matches(raw, drawing)
                or not _asc_ordered_polygon_points(raw, vertices, 'cl_pt', table='cl_Points')):
            return None
    first, last = (_asc_scalar(row, 'cl_Orientation') for row in (old, new))
    if (first is not None and last is not None and _asc_text_angle_print(
            first.arguments[0], last.arguments[0], drawing['TextAngle'], before, after)):
        return first.path+'/@0', last.path+'/@0'
    return None


def _cached_symbol_vertex_order(kind, old, new):
    if old == new:
        return True
    if kind == 2:
        return len(old) == 3 and _cross(*old) * _cross(*new) > 0
    if kind in (8, 9):
        return same_drawing_vertex_topology(kind, old, new)
    if len(old) != 2 or old[0] == old[1] or new[0] == new[1]:
        return False
    for (a, b), (x, y) in zip(zip(*old, strict=True), zip(*new, strict=True), strict=True):
        if (b > a) - (b < a) != (y > x) - (y < x) or (kind in (4, 5) and a == b):
            return False
    return True


def _cached_symbol_drawing_geometry(first, last, wire=None, units=None):
    kind = first['Type']
    types = _CACHED_SYMBOL_XML_TYPES if wire is not None else _CACHED_SYMBOL_WIRE_TYPES
    if (kind not in types or kind != last['Type'] or not first['Enabled'] or not last['Enabled']
            or first.get('Locked', False) != last.get('Locked', False)):
        return False
    a, b = first['PenWidth'], last['PenWidth']
    if a != b and min(a, b) <= 0:
        return False
    old, new = (row.select('Points_New/pt') for row in (first, last))
    if not old or len(old) != len(new) or not _cached_symbol_vertex_order(kind, tuple(map(_xy, old)), tuple(map(_xy, new))):
        return False
    for previous, saved in zip((first, *old), (last, *new), strict=True):
        if {(ref.source.path, ref.name) for ref in previous.incoming()} != {(ref.source.path, ref.name) for ref in saved.incoming()}:
            return False

    if wire is None:
        measures = [(a, b)] + [(p[axis], q[axis]) for p, q in zip(old, new, strict=True) for axis in 'XY']
        return all(_grid_number(x) and _grid_number(y) and _wire_grid(x) == y for x, y in measures)

    table = wire.child('Points')
    points = table.children() if table is not None else ()
    if (_xml_key(wire, 'Type') != types[kind]
            or bool(_xml_key(wire, 'Locked')) != last.get('Locked', False)
            or (wire.child('Id') is not None and _xml_key(wire, 'Id') != last.ordinal)
            or not _exact_xml_length(_xml_attribute(wire, 'LineWidth'), a, b, units)
            or len(points) != len(new)):
        return False
    return all(raw.kind in ('Item', 'Point') and
               all(_exact_xml_length(_xml_attribute(raw, axis), p[axis], q[axis], units, sign)
                   for axis, sign in (('X', 1), ('Y', -1))) for p, q, raw in zip(old, new, points, strict=True))


def _cached_symbol_xml_omits_font(first, last, wire):
    return (not any(line['Text'] for line in first.select('TextLine/pt')) and not last.select('TextLine/pt')
            and not any(wire.children(field) for field in (*_XML_DRAWING_TEXT_FIELDS, 'Name', 'FontColor', 'FontType'))
            and first.get('GroupId') == last.get('GroupId')
            and (_xml_key(wire, 'Group') if wire.child('Group') is not None else -1) == last.get('GroupId')
            and all(last.get(field) == value for field, value in _CACHED_SYMBOL_FONT_VALUES.items()))


def pcb_cached_symbol_drawing_geometry(before, after, left, right, verified, *, load_wire=None):
    """Verify the complete ordered drawing before accounting for its printed lengths."""
    changes = _cached_symbol_drawing_changes(left, right, verified)
    if not changes or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    tree = load_wire() if load_wire is not None else None
    if tree is not None:
        display = tree.metadata.get('units')
        if display not in UNIT_NAMES or after.root.get('Units') != display:
            return {}
        units = LengthUnits(display)
    else:
        units = None
    rule = _CACHED_SYMBOL_XML_GEOMETRY if tree is not None else _CACHED_SYMBOL_DIP_GEOMETRY
    legacy_xml = tree is not None and tree.metadata.get('source_version') == '4.3.0.5'
    rules = {}
    for (part, slot, definition), drawings in changes.items():
        if (any(left.get(part+'/'+field) != right.get(part+'/'+field) for field in (*_CACHED_PART_IDENTITY, 'Type'))
                or any(left.get(path := part+'/'+field) != right.get(path)
                       and (tree is None or verified.get(path) != PCB_XML_CACHED_SYMBOL_LENGTH_UNITS)
                       for field in ('Origin_X', 'Origin_Y'))):
            continue
        old, new = (doc.select(part) for doc in (before, after))
        if len(old) != 1 or len(new) != 1:
            continue
        first, last = (row[0].select('Shapes/Shape') for row in (old, new))
        if len(first) != len(last):
            continue
        if tree is None:
            wire = [None] * len(last)
        else:
            raw = tree.select(f'/Source/Library/Components/Component[{slot}]/Part[{definition}]')
            if (len(raw) != 1 or raw[0].scalar('Name', '') != new[0]['Name']
                    or (raw[0].scalar('PartName', '') or '') != new[0].get('PartName', '')
                    or (_xml_key(raw[0], 'RefDes') or '') != new[0]['RefDes']):
                continue
            wire = raw[0].select('Shapes/Shape')
            if len(wire) != len(last):
                continue
        for index, fields in drawings.items():
            if not 0 <= index < len(last):
                continue
            font_fields = fields & _CACHED_SYMBOL_FONT_VALUES.keys() if legacy_xml else set()
            geometry_fields = fields - font_fields
            if any(field != 'PenWidth' and not _LOCAL_DRAWING_VERTEX.fullmatch(field) for field in geometry_fields):
                continue
            a, b, raw = first[index], last[index], wire[index]
            if not _cached_symbol_drawing_geometry(a, b, raw, units):
                continue
            rules.update((b.path+'/'+field, rule) for field in geometry_fields)
            if font_fields and _cached_symbol_xml_omits_font(a, b, raw):
                rules.update((b.path+'/'+field, _CACHED_SYMBOL_XML_FONT_DEFAULTS) for field in font_fields)
    return rules


def _drawing_grid(source, target, pivots, rotation, keys, *, use_frame):
    if use_frame:
        # The origin and ordered drawing vertices must all share the same shift.
        original, written = (dict(zip(keys, points, strict=True)) for points in (source, target))
        exact = _same_pcb_world_anchor(*pivots, source[0], target[0], rotation)
        if _projected_placement_anchors(original, written, *pivots, rotation, keys[0], rebased=True,
                                        exact=exact) is not None:
            return _POSITIONAL_DRAWING_FRAME
    if all(_wire_grid(old) == new for a, b in zip((pivots[0], *source), (pivots[1], *target), strict=True)
           for old, new in zip(a, b, strict=True)):
        return _POSITIONAL_DRAWING_GRID
    return None


def _verify_positional_drawing(old, new, source_frame, saved_frame, wire, wire_frame, *, angles, shifted, projection):
    old_rows, new_rows = (row.select('Points_New/pt') for row in (old, new))
    first, last = (tuple(map(_xy, rows)) for rows in (old_rows, new_rows))
    if not same_drawing_vertex_topology(old['Type'], first, last):
        return None
    target_frame = saved_frame if wire_frame is None else wire_frame
    positions = source_frame[0], target_frame[0]
    before = (source_frame[1], *first)
    final = (target_frame[1], *(last if wire is None else _asc_drawing_points(wire, new) or ()))
    if len(before) != len(final) or not all(_grid_number(x) for pair in (*positions, *before, *final) for x in pair):
        return None
    if wire is not None:
        saved = (saved_frame[1], *last)
        rotation = _pcb_rotation(angles[1])
        if not all(_same_pcb_world_anchor(positions[1], saved_frame[0], a, b, rotation)
                   for a, b in zip(final, saved, strict=True)):
            return None
    rotation = _pcb_rotation(angles[0])
    keys = [('OriginX', 'OriginY'), *((row.path+'/X', row.path+'/Y') for row in old_rows)]
    rule = _drawing_grid(before, final, positions, rotation, keys,
                         use_frame=shifted and angles[0] == angles[1] and before[0] != final[0])
    if (rule is None and projection is not None and
            all(positional_placement_point(projection, original, written, reopened)
                for original, written, reopened in zip(first, final[1:], last, strict=True))):
        return _POSITIONAL_DRAWING_FRAME
    return rule


def pcb_positional_placed_drawing_precision(before, after, left, right, verified, *, destination, load_asc, frame_owners,
                                           include_generated=False):
    """Verify ordered drawing geometry and neutral options in the retained placement frame."""
    candidates = _positional_drawing_changes(left, right, verified, asc=destination == 'asc')
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    source, reopened = (doc.select('/Board/Components/Component') for doc in (before, after))
    written = load_asc().select('/Board/Components/Component') if destination == 'asc' else ()
    if len(source) != len(reopened) or (destination == 'asc' and len(source) != len(written)):
        return {}
    identities = [Counter(map(_placement_identity, rows)) for rows in (source, reopened)]
    rules = {}
    for first, last in zip(source, reopened, strict=True):
        changes = candidates.get(first.path)
        if changes is None:
            continue
        identity = _placement_identity(first)
        angles = first['Angle'], last['Angle']
        if (first.path != last.path or identity != _placement_identity(last)
                or any(counts[identity] != 1 for counts in identities)
                or any(first.get(flag, False) != last.get(flag, False) for flag in ('BottomSide', 'Flipped', 'HorizontalFlip'))
                or not all(map(_grid_number, angles))
                or (angles[0] != angles[1] and verified.get(first.path+'/Angle') != PCB_PLACEMENT_ANGLE_GRID)):
            continue
        early, saved = (row.one('Pattern') for row in (first, last))
        if (early['Name'], early['Type']) != (saved['Name'], saved['Type']):
            continue
        rows = [tuple(row for row in pattern.select('Shapes/Shape')
                      if include_generated or not row.get('MarkingGenerated', False))
                for pattern in (early, saved)]
        source_frame = _xy(first), (early['OriginX'], early['OriginY'])
        saved_frame = _xy(last), (saved['OriginX'], saved['OriginY'])
        if destination == 'asc':
            raw = written[last.ordinal]
            frame = asc_placement_frame(raw, last, saved)
            if frame is None or raw.scalar('Type') != saved['Type']:
                continue
            wire = _asc_placed_drawings(raw, include_generated=include_generated)
            if include_generated and not len(rows[0]) == len(rows[1]) == len(wire):
                # ASC can materialize a calculated caption beside authored drawings.
                rows = [tuple(row for row in drawings if not row.get('MarkingGenerated', False))
                        for drawings in rows]
                wire = _asc_placed_drawings(raw)
        else:
            raw = frame = None
            wire = (None,) * len(rows[1])
        if not len(rows[0]) == len(rows[1]) == len(wire):
            continue
        shifted = first.path in frame_owners
        projection = positional_placement_frame(first, last, raw, rebased=True) if shifted else None
        for old, new, raw_shape in zip(*rows, wire, strict=True):
            paths = changes.get(old.path)
            if (not paths or old.path != new.path or old['Type'] not in _PLACED_DRAWING_KINDS
                    or any(left.get(old.path+'/'+field) != right.get(new.path+'/'+field)
                           for field in _PLACED_XML_DRAWING_FIELDS)):
                continue
            if old.get('MarkingGenerated', False) or new.get('MarkingGenerated', False):
                if (raw_shape is None or old['Type'] != 7 or not old.get('MarkingGenerated', False)
                        or not new.get('MarkingGenerated', False) or not can_compact_caption(old)
                        or not can_compact_caption(new) or not asc_saved_caption(raw_shape, new, generated=True)):
                    continue
            width = old.path+'/Width'
            old_width, saved_width = old['Width'], new['Width']
            if (old_width != saved_width and (old['Type'] not in _PCB_FOOTPRINT_GEOMETRIC_DRAWINGS
                    or not _grid_number(old_width) or saved_width <= 0 or saved_width != _wire_grid(old_width))):
                continue
            rule = _verify_positional_drawing(old, new, source_frame, saved_frame, raw_shape, frame,
                                              angles=angles, shifted=shifted, projection=projection)
            if rule is None:
                continue
            vertices = {path for path in paths if _POINT.fullmatch(path)}
            if (vertices and old['Type'] == 9
                    and not preserves_polygon_winding(before, after, old.path+'/Points_New/pt', retained_coincidences=True)):
                continue
            rules.update(dict.fromkeys(vertices, rule))
            if width in paths:
                rules[width] = _POSITIONAL_DRAWING_STROKE
            if raw_shape is not None:
                fields = asc_fields(raw_shape[1])
                for field, (_, option_rule) in _ASC_PLACED_DRAWING_DEFAULTS.items():
                    path = old.path+'/'+field
                    if path in paths and not new.has(field) and field not in fields:
                        rules[path] = option_rule
    return rules


def _asc_drawing_axes(earlier, written, shapes, origins, left, right, frame):
    points = tuple([node for node in fields if node.kind == 'Points'] for _, fields in (earlier, written))
    if any(len(rows) != 1 for rows in points):
        return
    wire = tuple(rows[0].children('pt') for rows in points)
    model = tuple(shape.select('Points_New/pt') for shape in shapes)
    if not wire[0] or len({len(rows) for rows in (*wire, *model)}) != 1:
        return
    kind = shapes[0]['Type']
    if kind == 8:
        if len(model[0]) < 2 or any(len(row.values) != 2 or any(
                atom.kind != 'number' or atom.unit for atom in row.arguments) for rows in wire for row in rows):
            return
        authored = tuple(map(_xy, model[0]))
        contours = [tuple(tuple(map(float, row.values)) for row in rows) for rows in wire]
        contours.append(tuple(map(_xy, model[1])))
        if any(not same_drawing_vertex_topology(kind, authored, vertices) for vertices in contours):
            return
    if kind == 1:
        distinct = {len(set(tuple(row[axis] for axis in 'XY') for row in rows)) for rows in model}
        distinct.update(len({row.values for row in rows}) for rows in wire)
        if len(distinct) != 1:
            return
    if kind in (2, 3, 5):
        # A two-corner shape needs both spans after either print. Its corners
        # must retain their order on both axes against the authored body.
        if len(model[0]) != 2 or any(len(row.values) != 2
                or any(atom.kind != 'number' or atom.unit for atom in row.arguments)
                for rows in wire for row in rows):
            return
        for column, axis in enumerate('XY'):
            spans = [rows[1][axis] - rows[0][axis] for rows in model]
            spans.extend(rows[1].values[column] - rows[0].values[column] for rows in wire)
            if not (all(span > 0 for span in spans) or all(span < 0 for span in spans)):
                return
    verified = []
    for ordinal, (old, new, source, saved) in enumerate(zip(*wire, *model, strict=True), 1):
        if any(len(row.arguments) != 2 or row.children() for row in (old, new)):
            if frame is not None:
                return
            continue
        if frame is not None and (any(token.kind != 'number' or token.unit for token in new.arguments)
                                  or not positional_placement_point(frame, _xy(source), tuple(map(float, new.values)),
                                                                    _xy(saved))):
            return
        for column, axis in enumerate('XY'):
            (reference_origin, generated_origin), before, after, original = origins[column]
            a, b = old.arguments[column], new.arguments[column]
            legacy = Fraction(str(source[axis]))
            if frame is None:
                legacy += generated_origin - Fraction(str(original))
            canonical = _reference_length(saved, axis, left, right)
            if (not _asc_print(a, legacy, _PCB_ASC_LENGTH_STEP) or b.kind != 'number' or b.unit
                    or (frame is None and Fraction(b.value) != Fraction(round(legacy * 10_000), 10_000))
                    or canonical is None or not _same_relative_position(float(a.value), float(reference_origin), canonical, before)
                    or not _same_relative_position(float(b.value), float(generated_origin), saved[axis], after)):
                if frame is not None:
                    return
                continue
            coordinate = saved.path+'/'+axis, written[0].path+f'/Points[1]/pt[{ordinal}]/@{column}', a.value != b.value
            if frame is None:
                yield coordinate
            else:
                verified.append(coordinate)
    yield from verified


def reference_pcb_asc_placed_drawing_precision(before, after, left, right, input_delta, *, original, actual):
    """Verify three- and four-place vertices in the original placed footprint frame."""
    if not hasattr(original, 'select'):
        return {}, {}
    owners = {match['placement'] for path in left.keys() & right.keys() if (match := _POINT.fullmatch(path))}
    if not owners:
        return {}, {}
    modeled, serialized = {}, {}
    for first, last, authored_frame, saved_frame, origins, frame in _asc_reference_placement_frames(
            before, after, left, right, input_delta, original, actual, owners, allow_compensated=True):
        models = tuple([shape for shape in pat.select('Shapes/Shape') if not shape.get('MarkingGenerated', False)]
                       for pat in (authored_frame, saved_frame))
        sources = _asc_placed_drawings(first), _asc_placed_drawings(last)
        if len({len(table) for table in (*sources, *models)}) != 1:
            continue
        for earlier, written, authored, new in zip(*sources, *models, strict=True):
            if (earlier[0].values[0] not in _PLACED_ASC_KINDS or earlier[0].values[:3] != written[0].values[:3]
                    or any(authored.get(k) != new.get(k) for k in _PLACED_ASC_IDENTITY)
                    or not _pcb_owner_unchanged(left, right, input_delta, new.path, _PLACED_ASC_IDENTITY)):
                continue
            for path, wire, changed in _asc_drawing_axes(earlier, written, (authored, new), origins, left, right, frame):
                if path in left and path in right and left[path] != right[path]:
                    modeled[path] = _PLACED_ASC_RULE
                if changed:
                    serialized[wire] = _PLACED_ASC_RULE
    return modeled, serialized


def pcb_reference_board_boxes(document, left, right):
    """Retain point coordinates only for reference boxes without attachments."""
    changed = {path.partition('/Points[1]/')[0] for path in left
               if path.startswith(_BOARD_SHAPES) and '/Points[1]/pt[' in path and left[path] != right.get(path)}
    if not changed:
        return {}
    boxes = {}
    for row in document.select('/Board/Shapes/Shape'):
        if row['Type'] not in _BOARD_ASC_BOXES or row.path not in changed or not row['Enabled']:
            continue
        points = row.select('Points/pt')
        if len(points) == 2 and not any(record.incoming() for record in (row, *points)):
            boxes[row.path] = tuple(map(_xy, points))
    return boxes


def _reference_board_box_corners(wires, drawings, reference_points, units, left, right):
    """Verify the complete bounds of the same unreferenced board drawing."""
    tables = [wire.children('Points') for wire in wires]
    if any(len(side) != 1 or side[0].arguments or len(side[0].items) != 2 for side in tables):
        return {}, {}
    old, new = (side[0].children('Item') for side in tables)
    points = [drawing.select('Points/pt') for drawing in drawings]
    if (any(len(rows) != 2 for rows in (*points, old, new))
            or any(len(row.items) != 2 for row in (*old, *new))
            or any(not drawing['Enabled'] or any(row.incoming() for row in (drawing, *vertices))
                   for drawing, vertices in zip(drawings, points, strict=True))):
        return {}, {}

    reordered = False
    modeled, serialized = {}, {}
    for column, (axis, sign) in enumerate((('X', 1), ('Y', -1))):
        original, saved = (tuple(row[axis] for row in side) for side in points)
        canonical = tuple(point[column] for point in reference_points)
        earlier, written = (tuple(_wire_number(row, axis) for row in side) for side in (old, new))
        if (None in (*earlier, *written) or any(a == b for a, b in (original, canonical, saved))
                or any(sign * units.to_shared(token.values[0]) != value
                       for tokens, values in ((earlier, canonical), (written, saved))
                       for token, value in zip(tokens, values, strict=True))):
            return {}, {}

        old_bounds, new_bounds = (sorted(row.values[0] for row in side) for side in (earlier, written))
        authored = sorted(sign * units.from_shared(value) for value in original)
        if any(not _number_equals(saved_bound, value) or
               (old_bound != saved_bound and not _xml_measurement_prints_as(old_bound, saved_bound, 4, include_zero=True))
               for old_bound, saved_bound, value in zip(old_bounds, new_bounds, authored, strict=True)):
            return {}, {}
        reordered |= (canonical[0] < canonical[1]) != (saved[0] < saved[1])
        for index, (earlier_token, written_token, vertex) in enumerate(zip(earlier, written, points[1], strict=True)):
            path = vertex.path+'/'+axis
            if left.get(path) != right.get(path):
                if (left.get(path), right.get(path)) != ((*_LENGTH, canonical[index]), (*_LENGTH, saved[index])):
                    return {}, {}
                modeled[path] = PCB_XML_BOARD_BOX_CORNERS
            if earlier_token.values != written_token.values:
                serialized[written_token.path+'/@0'] = PCB_XML_BOARD_BOX_CORNERS
    return (modeled, serialized) if reordered else ({}, {})


def reference_pcb_xml_board_drawing_precision(before, after, left, right, input_delta, *, original, actual, reference_boxes):
    if not any(path.startswith(_BOARD_SHAPES) for path in left):
        return {}, {}
    display = before.metadata.get('units')
    if display not in ('mm', 'mil') or any(
        (tree.metadata.get('source_version'), tree.metadata.get('units')) != ('4.3.0.5', display)
        for tree in (before, after)
    ):
        return {}, {}
    units = LengthUnits(display)
    modeled, serialized = {}, {}
    scope = '/Board/Shapes/Shape'
    boxes = tuple({row.path: row for row in document.select(scope)
                   if row['Type'] in _BOARD_ASC_BOXES and row.path in reference_boxes}
                  if reference_boxes and hasattr(document, 'select') else {} for document in (original, actual))
    for a, b in _paired_rows(before, after, '/Source'+scope):
        owner = b.path.removeprefix('/Source[1]')
        if (a.path != b.path or _xml_key(a, 'Type') not in _BOARD_XML_KINDS
                or any(_xml_key(a, name) != _xml_key(b, name) for name in ('Type', 'Layer', 'LayId', 'Group', 'NetId'))
                or not _pcb_owner_unchanged(left, right, input_delta, owner, _BOARD_IDENTITY)):
            continue
        measurements = [reference_xml_retained_length(a, b, 'LineWidth', 1, owner, units, 4, left, right, input_delta,
                                              model_field='PenWidth')]
        old, new = (row.select('Points/Item') for row in (a, b))
        drawings = tuple(table.get(owner) for table in boxes)
        verified, corners = (_reference_board_box_corners((a, b), drawings, reference_boxes[owner], units, left, right)
                             if None not in drawings else ({}, {}))
        modeled.update(verified)
        serialized.update(corners)
        old_count, new_count = (len({(_xml_key(point, 'X'), _xml_key(point, 'Y')) for point in rows}) for rows in (old, new))
        if not corners and len(old) == len(new) and old_count == new_count:
            coordinates = (_board_box_input(owner, input_delta)
                           if len(old) == 2 and _xml_key(a, 'Type') in _BOARD_XML_BOXES else input_delta)
            for index, (earlier, written) in enumerate(zip(old, new, strict=True), 1):
                if _xml_contents(earlier, omit=('X', 'Y')) != _xml_contents(written, omit=('X', 'Y')):
                    continue
                point = f'{owner}/Points[1]/pt[{index}]'
                for axis, sign in (('X', 1), ('Y', -1)):
                    measurements.append(reference_xml_retained_length(earlier, written, axis, sign, point, units, 4,
                                                              left, right, coordinates, allow_midpoint=True))
        for measurement in measurements:
            if measurement is not None:
                path, raw, changed = measurement
                if changed:
                    modeled[path] = PCB_XML_BOARD_DRAWING_PRECISION
                serialized[raw] = PCB_XML_BOARD_DRAWING_PRECISION
    return modeled, serialized


def _wire_number(node, axis):
    value = _xml_attribute(node, axis)
    return value if value is not None and value.arguments[0].kind == 'number' and not value.arguments[0].unit else None


def _board_drawing_return_fields(raw_source, raw_saved, source, binary, reopened, fields, units):
    paths = {}
    for member, field, sign in fields:
        old, new = (_xml_attribute(row, member) for row in (raw_source, raw_saved))
        if not xml_length_after_dip(old, new, source[field], binary[field], reopened[field], units, sign):
            return None
        if old.values != new.values:
            paths[new.path+'/@0'] = reopened.path+'/'+field
    return paths


def _board_drawing_return_uses(rows):
    return [{(use.source.path, use.name) for use in row.incoming()} for row in rows]


def _board_text_angle_return(old, new, first, saved, last):
    if _xml_contents(old, omit=('Angle',)) != _xml_contents(new, omit=('Angle',)):
        return {}
    before, after = (_wire_number(row, 'Angle') for row in (old, new))
    start, middle, end = (row['TextAngle'] for row in (first, saved, last))
    if (before is None or after is None or before.values == after.values
            or not _grid_number(start) or not _grid_number(middle)
            or start == middle or middle != end or _wire_grid(start) != middle
            or not _number_equals(before.values[0], start) or not _number_equals(after.values[0], end)):
        return {}
    return {after.path+'/@0': last.path+'/TextAngle'}


def pcb_xml_board_drawing_return(before, after, *, original, binary, reopened, candidates=None):
    """Map verified XML tokens to model fields through an actual DIP save and reopen."""
    display = before.metadata.get('units')
    if display not in UNIT_NAMES or after.metadata.get('units') != display:
        return {}
    units = LengthUnits(display)
    scope = '/Board/Shapes/Shape'
    wire = [tree.select('/Source'+scope) for tree in (before, after)]
    if not wire[0] or len(wire[0]) != len(wire[1]):
        return {}
    models = [document.select(scope) for document in (original, binary, reopened)]
    if any(len(rows) != len(wire[0]) for rows in models):
        return {}

    indices = range(len(wire[0])) if candidates is None else sorted({
        int(_BOARD_SOURCE_DRAWING.fullmatch(path)['index'])-1 for path in candidates
    })
    proved = {}
    for index in indices:
        old, new, first, saved, last = (rows[index] for rows in (*wire, *models))
        saved_type = _xml_key(old, 'Type')
        kind = 6 if saved_type == 'Text' else _BOARD_XML_TYPES.get(saved_type)
        if (kind is None or old.path != new.path or _xml_key(old, 'Id') != first.ordinal
                or first.path != saved.path or first.path != last.path or not first['Enabled']
                or first['Type'] != kind):
            continue
        identity = [_shape_identity(row, (*_BOARD_IDENTITY, 'Locked')) for row in (first, saved, last)]
        a, b, c = _board_drawing_return_uses((first, saved, last))
        if not identity[0] == identity[1] == identity[2] or not a == b == c:
            continue
        if kind == 6:
            proved.update(_board_text_angle_return(old, new, first, saved, last))
            continue
        if (_xml_contents(old, ('LineWidth',), omit_elements=('Points',))
                != _xml_contents(new, ('LineWidth',), omit_elements=('Points',))):
            continue

        earlier, result = (row.select('Points/pt') for row in (first, last))
        tables = [row.child('Points') for row in (old, new)]
        if any(table is None or table.arguments for table in tables):
            continue
        vertices = [table.children() for table in tables]
        if not earlier or len(result) != len(earlier) or any(len(rows) != len(earlier) for rows in vertices):
            continue
        if (_xml_key(old, 'LineWidth') == _xml_key(new, 'LineWidth')
                and all(_xml_key(a, axis) == _xml_key(b, axis)
                        for a, b in zip(*vertices, strict=True) for axis in 'XY')):
            continue

        if kind == 9 or (kind == 8 and len(earlier) >= 4 and _xy(earlier[0]) == _xy(earlier[-1])):
            middle = _ordered_polygon_grid(first, saved, retained_coincidences=True)
        else:
            projection = _board_drawing_grid_points(first, saved, ordered_bounds=False)
            middle = None if projection is None else projection[0]
        if middle is None:
            continue

        proofs = {}
        if old.children('LineWidth') or new.children('LineWidth'):
            stroke = _board_drawing_return_fields(old, new, first, saved, last, (('LineWidth', 'PenWidth', 1),), units)
            if stroke is None:
                continue
            proofs.update(stroke)
        elif any(row['PenWidth'] != -1. for row in (first, saved, last)):
            continue

        for old_point, new_point, start, grid, end in zip(*vertices, earlier, middle, result, strict=True):
            if (old_point.kind not in ('Item', 'Point')
                    or _xml_contents(old_point, ('X', 'Y')) != _xml_contents(new_point, ('X', 'Y'))):
                break
            grid_uses, end_uses = _board_drawing_return_uses((grid, end))
            if grid_uses != end_uses:
                break
            fields = _board_drawing_return_fields(old_point, new_point, start, grid, end, (('X', 'X', 1), ('Y', 'Y', -1)), units)
            if fields is None:
                break
            proofs.update(fields)
        else:
            proved.update(proofs)
    return proved


def _xml_board_outline_points(tree):
    outlines = tree.select('/Source/Board/BoardOutline')
    if len(outlines) != 1:
        return ()
    tables = outlines[0].children('Points')
    if len(tables) != 1 or tables[0].arguments:
        return ()
    points = tables[0].children()
    return points if all(point.kind == 'Point' and not point.arguments for point in points) else ()


def _xml_outline_arc_matches(point, arc):
    value = _xml_key(point, 'Arc')
    return (point.child('Arc') is None or type(value) is bool) and arc == (value is True)


def pcb_xml_board_outline_display(before, after, *, saved_wire, source_wire=None):
    """Verify the forward unit conversion of the entire ordered board outline."""
    raw = _xml_board_outline_points(saved_wire)
    display = saved_wire.metadata.get('units')
    if not raw or display not in UNIT_NAMES or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}, {}
    units = LengthUnits(display)
    previous, saved = (doc.select('/Board/Points/pt') for doc in (before, after))
    if len(previous) != len(raw) or len(saved) != len(raw) or len({_xy(p) for p in previous}) != len({_xy(p) for p in saved}):
        return {}, {}

    if source_wire is not None:
        earlier = _xml_board_outline_points(source_wire)
        source_display = source_wire.metadata.get('units')
        if source_display not in UNIT_NAMES or len(earlier) != len(raw):
            return {}, {}
        source_units = LengthUnits(source_display)
    else:
        earlier = (None,) * len(raw)

    modeled, serialized = {}, {}
    for a, b, first, last in zip(previous, saved, earlier, raw, strict=True):
        if a['Arc'] != b['Arc'] or not _xml_outline_arc_matches(last, b['Arc']):
            return {}, {}
        if first is not None and (not _xml_outline_arc_matches(first, a['Arc'])
                or _xml_contents(first, ('X', 'Y', 'Arc')) != _xml_contents(last, ('X', 'Y', 'Arc'))):
            return {}, {}
        for axis, sign in (('X', 1), ('Y', -1)):
            written = _wire_number(last, axis)
            expected = units.from_shared(sign*a[axis])
            if (written is None or float(written.values[0]) != expected or b[axis] != sign*units.to_shared(expected)
                    or units.from_shared(sign*b[axis]) != expected):
                return {}, {}
            if a[axis] != b[axis]:
                modeled[b.path+'/'+axis] = _BOARD_OUTLINE_UNITS
            if first is not None:
                original = _wire_number(first, axis)
                if original is None or sign*source_units.to_shared(float(original.values[0])) != a[axis]:
                    return {}, {}
                if original.values != written.values:
                    serialized[written.path+'/@0'] = _BOARD_OUTLINE_UNITS
    return modeled, serialized


def _footprint_xml_places(profile, units):
    places = _MM_DRAWING_XML_PLACES.get(profile)
    if places is not None and units == 'mil':
        return 4
    return places if units == 'mm' else None


def _placed_drawing_wire_matches(old, new, wire, units, signs):
    kind = old['Type']
    drawing_type = _PCB_FOOTPRINT_XML_DRAWING_TYPES.get(kind)
    if (drawing_type is None or _xml_key(wire, 'Type') != drawing_type
            or _shape_identity(old) != _shape_identity(new)
            or any(_xml_key(wire, field) not in (None, -1) for field in ('PadId', 'Group'))):
        return False
    table = wire.child('Points')
    if table is None:
        return False
    original, reopened = (shape.select('Points_New/pt') for shape in (old, new))
    vertices = table.children()
    if not vertices or not len(original) == len(reopened) == len(vertices):
        return False
    if (not same_drawing_vertex_topology(kind, [_xy(row) for row in original], [_xy(row) for row in reopened])
            or (kind == 9 or kind == 6 and len(vertices) == 3)
            and not preserves_polygon_winding(old, new, 'Points_New/pt')):
        return False
    return all(
        {(ref.source.path, ref.name) for ref in first.incoming()}
        == {(ref.source.path, ref.name) for ref in last.incoming()}
        for first, last in zip((old, *original), (new, *reopened), strict=True)
    ) and all(
        _exact_xml_length(_wire_number(vertex, axis), first[axis], last[axis], units, sign)
        for first, last, vertex in zip(original, reopened, vertices, strict=True)
        for axis, sign in zip('XY', signs, strict=True)
    )


def _xy(row):
    return row['X'], row['Y']


def _printed_xy(row, units, signs):
    tokens = tuple(_wire_number(row, axis) for axis in 'XY')
    if any(token is None for token in tokens):
        return None
    return tuple(sign*units.to_shared(float(token.values[0])) for token, sign in zip(tokens, signs, strict=True))


def _placed_world_positions(first, last, template, placed, units, signs):
    """Bind the footprint origin through the written and reopened placement frames."""
    origin = template.child('Origin')
    printed_position = _printed_xy(placed, units, (1, -1))
    printed_origin = _printed_xy(origin, units, signs) if origin is not None else None
    if printed_position is None or printed_origin is None:
        return None
    first_origin, last_origin = (tuple(row.one('Pattern')['Origin'+axis] for axis in 'XY') for row in (first, last))
    angle = first['Angle']
    rotation = _pcb_rotation(angle)
    original, reopened = _xy(first), _xy(last)
    # XML import can recenter the template. The wire vertices are checked
    # relative to its printed origin, while the models use board coordinates.
    if (_same_pcb_world_anchor(original, reopened, first_origin, last_origin, rotation)
            and _same_pcb_world_anchor(printed_position, reopened, (0., 0.), (0., 0.), rotation)):
        return original, reopened, printed_origin, last_origin, rotation
    return None


def _placed_drawing_vertices_match(old, new, wire, world, units, signs):
    points = wire.child('Points')
    if points is None:
        return False
    first, last = (row.select('Points_New/pt') for row in (old, new))
    vertices = points.children()
    if not vertices or not len(first) == len(last) == len(vertices):
        return False
    source, reopened, written_origin, saved_origin, rotation = world
    for a, b, point in zip(first, last, vertices, strict=True):
        literal = _printed_xy(point, units, signs)
        if (literal is None or not _same_pcb_world_anchor(source, reopened, _xy(a), _xy(b), rotation)
                or not all(_same_relative_position(*axis) for axis in zip(literal, written_origin, _xy(b), saved_origin, strict=True))):
            return False
    return True


def _placed_geometric_font_matches(old, new, wire, world, units, signs):
    kind = _PCB_FOOTPRINT_XML_DRAWING_TYPES.get(old['Type'])
    if (kind is None or kind != _xml_key(wire, 'Type')
            or _shape_identity(old, _PLACED_XML_DRAWING_FIELDS) != _shape_identity(new, _PLACED_XML_DRAWING_FIELDS)
            or old['TextShow'] != 0 or new['TextShow'] != 0
            or old.get('MarkingGenerated', False) or new.get('MarkingGenerated', False)
            or any(_xml_key(wire, field) not in (None, -1) for field in ('PadId', 'Group'))
            or any(wire.children(field) for field in _XML_DRAWING_TEXT_FIELDS)
            or any(line['Text'] for line in old.select('TextLine/pt')) or new.select('TextLine/pt')
            or any(new.get(field) != value for field, value in _GEOMETRIC_FONT_DEFAULTS.items())):
        return False
    stroke = old['Width']
    token = _wire_number(wire, 'LineWidth')
    if stroke == -1.:
        if wire.children('LineWidth') or new['Width'] != -1.:
            return False
    else:
        printed = float(token.values[0]) if token is not None else None
        if printed != units.from_shared(stroke) or new['Width'] != units.to_shared(printed):
            return False
    return _placed_drawing_vertices_match(old, new, wire, world, units, signs)


def _placed_literal_text_matches(old, new, wire, world, units, signs):
    if (new['Type'] != 7 or old['TextShow'] != 0 or new['TextShow'] != 0
            or _xml_key(wire, 'Type') != 'Text' or _xml_key(wire, 'TextShow') != 'Any Text'
            or old.get('UserField') is not None or new.get('UserField') is not None
            or _shape_identity(old, _PLACED_XML_DRAWING_FIELDS) != _shape_identity(new, _PLACED_XML_DRAWING_FIELDS)
            or any(_xml_key(wire, field) not in (None, -1) for field in ('PadId', 'Group'))):
        return False
    lines = wire.child('Lines')
    if lines is None or lines.arguments or any(line.kind != 'Item' or line.children() for line in lines.children()):
        return False
    before, after = (tuple((line['Text'],) for line in row.select('TextLine/pt')) for row in (old, new))
    return (bool(before) and before == after == tuple(line.values or ('',) for line in lines.children())
            and _placed_drawing_vertices_match(old, new, wire, world, units, signs))


def _placed_explicit_drawing_matches(old, new, wire, world, units, signs):
    if (old.path != new.path or old.get('MarkingGenerated') is not False or new.has('MarkingGenerated')
            or wire.child('MarkingGenerated') is not None or wire.child('Marking_Generated') is not None
            or {(ref.source.path, ref.name) for ref in old.incoming()} != {(ref.source.path, ref.name) for ref in new.incoming()}):
        return False
    if old['Type'] == 7:
        return _placed_literal_text_matches(old, new, wire, world, units, signs)
    return _placed_geometric_font_matches(old, new, wire, world, units, signs)


def _pcb_xml_caption_compaction(before, after, left, right, candidates, verified):
    """Align verified survivors and keep changes to their reference targets visible."""
    eligible = {table: (original, retained, removed) for table, (original, retained, removed) in candidates.items()
                if all(verified.get(row.path) in (OMITTED, EMPTY_GENERATED_MARKING) and can_compact_caption(row) for row in removed)}
    if not eligible:
        return {}, {}, {}

    projected = before.clone()
    for row in [projected.one(row.path) for _, _, removed in eligible.values() for row in removed]:
        row.erase()
    omitted = model_changes(before, projected)
    aligned = model_changes(projected, after)
    aligned_left, aligned_right = aligned
    # All selected geometry has passed the written-vertex and ordered-world checks.
    shape_paths = {saved.path for _, retained, _ in eligible.values() for _, saved in retained}
    geometry = {}
    for path in aligned_left.keys() | aligned_right.keys():
        if (match := _PLACED_INITIAL_FIELD.fullmatch(path)) is not None and match['shape'] in shape_paths:
            if _POINT.fullmatch(path):
                geometry[path] = PCB_XML_PLACED_DRAWING_VERTEX_UNITS
            elif aligned_left.get(path) == _PCB_DISABLED and path not in aligned_right:
                geometry[path] = _PLACED_FONT_DEFAULTS
        elif (match := _PLACED_FONT_FIELD.fullmatch(path)) is not None and path.rsplit('/', 1)[0] in shape_paths:
            geometry[path] = _PLACED_FONT_DEFAULTS

    rules, exposed = compare_omitted_members(left, right, omitted, aligned, geometry,
                                             omission_rule=_CAPTION_COMPACTION, compound_rule=_CAPTION_COMPACTION)
    original_paths = {}
    for table, (original, retained, _) in eligible.items():
        order_path = table + '/@order'
        exposed[order_path] = ('order', '', tuple(row.path for row in original)), ('order', '', tuple(row.path for row, _ in retained))
        rules[order_path] = _CAPTION_COMPACTION
        slots = {saved.path: prior.path for prior, saved in retained if prior.path != saved.path}
        for path, (old, _) in exposed.items():
            if (prior := remap_sibling_path(path, slots, table)) != path:
                original_paths[path] = prior
            if old and old[0] == 'reference' and (target := remap_sibling_path(old[2], slots, table)) != old[2]:
                original_paths[path, old[2]] = target
    return rules, exposed, original_paths


def pcb_xml_placed_drawing_projection(before, after, left, right, *, load_wire, font_layout=None, version=None):
    """Verify geometric drawing projections and reconstructable PCB markings."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}, {}, {}
    display = after.root.get('Units')
    if display not in UNIT_NAMES:
        return {}, {}, {}
    units = LengthUnits(display)
    candidates = defaultdict(lambda: defaultdict(list))
    for path in left.keys() & right.keys():
        if ((match := _POINT.fullmatch(path)) is not None and left[path][:2] == right[path][:2] == _LENGTH
                and units.to_shared(units.from_shared(left[path][2])) == right[path][2]):
            candidates[match['placement']][int(match['draw']) - 1].append(path)
    options = defaultdict(lambda: defaultdict(dict))
    for path in right:
        if (path.rpartition('/')[2] in _GEOMETRIC_FONT_DEFAULTS and left.get(path) != right[path]
                and (match := _PLACED_FONT_FIELD.fullmatch(path)) is not None):
            options[match['placement']][int(match['draw']) - 1][path] = _PLACED_FONT_DEFAULTS
    explicit = defaultdict(dict)
    for path in left.keys() - right.keys():
        if left[path] == _PCB_DISABLED and (match := _PLACED_MANUAL_FIELD.fullmatch(path)):
            explicit[match['placement']][int(match['draw']) - 1] = path
        elif (left[path] == _PCB_UNASSIGNED and path.endswith('/ShieldGroup')
              and (match := re.fullmatch(_PLACED_DRAWING, path.removesuffix('/ShieldGroup'))) is not None):
            options[match['placement']][int(match['draw']) - 1][path] = PCB_XML_UNASSIGNED_DRAWING_SHIELD
    omissions = omitted_pcb_marking_paths(left, right)
    if not (candidates or options or explicit or omissions):
        return {}, {}, {}
    tree = load_wire()
    libraries = tree.select('/Source/Library/Library')
    if (tree.metadata.get('units') != display or len(libraries) != 1
            or _xml_key(libraries[0], 'Units') != display
            or _xml_key(libraries[0], 'Version') != tree.metadata.get('source_version')):
        return {}, {}, {}
    templates = _xml_unique_keys(tree, '/Source/Library/Library/Patterns/Pattern', 'PatternStyle')
    fields = ('RefDes', 'HiddenId', 'Angle')
    side_flags = ('BottomSide', 'Flipped', 'HorizontalFlip')
    rules, omitted_placements, compactions = {}, {}, {}
    for owner in candidates.keys() | options.keys() | explicit.keys() | omissions:
        old, new, rows = before.select(owner), after.select(owner), tree.select('/Source[1]'+owner)
        if not len(old) == len(new) == len(rows) == 1:
            continue
        a, b, placed = old[0], new[0], rows[0]
        if (not a['RefDes'] or a['RefDes'] != placed.scalar('RefDes')
                or any(a.get(field) != b.get(field) for field in fields)
                or any(a.get(field, False) != b.get(field, False) for field in side_flags)
                or a.get('BottomSide', False) != (_xml_key(placed, 'Side') == 'Bottom')
                or a['Angle'] != _printed_pose_angle(placed)):
            continue
        template = templates.get(_xml_key(placed, 'PatternStyle'))
        if template is None or (origin := template.child('Origin')) is None:
            continue
        source, saved = (placement.one('Pattern') for placement in (a, b))
        if source['Type'] != saved['Type']:
            continue
        signs = (-1 if a.get('BottomSide', False) else 1, -1)
        original, reopened, written = (row.select('Shapes/Shape') for row in (source, saved, template))
        if len(reopened) != len(written):
            continue
        kept = original
        if len(original) != len(reopened):
            kept = [row for row in original if not (row['Type'] == 7 and row.get('MarkingGenerated', False))]
        if ((owner in options or owner in explicit or owner in omissions)
                and (world := _placed_world_positions(a, b, template, placed, units, signs)) is not None):
            if len(kept) == len(reopened):
                for index, option_rules in options.get(owner, {}).items():
                    # The model comparison still uses positional paths. A surviving
                    # drawing that changes position needs its own alignment proof.
                    if (0 <= index < len(kept) and kept[index].path == reopened[index].path
                            and _placed_geometric_font_matches(
                                kept[index], reopened[index], written[index], world, units, signs)):
                        for path, rule in option_rules.items():
                            if (rule != PCB_XML_UNASSIGNED_DRAWING_SHIELD
                                    or not written[index].children('ShieldGroup')):
                                rules[path] = rule
                if (owner in explicit and _xml_key(placed, 'Id') == a.ordinal
                        and a['HiddenId'] == placed.scalar('UpdateId', -1)
                        and source['Name'] == saved['Name'] == (template.scalar('Name', '') or '')):
                    keys = tuple(_xml_key(row, 'Id') for row in written)
                    if len(set(keys)) == len(keys) and all(type(key) is int and key >= 0 for key in keys):
                        for index, path in explicit[owner].items():
                            if 0 <= index < len(kept) and _placed_explicit_drawing_matches(
                                    kept[index], reopened[index], written[index], world, units, signs):
                                rules[path] = _PLACED_MANUAL_DRAWING
                if owner in omissions and len(kept) < len(original) and all(
                        _label_key(x) == _label_key(y) for x, y in zip(kept, reopened, strict=True)):
                    old_origin = source['OriginX'], source['OriginY']
                    new_origin = saved['OriginX'], saved['OriginY']
                    removed = [row for row in original if row['Type'] == 7 and row.get('MarkingGenerated', False)]
                    original_groups = defaultdict(set)
                    if (not source.select('Pattern_Groups/pt') and template.child('Groups') is None
                            and any(row['Group'] >= 0 for row in removed)):
                        member_paths = ('Pads/Pad', 'Shapes/Shape', 'Holes/Hole', 'Dimensions/Dimension')
                        if all(row.get('Group', -1) == -1 for path in member_paths for row in saved.select(path)):
                            for path in member_paths:
                                for row in source.select(path):
                                    if (group := row.get('Group', -1)) >= 0:
                                        original_groups[group].add(row.path)
                    omitted_placements[owner] = old_origin, new_origin, original, removed, original_groups
                    retained = list(zip(kept, reopened, strict=True))
                    if (any(first.path != last.path for first, last in retained)
                            and all(_placed_geometric_font_matches(first, last, wire, world, units, signs)
                                    for (first, last), wire in zip(retained, written, strict=True))):
                        compactions[original[0].parent.path] = original, retained, removed

        if (owner in candidates and len(kept) == len(reopened)
                and source['Name'] == saved['Name'] == template.scalar('Name')
                and all(_exact_xml_length(_wire_number(placed, axis), a[axis], b[axis], units, sign)
                        for axis, sign in (('X', 1), ('Y', -1)))
                and all(_exact_xml_length(_wire_number(origin, axis), source['Origin'+axis], saved['Origin'+axis], units, sign)
                        for axis, sign in zip('XY', signs, strict=True))):
            for index, paths in candidates[owner].items():
                # Shifted rows are compared by caption compaction. These facts
                # still address the same drawing slot in the two models.
                if (0 <= index < len(kept) and kept[index].path == reopened[index].path
                        and _placed_drawing_wire_matches(kept[index], reopened[index], written[index], units, signs)):
                    rules.update(dict.fromkeys(paths, PCB_XML_PLACED_DRAWING_VERTEX_UNITS))
    verified = pcb_xml_reconstructed_markings(after, omitted_placements, font_layout, version=version)
    rules.update(pcb_xml_reconstructed_marking_facts(left, right, verified))
    compacted, exposed, original_paths = _pcb_xml_caption_compaction(before, after, left, right, compactions, verified)
    # The compacted comparison compares each surviving row with its own
    # fields. Prefer its classification when a raw slot holds different rows.
    rules.update(compacted)
    return rules, exposed, original_paths


def _verified_printed_axes(before, after, owner, units, left, right, input_delta, axes, *, places=4, prefix=''):
    source, output = input_delta
    measures = []
    for axis, sign in axes:
        a, b = (_wire_number(row, axis) for row in (before, after))
        if a is None or b is None or (a.values != b.values and not _xml_measured_rounding(a, b, places, include_zero=True)):
            return None
        path = f'{owner}/{prefix}{axis}'
        printed, written = ((*_LENGTH, units.to_shared(sign*float(node.values[0]))) for node in (a, b))
        authored = source.get(path, None if path in output else written)
        reopened = left.get(path, None if path in right else written), right.get(path, None if path in left else written)
        if (authored is None or authored[:2] != _LENGTH or units.from_shared(sign*authored[2]) != float(b.values[0])
                or reopened != (printed, written)):
            return None
        if a.values != b.values:
            measures.append((path, b.path+'/@0', printed != written))
    return measures


def _verified_ordered_vertices(before, after, table, units, left, right, input_delta, *, minimum, places=4):
    points = tuple(row.child('Points') for row in (before, after))
    if any(row is None for row in points):
        return None
    old, new = (row.children() for row in points)
    if len(old) != len(new) or len(old) < minimum:
        return None
    measures = []
    for index, (first, last) in enumerate(zip(old, new, strict=True), 1):
        if _xml_contents(first, omit=('X', 'Y')) != _xml_contents(last, omit=('X', 'Y')):
            return None
        vertex = _verified_printed_axes(first, last, f'{table}/pt[{index}]', units, left, right, input_delta,
                                        (('X', 1), ('Y', -1)), places=places)
        if vertex is None:
            return None
        measures.extend(vertex)
    return measures


def _same_xml_symbol_origin(first, last):
    a, b = (part.child('Origin') for part in (first, last))
    if a is None or b is None:
        return a is b
    return _xml_contents(a) == _xml_contents(b)


def reference_pcb_xml_cached_symbol_drawings(before, after, left, right, input_delta):
    """Compare a matched symbol's stored drawing vertices and stroke width."""
    profile, display = _same_pcb_xml_placement_units(before, after)
    places = _MM_DRAWING_XML_PLACES.get(profile) if display == 'mm' else None
    strokes = profile == '4.3.0.5' and display in ('mm', 'mil')
    if places is None and not strokes:
        return {}, {}
    units = LengthUnits(display)
    modeled, serialized = {}, {}
    for (part, slot, definition), drawings in _cached_drawing_candidates(left, right, strokes=strokes).items():
        scope = f'/Source/Library/Components/Component[{slot}]/Part[{definition}]'
        parts = tuple(tree.select(scope) for tree in (before, after))
        if any(len(rows) != 1 for rows in parts):
            continue
        first, last = (rows[0] for rows in parts)
        # An empty PartName can be omitted. Its raw declaration is compared separately.
        if (first.scalar('Name') != last.scalar('Name')
                or (first.scalar('PartName') or '') != (last.scalar('PartName') or '')
                or any(_xml_key(first, field) != _xml_key(last, field) for field in ('PartType', 'Type', 'RefDes'))
                or not _pcb_owner_unchanged(left, right, input_delta, part, _CACHED_PART_IDENTITY)):
            continue
        origin = (places is not None and _same_xml_symbol_origin(first, last)
                  and _pcb_owner_unchanged(left, right, input_delta, part, ('Origin_X', 'Origin_Y')))
        old, new = (row.select('Shapes/Shape') for row in (first, last))
        if len(old) != len(new):
            continue
        for index in drawings:
            if not 1 <= index <= len(new):
                continue
            a, b = old[index-1], new[index-1]
            drawing = f'{part}/Shapes[1]/Shape[{index}]'
            if (_xml_key(a, 'Type') not in _BOARD_XML_KINDS
                    or bool(_xml_key(a, 'Locked')) != bool(_xml_key(b, 'Locked'))
                    or _xml_contents(a, omit=('LineWidth', 'Locked'), omit_elements=('Points',))
                    != _xml_contents(b, omit=('LineWidth', 'Locked'), omit_elements=('Points',))
                    or not _pcb_owner_unchanged(left, right, input_delta, drawing, ('@record', 'Type', 'Locked', 'Group'))):
                continue
            vertices = _verified_ordered_vertices(a, b, drawing+'/Points_New[1]', units, left, right,
                                                   input_delta, minimum=2, places=places or 4)
            if vertices is None:
                continue
            if origin:
                for path, wire, changed in vertices:
                    if changed:
                        modeled[path] = _CACHED_XML_RULE
                    if a.path == b.path:
                        serialized[wire] = _CACHED_XML_RULE
            if strokes:
                path = drawing+'/PenWidth'
                first_width, last_width = (_xml_attribute(row, 'LineWidth') for row in (a, b))
                if _pcb_xml_printed_positive_length(first_width, last_width, units, path, left, right, input_delta) is not None:
                    modeled[path] = _CACHED_STROKE_RULE
                    if a.path == b.path:
                        serialized[last_width.path+'/@0'] = _CACHED_STROKE_RULE
    return modeled, serialized


def reference_pcb_xml_cached_footprint_vertices(before, after, left, right, input_delta):
    """Follow a cached part's selected footprint and verify its printed frame."""
    profile, display = _same_pcb_xml_placement_units(before, after)
    places = _footprint_xml_places(profile, display)
    candidates = _cached_footprint_candidates(left, right) if places is not None else {}
    if not candidates:
        return {}, {}
    patterns = tuple(_pcb_xml_patterns(tree)[0] for tree in (before, after))
    units = LengthUnits(display)
    modeled, serialized = {}, {}
    for (owner, slot, definition), drawings in candidates.items():
        first, last = (table.get((slot, definition)) for table in patterns)
        if (first is None or last is None or first.scalar('Name') != last.scalar('Name')
                or _xml_key(first, 'Type') != _xml_key(last, 'Type')
                or not _pcb_owner_unchanged(left, right, input_delta, owner, _CACHED_FOOTPRINT_IDENTITY)
                or not _pcb_owner_unchanged(left, right, input_delta, owner.rsplit('/', 1)[0]+'/Part[1]', _CACHED_PART_IDENTITY)):
            continue
        a, b = (pattern.child('Origin') for pattern in (first, last))
        if a is None or b is None or _verified_printed_axes(a, b, owner, units, left, right, input_delta,
                (('X', 1), ('Y', -1)), places=places, prefix='Origin') is None:
            continue
        old, new = (pattern.select('Shapes/Shape') for pattern in (first, last))
        if len(old) != len(new):
            continue
        for index in drawings:
            if not 1 <= index <= len(new):
                continue
            previous, written = old[index-1], new[index-1]
            drawing = f'{owner}/Shapes[1]/Shape[{index}]'
            if (_xml_key(previous, 'Type') not in _BOARD_XML_KINDS
                    or bool(_xml_key(previous, 'Locked')) != bool(_xml_key(written, 'Locked'))
                    or _xml_contents(previous, omit=('LineWidth', 'Locked'), omit_elements=('Points',))
                    != _xml_contents(written, omit=('LineWidth', 'Locked'), omit_elements=('Points',))
                    or not _pcb_owner_unchanged(left, right, input_delta, drawing, _PLACED_ASC_IDENTITY)):
                continue
            vertices = _verified_ordered_vertices(previous, written, drawing+'/Points_New[1]', units,
                                                   left, right, input_delta, minimum=2, places=places)
            for path, wire, changed in vertices or ():
                if changed:
                    modeled[path] = _CACHED_FOOTPRINT_XML
                if previous.path == written.path:
                    serialized[wire] = _CACHED_FOOTPRINT_XML
    return modeled, serialized


def reference_pcb_xml_teardrop_geometry(before, after, left, right, input_delta):
    if not any(path.startswith('/Board[1]/Nets[1]/') and '/Teardrops[1]/' in path for path in left):
        return {}, {}
    profile, display = _same_pcb_xml_placement_units(before, after)
    if profile != '4.3.0.5' or display not in ('mm', 'mil'):
        return {}, {}
    changed_targets = _pcb_changed_teardrop_targets(left, right) | _pcb_changed_teardrop_targets(*input_delta)
    units = LengthUnits(display)
    modeled, serialized = {}, {}
    for first, last in _paired_rows(before, after, '/Source/Board/Nets/Net'):
        net = last.path.removeprefix('/Source[1]')
        if first.scalar('Name') != last.scalar('Name') or not _pcb_owner_unchanged(
                left, right, input_delta, net, ('@record', 'Name', 'Number')):
            continue
        for a, b in _paired_rows(first, last, 'Teardrops/Teardrop'):
            owner = b.path.removeprefix('/Source[1]')
            if (owner in changed_targets or not _pcb_owner_unchanged(left, right, input_delta, owner, ('@record', 'Layer'))
                    or _xml_contents(a, omit=('DrawX', 'DrawY'), omit_elements=('Points',))
                    != _xml_contents(b, omit=('DrawX', 'DrawY'), omit_elements=('Points',))):
                continue
            anchor = _verified_printed_axes(a, b, owner, units, left, right, input_delta, (('DrawX', 1), ('DrawY', -1)))
            points = _verified_ordered_vertices(a, b, owner+'/Points[1]', units, left, right, input_delta, minimum=3)
            if anchor is None or points is None:
                continue
            for path, raw, changed in (*anchor, *points):
                if changed:
                    modeled[path] = _TEARDROP_RULE
                serialized[raw] = _TEARDROP_RULE
    return modeled, serialized


def _shape_identity(record, fields=_IDENTITY):
    values = (record.get(name) for name in fields[1:])
    return tuple(getattr(value, 'path', value) for value in values)


def _same_position(vertex, origin, coordinate, modeled_origin, sign, units):
    return _same_relative_position(sign*units.to_shared(vertex.values[0]), sign*units.to_shared(origin.values[0]),
                                   coordinate, modeled_origin)


def _same_xml_print(first, last, places):
    return (first is not None and last is not None
            and (first.values == last.values or _xml_measured_rounding(first, last, places, include_zero=True)))


def _printed_pose_angle(row):
    if not row.children('Angle'):
        return 0.
    value = _wire_number(row, 'Angle')
    return None if value is None else float(value.values[0])


def _repeated_placed_drawings(wire_pair, templates, documents, units, *, projected_frame):
    first, last = wire_pair
    owner = last.path.removeprefix('/Source[1]')
    rows = [doc.select(owner) for doc in documents]
    if any(len(matches) != 1 for matches in rows):
        return None
    placements = [matches[0] for matches in rows]
    part = placements[0]
    side = part['BottomSide']
    if (not part['RefDes'] or any(wire.scalar('RefDes') != part['RefDes'] for wire in wire_pair)
            or any(_placement_identity(row) != _placement_identity(part) for row in placements)
            or any(row[field] != part[field] for row in placements for field in ('Angle', 'BottomSide'))
            or any(row.get(field) != part.get(field) for row in placements for field in ('Flipped', 'HorizontalFlip'))):
        return None
    signs = (-1 if side else 1, -1)
    for wire, placement in zip((first, last), placements[:2], strict=True):
        pivot = _printed_xy(wire, units, (1, -1))
        if (pivot is None or _printed_pose_angle(wire) != placement['Angle']
                or (_xml_key(wire, 'Side') == 'Bottom') != side
                or not all(_same_relative_position(a, 0., b, 0.) for a, b in zip(pivot, _xy(placement), strict=True))):
            return None
    patterns = [row.one('Pattern') for row in placements]
    if (any(pattern['Name'] != patterns[0]['Name'] or pattern['Type'] != patterns[0]['Type'] for pattern in patterns)
            or any(template.scalar('Name') != patterns[0]['Name'] for template in templates)):
        return None
    origins = tuple(tuple(pattern['Origin'+axis] for axis in 'XY') for pattern in patterns)
    frame_fields = {row.path+'/'+field for rows, fields in ((placements, ('X', 'Y')), (patterns, ('OriginX', 'OriginY')))
                    for row in rows[1:] for field in fields
                    if not _same_relative_position(rows[0][field], 0., row[field], 0.)}
    if frame_fields and not projected_frame:
        return None
    drawings = [tuple(row for row in pattern.select('Shapes/Shape')
                      if row['Type'] > 0 and not (row['Type'] == 7 and row.get('MarkingGenerated', False)))
                for pattern in patterns]
    return drawings, signs, origins, frame_fields


def _repeated_drawing_coordinates(raw_points, written_origins, drawing_pair, signs, origins, units, proved):
    source, binary, *reopened = drawing_pair
    if (source['Type'] not in _PCB_FOOTPRINT_GEOMETRIC_DRAWINGS
            or any(row.path != source.path or _shape_identity(row) != _shape_identity(source) for row in drawing_pair)):
        return None
    points = [row.select('Points_New/pt') for row in drawing_pair]
    if len(set(map(len, (*points, *raw_points)))) != 1 or len(points[0]) < 2:
        return None
    old, saved = points[:2]
    if (len(set(map(_xy, old))) != len(set(map(_xy, saved)))
            or (source['Type'] == 9 and not preserves_polygon_winding(source, binary, 'Points_New/pt'))):
        return None
    if reopened and tuple(map(_xy, saved)) != tuple(map(_xy, points[2])):
        return None
    if source['Type'] in (2, 3, 4, 5) and any(len(set(a)) != len(set(b)) for a, b in
                                               zip(zip(*map(_xy, old)), zip(*map(_xy, saved)), strict=True)):
        return None
    members = [(row, *vertices) for row, vertices in zip(drawing_pair, points, strict=True)]
    for first, *matching in zip(*members, strict=True):
        users = {(use.source.path, use.name) for use in first.incoming()}
        if any({(use.source.path, use.name) for use in row.incoming()} != users for row in matching):
            return None

    model, wire = set(), {}
    for a, b, first, last in zip(*raw_points, old, saved, strict=True):
        for i, axis in enumerate('XY'):
            previous, written = (_wire_number(node, axis) for node in (a, b))
            if previous is None or written is None or first.path != last.path:
                return None
            if not all(_same_position(point, origin[i], row[axis], frame[i], signs[i], units)
                       for point, origin, row, frame in zip((previous, written), written_origins, (first, last),
                                                            origins[:2], strict=True)):
                return None
            if first[axis] != last[axis]:
                path = last.path+'/'+axis
                if proved is not None and path not in proved:
                    return None
                model.add(path)
                if previous.values != written.values:
                    wire[written.path+'/@0'] = path
    return model, wire


def pcb_xml_saved_drawing_vertices(before, after, baseline, saved, proved, *, reopened=None, projected_frame=False):
    """Bind DIP vertex projections to the selected templates in both XML saves."""
    _, display = _same_pcb_xml_placement_units(before, after)
    if display not in UNIT_NAMES or not proved:
        return {}, {}
    units = LengthUnits(display)
    documents = (baseline, saved) if reopened is None else (baseline, saved, reopened)
    owners = {_POINT.fullmatch(path)['placement'] for path in proved}
    modeled, serialized = {}, {}
    for first, last, pairs in _pcb_xml_placed_pattern_pairs(before, after):
        pairs = tuple(pairs)
        if not any(row.path.removeprefix('/Source[1]') in owners for _, row in pairs):
            continue
        templates = first, last
        origin_rows = [template.child('Origin') for template in templates]
        if any(row is None for row in origin_rows):
            continue
        written_origins = [tuple(_wire_number(row, axis) for axis in 'XY') for row in origin_rows]
        if any(node is None for row in written_origins for node in row):
            continue
        bindings = [_repeated_placed_drawings(pair, templates, documents, units, projected_frame=projected_frame)
                    for pair in pairs]
        if any(binding is None for binding in bindings):
            continue
        shapes = [template.select('Shapes/Shape') for template in templates]
        if len(set(map(len, (*shapes, *(table for tables, _, _, _ in bindings for table in tables))))) != 1:
            continue
        for index, (old, new) in enumerate(zip(*shapes, strict=True)):
            if (_xml_key(old, 'Type') not in _PCB_FOOTPRINT_XML_DRAWING_TYPES.values()
                    or _xml_contents(old, omit_elements=('Points',)) != _xml_contents(new, omit_elements=('Points',))):
                continue
            tables = [row.child('Points') for row in (old, new)]
            if any(table is None for table in tables):
                continue
            points = [table.children() for table in tables]
            if len(points[0]) != len(points[1]) or any(
                    _xml_contents(a, omit=('X', 'Y')) != _xml_contents(b, omit=('X', 'Y')) for a, b in zip(*points, strict=True)):
                continue
            results = [_repeated_drawing_coordinates(points, written_origins, [table[index] for table in drawings],
                                                     signs, origins, units, None if projected_frame else proved)
                       for drawings, signs, origins, _ in bindings]
            if any(result is None for result in results):
                continue
            if not projected_frame:
                for model, _ in results:
                    modeled.update(dict.fromkeys(model, _REPEATED_DIP_DRAWING_GRID))
            wire_paths = [wire for _, wire in results]
            for field in wire_paths[0]:
                if all(field in paths for paths in wire_paths[1:]):
                    # The recentered coordinates depend on the complete shape and
                    # placement frame. The caller verifies those facts on both legs.
                    dependencies = (frame | (model if projected_frame else {wire[field]})
                                    for (_, _, _, frame), (model, wire) in zip(bindings, results, strict=True))
                    serialized[field] = frozenset().union(*dependencies)
    return modeled, serialized


def _placed_xml_frame(first, last, source, saved, origins, places, left, right):
    angle = source['Angle']
    if not angle == saved['Angle'] == _printed_pose_angle(last):
        return False
    canonical = _printed_pose_angle(first)
    path = saved.path+'/Angle'
    radians = ('number', 'radians')
    if canonical != angle and (not _same_xml_print(_wire_number(first, 'Angle'), _wire_number(last, 'Angle'), places)
                               or (left.get(path), right.get(path)) != ((*radians, canonical), (*radians, angle))):
        return False
    # Board anchors and footprint origins are separate fields. Reopening XML
    # can center the footprint, so its vertex proof uses the reopened origin.
    anchors = tuple([_wire_number(row, axis) for axis in 'XY'] for row in (first, last))
    return all(_same_xml_print(a, b, places) for a, b in (*zip(*anchors, strict=True), *zip(*origins, strict=True)))


def pcb_xml_reference_drawing_anchors(reference, left, right):
    """Keep the needed reference vertices and attachment checks after releasing the model."""
    candidates = {path.split('/Points_New[1]/', 1)[0].removesuffix('/Width') for path in left if path in right
                  and (_POINT.fullmatch(path) or _PLACED_DRAWING_WIDTH.fullmatch(path))}
    anchors = {}
    for path in candidates:
        rows = reference.select(path)
        if len(rows) == 1 and rows[0]['Type'] in (2, 3, 4, 5, 6):
            drawing = rows[0]
            anchors[path] = (tuple(map(_xy, drawing.select('Points_New/pt'))),
                             not any(row.incoming() for row in drawing.walk(include_self=True)))
    return anchors


def _reversed_box_axes(old, new, drawings, reference_points):
    """Find independently ordered bounds of the same unreferenced box."""
    if any(len(points) != 2 for points in (old, new)):
        return set()
    reversed_axes = set()
    for axis in 'XY':
        earlier, written = (tuple(_wire_number(row, axis) for row in points) for points in (old, new))
        if any(token is None for token in (*earlier, *written)):
            return set()
        a, b = (tuple(token.values[0] for token in pair) for pair in (earlier, written))
        if a[0] == a[1] or b[0] == b[1]:
            return set()
        if (a[0] < a[1]) != (b[0] < b[1]):
            reversed_axes.add(axis)
    if not reversed_axes or any(len(point.items) != 2 for point in (*old, *new)):
        return set()
    for points in (reference_points, *(tuple(map(_xy, row.select('Points_New/pt'))) for row in drawings)):
        if len(points) != 2 or any(a == b for a, b in zip(*points, strict=True)):
            return set()
    if any(row.incoming() for drawing in drawings for row in drawing.walk(include_self=True)):
        return set()
    return reversed_axes


def _drawing_coordinates(old, new, source, saved, frames, origins, signs, units, places, left, right, *, anchors):
    points = [node.child('Points') for node in (old, new)]
    if any(table is None for table in points):
        return None
    old_points, new_points = [table.children() for table in points]
    first, last = (row.select('Points_New/pt') for row in (source, saved))
    if not len(old_points) == len(new_points) == len(first) == len(last) or len(old_points) < 2:
        return None
    kind = _xml_key(new, 'Type')
    reference_points, unreferenced = anchors.get(saved.path, ((), False))
    if kind == 'Arc':
        if not len(first) == len(reference_points) == 3:
            return None
        # Rounding must preserve the direction of the ordered three-point arc.
        directions = [_cross(*(tuple(Fraction(str(value)) for value in point) for point in points))
                      for points in (tuple(map(_xy, first)), reference_points, tuple(map(_xy, last)))]
        if not (min(directions) > 0 or max(directions) < 0):
            return None
    reverse = (_reversed_box_axes(old_points, new_points, (source, saved), reference_points)
               if kind in _BOARD_XML_BOXES and unreferenced else set())
    source_frame, saved_frame = frames
    origin_facts = {}
    for axis in 'XY':
        path = saved_frame.path+'/Origin'+axis
        current = saved_frame['Origin'+axis]
        previous = left.get(path, None if path in right else (*_LENGTH, current))
        if previous is None or previous[:2] != _LENGTH:
            return None
        origin_facts[axis] = source_frame['Origin'+axis], previous[2], current
    checked, serialized = {}, {}
    for index, (old_point, new_point, original, current) in enumerate(zip(old_points, new_points, first, last, strict=True)):
        if _xml_contents(old_point, omit=('X', 'Y')) != _xml_contents(new_point, omit=('X', 'Y')):
            return None
        for axis, old_origin, new_origin, sign in zip('XY', *origins, signs, strict=True):
            prior = 1 - index if axis in reverse else index
            a, b = (_wire_number(point, axis) for point in (old_points[prior], new_point))
            if not _same_xml_print(a, b, places):
                return None
            path = current.path+'/'+axis
            modeled = current[axis]
            reference_path = last[prior].path+'/'+axis
            previous = left.get(reference_path, None if reference_path in right else (*_LENGTH, last[prior][axis]))
            if previous is None or previous[:2] != _LENGTH:
                return None
            source_origin, reference_origin, saved_origin = origin_facts[axis]
            if not all(_same_position(vertex, origin, value, frame, sign, units)
                       for vertex, origin, value, frame in (
                           (b, new_origin, original[axis], source_origin),
                           (b, new_origin, modeled, saved_origin),
                           (a, old_origin, previous[2], reference_origin),
                       )):
                return None
            if path in left and right.get(path) == (*_LENGTH, modeled) and left[path] != right[path]:
                checked[path] = _BOX_CORNERS_RULE if axis in reverse else _RULE
            if axis not in reverse and a.values != b.values:
                # Reversed box corners have a model proof, but this syntax
                # comparison still reports the change in coordinate order.
                serialized[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = _RULE
    return checked, serialized


def reference_pcb_placed_xml_drawings(before, after, left, right, input_delta, *, original, actual, anchors,
                                      caption_owners=(), caption_frames=None):
    """Verify placed drawing vertices or box bounds in their respective frames."""
    profile, display = _same_pcb_xml_placement_units(before, after)
    places = _footprint_xml_places(profile, display)
    if places is None or not hasattr(original, 'select'):
        return {}, {}
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        match = _POINT.fullmatch(path) or _PLACED_DRAWING_WIDTH.fullmatch(path)
        if match is not None and left[path] != right[path]:
            candidates[match['placement']].add(int(match['draw']) - 1)
    if not candidates and not caption_owners:
        return {}, {}
    placements = [patterns[1] for patterns in map(_pcb_xml_patterns, (before, after))]
    units = LengthUnits(display)
    rules, serialized = {}, {}
    for owner in candidates.keys() | caption_owners:
        index = int(owner.rsplit('[', 1)[1][:-1])
        old, new = (tree.select('/Source[1]'+owner) for tree in (before, after))
        start, saved = (doc.select(owner) for doc in (original, actual))
        if not len(old) == len(new) == len(start) == len(saved) == 1:
            continue
        first, last = old[0], new[0]
        if (not first.scalar('RefDes') or first.scalar('RefDes') != last.scalar('RefDes') or _xml_key(first, 'Id') is None
                or any(row[0].get('RefDes') != first.scalar('RefDes') for row in (start, saved))
                or any(_xml_key(first, key) != _xml_key(last, key) for key in ('Id', 'Side', 'UpdateId'))
                or not _pcb_owner_unchanged(left, right, input_delta, owner,
                        ('Name', 'RefDes', 'GsType', 'HiddenId', 'BottomSide', 'Flipped', 'HorizontalFlip'))
                or any(index not in uses for uses in placements)):
            continue
        a, b = (uses[index] for uses in placements)
        if a[1] != b[1] or any(row[0].get('BottomSide') != a[1] for row in (start, saved)):
            continue
        frames = [row[0].one('Pattern') for row in (start, saved)]
        if not a[0].scalar('Name') == b[0].scalar('Name') == frames[0]['Name'] == frames[1]['Name']:
            continue
        bodies = [a[0], b[0]]
        if any(body.child('Origin') is None for body in bodies):
            continue
        origins = [[_wire_number(body.child('Origin'), axis) for axis in 'XY'] for body in bodies]
        signs = (-1 if a[1] else 1, -1)
        if not _placed_xml_frame(first, last, start[0], saved[0], origins, places, left, right):
            continue
        if caption_frames is not None and owner in caption_owners:
            caption_frames.add(owner)
        source_drawings = [row for row in frames[0].select('Shapes/Shape') if row['Type'] > 0
                           and not (row['Type'] == 7 and row.get('MarkingGenerated', False))]
        tables = [*(body.select('Shapes/Shape') for body in bodies), source_drawings, frames[1].select('Shapes/Shape')]
        if len(set(map(len, tables))) != 1:
            continue
        for drawing in candidates.get(owner, ()):
            if not 0 <= drawing < len(tables[0]):
                continue
            old_shape, new_shape, source_shape, saved_shape = (table[drawing] for table in tables)
            if (_xml_key(old_shape, 'Type') not in (*_BOARD_XML_BOXES, 'Line', 'Polyline', 'Arc')
                    or _xml_contents(old_shape, omit=('LineWidth',), omit_elements=('Points',))
                    != _xml_contents(new_shape, omit=('LineWidth',), omit_elements=('Points',))
                    or not _pcb_owner_unchanged(left, right, input_delta, saved_shape.path, _PLACED_XML_DRAWING_FIELDS)):
                continue
            if _shape_identity(source_shape, _PLACED_XML_DRAWING_FIELDS) != _shape_identity(saved_shape, _PLACED_XML_DRAWING_FIELDS):
                continue
            measured_width = None
            if _xml_key(old_shape, 'LineWidth') != _xml_key(new_shape, 'LineWidth'):
                measured_width = reference_xml_retained_length(old_shape, new_shape, 'LineWidth', 1,
                            saved_shape.path, units, places, left, right, input_delta, model_field='Width')
                if measured_width is None:
                    continue
            elif not _pcb_owner_unchanged(left, right, input_delta, saved_shape.path, ('Width',)):
                continue
            proof = _drawing_coordinates(old_shape, new_shape, source_shape, saved_shape, frames, origins, signs,
                                         units, places, left, right, anchors=anchors)
            if proof is not None:
                modeled, wire = proof
                rules.update(modeled)
                serialized.update(wire)
                if measured_width is not None:
                    model_path, written_path, changed = measured_width
                    if changed:
                        rules[model_path] = _PLACED_STROKE_RULE
                    previous_path = old_shape.path+written_path.removeprefix(new_shape.path)
                    serialized[_xml_wire_pair(previous_path, written_path)] = _PLACED_STROKE_RULE
    return rules, serialized
