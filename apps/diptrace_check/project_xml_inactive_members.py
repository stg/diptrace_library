"""Compare cached symbol and footprint members projected into XML."""

from collections import Counter, defaultdict
from decimal import Decimal
import math
import re

from diptracelib import Record
from diptracelib.common.measurements import LengthUnits, SHARED_PER_UNIT

from .acceptance import (
    NON_TEXT_DRAWING_CONTENT, PCB_XML_CACHED_PIN_DELAY_DEFAULT, SCHEMATIC_INACTIVE_PAD_ASSIGNMENT, SCHEMATIC_PIN_LABEL_CONFLICT,
    _BINARY_COORDINATE_LIMIT, _PAD_ORDINAL, _PCB_FOOTPRINT_XML_DRAWING_TYPES, _PCB_UNASSIGNED, _PCB_XML_PAD_DIMENSION,
    _PCB_XML_PATTERN_OWNER, _dchxml_cached_patterns, _dchxml_placed_patterns,
    _exact_xml_length, _number_equals, _reflected_angle, _wire_grid, _xml_attribute,
    _xml_contour_vertices, _xml_key, _xml_pad_styles, _xml_unique_keys, disabled_library_projection,
    schematic_pin_label_matches,
)
from .asc_frames import asc_scalar
from .cache_order import PCB_CACHE_PART_IDENTITY, _schematic_slot_labels, remap_sibling_path, written_pcb_cache_slots
from .comparison import compare_omitted_members, model_changes
from .pcb_drawing_precision import PCB_XML_UNASSIGNED_DRAWING_SHIELD, pcb_cached_symbol_drawing_geometry
from .pcb_placement_precision import (
    _XML_CACHED_LENGTH_FIELDS, pcb_xml_declared_footprint_lengths, positional_pad_contour_grid,
    preserves_polygon_winding, same_drawing_vertex_topology,
)
from .project_xml_cached_pins import pcb_xml_cached_symbol_lengths
from .schematic_xml_footprint_frames import _boundary_pad_or_hole, _relative_position, footprint_wire_coordinate_matches


NOTICE = 'inactive-library-records'
EMPTY_DRAWING_NOTICE = 'inactive-empty-drawings'
_PIN_RULE = 'dchxml-omitted-inactive-cache-pins'
_PCB_PIN_RULE = 'dipxml-omitted-inactive-cache-pins'
_DRAWING_RULE = 'dchxml-omitted-inactive-cache-drawings'
_PCB_DRAWING_RULE = 'dipxml-omitted-inactive-cache-drawings'
SCHEMATIC_XML_CACHED_PIN_DELAY_DEFAULT = 'schematic-xml-cached-pin-delay-default'
_DIMENSION_RULE = 'dchxml-omitted-inactive-cache-dimensions'
_PCB_DIMENSION_RULE = 'dipxml-omitted-inactive-cache-dimensions'
_HOLE_RULE = 'project-xml-omitted-inactive-cache-holes'
SCHEMATIC_BOUNDARY_HOLE = 'schematic-boundary-hole'
_DCH_LEGACY_RESERVED_HOLE = 'schematic-dch-legacy-reserved-hole'
_DCH_EMPTY_HOLE_BOUNDARIES = 'schematic-dch-empty-hole-boundaries'
_SCHEMATIC_HOLE_UNITS = 'schematic-xml-footprint-hole-units'
_MEMBER = re.compile(r'(?P<definition>/(?P<design>Schematic|Board)\[1\]/CacheLib\[1\]/Slots\[1\]/'
                     r'Slot\[(?P<slot>[1-9]\d*)\]/Definition\[(?P<variant>[1-9]\d*)\])'
                     r'(?:/Part\[1\]/(?P<table>Pins|Shapes)\[1\]/(?:Pin|Shape)'
                     r'|/Pattern\[1\]/(?:(?P<dimensions>Dimensions)\[1\]/Dimension'
                     r'|(?P<holes>Holes)\[1\]/Hole))\[\d+\]')
_COLLECTION = re.compile(r'/(?:Pins|Shapes|Dimensions|Holes)\[1\]/')
_CACHE_PAD_ID = re.compile(r'(?P<pattern>/Board\[1\]/CacheLib\[1\]/Slots\[1\]/'
                           r'Slot\[(?P<slot>[1-9]\d*)\]/Definition\[(?P<variant>[1-9]\d*)\]/'
                           r'Pattern\[1\])/Pads\[1\]/Pad\[[1-9]\d*\]/Id')
_PCB_CACHE_PAD_KEY_RULE = 'pcb-xml-cached-pad-keys'
_PCB_CACHE_PAD_STACK_UNITS = 'pcb-xml-cached-pad-stack-units'
_PCB_CACHE_PAD_POSITION_UNITS = 'pcb-xml-cached-pad-position-units'
_PCB_CACHE_PAD_CONTOUR_UNITS = 'pcb-xml-cached-pad-contour-units'
_PCB_CACHE_PAD_DRILL_UNITS = 'pcb-xml-cached-pad-drill-units'
_PCB_CACHE_HOLE_UNITS = 'pcb-xml-cached-hole-units'
PCB_POSITIONAL_CACHED_PAD_NOTICES = {'dip': 'cached-pad-persistent-key', 'asc': 'pad-persistent-key'}
_PCB_POSITIONAL_CACHE_PAD_KEY_RULE = 'pcb-positional-cached-pad-keys'
_PCB_POSITIONAL_CACHE_PAD_GRID = 'pcb-positional-cached-pad-grid'
_PCB_POSITIONAL_CACHE_DRILL_GRID = 'pcb-positional-cached-drill-grid'
_CACHE_PAD_IDENTITY = ('Name', 'StringNumber', 'SurfacePad', 'Sided', 'PadShape_New', 'PadAngle', 'PadCorner')
_CACHE_PAD_STACK_FIELDS = (('PadWidth_New', 'Width', 1), ('PadHeight_New', 'Height', 1),
                          ('PadShape_X', 'XOff', 1), ('PadShape_Y', 'YOff', -1))
_PAD_DRILL_FIELDS = (('PadHole', 'Hole'), ('PadHoleH', 'HoleH'))
_PAD_DRILL_NAMES = frozenset(field for field, _ in _PAD_DRILL_FIELDS)
_DEFAULT_PAD_STACK = (('PadWidth', 'Width'), ('PadHeight', 'Height'))
_DEFAULT_PAD_FIELDS = _PAD_DRILL_NAMES | {field for field, _ in _DEFAULT_PAD_STACK}
_HOLE_DIAMETERS = ('Diam', 'HoleDiam')
_CACHE_HOLE_LENGTHS = (*_HOLE_DIAMETERS, 'X', 'Y')
_PAD_DRILL_TYPES = ('Round', 'Obround')
_MAIN_PAD_SHAPES = {0: 'Ellipse', 1: 'Obround', 2: 'Rectangle', 3: 'Polygon', 4: 'D-shape', 20: 'Fiducial'}
_PCB_XML_TERMINAL_UNITS = 'pcb-xml-pad-terminal-units'
_XML_TERMINAL_LENGTHS = {'X': 'X', 'Y': 'Y', 'ShapeWidth': 'Width', 'ShapeHeight': 'Height'}
_XML_TERMINAL_PATH = re.compile(
    rf'(?P<stack>(?P<pattern>{_PCB_XML_PATTERN_OWNER})(?:{_PAD_ORDINAL})?)'
    rf'/PadTerminal\[[1-9]\d*\]/(?:{"|".join(_XML_TERMINAL_LENGTHS)})'
)
_CACHE_PAD_GRID_FIELDS = ('X', 'Y', *(field for field, _, _ in _CACHE_PAD_STACK_FIELDS))
_IDENTITY = ('Name', 'StringNumber', 'Type', 'ElectricType', 'Orientation')
_DRAWING_TYPES = ('Undefined', 'Line', 'Arc', 'Arrow', 'Rectangle', 'FillRect',
                  'Obround', 'FillObround', 'Polyline', 'Polygon', 'Text')
_DIMENSION_TYPES = ('Horizontal', 'Vertical', 'Free', 'Radius', 'Pointer')
_DIMENSION_COORDINATES = ('X1', 'Y1', 'X2', 'Y2', 'XD', 'YD')
_ZERO_PIN_DELAY = ('number', 'delay', 0.)
_PCB_CACHED_GEOMETRIC_FONT_RULE = 'pcb-xml-cached-geometric-font-defaults'
_PCB_CACHED_SYMBOL_ANGLE_RULE = 'pcb-xml-cached-geometric-text-angle'
_PCB_TEXT_ANGLE = ('number', 'radians')
_PCB_ZERO_TEXT_ANGLE = (*_PCB_TEXT_ANGLE, 0.)
_PCB_CACHED_FOOTPRINT_DRAWING_UNITS = 'pcb-xml-cached-footprint-drawing-units'
_PCB_CACHED_TEXT_PROPORTIONAL = 'pcb-xml-cached-text-proportional-default'
_PCB_CACHED_DRAWING = re.compile(r'(?P<definition>/Board\[1\]/CacheLib\[1\]/Slots\[1\]/'
    r'Slot\[(?P<slot>[1-9]\d*)\]/Definition\[(?P<variant>[1-9]\d*)\])/(?P<owner>Part|Pattern)\[1\]/'
    r'Shapes\[1\]/Shape\[(?P<drawing>[1-9]\d*)\]')
_PCB_CACHED_VERTEX = re.compile(r'pt\[[1-9]\d*\]/[XY]')
_INACTIVE_FONT_DEFAULTS = {
    'FontName': ('',), 'FontMono': (False, None), 'FontSize': (6., 0.), 'FontWidth': (-1., -2., 0.),
    'FontScale': (1., 0.), 'VectorFont': (True, False), 'TextAlign': (0, -1), 'TextHorz': (0, -1),
    'TextVert': (0, -1), 'LineSpacing': (1.2, 0.),
}
_CACHED_GEOMETRIC_VECTOR_PRESET = {
    'FontName': 'Tahoma', 'FontMono': None, 'FontSize': 4., 'FontWidth': -2.,
    'FontScale': 1., 'VectorFont': True, 'TextAlign': -1, 'TextHorz': 0, 'TextVert': 0,
    'LineSpacing': 1.2,
}
_INACTIVE_FONT_XML = (*_INACTIVE_FONT_DEFAULTS, 'FontVector', 'FontSizeFloat', 'FontColor', 'TextShow',
                      'HorzAlign', 'VertAlign', 'Angle', 'TextWidth', 'TextHeight', 'Lines', 'TextLines')


def _wire_pins_match(raw, retained, reopened, *, verified_labels=()):
    if len(raw) != len(retained) or len(raw) != len(reopened):
        return False
    identities = [tuple(row.get(field) for field in _IDENTITY) for row in retained]
    repeated = {identity for identity, count in Counter(identities).items() if count > 1}
    seen = set()
    for index, (wire, old, saved, identity) in enumerate(zip(raw, retained, reopened, identities, strict=True)):
        written = tuple(saved.get(field) for field in _IDENTITY)
        expected = identity
        if verified_labels and old.path+'/StringNumber' in verified_labels:
            expected = (identity[0], written[1], *identity[2:])
        if (not saved['Enabled'] or _xml_key(wire, 'Id') not in (None, index)
                or wire.scalar('Name', '') != saved['Name'] or wire.scalar('PadNumber', '') != saved['StringNumber']
                or written != expected):
            return False
        if identity in repeated:
            anchor = (*identity, old['X'], old['Y'])
            if anchor in seen or anchor[-2:] != (saved['X'], saved['Y']):
                return False
            seen.add(anchor)
    return True


def _wire_drawings_match(raw, retained, reopened, units):
    if len(raw) != len(retained) or len(raw) != len(reopened):
        return False
    for index, (wire, old, saved) in enumerate(zip(raw, retained, reopened, strict=True)):
        kind = old['Type']
        if (not saved['Enabled'] or saved['Type'] != kind or not 0 <= kind < len(_DRAWING_TYPES)
                or _xml_key(wire, 'Type') != _DRAWING_TYPES[kind] or _xml_key(wire, 'Id') not in (None, index)):
            return False
        vertices = wire.child('Points')
        written = tuple((_xml_key(pt, 'X'), _xml_key(pt, 'Y')) for pt in vertices.children()) if vertices else ()
        points = tuple((units.from_shared(pt['X']), -units.from_shared(pt['Y'])) for pt in old.select('Points_New/pt'))
        if (any(type(x) not in (Decimal, float, int) or type(y) not in (Decimal, float, int) for x, y in written)
                or tuple((float(x), float(y)) for x, y in written) != points):
            return False
        if kind == 10:
            lines = wire.child('TextLines') or wire.child('Lines')
            text = tuple(row.values[0] if row.values else '' for row in lines.children()) if lines else ()
            if text != tuple(row['Text'] for row in old.select('TextLine/pt')):
                return False
    return True


def _wire_dimensions_match(pattern, retained, reopened, original, saved):
    dimensions = pattern.select('Dimensions/Dimension')
    if (len(dimensions) != len(retained) or len(dimensions) != len(reopened)
            or any(original[field] != saved[field] for field in ('Name', 'Type', 'PatternOrientation'))
            or pattern.scalar('Name') != saved['Name']):
        return False
    if not retained:
        return True
    units = _xml_key(pattern.parent.parent, 'Units')
    if units is None:
        return False
    scale = LengthUnits(units)
    origin = pattern.child('Origin')
    anchors = set()
    for raw, old, new in zip(dimensions, retained, reopened, strict=True):
        code = old['Type']
        anchor = (code, old['PointerText'], *(old[field] for field in _DIMENSION_COORDINATES))
        if (anchor in anchors or not new['Enabled'] or code != new['Type'] or not 0 <= code < len(_DIMENSION_TYPES)
                or _xml_key(raw, 'Type') != _DIMENSION_TYPES[code]
                or (raw.scalar('PointerText', '') or '') != old['PointerText'] or new['PointerText'] != old['PointerText']
                or not all(footprint_wire_coordinate_matches(old[field], new[field], original['Origin'+field[0]],
                           saved['Origin'+field[0]], raw, origin, scale, field) for field in _DIMENSION_COORDINATES)):
            return False
        anchors.add(anchor)
    return True


def _wire_holes_match(pattern, retained, reopened, original, saved):
    raw = pattern.select('Holes/Hole')
    earlier = [row for row in retained if row['Enabled']]
    later = [row for row in reopened if row['Enabled']]
    if (not len(raw) == len(earlier) == len(later)
            or any(original[field] != saved[field] for field in ('Name', 'Type', 'PatternOrientation'))
            or (pattern.scalar('Name', '') or '') != saved['Name']):
        return False
    keys = [_xml_key(row, 'Id') for row in raw]
    units = _xml_key(pattern.parent.parent, 'Units')
    if (units not in SHARED_PER_UNIT or len(set(keys)) != len(keys)
            or any(type(key) is not int or key < 0 for key in keys)):
        return False
    scale = LengthUnits(units)
    origin = pattern.child('Origin')
    for wire, old, new in zip(raw, earlier, later, strict=True):
        if (old['Locked'] != new['Locked'] or bool(_xml_key(wire, 'Locked')) != new['Locked']
                or not all(footprint_wire_coordinate_matches(old[axis], new[axis], original['Origin'+axis],
                                                             saved['Origin'+axis], wire, origin, scale, axis)
                           for axis in 'XY')
                or not all(_exact_xml_length(_xml_attribute(wire, field), old[field], new[field], scale)
                           for field in _HOLE_DIAMETERS)):
            return False
    return True


def _empty_footprint_hole(row, *, pcb):
    group = row.get('Group' if pcb else 'GroupRef')
    return not row['Locked'] and group in (None, -1) and _boundary_pad_or_hole(row, 'Holes/Hole')


def schematic_xml_hole_projections(before, after, left, right, owners, *, load_wire):
    """Verify the emitted physical holes and the clearing of reserved slots."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    table = '/Pattern[1]/Holes[1]/Hole['
    lengths = {path for path in left.keys() & right.keys()
               if table in path and path.rsplit('/', 1)[1] in _HOLE_DIAMETERS and left[path] != right[path]}
    candidates = {path.split(table, 1)[0] for path in owners | lengths if table in path}
    if not candidates:
        return {}
    tree = load_wire()
    cached = _dchxml_cached_patterns(tree, candidates, include_unnamed_symbols=True)
    patterns = cached | _dchxml_placed_patterns(tree, candidates)
    cache_slots = None
    rules = {}
    for owner, (identity, footprint) in patterns.items():
        a, b = (doc.select(owner+'/Pattern') for doc in (before, after))
        if len(a) != 1 or len(b) != 1:
            continue
        first, saved = a[0], b[0]
        if owner in cached and not identity[2][0]:
            if first.parent.one('Part')['Name'] or saved.parent.one('Part')['Name']:
                continue
            if cache_slots is None:
                cache_slots = _schematic_cache_slots(
                    tuple(doc.one('/Schematic') for doc in (before, after)), tree,
                    tree.select('/Source/Library/Components/Component'))
            definition = first.parent
            slot, variant = definition.parent.ordinal, definition.ordinal
            if (slot >= len(cache_slots) or variant >= len(cache_slots[slot])
                    or cache_slots[slot][variant].scalar('Name')):
                continue
        old, new = (row.select('Holes/Hole') for row in (first, saved))
        if len(old) != len(new) or len(old) < 2 or not _wire_holes_match(footprint, old[1:-1], new[1:-1], first, saved):
            continue
        active = tuple(zip(old[1:-1], new[1:-1], strict=True))
        if all(a.path == b.path and a['Enabled'] == b['Enabled']
               and all(left.get(a.path+'/'+field) == right.get(b.path+'/'+field) for field in ('Group', 'GroupRef'))
               for a, b in active):
            for earlier, written in active:
                if earlier['Enabled']:
                    for field in _HOLE_DIAMETERS:
                        path = written.path+'/'+field
                        if path in lengths and earlier[field] > 0 and written[field] > 0:
                            rules[path] = _SCHEMATIC_HOLE_UNITS
        for earlier, written in ((old[0], new[0]), (old[-1], new[-1])):
            if (earlier.path not in owners or not earlier['Enabled'] or earlier.incoming()
                    or earlier.get('GroupRef') is not None or not _empty_footprint_hole(written, pcb=False)):
                continue
            for name in ('Enabled', 'Locked', 'X', 'Y', 'Diam', 'HoleDiam'):
                path = earlier.path+'/'+name
                if path in left and path in right and left[path] != right[path]:
                    rules[path] = SCHEMATIC_BOUNDARY_HOLE
    return rules


def _same_schematic_hole_owners(footprints):
    parts = [row.parent if row.parent.type == 'Part' else row.parent.one('Part') for row in footprints]
    names = ('RefDes', 'Name', 'PartName', 'Type', 'PartType', 'HiddenId')
    if (len({tuple(part.get(field) for field in names) for part in parts}) != 1
            or len({(row['Name'], row['Type'], row['PatternOrientation']) for row in footprints}) != 1):
        return False
    if parts[0].type == 'Part':
        sheets = [part.get('Sheet') for part in parts]
        return (all(isinstance(sheet, Record) for sheet in sheets)
                and len({(sheet.path, sheet['Name']) for sheet in sheets}) == 1)
    return True


def reference_dch_reserved_holes(source, reference, generated, left, right, *, load_wire, legacy_closing_slot):
    """Verify empty reserved pairs and the older editor's closing-slot data."""
    if source is None:
        return {}
    candidates = ({path.removesuffix('/Enabled') for path, fact in left.items()
                   if '/Pattern[1]/Holes[1]/Hole[' in path and path.endswith('/Enabled')
                   and fact == ('boolean', '', True) and right.get(path) == ('boolean', '', False)}
                  if legacy_closing_slot else ())
    owners = set()
    for path in candidates:
        selections = [doc.select(path) for doc in (source, reference, generated)]
        if any(len(rows) != 1 for rows in selections):
            continue
        original, previous, written = (rows[0] for rows in selections)
        holes = original, previous, written
        if (any(hole.ordinal < 1 or hole.ordinal != hole.parent.child_count() - 1 or hole.incoming()
                for hole in holes) or not _empty_footprint_hole(original, pcb=False)
                or not _empty_footprint_hole(written, pcb=False) or previous['Locked']):
            continue
        if _same_schematic_hole_owners([hole.parent.parent for hole in holes]):
            owners.add(path)

    boundary = '/Pattern[1]/Holes[1]/Hole[1]/@record'
    removed = left.keys() - right.keys()
    empty_pairs = {path.removesuffix(boundary) for path in removed if path.endswith(boundary)}
    if not owners and not empty_pairs:
        return {}
    tree = load_wire()
    rules = {}
    if owners:
        verified = schematic_xml_hole_projections(reference, generated, left, right, owners, load_wire=lambda: tree)
        rules.update((path, _DCH_LEGACY_RESERVED_HOLE) for path, rule in verified.items() if rule == SCHEMATIC_BOUNDARY_HOLE)
    if empty_pairs:
        rules.update(_reference_dch_empty_hole_boundaries(tree, (source, reference, generated), removed, empty_pairs))
    return rules


def _reference_dch_empty_hole_boundaries(tree, documents, removed, candidates):
    patterns = (_dchxml_cached_patterns(tree, candidates, include_unnamed=True, include_unnamed_symbols=True)
                | _dchxml_placed_patterns(tree, candidates, include_unnamed=True))
    rules = {}
    for owner, (_, pattern_wire) in patterns.items():
        if pattern_wire.children('Holes'):
            continue
        selections = [doc.select(owner+'/Pattern') for doc in documents]
        if any(len(rows) != 1 for rows in selections):
            continue
        original, previous, written = footprints = [rows[0] for rows in selections]
        if not _same_schematic_hole_owners(footprints) or (pattern_wire.scalar('Name') or '') != original['Name']:
            continue
        if any(previous[axis] != written[axis] or written[axis] not in (original[axis], _wire_grid(original[axis]))
               for axis in ('OriginX', 'OriginY')):
            continue
        holes = previous.select('Holes/Hole')
        groups = (-1,) if any(row.select('Pattern_Groups/pt') for row in footprints) else (-1, 0)
        if (original.select('Holes/Hole') or written.select('Holes/Hole') or len(holes) != 2
                or any(not _empty_footprint_hole(hole, pcb=False) or hole['Group'] not in groups or hole.incoming()
                       for hole in holes)):
            continue
        fields = ('@record', 'Enabled', 'Locked', 'Group', 'GroupRef', 'X', 'Y', 'Diam', 'HoleDiam')
        paths = {hole.path+'/'+field for hole in holes for field in fields}
        if not original.children('Holes') and not written.children('Holes'):
            paths.add(holes[0].parent.path+'/@record')
        rules.update(dict.fromkeys(paths & removed, _DCH_EMPTY_HOLE_BOUNDARIES))
    return rules


def _schematic_cache_slots(designs, tree, written):
    a, b = designs
    declarations = tree.select('/Source/Schematic/DesignCache')
    count = a['DesignCache_Count']+1
    if (count < 1 or b['DesignCache_Count'] != count-1 or len(declarations) != 1
            or _xml_key(declarations[0], 'Count') != count or len(written) < count):
        return ()
    earlier, reopened = (doc.select('DesignCache_Links/Link')[:count] for doc in designs)
    if len(earlier) != count or len(reopened) != count:
        return ()
    slots = []
    for i, (a, b) in enumerate(zip(earlier, reopened, strict=True)):
        first, last = a.target('Slot'), b.target('Slot')
        if (first is None or last is None or first.ordinal != i or last.ordinal != i
                or _xml_key(written[i], 'ComponentStyle') != f'CompType{i}'
                or _schematic_slot_labels(first) != _schematic_slot_labels(last)):
            slots.append(())
        else:
            slots.append(written[i].children('Part'))
    return slots


def _pcb_cached_drawing_geometry(first, last, wire, index, units, footprint, *, exact=False, omitted_dimensions=()):
    kind = first['Type']
    literal = footprint is not None and kind == 7
    label = (_PCB_FOOTPRINT_XML_DRAWING_TYPES.get(kind) if footprint is not None else
             _DRAWING_TYPES[kind] if 0 < kind < 10 else None)
    if literal and exact:
        label = 'Text'
    if (label is None or kind != last['Type'] or _xml_key(wire, 'Type') != label
            or (footprint is None and _xml_key(wire, 'Id') not in (None, index))
            or first['Locked'] != last['Locked'] or bool(_xml_key(wire, 'Locked')) != last['Locked']
            or _xml_key(wire, 'Group') not in (None, -1)
            or any(not row.get('Enabled', True) or row.get('Group') not in (None, -1) or row.get('MarkingGenerated', False)
                   for row in (first, last))):
        return False
    stroke_name = 'Width' if footprint is not None else 'PenWidth'
    stroke = _xml_attribute(wire, 'LineWidth')
    if footprint is not None:
        if (first['Layer'] != last['Layer'] or first['AllLayers'] != last['AllLayers']
                or bool(_xml_key(wire, 'AllLayers')) != last['AllLayers']
                or first.get('Pad') not in (None, -1) or last.get('Pad') not in (None, -1)
                or _xml_key(wire, 'PadId') not in (None, -1)
                or first['TextShow'] != 0 or last['TextShow'] != 0):
            return False
        if first[stroke_name] == -1. and last[stroke_name] == -1.:
            if stroke is not None:
                return False
        elif not _exact_xml_length(stroke, first[stroke_name], last[stroke_name], units):
            return False
    elif not _exact_xml_length(stroke, first[stroke_name], last[stroke_name], units):
        return False
    written = wire.child('Points')
    a, b = (row.select('Points_New/pt') for row in (first, last))
    if (written is None or not len(a) == len(b) == len(written.children())
            or (len(a) != 1 if literal else len(a) < 2)):
        return False
    if exact:
        if footprint is None:
            return False
        previous, reopened, origin = footprint
        points = [tuple((row['X'], row['Y']) for row in rows) for rows in (a, b)]
        if (origin is None or not same_drawing_vertex_topology(kind, *points)
                or not all(_exact_xml_length(_xml_attribute(origin, axis), previous['Origin'+axis], reopened['Origin'+axis],
                                             units, sign) for axis, sign in (('X', 1), ('Y', -1)))):
            return False
        if (kind == 9 or kind == 6 and len(a) == 3) and not preserves_polygon_winding(first, last, 'Points_New/pt'):
            return False
        earlier = {(ref.source.path, ref.name) for ref in first.incoming()
                   if ref.source.path not in omitted_dimensions or ref.source.get('Enabled') is not False}
        reopened = {(ref.source.path, ref.name) for ref in last.incoming()}
        if earlier != reopened:
            return False
    for old, saved, raw in zip(a, b, written.children(), strict=True):
        if footprint is None or exact:
            if not all(_exact_xml_length(_xml_attribute(raw, axis), old[axis], saved[axis], units, sign)
                       for axis, sign in (('X', 1), ('Y', -1))):
                return False
        else:
            previous, reopened, origin = footprint
            if not all(footprint_wire_coordinate_matches(old[axis], saved[axis], previous['Origin'+axis],
                       reopened['Origin'+axis], raw, origin, units, axis) for axis in 'XY'):
                return False
    return True


def _pcb_cached_literal_text(first, last, wire):
    """Match the authored label and its effective spacing at the written anchor."""
    if (_xml_key(wire, 'TextShow') != 'Any Text'
            or any(row.get('UserField') is not None for row in (first, last))
            or any(first.get(field) != last.get(field) for field in (
                'FontName', 'VectorFont', 'FontSize', 'FontScale', 'FontWidth',
                'TextAngle', 'TextAlign', 'TextHorz', 'TextVert', 'LineSpacing'))):
        return False
    printed_mono = _xml_key(wire, 'FontMono') if wire.children('FontMono') else False
    if (type(printed_mono) is not bool or last.get('FontMono') is not printed_mono
            or (first.get('FontMono') is True) != printed_mono):
        return False
    lines = wire.child('Lines')
    if lines is None or lines.arguments:
        return False
    text = lines.children()
    if not text or any(line.kind != 'Item' or line.children() or len(line.arguments) > 1 for line in text):
        return False
    original, saved = (tuple(line['Text'] for line in row.select('TextLine/pt')) for row in (first, last))
    return original == saved == tuple(line.values[0] if line.values else '' for line in text)


def _pcb_cached_geometric_drawing(first, last, wire, index, units, footprint, *, omitted_dimensions=(), text_omitted=False):
    lines = first.select('TextLine/pt')
    if (any(wire.children(field) for field in _INACTIVE_FONT_XML)
            or (not text_omitted and any(line['Text'] for line in lines)) or last.select('TextLine/pt')
            or any(last.get(field) != allowed[0] for field, allowed in _INACTIVE_FONT_DEFAULTS.items())):
        return False
    if all(first.get(field) in allowed for field, allowed in _INACTIVE_FONT_DEFAULTS.items()):
        return _pcb_cached_drawing_geometry(first, last, wire, index, units, footprint)
    if (footprint is not None and (not lines or text_omitted)
            and all(first.get(field) == value for field, value in _CACHED_GEOMETRIC_VECTOR_PRESET.items())):
        return _pcb_cached_drawing_geometry(first, last, wire, index, units, footprint, exact=True,
                                            omitted_dimensions=omitted_dimensions)
    return False


def _pcb_cached_drawing_omitted_lines(first, last, wire, left, right):
    lines = first.select('TextLine/pt')
    if (not lines or (len(lines) == 1 and not lines[0]['Text']) or last.select('TextLine/pt')
            or wire.child('Lines') is not None or wire.child('TextLines') is not None):
        return {}
    removed = {}
    for line in lines:
        removed[line.path+'/@record'] = ('record', '', 'TextLine')
        removed[line.path+'/Text'] = ('text', '', line['Text'])
    table = first.path+'/TextLine[1]/@record'
    if left.get(table) == ('record', '', 'TextLines'):
        removed[table] = left[table]
    if all(left.get(path) == fact and path not in right for path, fact in removed.items()):
        return dict.fromkeys(removed, NON_TEXT_DRAWING_CONTENT)
    return {}


def _pcb_inactive_symbol_angle(first, last):
    angle = first['TextAngle']
    if angle == 0. or not math.isfinite(angle) or last['TextAngle'] != 0.:
        return False
    old, new = (row.select('Points_New/pt') for row in (first, last))
    for a, b in zip((first, *old), (last, *new), strict=True):
        if {(ref.source.path, ref.name) for ref in a.incoming()} != {(ref.source.path, ref.name) for ref in b.incoming()}:
            return False
    points = [tuple((point['X'], point['Y']) for point in rows) for rows in (old, new)]
    if points[0] == points[1]:
        return True
    kind = first['Type']
    if not same_drawing_vertex_topology(2 if kind in (4, 5, 6, 7) else 1, *points):
        return False
    return kind not in (2, 9) or preserves_polygon_winding(first, last, 'Points_New/pt')


def pcb_xml_cached_drawing_projection(before, after, left, right, load_wire, *, verified_omissions=None,
                                      omitted_text=()):
    """Verify projections on retained cached drawings against their written templates."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(lambda: defaultdict(dict))
    for path in left.keys() | right.keys():
        if not path.startswith('/Board[1]/CacheLib[1]/'):
            continue
        drawing, _, field = path.rpartition('/')
        font_default = field in _INACTIVE_FONT_DEFAULTS and path in right and left.get(path) != right[path]
        angle_default = (field == 'TextAngle' and right.get(path) == _PCB_ZERO_TEXT_ANGLE
                         and (original := left.get(path)) is not None
                         and original[:2] == _PCB_TEXT_ANGLE and original != _PCB_ZERO_TEXT_ANGLE)
        shield_default = field == 'ShieldGroup' and left.get(path) == _PCB_UNASSIGNED and path not in right
        shape, marker, point = path.partition('/Points_New[1]/')
        coordinate = (marker and _PCB_CACHED_VERTEX.fullmatch(point) and path in left and path in right
                      and left[path] != right[path] and left[path][:2] == right[path][:2] == ('number', 'shared length'))
        if not (font_default or angle_default or shield_default or coordinate):
            continue
        match = _PCB_CACHED_DRAWING.fullmatch(shape if coordinate else drawing)
        if (match is None or ((shield_default or coordinate) and match['owner'] != 'Pattern')
                or (angle_default and match['owner'] != 'Part')):
            continue
        identity = match['definition'], int(match['slot'])-1, int(match['variant'])-1, match['owner']
        rule = (_PCB_CACHED_FOOTPRINT_DRAWING_UNITS if coordinate else
                PCB_XML_UNASSIGNED_DRAWING_SHIELD if shield_default else
                _PCB_CACHED_SYMBOL_ANGLE_RULE if angle_default else _PCB_CACHED_GEOMETRIC_FONT_RULE)
        candidates[identity][int(match['drawing'])-1][path] = rule
    for owner in omitted_text:
        match = _PCB_CACHED_DRAWING.fullmatch(owner)
        if match is not None and match['owner'] == 'Pattern':
            identity = match['definition'], int(match['slot'])-1, int(match['variant'])-1, match['owner']
            candidates[identity].setdefault(int(match['drawing'])-1, {})
    if not candidates:
        return {}
    tree = load_wire()
    libraries = tree.select('/Source/Library')
    if len(libraries) != 1 or (symbol_units := _xml_key(libraries[0], 'Units')) not in SHARED_PER_UNIT:
        return {}
    library = libraries[0]
    physical = library.child('Library')
    footprint_units = _xml_key(physical, 'Units') if physical is not None else None
    templates = (_xml_unique_keys(tree, '/Source/Library/Library/Patterns/Pattern', 'PatternStyle')
                 if footprint_units in SHARED_PER_UNIT and any(key[-1] == 'Pattern' for key in candidates) else {})
    slots = written_pcb_cache_slots((before.one('/Board'), after.one('/Board')),
                                    tree.select('/Source/Library/Components/Component'))
    omitted_dimensions = {path.removesuffix('/@record') for path, rule in (verified_omissions or {}).items()
                          if rule == _PCB_DIMENSION_RULE and path.endswith('/@record') and path not in right}
    rules = {}
    for (definition, slot, variant, owner), members in candidates.items():
        if slot >= len(slots) or variant >= len(slots[slot]):
            continue
        wire = slots[slot][variant]
        old, new = (doc.select(f'{definition}/{owner}') for doc in (before, after))
        if len(old) != 1 or len(new) != 1:
            continue
        first, last = old[0], new[0]
        anchor = None
        units = symbol_units
        if owner == 'Pattern':
            selector = wire.child('Pattern')
            wire = templates.get(_xml_key(selector, 'Style')) if selector is not None else None
            if (wire is None or first['Name'] != last['Name'] or first['Type'] != last['Type']
                    or (wire.scalar('Name', '') or '') != last['Name']):
                continue
            anchor = first, last, wire.child('Origin')
            units = footprint_units
        elif any(first.get(field) != last.get(field) for field in PCB_CACHE_PART_IDENTITY):
            continue
        original, saved, written = (row.select('Shapes/Shape') for row in (first, last, wire))
        if not len(original) == len(saved) == len(written):
            continue
        if anchor is not None:
            keys = tuple(_xml_key(row, 'Id') for row in written)
            if any(type(key) is not int or key < 0 for key in keys) or len(set(keys)) != len(keys):
                continue
        units = LengthUnits(units)
        for index, paths in members.items():
            if index >= len(saved):
                continue
            old, new, raw = original[index], saved[index], written[index]
            coordinates = {path: rule for path, rule in paths.items() if rule == _PCB_CACHED_FOOTPRINT_DRAWING_UNITS}
            if anchor is not None and old['Type'] == 7:
                if (_pcb_cached_literal_text(old, new, raw)
                        and _pcb_cached_drawing_geometry(old, new, raw, index, units, anchor, exact=True,
                                                         omitted_dimensions=omitted_dimensions)):
                    rules.update(coordinates)
                    mono = old.path+'/FontMono'
                    if mono in paths and old.get('FontMono') is None and new.get('FontMono') is False:
                        rules[mono] = _PCB_CACHED_TEXT_PROPORTIONAL
                continue
            omitted = (_pcb_cached_drawing_omitted_lines(old, new, raw, left, right)
                       if anchor is not None and old.path in omitted_text else {})
            exact = bool(coordinates or omitted) and _pcb_cached_drawing_geometry(
                old, new, raw, index, units, anchor, exact=True, omitted_dimensions=omitted_dimensions)
            if exact:
                rules.update(coordinates)
                rules.update(omitted)
            if len(coordinates) != len(paths) and _pcb_cached_geometric_drawing(
                    old, new, raw, index, units, anchor, omitted_dimensions=omitted_dimensions,
                    text_omitted=bool(omitted and exact)):
                rules.update((path, rule) for path, rule in paths.items() if path not in coordinates
                             and (rule != PCB_XML_UNASSIGNED_DRAWING_SHIELD or not raw.children('ShieldGroup'))
                             and (rule != _PCB_CACHED_SYMBOL_ANGLE_RULE or _pcb_inactive_symbol_angle(old, new)))
    return rules


def _cached_pad_key_candidates(paths):
    candidates = defaultdict(set)
    for path in paths:
        if (match := _CACHE_PAD_ID.fullmatch(path)) is not None:
            candidates[match['pattern'], int(match['slot'])-1, int(match['variant'])-1].add(path)
    return candidates


def changed_pad_targets(left, right, keys, *, accounted_fields=()):
    pads = {path.removesuffix('/Id') for path in keys}
    return {fact[2] for path in left.keys() | right.keys() if path not in accounted_fields and left.get(path) != right.get(path)
            for fact in (left.get(path), right.get(path)) if fact and fact[0] == 'reference' and fact[2] in pads}


def _pcb_xml_pad_contour_units(old, new, stack, scale, *, x_sign=1, rule, default_pad=False):
    contour, field = ('PadPoints/pt', 'PadShape') if default_pad else ('PadPoints_New/pt', 'PadShape_New')
    source, saved = (pad.select(contour) for pad in (old, new))
    shape = _MAIN_PAD_SHAPES.get(old[field])
    if not source and not saved and old[field] != 3:
        return {}
    if (stack is None or shape is None or _xml_key(stack, 'Shape') != shape
            or old[field] != new[field]
            or any(old.get(name) != new.get(name) for name in ('PadHoleType', 'Standard'))):
        return None
    vertices = _xml_contour_vertices(stack)
    if vertices is None or not len(source) == len(saved) == len(vertices):
        return None
    changed = {}
    for a, b, raw in zip(source, saved, vertices, strict=True):
        if {(use.source.path, use.name) for use in a.incoming()} != {(use.source.path, use.name) for use in b.incoming()}:
            return None
        for axis, token, sign in zip('XY', raw, (x_sign, -1), strict=True):
            if not _exact_xml_length(token, a[axis], b[axis], scale, sign):
                return None
            if a[axis] != b[axis]:
                changed[b.path+'/'+axis] = rule
    if not changed:
        return changed
    if shape == 'Rectangle' and len(source) == 2:
        # A retained rectangular outline can store two opposite corners.
        return changed if all(rows[0][axis] != rows[1][axis] for rows in (source, saved) for axis in 'XY') else None
    return changed if preserves_polygon_winding(old, new, contour) else None


def _pcb_xml_pad_drill_units(before, after, style, units, rule, *, verified_membership=False):
    if (style is None or any(before.get(field) != after.get(field) for field in ('PadHoleType', 'SurfacePad'))
            or (not verified_membership and before.get('Standard') != after.get('Standard'))):
        return {}
    drill = after['PadHoleType']
    pad_type = 'Surface' if after['SurfacePad'] else 'Through'
    if (type(drill) is not int or not 0 <= drill < len(_PAD_DRILL_TYPES)
            or _xml_key(style, 'HoleType') != _PAD_DRILL_TYPES[drill] or _xml_key(style, 'Type') != pad_type):
        return {}
    projected = {}
    for field, attribute in _PAD_DRILL_FIELDS:
        old, saved = before[field], after[field]
        if not _exact_xml_length(_xml_attribute(style, attribute), old, saved, units):
            return {}
        if old != saved:
            if old <= 0 or saved <= 0:
                return {}
            projected[after.path+'/'+field] = rule
    return projected


def pcb_xml_default_pad_units(before, after, style, units, drill_rule):
    """Verify default pad geometry against the referenced XML style."""
    rules = _pcb_xml_pad_drill_units(before, after, style, units, drill_rule)
    if style is None or any(before[field] != after[field] for field in ('PadShape', 'SurfacePad')):
        return rules
    stack = style.child('MainStack')
    shape = _MAIN_PAD_SHAPES.get(after['PadShape'])
    if (stack is None or shape is None or _xml_key(stack, 'Shape') != shape
            or _xml_key(style, 'Type') != ('Surface' if after['SurfacePad'] else 'Through')):
        return rules
    dimensions = [(field, before[field], after[field], _xml_attribute(stack, attribute))
                  for field, attribute in _DEFAULT_PAD_STACK]
    if all(old > 0 and saved > 0 and _exact_xml_length(token, old, saved, units)
           for _, old, saved, token in dimensions):
        rules.update((after.path+'/'+field, 'pcb-xml-default-pad-stack-units')
                     for field, old, saved, _ in dimensions if old != saved)
        contour = _pcb_xml_pad_contour_units(before, after, stack, units,
                                             rule='pcb-xml-default-pad-contour-units', default_pad=True)
        if contour:
            rules.update(contour)
    return rules


def pcb_xml_terminal_stacks(left, right):
    """Find default or individual pad stacks with changed terminal lengths."""
    return {match['stack']: match for path, fact in left.items() if '/PadTerminal[' in path
            and fact[:2] == ('number', 'shared length') and path in right and right[path][:2] == fact[:2]
            and right[path] != fact and (match := _XML_TERMINAL_PATH.fullmatch(path)) is not None}


def pcb_xml_pad_terminal_units(before, after, style, units, *, reflected=False):
    """Verify the complete written terminal in the selected PCB pad style."""
    sections = style.children('Terminals') if style is not None else ()
    if len(sections) != 1:
        return {}
    original, saved = (pad.children('PadTerminal') for pad in (before, after))
    written = sections[0].children('Terminal')
    if not len(original) == len(saved) == len(written) == len(sections[0].items):
        return {}
    x_sign = -1 if reflected else 1
    rules = {}
    for old, new, raw in zip(original, saved, written, strict=True):
        shape = _MAIN_PAD_SHAPES.get(old['Type']) if old['Type'] != 20 else None
        if old['Type'] == -1:
            shape = 'None'
        corner = _xml_key(raw, 'Corner') if raw.children('Corner') else 0
        if (shape is None or any(old[field] != new[field] for field in ('Type', 'Angle', 'ShapeCorner'))
                or _xml_key(raw, 'Shape') != shape
                or not _number_equals(_xml_key(raw, 'Angle'), _reflected_angle(old['Angle']) if reflected else old['Angle'])
                or not _number_equals(corner, old['ShapeCorner'])):
            continue
        points = _xml_contour_vertices(raw)
        earlier, reopened = (term.select('ShapePoints/pt') for term in (old, new))
        if points is None or not len(earlier) == len(reopened) == len(points):
            continue
        if any(a[axis] != b[axis] or not _exact_xml_length(token, a[axis], b[axis], units, sign)
               for a, b, pair in zip(earlier, reopened, points, strict=True)
               for axis, token, sign in zip('XY', pair, (x_sign, -1), strict=True)):
            continue
        lengths = [(field, old[field], new[field], _xml_attribute(raw, attr), sign)
                   for (field, attr), sign in zip(_XML_TERMINAL_LENGTHS.items(), (x_sign, -1, 1, 1), strict=True)]
        if all(bool(a) == bool(b) and _exact_xml_length(token, a, b, units, sign)
               for _, a, b, token, sign in lengths):
            rules.update((new.path+'/'+field, _PCB_XML_TERMINAL_UNITS) for field, a, b, _, _ in lengths if a != b)
    return rules


def _pcb_xml_cached_hole_units(first, last, wire, fields):
    earlier, saved = (pattern.select('Holes/Hole') for pattern in (first, last))
    if not _wire_holes_match(wire, earlier, saved, first, last):
        return {}
    dimensions = [row for row in last.select('Dimensions/Dimension') if row['Enabled']]
    serialized = wire.select('Dimensions/Dimension')
    if len(dimensions) != len(serialized):
        return {}
    links = defaultdict(set)
    for model, raw in zip(dimensions, serialized, strict=True):
        for side in ('1', '2'):
            if _xml_key(raw, 'Connected'+side) == 'Hole':
                links[_xml_key(raw, 'SubObject'+side)].add((model.path, 'Attachment'+side, _xml_key(raw, 'Point'+side)))

    def incoming(hole):
        return {(ref.source.path, ref.name, ref.source.get('Anchor'+ref.name[-1])) for ref in hole.incoming()}

    rules = {}
    earlier, saved = ([row for row in holes if row['Enabled']] for holes in (earlier, saved))
    for old, new, raw in zip(earlier, saved, wire.select('Holes/Hole'), strict=True):
        candidates = [new.path+'/'+field for field in _CACHE_HOLE_LENGTHS if new.path+'/'+field in fields]
        if (candidates and old.path == new.path and old.get('Group') is None and new.get('Group') is None
                and _xml_key(raw, 'Group') is None and incoming(old) == incoming(new) == links[_xml_key(raw, 'Id')]):
            rules.update(dict.fromkeys(candidates, _PCB_CACHE_HOLE_UNITS))
    return rules


def pcb_xml_cached_footprint_projection(before, after, left, right, load_wire, *, terminal_stacks, verified_fields=()):
    """Verify pad addresses and stored lengths in retained cached footprints."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    added = right.keys() - left.keys()
    contour_keys = {path.split('/PadPoints_New[1]/', 1)[0]+'/Id' for path in left.keys() & right.keys()
                    if path.startswith('/Board[1]/CacheLib[1]/Slots[1]/') and '/PadPoints_New[1]/pt[' in path
                    and path.endswith(('/X', '/Y')) and left[path] != right[path]}
    candidates = _cached_pad_key_candidates(added | contour_keys)
    default_pads = set()
    for stack, match in terminal_stacks.items():
        if match['slot'] is None:
            continue
        key = match['pattern'], int(match['slot'])-1, int(match['definition'])-1
        pads = candidates.setdefault(key, set())
        if match['pad'] is None:
            default_pads.add(stack)
        else:
            pads.add(stack+'/Id')
    declared_lengths = defaultdict(set)
    hole_lengths = defaultdict(set)
    for path in left.keys() & right.keys():
        if not path.startswith('/Board[1]/CacheLib[1]/Slots[1]/'):
            continue
        footprint, separator, member = path.partition('/Pattern[1]/')
        if (separator and member in _XML_CACHED_LENGTH_FIELDS and path not in verified_fields and left[path] != right[path]
                and left[path][:2] == right[path][:2] == ('number', 'shared length')):
            footprint += '/Pattern[1]'
            match = re.fullmatch(_PCB_XML_PATTERN_OWNER, footprint)
            if match is not None and match['slot'] is not None:
                declared_lengths[footprint].add(member)
                candidates.setdefault((footprint, int(match['slot'])-1, int(match['definition'])-1), set())
            continue
        owner, _, field = path.rpartition('/')
        if (field in _CACHE_HOLE_LENGTHS and left[path] != right[path] and path not in verified_fields
                and (match := _MEMBER.fullmatch(owner)) is not None and match['holes']):
            pattern = match['definition']+'/Pattern[1]'
            hole_lengths[pattern].add(path)
            candidates.setdefault((pattern, int(match['slot'])-1, int(match['variant'])-1), set())
        if field not in _DEFAULT_PAD_FIELDS or left[path] == right[path]:
            continue
        if (match := re.fullmatch(_PCB_XML_PATTERN_OWNER, owner)) is not None and match['slot'] is not None:
            default_pads.add(owner)
            candidates.setdefault((owner, int(match['slot'])-1, int(match['definition'])-1), set())
        elif (field in _PAD_DRILL_NAMES and (match := _PCB_XML_PAD_DIMENSION.fullmatch(path)) is not None
              and match['slot'] is not None and match['pad'] is not None):
            pattern = owner.rsplit('/Pads[1]/', 1)[0]
            candidates[pattern, int(match['slot'])-1, int(match['definition'])-1].add(owner+'/Id')
    if not candidates:
        return {}

    tree = load_wire()
    slots = written_pcb_cache_slots((before.one('/Board'), after.one('/Board')),
                                    tree.select('/Source/Library/Components/Component'))
    physical = '/Source/Library/Library'
    patterns = _xml_unique_keys(tree, physical+'/Patterns/Pattern', 'PatternStyle')
    styles = _xml_pad_styles(tree, physical)
    libraries = tree.select(physical)
    unit = _xml_key(libraries[0], 'Units') if len(libraries) == 1 else None
    if not slots or unit not in SHARED_PER_UNIT:
        return {}

    # The member comparison has already followed surviving pins and dimensions
    # to their new positions and kept changes to their targets in review.
    accounted = {path for path, rule in (verified_fields or {}).items() if rule in (_PCB_PIN_RULE, _PCB_DIMENSION_RULE)}
    changed_targets = changed_pad_targets(left, right, (path for paths in candidates.values() for path in paths),
                                         accounted_fields=accounted)
    scale = LengthUnits(unit)
    rules = {}
    for (path, slot, variant), pad_keys in candidates.items():
        if slot >= len(slots) or variant >= len(slots[slot]):
            continue
        selector = slots[slot][variant].child('Pattern')
        wire = patterns.get(_xml_key(selector, 'Style')) if selector is not None else None
        old, new = (doc.select(path) for doc in (before, after))
        if wire is None or len(old) != 1 or len(new) != 1:
            continue
        first, last = old[0], new[0]
        if first['Name'] != last['Name'] or (wire.scalar('Name', '') or '') != last['Name']:
            continue
        if path in declared_lengths:
            rules.update(pcb_xml_declared_footprint_lengths(
                first, last, wire, scale, declared_lengths[path], cached=True))
        if path in hole_lengths:
            rules.update(_pcb_xml_cached_hole_units(first, last, wire, hole_lengths[path]))
        if path not in default_pads and not pad_keys:
            continue
        earlier, saved = (pattern.select('Pads/Pad') for pattern in (first, last))
        written = wire.select('Pads/Pad')
        keys = tuple(row.get('Id') for row in saved)
        if (len(earlier) != len(saved) or len(saved) != len(written)
                or any(type(key) is not int or key < 0 for key in keys) or len(set(keys)) != len(keys)
                or keys != tuple(_xml_key(row, 'Id') for row in written)
                or any(a.get('Id') is not None and a['Id'] != b['Id'] for a, b in zip(earlier, saved))):
            continue
        if path in default_pads and all(first[field] == last[field] for field in ('Type', 'PatternOrientation')):
            defaults = wire.children('DefPad')
            if len(defaults) == 1:
                style = styles.get(_xml_key(defaults[0], 'Style'))
                rules.update(pcb_xml_default_pad_units(first, last, style, scale, _PCB_CACHE_PAD_DRILL_UNITS))
                if path in terminal_stacks:
                    rules.update(pcb_xml_pad_terminal_units(first, last, style, scale))
        anchors = [tuple(row[field] for field in (*_CACHE_PAD_IDENTITY, *_CACHE_PAD_GRID_FIELDS)) for row in earlier]
        counts = Counter(anchors)
        origin = wire.child('Origin')
        for a, b, raw, anchor in zip(earlier, saved, written, anchors, strict=True):
            key = b.path+'/Id'
            if (key not in pad_keys or counts[anchor] != 1 or b.path in changed_targets
                    or any(a[field] != b[field] for field in _CACHE_PAD_IDENTITY)
                    or (raw.scalar('Number', '') or '') != b['StringNumber']
                    or (raw.scalar('Note', '') or '') != b['Name']
                    or _xml_key(raw, 'Side') != ('Bottom' if b['Sided'] else 'Top')):
                continue
            lengths = [(b.path+'/'+field, a[field], b[field], attr, sign)
                       for field, attr, sign in _CACHE_PAD_STACK_FIELDS
                       if a[field] != b[field] and b.path+'/'+field not in verified_fields]
            style = styles.get(_xml_key(raw, 'Style'))
            stack = style.child('MainStack') if style is not None else None
            if lengths and (stack is None or any(not _exact_xml_length(
                    _xml_attribute(stack, attr), old, new, scale, sign) for _, old, new, attr, sign in lengths)):
                continue
            if all(footprint_wire_coordinate_matches(a[axis], b[axis], first['Origin'+axis], last['Origin'+axis],
                                                     raw, origin, scale, axis) for axis in 'XY'):
                contour = _pcb_xml_pad_contour_units(a, b, stack, scale, rule=_PCB_CACHE_PAD_CONTOUR_UNITS)
                if contour is None and a['PadShape_New'] == 3:
                    continue
                if key in added:
                    rules[key] = _PCB_CACHE_PAD_KEY_RULE
                if contour:
                    rules.update(contour)
                rules.update((field, _PCB_CACHE_PAD_STACK_UNITS) for field, *_ in lengths)
                if any(a[field] != b[field] for field in _PAD_DRILL_NAMES):
                    rules.update(_pcb_xml_pad_drill_units(a, b, style, scale, _PCB_CACHE_PAD_DRILL_UNITS,
                                                         verified_membership=b.path+'/Standard' in verified_fields))
                if b.path in terminal_stacks:
                    rules.update(pcb_xml_pad_terminal_units(a, b, style, scale))
                for axis, sign in (('X', 1), ('Y', -1)):
                    field = b.path+'/'+axis
                    if (field not in verified_fields and a[axis] != b[axis]
                            and _exact_xml_length(_xml_attribute(raw, axis), a[axis], b[axis], scale, sign)):
                        rules[field] = _PCB_CACHE_PAD_POSITION_UNITS
    return rules


def asc_positional_pad_roster(rows, number_tag):
    active = []
    for position, row in enumerate(rows):
        fields = row.values
        number = row.child(number_tag)
        if (len(fields) != 5 or fields[0] != position or number is None
                or any(cell.kind != 'number' or cell.unit for cell in row.arguments[3:5])):
            return None
        if position > 0 and number.values == (position,):
            active.append(row)
    return active


def saved_pad_grid_length(old, new):
    return old == new or (type(old) in (float, int) and abs(old) <= _BINARY_COORDINATE_LIMIT and new == _wire_grid(old))


def _cached_drill_grid(old, new, wire):
    hole_type = old['PadHoleType']
    if hole_type != new['PadHoleType'] or old.get('Standard') != new.get('Standard'):
        return {}
    if wire is not None and wire.scalar('cl_PadHoleType') != hole_type:
        return {}
    changed = {}
    for field in ('PadHole', 'PadHoleH'):
        first, final = old[field], new[field]
        if not saved_pad_grid_length(first, final) or (first == 0) != (final == 0):
            return {}
        if wire is not None:
            token = asc_scalar(wire, 'cl_'+field)
            if (token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
                    or float(token.values[0]) != final):
                return {}
        if first != final:
            changed[new.path+'/'+field] = _PCB_POSITIONAL_CACHE_DRILL_GRID
    return changed


def pcb_positional_cached_pad_keys(before, after, left, right, owners, destination, load_asc, *, verified_fields=()):
    """Verify reported XML key removal when the output retains the same cached pad positions."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    removed = (left.keys() - right.keys()) & {owner+'/Id' for owner in owners}
    candidates = _cached_pad_key_candidates(key for key in removed if left[key][:2] == ('integer', ''))
    if not candidates:
        return {}
    slots = tuple(doc.select('/Board/CacheLib/Slots/Slot') for doc in (before, after))
    if len(slots[0]) != len(slots[1]):
        return {}
    written = load_asc().select('/Board/CacheLib/cl_Components/cl_Component') if destination == 'asc' else ()
    if destination == 'asc' and len(written) != len(slots[1]):
        return {}

    changed_targets = changed_pad_targets(left, right, removed)
    rules = {}
    for (path, slot, variant), removals in candidates.items():
        if slot >= len(slots[0]):
            continue
        parts = [tuple(tuple(part.get(field) for field in PCB_CACHE_PART_IDENTITY)
                       for part in rows[slot].select('Definition/Part')) for rows in slots]
        if parts[0] != parts[1] or variant >= len(parts[0]):
            continue
        old, new = (doc.select(path) for doc in (before, after))
        if len(old) != 1 or len(new) != 1:
            continue
        first, last = old[0], new[0]
        if (first['Name'] != last['Name'] or any(not saved_pad_grid_length(first[field], last[field])
                                                for field in ('OriginX', 'OriginY'))):
            continue
        earlier, saved = (pattern.select('Pads/Pad') for pattern in (first, last))
        if len(earlier) != len(saved) or any(row.has('Id') for row in saved):
            continue
        if destination == 'asc':
            pattern = written[slot].child('cl_Pattern')
            if variant != 0 or pattern is None or pattern.values != (last['Name'],):
                continue
            roster = asc_positional_pad_roster(pattern.select('cl_Pads/cl_Pad'), 'cl_Number')
            expected = [(pad['StringNumber'], pad['Name'], pad['X'], pad['Y']) for pad in saved]
            if roster is None or [row.values[1:3] + tuple(map(float, row.values[3:5])) for row in roster] != expected:
                continue
        anchors = [tuple(row[field] for field in (*_CACHE_PAD_IDENTITY, *_CACHE_PAD_GRID_FIELDS)) for row in earlier]
        counts = Counter(anchors)
        for index, (a, b, anchor) in enumerate(zip(earlier, saved, anchors, strict=True)):
            key = a.path+'/Id'
            if (key not in removals or a.path in changed_targets or counts[anchor] != 1
                    or any(a[field] != b[field] and b.path+'/'+field not in verified_fields
                           for field in _CACHE_PAD_IDENTITY)
                    or any(not saved_pad_grid_length(a[field], b[field]) for field in _CACHE_PAD_GRID_FIELDS)):
                continue
            rules[key] = _PCB_POSITIONAL_CACHE_PAD_KEY_RULE
            rules.update((b.path+'/'+field, _PCB_POSITIONAL_CACHE_PAD_GRID)
                         for field in _CACHE_PAD_GRID_FIELDS
                         if a[field] != b[field] and b.path+'/'+field not in verified_fields)
            raw_pad = roster[index] if destination == 'asc' else None
            rules.update((field, rule) for field, rule in _cached_drill_grid(a, b, raw_pad).items()
                         if field not in verified_fields)
            rules.update((field, rule) for field, rule in positional_pad_contour_grid(a, b, raw_pad, cached=True).items()
                         if field not in verified_fields)
    return rules


def _same_xml_pin_pad(old, saved, wire):
    first, last = (pin.get('Pad') for pin in (old, saved))
    key = _xml_key(wire, 'PadId')
    if isinstance(first, Record) and isinstance(last, Record):
        a, b = first.parent.parent, last.parent.parent
        return (first.path == last.path and key == last.get('Id')
                and all(first.get(f) == last.get(f) for f in ('StringNumber', 'Name'))
                and all(_relative_position(first[axis], last[axis], a['Origin'+axis], b['Origin'+axis]) for axis in 'XY'))
    if not isinstance(first, Record) and not isinstance(last, Record):
        return (type(first) is type(last) and getattr(first, 'selectors', None) == getattr(last, 'selectors', None)
                and old['Number'] == saved['Number'] == key)
    return False


def _wire_cached_zero_delay(wire, old, saved, units, *, explicit):
    token = _xml_attribute(wire, 'SignalDelay')
    zero = (token is not None and token.arguments[0].kind == 'number'
            and not token.arguments[0].unit and token.values[0] == 0)
    return (old.get('SignalDelay') is None and saved.get('SignalDelay') == 0.
            and (zero or (not explicit and not wire.children('SignalDelay')))
            and all(_exact_xml_length(_xml_attribute(wire, field), old[field], saved[field], units, sign)
                    for field, sign in (('X', 1), ('Y', -1), ('Length', 1))))


def _schematic_wire_pin_pad(old, saved, footprint, pads):
    first, last = (pin.get('Pad') for pin in (old, saved))
    if not isinstance(first, Record):
        return True
    raw = pads.get(last.get('Id'))
    if raw is None:
        return False
    a, b = first.parent.parent, last.parent.parent
    if (a.child('Pads').child_count('Pad') != b.child('Pads').child_count('Pad')
            or any(a.get(field) != b.get(field) for field in ('Name', 'Type', 'PatternOrientation'))
            or footprint.scalar('Name') != b['Name']
            or raw.scalar('Number', '') != last['StringNumber'] or raw.scalar('Note', '') != last['Name']):
        return False
    scale = LengthUnits(_xml_key(footprint.parent.parent, 'Units'))
    return all(footprint_wire_coordinate_matches(first[axis], last[axis], a['Origin'+axis],
               b['Origin'+axis], raw, footprint.child('Origin'), scale, axis) for axis in 'XY')


def _wire_pin_delay_defaults(before, after, raw, retained, reopened, units, *, pcb, footprint=None):
    if any(before[field] != after[field] for field in PCB_CACHE_PART_IDENTITY):
        return {}
    if not pcb and raw:
        part = raw[0].parent.parent
        if (part.scalar('Name', '') or '', part.scalar('PartName', '') or '', _xml_key(part, 'RefDes') or '') != (
                after['Name'], after['PartName'], after['RefDes']):
            return {}
    pads = {}
    if not pcb and footprint is not None and _xml_key(footprint.parent.parent, 'Units') is not None:
        written = [(_xml_key(pad, 'Id'), pad) for pad in footprint.select('Pads/Pad')]
        counts = Counter(key for key, _ in written)
        pads = {key: pad for key, pad in written if type(key) is int and counts[key] == 1}
    matched = {}
    for row, old, saved in zip(raw, retained, reopened, strict=True):
        if (not _wire_cached_zero_delay(row, old, saved, units, explicit=not pcb)
                or not _same_xml_pin_pad(old, saved, row)
                or (not pcb and (type(_xml_key(row, 'PadId')) is not int
                                 or not _schematic_wire_pin_pad(old, saved, footprint, pads)))):
            continue
        matched[saved.path+'/SignalDelay'] = old.path+'/SignalDelay'
    return matched


def project_xml_inactive_members(before, after, left, right, owners, *, family, load_wire,
                                 checked_delays=(), verified_labels=(), notices=None):
    """Align the surviving members of each verified compacted cache table."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}, {}, {}
    pcb = family == 'pcb'
    design = 'Board' if pcb else 'Schematic'
    candidates = defaultdict(set)
    for path in owners:
        if (match := _MEMBER.fullmatch(path)) is not None and match['design'] == design:
            table = match['table'] or match['dimensions'] or match['holes']
            candidates[match['definition'], int(match['slot'])-1, int(match['variant'])-1, table].add(path)
    for path, fact in right.items():
        if (path.endswith('/SignalDelay') and fact == _ZERO_PIN_DELAY and path not in left and path not in checked_delays
                and (match := _MEMBER.fullmatch(path.removesuffix('/SignalDelay'))) is not None
                and match['design'] == design and match['table'] == 'Pins'):
            candidates.setdefault((match['definition'], int(match['slot'])-1, int(match['variant'])-1, 'Pins'), set())
    if not candidates:
        return {}, {}, {}

    designs = tuple(doc.one('/'+design) for doc in (before, after))
    tree = load_wire()
    written = tree.select('/Source/Library/Components/Component')
    parts = written_pcb_cache_slots(designs, written) if pcb else _schematic_cache_slots(designs, tree, written)
    libraries = tree.select('/Source/Library')
    units = _xml_key(libraries[0], 'Units') if len(libraries) == 1 else None
    physical_owners = {path for path, _, _, table in candidates if table in ('Dimensions', 'Holes')}
    pcb_patterns = (_xml_unique_keys(tree, '/Source/Library/Library/Patterns/Pattern', 'PatternStyle')
                    if pcb and physical_owners else {})
    footprint_owners = physical_owners | {path for path, _, _, table in candidates if table == 'Pins'}
    schematic_patterns = _dchxml_cached_patterns(tree, footprint_owners) if not pcb else {}

    pin_rule = _PCB_PIN_RULE if pcb else _PIN_RULE
    delay_rule = PCB_XML_CACHED_PIN_DELAY_DEFAULT if pcb else SCHEMATIC_XML_CACHED_PIN_DELAY_DEFAULT
    omitted, tables = set(), {}
    restored_delays = {}
    shifted_labels = {}
    verified_font_drawings = set()
    label_conflicts = (notices or {}).get(SCHEMATIC_PIN_LABEL_CONFLICT, ())
    inactive_assignments = (notices or {}).get(SCHEMATIC_INACTIVE_PAD_ASSIGNMENT, ())
    for (definition, slot, variant, table), notified in candidates.items():
        if not 0 <= slot < len(parts) or not 0 <= variant < len(parts[slot]):
            continue
        physical = table in ('Dimensions', 'Holes')
        owner = 'Pattern' if physical else 'Part'
        first, last = (doc.select(definition+'/'+owner) for doc in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        members = {'Pins': 'Pins/Pin', 'Shapes': 'Shapes/Shape', 'Dimensions': 'Dimensions/Dimension',
                   'Holes': 'Holes/Hole'}[table]
        all_members, survivors = (part[0].select(members) for part in (first, last))
        inactive = {row.path for row in all_members if not row['Enabled'] and not row.incoming()}
        if table == 'Holes':
            if not pcb and all_members and survivors and not survivors[0]['Enabled']:
                edges = (all_members[0], all_members[-1], survivors[0], survivors[-1])
                if any(not _empty_footprint_hole(row, pcb=pcb) for row in edges):
                    continue
                if [row.path for row in survivors if not row['Enabled']] != [survivors[0].path, survivors[-1].path]:
                    continue
                inactive.difference_update((all_members[0].path, all_members[-1].path))
            if (not notified <= inactive or len(all_members) - len(inactive) != len(survivors)
                    or any(row.path in inactive - notified and not _empty_footprint_hole(row, pcb=pcb)
                           for row in all_members)):
                continue
        elif inactive != notified:
            continue
        retained = [row for row in all_members if row.path not in inactive]
        if physical:
            if pcb:
                selector = parts[slot][variant].child('Pattern')
                footprint = pcb_patterns.get(_xml_key(selector, 'Style')) if selector is not None else None
            else:
                footprint = schematic_patterns[definition][1] if definition in schematic_patterns else None
            match = _wire_dimensions_match if table == 'Dimensions' else _wire_holes_match
            if footprint is None or not match(footprint, retained, survivors, first[0], last[0]):
                continue
            rule = _HOLE_RULE if table == 'Holes' else _PCB_DIMENSION_RULE if pcb else _DIMENSION_RULE
        elif table == 'Pins':
            raw = parts[slot][variant].select(members)
            labels = {}
            if label_conflicts and len(retained) == len(survivors):
                labels = {old.path+'/StringNumber': saved.path+'/StringNumber'
                          for old, saved in zip(retained, survivors, strict=True)
                          if old.path != saved.path and old.path in label_conflicts
                          and schematic_pin_label_matches(old, saved, 'dchxml',
                                                          inactive_assignment=old.path in inactive_assignments)}
            matched_labels = set(verified_labels) | labels.keys() if labels else verified_labels
            if not _wire_pins_match(raw, retained, survivors, verified_labels=matched_labels):
                continue
            shifted_labels.update(labels)
            if units is not None:
                footprint = schematic_patterns[definition][1] if definition in schematic_patterns else None
                restored_delays.update(_wire_pin_delay_defaults(first[0], last[0], raw, retained, survivors,
                                                                LengthUnits(units), pcb=pcb, footprint=footprint))
            rule = pin_rule
        else:
            if units is None:
                continue
            scale = LengthUnits(units)
            raw = parts[slot][variant].select(members)
            if not _wire_drawings_match(raw, retained, survivors, scale):
                continue
            if pcb and all(first[0].get(field) == last[0].get(field) for field in PCB_CACHE_PART_IDENTITY):
                for index, (old, saved, wire) in enumerate(zip(retained, survivors, raw, strict=True)):
                    if _pcb_cached_geometric_drawing(old, saved, wire, index, scale, None):
                        verified_font_drawings.add(saved.path)
            rule = _PCB_DRAWING_RULE if pcb else _DRAWING_RULE
        if inactive:
            omitted.update(inactive)
            tables[all_members[0].parent.path] = (tuple(row.path for row in all_members), tuple(row.path for row in retained), rule)

    shifted = {}
    projected = disabled_library_projection(before, omitted, _MEMBER, source_paths=shifted)
    if projected is None:
        additions = {path for path in restored_delays if path not in left and right.get(path) == _ZERO_PIN_DELAY}
        return dict.fromkeys(additions, delay_rule), {}, {}
    aligned_left, aligned_right = model_changes(projected, after)
    rules, exposed = compare_omitted_members(left, right, model_changes(before, projected),
                                             (aligned_left, aligned_right), {}, omission_rule=pin_rule, compound_rule=pin_rule)
    for path in rules:
        if (match := _COLLECTION.search(path)) is not None and (table := tables.get(path[:match.end()-1])):
            rules[path] = table[2]
    for path in aligned_left.keys() | aligned_right.keys():
        if ((match := _COLLECTION.search(path)) is not None
                and remap_sibling_path(path, shifted, path[:match.end()-1]) != path):
            # At the same output position, the unaligned comparison may use
            # a different pin or drawing. Show the surviving member's change.
            side = aligned_left.get(path), aligned_right.get(path)
            if side[0] != side[1]:
                exposed[path] = side
    paths = {}
    for path, (first, _) in exposed.items():
        if (match := _COLLECTION.search(path)) is not None:
            table = path[:match.end()-1]
            if (source := remap_sibling_path(path, shifted, table)) != path:
                paths[path] = source
        if first and first[0] == 'reference' and (match := _COLLECTION.search(first[2])) is not None:
            table = first[2][:match.end()-1]
            if (target := remap_sibling_path(first[2], shifted, table)) != first[2]:
                paths[path, first[2]] = target
    for table, (all_members, retained, rule) in tables.items():
        path = table+'/@order'
        exposed[path] = ('order', '', all_members), ('order', '', retained)
        rules[path] = rule
    for path, source in restored_delays.items():
        if path not in aligned_left and aligned_right.get(path) == _ZERO_PIN_DELAY:
            rules[path] = delay_rule
            if path != source:
                exposed[path] = None, _ZERO_PIN_DELAY
                paths[path] = source
    for source, path in shifted_labels.items():
        if paths.get(path) == source:
            rules[path] = SCHEMATIC_PIN_LABEL_CONFLICT
    drawing_rules = {}
    for owner in verified_font_drawings:
        drawings = [doc.one(owner) for doc in (projected, after)]
        incoming = [{(row.path, ref.source.path, ref.name)
                     for row in drawing.walk(include_self=True) for ref in row.incoming()} for drawing in drawings]
        if incoming[0] != incoming[1]:
            continue
        drawing_rules.update((owner+'/'+field, _PCB_CACHED_GEOMETRIC_FONT_RULE) for field in _INACTIVE_FONT_DEFAULTS)
        if _pcb_inactive_symbol_angle(*drawings):
            drawing_rules[owner+'/TextAngle'] = _PCB_CACHED_SYMBOL_ANGLE_RULE
        # A geometric symbol can carry an empty compatibility text row in DIP.
        blank, written = (drawing.select('TextLine/pt') for drawing in drawings)
        if (len(blank) == 1 and not written and blank[0].get('Text') == ''
                and tuple(blank[0].field_names()) == ('Text',) and not blank[0].child_count()):
            for field in ('/@record', '/Text'):
                drawing_rules[blank[0].path+field] = _PCB_CACHED_GEOMETRIC_FONT_RULE
    compacted_drawings = tuple(table+'/' for table, (_, _, rule) in tables.items() if rule == _PCB_DRAWING_RULE)
    if compacted_drawings:
        parts = {table.removesuffix('/Shapes[1]/') for table in compacted_drawings}
        earlier, saved = ({path: fact for path, fact in side.items()
                           if path.startswith(compacted_drawings) or path.rpartition('/')[0] in parts}
                          for side in (aligned_left, aligned_right))
        lengths = pcb_xml_cached_symbol_lengths(projected, after, earlier, saved, load_wire)
        drawing_rules.update(pcb_cached_symbol_drawing_geometry(
            projected, after, earlier, saved, drawing_rules | lengths, load_wire=load_wire))
    for path, rule in drawing_rules.items():
        earlier, saved = aligned_left.get(path), aligned_right.get(path)
        if earlier != saved and exposed.get(path, (left.get(path), right.get(path))) == (earlier, saved):
            rules[path] = rule
    return rules, exposed, paths
