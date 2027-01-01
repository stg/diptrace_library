"""Verify PCB placement addresses, settings and saved pad geometry."""

from collections import Counter, defaultdict
from itertools import repeat
import re

from diptracelib import pattern_bounds
from diptracelib.common.measurements import LengthUnits, UNIT_NAMES

from .acceptance import (
    LEGACY_PCB_PAD_MEMBERSHIP_PROFILES, PCB_PAD_ANGLE_GRID, PCB_PLACEMENT_ANGLE_GRID, _PCB_DISABLED, _PCB_PLACED_EXTENT, _PCB_PLACED_PATH, _PCB_XML_EMPTY_PAD_TABLES, _asc_scalar,
    _exact_xml_length, _number_equals, _pcb_markings_rotate, _pcb_rotation, _pcb_xml_placed_anchor_fields, _reflected_angle,
    _same_pcb_world_anchor, _xml_attribute, _xml_contents, _xml_key,
    _wire_grid, _xml_pad_styles, _xml_unique_keys,
)
from .asc_frames import asc_placement_frame
from .asc_slots import asc_empty_hole_slot, pcb_asc_empty_shape_slot
from .pcb_drawing_precision import (
    _placed_drawing_vertices_match, _placed_world_positions, _printed_pose_angle, _printed_xy, _wire_number,
)
from .pcb_placement_precision import (
    _DIP_PLACEMENT_GRID, _POSITIONAL_PAD_GRID, _XML_FOOTPRINT_SIZES, _XML_PLACED_LENGTH_FIELDS, _asc_mounting_hole, _hole_grid_values,
    _placement_anchors, _placement_candidates,
    _placement_identity, _projected_placement_anchors, _same_relative_position, _wire_number as _grid_number, pcb_xml_declared_footprint_lengths,
    pcb_xml_remeasured_placement_extents, positional_pad_contour_grid, positional_placement_frame,
    positional_placement_point,
)
from .project_xml_inactive_members import (
    _pcb_xml_pad_contour_units, _pcb_xml_pad_drill_units, asc_positional_pad_roster, changed_pad_targets,
    pcb_xml_default_pad_units, pcb_xml_pad_terminal_units, saved_pad_grid_length,
)


_OWNER = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})/(?P<field>.+)')
_ASC_ANCHOR = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})(?:(?P<pad>/Pattern\[1\]/Pads\[1\]/Pad\[\d+\])?/[XY]'
                         r'|/Pattern\[1\]/Origin[XY])')
_PAD_ID = re.compile(r'Pattern\[1\]/Pads\[1\]/Pad\[\d+\]/Id')
_PAD_CONTOUR_VERTEX = re.compile(r'(?P<pad>Pattern\[1\]/Pads\[1\]/Pad\[\d+\])/PadPoints_New\[1\]/pt\[\d+\]/[XY]')
_DEFAULT_PAD_CONTOUR_VERTEX = re.compile(r'Pattern\[1\]/PadPoints\[1\]/pt\[\d+\]/[XY]')
_PAD_OPTION = re.compile(r'(?P<pad>Pattern\[1\]/Pads\[1\]/Pad\[\d+\])/(?P<field>.+)')
_MOUNTING_HOLE = re.compile(r'Pattern\[1\]/Holes\[1\]/Hole\[1\]/(?:Diam|HoleDiam|Group)')
_PLACED_HOLE_LENGTH = re.compile(r'Pattern\[1\]/Holes\[1\]/Hole\[\d+\]/(?:X|Y|Diam|HoleDiam)')
_PAD_DETAIL = re.compile(
    rf'(?P<placement>{_PCB_PLACED_PATH})/Pattern\[1\](?P<pad>/Pads\[1\]/Pad\[\d+\])?'
    r'/(?:(?P<terminal>PadTerminal\[\d+\])/(?:X|Y|ShapeWidth|ShapeHeight)'
    r'|CustomSpokes\[1\]/(?P<spoke>CustomSpoke\[\d+\])/Width)')
_CATEGORY_TYPES = 'Component_CategoryTypes[1]/@record'
_EMPTY_CATEGORY = {
    'Component_CategoryIndex': ('integer', '', -1),
    'Component_CategoryName': ('text', '', ''),
    _CATEGORY_TYPES: ('record', '', 'Classifications'),
}
_CATEGORY_RULE = 'pcb-xml-empty-placed-classification'
_PAD_KEY_RULE = 'pcb-xml-placed-pad-keys'
_PAD_STACK_RULE = 'pcb-xml-placed-pad-stack-units'
_PAD_DRILL_RULE = 'pcb-xml-placed-pad-drill-units'
_PAD_CONTOUR_RULE = 'pcb-xml-placed-pad-contour-units'
_PAD_COORDINATE_RULE = 'pcb-xml-placed-pad-position-units'
_PAD_FRAME_RULE = 'pcb-xml-recentered-placed-pad-position'
_PAD_ANGLE_RULE = 'pcb-xml-placed-pad-reflection'
_PLACEMENT_XML_UNITS = 'pcb-xml-placed-coordinate-units'
_PLACEMENT_XML_FRAME = 'pcb-xml-compensated-placement-frame'
_FIXED_MARKING_XML_UNITS = 'pcb-xml-fixed-marking-position-units'
_FIXED_MARKING_COORDINATE = re.compile(r'(RefDes|Name|Value|Pattern|Manufacturer|Datasheet)_(Silk|Assy)[XY]')
_PLACEMENT_LENGTH = ('number', 'shared length')
_PAD_LABEL = ('Name', 'StringNumber')
_PAD_GEOMETRY = ('SurfacePad', 'Sided', 'PadShape_New', 'PadAngle', 'PadCorner')
_PAD_IDENTITY = (*_PAD_LABEL, *_PAD_GEOMETRY)
_SIDE_FIELDS = ('BottomSide', 'Flipped', 'HorizontalFlip')
_STACK_SIZE = (('PadWidth_New', 'Width'), ('PadHeight_New', 'Height'))
_POSITIONAL_PAD_KEY_RULE = 'pcb-positional-placed-pad-keys'
_ASC_REBASED_PIVOT = 'pcb-asc-compensated-placement-frame'
_ASC_REOPENED_FRAME = 'pcb-asc-reopened-placement-frame'
_POSITIONAL_PAD_FRAME = 'pcb-positional-placed-pad-frame'
_TERMINAL_GRID = 'pcb-positional-terminal-grid'
_SPOKE_GRID = 'pcb-positional-custom-spoke-grid'
_TERMINAL_LENGTHS = ('X', 'Y', 'ShapeWidth', 'ShapeHeight')
_TERMINAL_SELECTORS = ('Type', 'Angle', 'ShapeCorner')
_POSITIONAL_PAD_LENGTHS = ('PadWidth_New', 'PadHeight_New', 'PadShape_X', 'PadShape_Y', 'PadHole', 'PadHoleH', 'PadCorner')
_POSITIONAL_EMPTY_PAD_OPTIONS = 'pcb-positional-empty-pad-option-table'
_ASC_UNASSIGNED_PAD_SHIELD = 'pcb-asc-unassigned-pad-shield'
_POSITIONAL_EMPTY_CLASSIFICATION = 'pcb-positional-empty-placed-classification'
_DIP_PLACEMENT_MARKING_DEFAULTS = 'pcb-dip-placement-marking-defaults'
_ASC_PLACEMENT_GRID = 'pcb-asc-placement-coordinate-grid'
_ASC_PLACEMENT_FRAME_GRID = 'pcb-asc-compensated-placement-grid'
_DIP_EMPTY_METADATA_MARKING = 'pcb-dip-empty-metadata-marking'
_DIP_HIDDEN_MARKING_DEFAULTS = 'pcb-dip-hidden-marking-defaults'
_DIP_EMPTY_PLACEMENT_LIBRARY_PATH = 'pcb-dip-empty-placement-library-path'
_MOUNTING_HOLE_MARKING_FONT_DEFAULTS = 'pcb-xml-mounting-hole-marking-font-defaults'
_MOUNTING_HOLE_HIDDEN_MARKING_DEFAULTS = 'pcb-xml-mounting-hole-hidden-marking-defaults'
_MOUNTING_HOLE_DIAMETERS = 'pcb-xml-mounting-hole-diameter-units'
_PLACED_HOLE_UNITS = 'pcb-xml-placed-footprint-hole-units'
_MOUNTING_HOLE_UNASSIGNED_GROUP = 'pcb-xml-mounting-hole-unassigned-group'
_MOUNTING_HOLE_EMPTY_PATH = 'pcb-xml-mounting-hole-empty-library-path'
_STATIC_VIA_EMPTY_PATH = 'pcb-xml-static-via-empty-library-path'
_MOUNTING_HOLE_EXTENT = 'pcb-xml-mounting-hole-outer-extent'
_STATIC_VIA_HIDDEN_MARKING_DEFAULTS = 'pcb-xml-static-via-hidden-marking-defaults'
_VIA_EMPTY_FOOTPRINT = 'pcb-positional-static-via-empty-footprint'
_VIA_STYLE_GRID = 'pcb-positional-static-via-style-grid'
PCB_ASC_VIA_PAD_INHERITANCE = 'pcb-asc-static-via-pad-inheritance'
_POSITIONAL_TEMPLATE_PAD_GRID = 'pcb-positional-template-pad-grid'
_POSITIONAL_TEMPLATE_DRILL_GRID = 'pcb-positional-template-drill-grid'
_ASC_UNASSIGNED_COMPONENT_SHIELD = 'pcb-asc-unassigned-component-shield'
_MARKING_DEFAULTS = dict.fromkeys(('CustomMarkingFont', 'MarkingFontAll'), ('boolean', '', False))
_METADATA_MARKINGS = {'Manufacturer': 'Pattern_Manufacturer', 'Datasheet': 'Datasheet'}
_MARKING_OFFSETS = {
    **dict.fromkeys(('Align', 'Horz', 'Vert'), ('integer', '', 0)),
    **dict.fromkeys(('X', 'Y'), ('number', 'shared length', 0.)),
    'Angle': ('number', 'radians', 0.),
}
_METADATA_MARKING_DEFAULTS = {label+'_'+side+field: fact
                             for label in _METADATA_MARKINGS for side in ('Silk', 'Assy')
                             for field, fact in _MARKING_OFFSETS.items()}
_HIDDEN_MARKING_FIELDS = {label+'_'+side: {label+'_'+side+field: fact for field, fact in _MARKING_OFFSETS.items()}
                          for label in ('RefDes', 'Name', 'Value', 'Pattern') for side in ('Silk', 'Assy')}
_HIDDEN_MARKING_DEFAULTS = {field: fact for offsets in _HIDDEN_MARKING_FIELDS.values() for field, fact in offsets.items()}
_OMITTABLE_MARKING_DEFAULTS = _MARKING_DEFAULTS | _METADATA_MARKING_DEFAULTS | _HIDDEN_MARKING_DEFAULTS
_EMPTY_LIBRARY_PATH = dict.fromkeys(('LibPath', 'LibPath_Variable'), ('text', '', ''))
_VIA_ASC_TABLES = {'Holes': 'PcbHoles', 'Shapes': 'PcbPatternDrawings', 'Pattern_CategoryTypes': 'Classifications',
                   'PossibleNames': 'PossibleNames'}
_VIA_ASC_DEFAULTS = {f'Pattern[1]/{name}[1]/@record': ('record', '', kind) for name, kind in _VIA_ASC_TABLES.items()}
_VIA_DIP_DEFAULTS = _VIA_ASC_DEFAULTS | {
    'Pattern[1]/PadPoints[1]/@record': ('record', '', 'Points'),
    'Pattern[1]/Pattern_CategoryIndex': ('integer', '', -1),
    'Pattern[1]/Pattern_CategoryName': ('text', '', ''),
}
_VIA_PAD_DIMENSIONS = {'PadWidth_New': 'Size', 'PadHeight_New': 'Size', 'PadHole': 'HoleSize', 'PadHoleH': 'HoleSize'}
_VIA_BODY_DIMENSIONS = ('Width', 'Height', 'PadWidth', 'PadHeight')
_XML_VIA_EMPTY = _VIA_DIP_DEFAULTS | {'Pattern[1]/Dimensions[1]/@record': ('record', '', 'PcbPatternDimensions')}
_XML_VIA_LENGTHS = ({'Pattern[1]/'+field for field in _VIA_BODY_DIMENSIONS}
                    | {'Pattern[1]/Pads[1]/Pad[1]/'+field for field in _VIA_PAD_DIMENSIONS})
_XML_VIA_PAD = 'Pattern[1]/Pads[1]/Pad[1]/'
_XML_VIA_LABELS = {_XML_VIA_PAD+field for field in _PAD_LABEL}
_XML_VIA_REMOVED_TABLES = {_XML_VIA_PAD+name+'/@record' for name in _PCB_XML_EMPTY_PAD_TABLES}
_XML_VIA_SHIELD = _XML_VIA_PAD+'ShieldGroup'
_XML_VIA_CHANGED_FIELDS = _XML_VIA_LENGTHS | _XML_VIA_LABELS
_XML_VIA_CHANGED_SUFFIXES = tuple('/'+field for field in _XML_VIA_CHANGED_FIELDS)
_XML_VIA_EMPTY_FOOTPRINT = 'pcb-xml-static-via-empty-footprint'
_XML_VIA_STYLE_UNITS = 'pcb-xml-static-via-style-units'
_XML_VIA_TEMPLATE_DRILL = 'pcb-xml-static-via-template-drill-units'
PCB_XML_VIA_GENERATED_PAD_NUMBER = 'pcb-xml-static-via-generated-pad-number'
PCB_XML_PAD_INHERITANCE = 'pad-style-inheritance'
_VIA_MASK_OVERRIDES = {'CustomSwell': 'CustomSwell_New', 'CustomShrink': 'CustomShrink_New'}
_TEMPLATE_DRILLS = ('PadHole', 'PadHoleH')
_XML_PAD_TRACKED_FIELDS = ('PadAngle', *_TEMPLATE_DRILLS)
_TEMPLATE_PAD_DIMENSIONS = {'Pattern[1]/'+field for field in ('PadWidth', 'PadHeight', *_TEMPLATE_DRILLS)}
_UNASSIGNED_SHIELD = ('integer', '', -1)
_LIBRARY = '/Source/Library/Library'


def _classification_omitted(first, last, wire, left, right):
    owner = first.path+'/'
    table = owner+_CATEGORY_TYPES
    if (first.child_count('Component_CategoryTypes') != 1 or first.child('Component_CategoryTypes').child_count()
            or last.child_count('Component_CategoryTypes') or left.get(table) != _EMPTY_CATEGORY[_CATEGORY_TYPES]
            or table in right):
        return {}
    category = wire.child('Category')
    if category is not None:
        name = category.scalar('Name', '')
        if name == ():
            name = ''
        if (category.child('CategoryTypes') is None
                and first.get('Component_CategoryName') == last.get('Component_CategoryName') == name
                and first.get('Component_CategoryIndex') == last.get('Component_CategoryIndex') == _xml_key(category, 'Index')):
            return {table: _CATEGORY_RULE}
        return {}
    paths = {owner+field: fact for field, fact in _EMPTY_CATEGORY.items()}
    if (last.has('Component_CategoryName') or last.has('Component_CategoryIndex')
            or any(left.get(path) != fact or path in right for path, fact in paths.items())):
        return {}
    return dict.fromkeys(paths, _CATEGORY_RULE)


def _xml_hidden_marking_defaults(first, last, wire, left, right, rule):
    owner = first.path+'/'
    rules = {}
    for label in ('RefDes', 'Name', 'Value', 'Pattern', *_METADATA_MARKINGS):
        if wire.child(label+'Marking') is not None:
            continue
        prefixes = (label+'_Silk', label+'_Assy')
        offsets = {prefix+name: fact for prefix in prefixes for name, fact in _MARKING_OFFSETS.items()}
        if (any(part.get(prefix+'Show') != 2 for part in (first, last) for prefix in prefixes)
                or any(part.get(field, 0) != 0 for part in (first, last) for field in offsets)):
            continue
        rules.update((owner+field, rule) for field, fact in offsets.items()
                     if left.get(owner+field) == fact and owner+field not in right)
    return rules


def _xml_empty_library_path(first, last, wire, rule):
    if wire.child('LibPath') is None and all(first.get(field, '') == '' and not last.has(field)
                                             for field in _EMPTY_LIBRARY_PATH):
        return {first.path+'/'+field: rule for field in _EMPTY_LIBRARY_PATH if first.has(field)}
    return {}


def _mounting_hole_marking_defaults(first, last, wire, left, right):
    if _xml_key(wire, 'Type') != 'MtHole' or any(part.one('Pattern')['Type'] != 15 for part in (first, last)):
        return {}
    owner = first.path+'/'
    rules = _xml_hidden_marking_defaults(first, last, wire, left, right, _MOUNTING_HOLE_HIDDEN_MARKING_DEFAULTS)
    if all(first.get(field, False) == last.get(field, False) for field in _MARKING_DEFAULTS):
        rules.update((owner+field, _MOUNTING_HOLE_MARKING_FONT_DEFAULTS) for field, fact in _MARKING_DEFAULTS.items()
                     if wire.child(field) is None and left.get(owner+field) == fact and owner+field not in right)
    return rules


def _xml_via_anchor(row, units=None):
    if row.one('Pattern')['Type'] != 16 or not row['Enabled']:
        return None
    identity, position, style = _via_anchor(row)
    if style is None:
        return None
    if units is not None:
        position = tuple(units.to_shared(units.from_shared(value)) for value in position)
    return identity, position, style


def _xml_mounting_hole_anchor(row, units=None):
    if row.one('Pattern')['Type'] != 15 or not row['Enabled']:
        return None
    position = _xy(row)
    if units is not None:
        position = tuple(units.to_shared(units.from_shared(value)) for value in position)
    return _placement_identity(row), position


def _xml_pivot_matches(first, last, wire, units):
    return all(_exact_xml_length(_xml_attribute(wire, axis), first[axis], last[axis], units, sign)
               for axis, sign in (('X', 1), ('Y', -1)))


def _matching_static_via(first, last, wire, units, anchors):
    if _xml_key(wire, 'Type') != 'Via':
        return False
    earlier, saved = _xml_via_anchor(first, units), _xml_via_anchor(last)
    if earlier is None or earlier != saved or any(count[earlier] != 1 for count in anchors):
        return False
    style = last.target('Via')
    return _xml_key(wire, 'ViaStyle') == style.ordinal and _xml_pivot_matches(first, last, wire, units)


def _mounting_hole_fields(first, last, wire, template, units, anchors):
    """Return verified changes, or None when the physical placement cannot be matched."""
    earlier, saved = _xml_mounting_hole_anchor(first, units), _xml_mounting_hole_anchor(last)
    if (earlier is None or earlier != saved or any(count[earlier] != 1 for count in anchors)
            or _xml_key(wire, 'Type') != 'MtHole' or not _xml_placement_orientation_matches(first, last, wire)
            or not _xml_pivot_matches(first, last, wire, units)):
        return None
    a, b = (placement.one('Pattern') for placement in (first, last))
    if (not _xml_placement_template_matches(a, b, template) or template.child('Groups') is not None
            or any(owner.child_count('Pattern_Groups') and owner.one('Pattern_Groups').child_count() for owner in (a, b))):
        return None
    original, reopened, declarations = (row.select('Holes/Hole') for row in (a, b, template))
    if not len(original) == len(reopened) == len(declarations) == 1:
        return None
    old, new, declared = original[0], reopened[0], declarations[0]
    key, locked = (_xml_key(declared, field) for field in ('Id', 'Locked'))
    origin = template.child('Origin')
    if (type(key) is not int or key < 0 or origin is None or not old['Enabled'] or not new['Enabled']
            or not old['Locked'] == new['Locked'] == locked or declared.child('Group') is not None
            or old['Group'] not in (-1, 0) or new['Group'] != -1
            or {(ref.source.path, ref.name) for ref in old.incoming()} != {(ref.source.path, ref.name) for ref in new.incoming()}
            or any(not _exact_xml_length(_xml_attribute(origin, axis), a['Origin'+axis], b['Origin'+axis], units, sign)
                   or not _exact_xml_length(_xml_attribute(declared, axis), old[axis], new[axis], units, sign)
                   for axis, sign in zip('XY', (-1 if first.get('BottomSide', False) else 1, -1), strict=True))):
        return None
    diameters = ('Diam', 'HoleDiam')
    if any(old[field] <= 0 or not _exact_xml_length(
            _xml_attribute(declared, field), old[field], new[field], units) for field in diameters):
        return None
    rules = {new.path+'/'+field: _MOUNTING_HOLE_DIAMETERS for field in diameters if old[field] != new[field]}
    drill, outer = old['HoleDiam'], old['Diam']
    if a['Width'] == a['Height'] == drill < outer:
        declared_drill = units.to_shared(units.from_shared(drill))
        for axis in ('Width', 'Height'):
            extent = _xml_attribute(template, axis)
            if (b[axis] == new['Diam'] and b[axis] != drill
                    and (_exact_xml_length(extent, outer, new['Diam'], units)
                         or _exact_xml_length(extent, drill, declared_drill, units))):
                rules[b.path+'/'+axis] = _MOUNTING_HOLE_EXTENT
    if old['Group'] == 0:
        rules[new.path+'/Group'] = _MOUNTING_HOLE_UNASSIGNED_GROUP
    rules.update(_xml_empty_library_path(first, last, wire, _MOUNTING_HOLE_EMPTY_PATH))
    return rules


def _xml_indexed_records(tree, path):
    rows = [(_xml_key(row, 'Id'), row) for row in tree.select(path)]
    counts = Counter(key for key, _ in rows)
    return {key: row for key, row in rows if type(key) is int and key >= 0 and counts[key] == 1}


def _via_pad_options_match(wire, old, new, units):
    fields = [field.kind for field in wire.children()]
    if (wire.arguments or len(fields) != len(set(fields)) or set(fields) - {'Id', 'NetId', 'MaskPaste', 'DefStyle'}
            or ('DefStyle' in fields and _xml_key(wire, 'DefStyle') is not new['Standard'])):
        return False
    mask = wire.child('MaskPaste')
    if mask is None:
        return True
    overrides = [field.kind for field in mask.children()]
    return (not mask.arguments and len(overrides) == len(set(overrides))
            and all(name in _VIA_MASK_OVERRIDES for name in overrides)
            and all(_exact_xml_length(_xml_attribute(mask, name), old[field], new[field], units)
                    for name, field in _VIA_MASK_OVERRIDES.items() if name in overrides))


def _matching_through_via_style(first, last, written_style, units):
    if written_style is None:
        return None
    old_style, style = (part.target('Via') for part in (first, last))
    if (not old_style['Through'] or not style['Through']
            or not old_style['Name'] == style['Name'] == written_style.scalar('Name', '')
            or any(not _exact_xml_length(_xml_attribute(written_style, field), old_style[field], style[field], units)
                   for field in ('Size', 'HoleSize'))):
        return None
    return old_style, style


def _static_via_dimensions(original, saved, old, new, selected):
    old_style, style = selected
    dimensions = [(original, saved, field, 'Size') for field in _VIA_BODY_DIMENSIONS]
    dimensions.extend((old, new, field, selector) for field, selector in _VIA_PAD_DIMENSIONS.items())
    if any(a[field] != old_style[selector] or b[field] != style[selector] for a, b, field, selector in dimensions):
        return None
    return {b.path+'/'+field: _XML_VIA_STYLE_UNITS for a, b, field, _ in dimensions if a[field] != b[field]}


def _reported_via_inheritance(old, new, wire, reported_pads):
    return (old.path in reported_pads and old['Standard'] is True and new['Standard'] is False
            and wire.child('DefStyle') is None)


def _static_via_label_projection(old, new):
    a, b = (tuple(pad[field] for field in _PAD_LABEL) for pad in (old, new))
    if a == b:
        return {}
    if a not in (('', ''), ('1', '')) or b != ('', '1'):
        return None
    return {new.path+'/'+field: PCB_XML_VIA_GENERATED_PAD_NUMBER
            for field in _PAD_LABEL if old[field] != new[field]}


def _static_via_omitted_options(old, new):
    rules = {}
    for tag in _PCB_XML_EMPTY_PAD_TABLES:
        field = tag.removesuffix('[1]')
        table = old.child(field)
        if table is not None and not table.child_count() and not new.child_count(field):
            rules[old.path+'/'+tag+'/@record'] = 'pcb-xml-empty-pad-option-table'
    if not old.has('ShieldGroup') and new.get('ShieldGroup') == -1:
        rules[new.path+'/ShieldGroup'] = 'pcb-xml-unassigned-placement-shield'
    return rules


def _implicit_via_footprint_fields(first, last, wire, written_style, units, left, right, reported_pads):
    selected = _matching_through_via_style(first, last, written_style, units)
    if selected is None:
        return {}
    original, saved = (part.one('Pattern') for part in (first, last))
    old_pads, new_pads = (pattern.select('Pads/Pad') for pattern in (original, saved))
    records = wire.select('Pads/Pad')
    if not len(old_pads) == len(new_pads) == len(records) == 1:
        return {}
    old, new, record = old_pads[0], new_pads[0], records[0]
    labels = _static_via_label_projection(old, new)
    if (labels is None or not _via_pad_options_match(record, old, new, units)
            or old.has('Id') or new.has('Id') or _xml_key(record, 'Id') != 1
            or not old['NetNumber'] == new['NetNumber'] == _xml_key(record, 'NetId')
            or any(original[field] != saved[field] for field in ('OriginX', 'OriginY'))
            or any(old[field] != new[field] for field in (*_PAD_GEOMETRY, 'X', 'Y'))
            or not _same_effective_blind_layers(old, new)
            or {(ref.source.path, ref.name) for ref in old.incoming()} != {(ref.source.path, ref.name) for ref in new.incoming()}
            or any(left.get(old.path+'/'+field) != right.get(new.path+'/'+field) for field in ('Net', 'DirectNet'))):
        return {}
    rules = _static_via_dimensions(original, saved, old, new, selected)
    if rules is None:
        return {}
    rules.update(labels)
    rules.update(_static_via_omitted_options(old, new))
    if _reported_via_inheritance(old, new, record, reported_pads):
        rules[new.path+'/Standard'] = PCB_XML_PAD_INHERITANCE
    for field, default in _XML_VIA_EMPTY.items():
        path = first.path+'/'+field
        if left.get(path) != default or path in right:
            continue
        name = field.removeprefix('Pattern[1]/').removesuffix('[1]/@record')
        if field.endswith('/@record'):
            table = original.child(name)
            if table is None or table.child_count() or saved.child_count(name):
                continue
        elif saved.has(name):
            continue
        rules[path] = _XML_VIA_EMPTY_FOOTPRINT
    return rules


def _explicit_via_fields(first, last, wire, template, written_style, styles, units, changed_targets, reported_pads):
    selected = _matching_through_via_style(first, last, written_style, units)
    if (selected is None or any(written_style.child(field) is not None for field in ('Lay1', 'Lay2'))
            or not _xml_placement_orientation_matches(first, last, wire)):
        return {}
    a, b = (placement.one('Pattern') for placement in (first, last))
    if (not _xml_placement_template_matches(a, b, template)
            or any(owner['Origin'+axis] != 0 for owner in (a, b) for axis in 'XY')):
        return {}
    earlier, saved, overrides, declarations = (row.select('Pads/Pad') for row in (a, b, wire, template))
    if not len(earlier) == len(saved) == len(overrides) == len(declarations) == 1:
        return {}
    old, new, override, declaration = earlier[0], saved[0], overrides[0], declarations[0]
    labels = _static_via_label_projection(old, new)
    standard = _xml_key(override, 'DefStyle') if override.child('DefStyle') is not None else False
    inherited = _reported_via_inheritance(old, new, override, reported_pads)
    if (labels is None or (labels and declaration.child('Note') is not None)
            or old.has('Id') or new.has('Id') or new.path in changed_targets
            or not _xml_key(override, 'Id') == _xml_key(declaration, 'Id') == 1
            or new['Standard'] != standard or (old['Standard'] != new['Standard'] and not inherited)
            or any(pad['EffectiveBlindLayers'] for pad in (old, new)) or override.child('BlindLay') is not None
            or any(old[field] != new[field] for field in _PAD_GEOMETRY)
            or not _placed_pad_angle_matches(old, new, declaration, first.get('BottomSide', False))
            or not _placed_pad_net_matches(old, new, override)
            or (declaration.scalar('Number', '') or '') != new['StringNumber']
            or any(old[axis] != 0 or new[axis] != 0 or not _exact_xml_length(
                _xml_attribute(declaration, axis), old[axis], new[axis], units) for axis in 'XY')
            or any(pad[field] != style['HoleSize'] for pad, style in zip((old, new), selected, strict=True)
                   for field in _TEMPLATE_DRILLS)):
        return {}
    style = styles.get(_xml_key(declaration, 'Style'))
    rules = _pcb_xml_pad_drill_units(old, new, style, units, _XML_VIA_TEMPLATE_DRILL)
    stack = style.child('MainStack') if style is not None else None
    if (stack is None or _xml_key(style, 'Type') != 'Through' or _xml_key(style, 'HoleType') != 'Round'
            or _xml_key(stack, 'Shape') != 'Ellipse' or not _via_pad_options_match(override, old, new, units)
            or {(ref.source.path, ref.name) for ref in old.incoming()} != {(ref.source.path, ref.name) for ref in new.incoming()}
            or any(not _exact_xml_length(_xml_attribute(row, key), old[field], new[field], units)
                   for row, key, field in ((stack, 'Width', 'PadWidth_New'), (stack, 'Height', 'PadHeight_New'),
                                           (style, 'Hole', 'PadHole'), (style, 'HoleH', 'PadHoleH')))):
        return rules
    dimensions = _static_via_dimensions(a, b, old, new, selected)
    if dimensions is None:
        return rules
    for path, rule in dimensions.items():
        rules[path] = _XML_VIA_TEMPLATE_DRILL if path.endswith(('/PadHole', '/PadHoleH')) else rule
    rules.update(labels)
    rules.update(_static_via_omitted_options(old, new))
    if inherited:
        rules[new.path+'/Standard'] = PCB_XML_PAD_INHERITANCE
    return rules


def _same_pad_keys(pads, placed, template):
    keys = tuple(row.get('Id') for row in pads)
    return (len(keys) == len(set(keys)) and all(type(key) is int and key >= 0 for key in keys)
            and keys == tuple(_xml_key(row, 'Id') for row in template)
            and keys == tuple(_xml_key(row, 'Id') for row in placed))


def _placed_member_coordinates_unchanged(first, last, wire, world, units, signs):
    earlier, reopened, printed_origin, saved_origin, rotation = world
    printed = _printed_xy(wire, units, signs)
    old_xy, new_xy = (tuple(row[axis] for axis in 'XY') for row in (first, last))
    return (printed is not None and _same_pcb_world_anchor(earlier, reopened, old_xy, new_xy, rotation)
            and all(_same_relative_position(*axis)
                    for axis in zip(printed, printed_origin, new_xy, saved_origin, strict=True)))


def _xml_placement_orientation_matches(first, last, wire):
    return (all(first.get(flag, False) == last.get(flag, False) for flag in _SIDE_FIELDS)
            and first.get('BottomSide', False) == (_xml_key(wire, 'Side') == 'Bottom')
            and first.get('Angle', 0.) == last.get('Angle', 0.) == _printed_pose_angle(wire))


def _xml_placement_template_matches(first, last, template):
    return (template is not None and first['Type'] == last['Type']
            and first['Name'] == last['Name'] == (template.scalar('Name', '') or ''))


def _unshifted_xml_frame(first, last, wire, template, units, *, implicit_via=False):
    if not first.get('Enabled', True) or not last.get('Enabled', True) or not _xml_placement_orientation_matches(first, last, wire):
        return False
    a, b = (placement.one('Pattern') for placement in (first, last))
    if implicit_via:
        if any(pattern['Origin'+axis] != 0 for pattern in (a, b) for axis in 'XY'):
            return False
    else:
        if not _xml_placement_template_matches(a, b, template):
            return False
        kind = b['Type']
        expected = {14: 'Pad', 15: 'MtHole', 16: 'Via'}.get(kind, str(kind))
        origin = template.child('Origin')
        signs = (-1 if first.get('BottomSide', False) else 1, -1)
        if (_xml_key(wire, 'Type') != expected or origin is None or any(
                not _exact_xml_length(_xml_attribute(origin, axis), a['Origin'+axis], b['Origin'+axis], units, sign)
                for axis, sign in zip('XY', signs, strict=True))):
            return False
    return _xml_pivot_matches(first, last, wire, units)


def _placement_coordinate_units(first, last, wire, template, units, *, implicit_via):
    if not _unshifted_xml_frame(first, last, wire, template, units, implicit_via=implicit_via):
        return {}
    earlier, saved = (part.one('Pattern') for part in (first, last))
    rules = {last.path+'/'+axis: _PLACEMENT_XML_UNITS for axis in 'XY' if first[axis] != last[axis]}
    rules.update((saved.path+'/'+field, _PLACEMENT_XML_UNITS)
                 for field in ('OriginX', 'OriginY') if earlier[field] != saved[field])
    return rules


def _placed_footprint_hole_units(first, last, wire, template, units, fields):
    if not first['Enabled'] or not last['Enabled'] or not _xml_placement_orientation_matches(first, last, wire):
        return {}
    a, b = (placement.one('Pattern') for placement in (first, last))
    if a['Type'] == 15 or not _xml_placement_template_matches(a, b, template):
        return {}
    signs = (-1 if first.get('BottomSide', False) else 1, -1)
    world = _placed_world_positions(first, last, template, wire, units, signs)
    if world is None:
        return {}
    original, saved, written = (owner.select('Holes/Hole') for owner in (a, b, template))
    if not len(original) == len(saved) == len(written):
        return {}
    keys = [_xml_key(hole, 'Id') for hole in written]
    if any(type(key) is not int or key < 0 for key in keys) or len(set(keys)) != len(keys):
        return {}
    diameters = ('Diam', 'HoleDiam')
    rules = {}
    for old, new, declared in zip(original, saved, written, strict=True):
        if (not old['Enabled'] or not new['Enabled'] or old['Locked'] != new['Locked']
                or bool(_xml_key(declared, 'Locked')) != new['Locked'] or old['Group'] != -1 or new['Group'] != -1
                or declared.child('Group') is not None or old.incoming() or new.incoming()
                or not _placed_member_coordinates_unchanged(old, new, declared, world, units, signs)
                or any(not _exact_xml_length(_xml_attribute(declared, field), old[field], new[field], units)
                       for field in diameters)):
            return {}
        rules.update((path, _PLACED_HOLE_UNITS) for field in ('X', 'Y', *diameters)
                     if (path := new.path+'/'+field) in fields and old[field] != new[field])
    return rules


def _fixed_xml_marking_units(first, last, wire, template, units, markings):
    """Verify a fixed label's two offsets and its owning placement frame."""
    if not _unshifted_xml_frame(first, last, wire, template, units):
        return {}
    settings = {'Show': {0: 'Common', 1: 'Show', 2: 'Hide'}, 'Align': {8: 'Position'},
                'Horz': {-1: 'Left', 0: 'Center', 1: 'Right'}, 'Vert': {-1: 'Top', 0: 'Center', 1: 'Bottom'}}
    rules = {}
    for label, side in markings:
        prefix = label+'_'+side
        rows = wire.select(label+'Marking/'+side)
        if len(rows) != 1:
            continue
        raw, = rows
        if (any(first.get(prefix+key, 0) != last.get(prefix+key, 0)
                or _xml_key(raw, key) is None or names.get(last.get(prefix+key, 0)) != _xml_key(raw, key)
                for key, names in settings.items())
                or first.get(prefix+'Angle', 0.) != last.get(prefix+'Angle', 0.)
                or not _number_equals(_xml_key(raw, 'Angle'), last.get(prefix+'Angle', 0.))):
            continue
        offsets = [(axis, first.get(prefix+axis, 0.), last.get(prefix+axis, 0.), sign)
                   for axis, sign in (('X', 1), ('Y', -1))]
        if all(_exact_xml_length(_xml_attribute(raw, axis), a, b, units, sign) for axis, a, b, sign in offsets):
            rules.update((last.path+'/'+prefix+axis, _FIXED_MARKING_XML_UNITS) for axis, a, b, _ in offsets if a != b)
    return rules


def _compensated_xml_placement_coordinates(first, last, wire, template, units, left, right):
    """Verify a recentered placement and its independently located anchors."""
    if not first.get('Enabled', True) or not last.get('Enabled', True) or not _xml_placement_orientation_matches(first, last, wire):
        return {}
    earlier, saved = (part.one('Pattern') for part in (first, last))
    if (not _xml_placement_template_matches(earlier, saved, template)
            or all(earlier['Origin'+axis] == saved['Origin'+axis] for axis in 'XY')):
        return {}
    signs = (-1 if first.get('BottomSide', False) else 1, -1)
    world = _placed_world_positions(first, last, template, wire, units, signs)
    if world is None:
        return {}

    source_anchors, saved_anchors = (dict(_placement_anchors(row, include_generated=False)) for row in (first, last))
    rotate_markings = _pcb_markings_rotate(first)
    if rotate_markings != _pcb_markings_rotate(last):
        return {}
    if (source_anchors.keys() != saved_anchors.keys() or len(saved_anchors) < 2
            or any(not _same_pcb_world_anchor(world[0], world[1], old, saved_anchors[pair],
                       (1., 0.) if not rotate_markings and pair[0].endswith(('SilkX', 'AssyX')) else world[4])
                   for pair, old in source_anchors.items())):
        return {}

    pads = [row.select('Pads/Pad') for row in (earlier, saved, wire, template)]
    old_pads, new_pads, overrides, declarations = pads
    if len(old_pads) != len(new_pads) or not _same_pad_keys(new_pads, overrides, declarations):
        return {}
    for old, new, options, declared in zip(*pads, strict=True):
        if (old['StringNumber'] != new['StringNumber'] or (declared.scalar('Number', '') or '') != new['StringNumber']
                or (old.has('Id') and old['Id'] != new['Id'])
                or not _placed_pad_net_matches(old, new, options)
                or not _placed_member_coordinates_unchanged(old, new, declared, world, units, signs)):
            return {}
    old_drawings = [row for row in earlier.select('Shapes/Shape') if row['Type'] != 7 or not row.get('MarkingGenerated', False)]
    new_drawings, declared_drawings = (row.select('Shapes/Shape') for row in (saved, template))
    if (not (new_pads or new_drawings) or not len(old_drawings) == len(new_drawings) == len(declared_drawings)
            or any((a['Type'], a['Layer'], a['TextShow']) != (b['Type'], b['Layer'], b['TextShow'])
                   or not _placed_drawing_vertices_match(a, b, declaration, world, units, signs)
                   for a, b, declaration in zip(old_drawings, new_drawings, declared_drawings, strict=True))):
        return {}
    markings = _pcb_xml_placed_anchor_fields(wire)
    for pair, values in saved_anchors.items():
        if pair[0].startswith(saved.path+'/'):
            continue
        for path, value, sign in zip(pair, values, (1, -1), strict=True):
            token = markings.get(path.removeprefix(last.path))
            if not _exact_xml_length(token, value, value, units, sign):
                return {}
    coordinates = {last.path+'/'+axis for axis in 'XY'} | {path for pair in saved_anchors for path in pair}
    return {path: _PLACEMENT_XML_FRAME for path in coordinates if path in left and path in right
            and left[path] != right[path] and left[path][:2] == right[path][:2] == ('number', 'shared length')}


def _placed_pad_angle_matches(first, last, wire, reflected):
    old, new = first['PadAngle'], last['PadAngle']
    angle = _wire_number(wire, 'Angle')
    if angle is None:
        return old == new == 0 and wire.child('Angle') is None
    shown = float(angle.values[0])
    if reflected:
        return _reflected_angle(old) == _reflected_angle(new) == shown and _reflected_angle(shown) == new
    return old == new == shown


def _placed_pad_net_matches(first, last, wire):
    if not first['NetNumber'] == last['NetNumber'] == _xml_key(wire, 'NetId'):
        return False
    nets = ((pad.get('Net'), pad.get('DirectNet')) for pad in (first, last))
    old, new = (tuple(getattr(net, 'path', net) for net in refs) for refs in nets)
    return old == new


def _placed_default_style_inference(first, last, wire, template, styles, units, reported):
    a, b = (placement.one('Pattern') for placement in (first, last))
    if (a['Type'] == 16 or not _xml_placement_template_matches(a, b, template)
            or not _xml_placement_orientation_matches(first, last, wire)):
        return set()
    defaults = template.children('DefPad')
    key = _xml_key(defaults[0], 'Style') if len(defaults) == 1 else None
    style = styles.get(key)
    stack = style.child('MainStack') if style is not None else None
    earlier, saved, overrides, declarations = (row.select('Pads/Pad') for row in (a, b, wire, template))
    if stack is None or len(earlier) != len(saved) or not _same_pad_keys(saved, overrides, declarations):
        return set()
    default_style = _xml_contents(style, omit=('Name',))
    verified = set()
    for old, new, override, declaration in zip(earlier, saved, overrides, declarations, strict=True):
        if (old.path not in reported or old['PadShape_New'] == 20 or old['Standard'] or not new['Standard']
                or override.child('DefStyle') is not None or declaration.child('DefStyle') is not None
                or (old.has('Id') and old['Id'] != new['Id'])
                or (declaration.scalar('Number', '') or '') != new['StringNumber']
                or not _placed_pad_net_matches(old, new, override)
                or {(use.source.path, use.name) for use in old.incoming()} != {(use.source.path, use.name) for use in new.incoming()}):
            continue
        selected = styles.get(_xml_key(declaration, 'Style'))
        if selected is None or _xml_contents(selected, omit=('Name',)) != default_style:
            continue
        lengths = [(stack, attr, field) for field, attr in _STACK_SIZE]
        if not old['SurfacePad']:
            lengths.extend((style, attr, field) for attr, field in (('Hole', 'PadHole'), ('HoleH', 'PadHoleH')))
        if all(_exact_xml_length(_xml_attribute(row, attr), old[field], new[field], units) for row, attr, field in lengths):
            verified.add(new.path+'/Standard')
    return verified


def _placed_pad_keys(first, last, wire, template, styles, units, candidates, changed_targets, terminal_stacks):
    if not _xml_placement_orientation_matches(first, last, wire):
        return {}
    a, b = (row.one('Pattern') for row in (first, last))
    if not _xml_placement_template_matches(a, b, template):
        return {}
    earlier, saved, overrides, declarations = (row.select('Pads/Pad') for row in (a, b, wire, template))
    if (len(earlier) != len(saved) or not _same_pad_keys(saved, overrides, declarations)
            or any(old.has('Id') and old['Id'] != new['Id'] for old, new in zip(earlier, saved, strict=True))):
        return {}
    signs = (-1 if first.get('BottomSide', False) else 1, -1)
    world = _placed_world_positions(first, last, template, wire, units, signs)
    if world is None:
        return {}

    stack_fields = tuple((field, attribute, 1) for field, attribute in _STACK_SIZE) + (
        ('PadShape_X', 'XOff', signs[0]), ('PadShape_Y', 'YOff', signs[1]),
    )
    fields = (*_PAD_IDENTITY, *(field for field, _, _ in stack_fields), 'X', 'Y')
    anchors = [tuple(row[field] for field in fields) for row in earlier]
    counts = Counter(anchors)
    rules = {}
    for old, new, override, declaration, anchor in zip(earlier, saved, overrides, declarations, anchors, strict=True):
        path = new.path+'/Id'
        if (path not in candidates or counts[anchor] != 1 or new.path in changed_targets
                or any(old[field] != new[field] for field in _PAD_IDENTITY if field != 'PadAngle')
                or not _placed_pad_angle_matches(old, new, declaration, signs[0] < 0)
                or not _placed_pad_net_matches(old, new, override)
                or (declaration.scalar('Number', '') or '') != new['StringNumber']
                or not _placed_member_coordinates_unchanged(old, new, declaration, world, units, signs)):
            continue
        lengths = [(field, attribute, sign) for field, attribute, sign in stack_fields if old[field] != new[field]]
        drill_changed = any(old[field] != new[field] for field in _TEMPLATE_DRILLS)
        contour = old.child_count('PadPoints_New') and old.one('PadPoints_New').child_count()
        has_terminal_changes = new.path in terminal_stacks
        style = styles.get(_xml_key(declaration, 'Style')) if lengths or drill_changed or contour or has_terminal_changes else None
        stack = style.child('MainStack') if style is not None else None
        if lengths:
            if stack is None or any(not _exact_xml_length(
                    _xml_attribute(stack, attr), old[field], new[field], units, sign) for field, attr, sign in lengths):
                continue
        points = (_pcb_xml_pad_contour_units(old, new, stack, units, x_sign=signs[0], rule=_PAD_CONTOUR_RULE)
                  if contour else {})
        if points is None and old['PadShape_New'] == 3:
            continue
        if not old.has('Id'):
            rules[path] = _PAD_KEY_RULE
        if old['PadAngle'] != new['PadAngle']:
            rules[new.path+'/PadAngle'] = _PAD_ANGLE_RULE
        rules.update((new.path+'/'+field, _PAD_STACK_RULE) for field, _, _ in lengths)
        if drill_changed:
            rules.update(_pcb_xml_pad_drill_units(old, new, style, units, _PAD_DRILL_RULE))
        if has_terminal_changes:
            rules.update(pcb_xml_pad_terminal_units(old, new, style, units, reflected=signs[0] < 0))
        if points:
            rules.update(points)
        printed_origin, saved_origin = world[2:4]
        for axis, sign, printed, saved_value in zip('XY', signs, printed_origin, saved_origin, strict=True):
            if old[axis] == new[axis]:
                continue
            if _exact_xml_length(_xml_attribute(declaration, axis), old[axis], new[axis], units, sign):
                rules[new.path+'/'+axis] = _PAD_COORDINATE_RULE
            elif printed != saved_value and a['Origin'+axis] != b['Origin'+axis]:
                # The origin-relative and board-space equations have both passed.
                rules[new.path+'/'+axis] = _PAD_FRAME_RULE
    return rules


def _placement_pad_candidates(paths, facts):
    pads = defaultdict(set)
    for path in paths:
        if (path.endswith('/Id') and facts[path][:2] == ('integer', '')
                and (match := _OWNER.fullmatch(path)) and _PAD_ID.fullmatch(match['field'])):
            pads[match['owner']].add(path)
    return pads


def _xml_pad_address_candidates(left, right):
    pads = _placement_pad_candidates(right.keys() - left.keys(), right)
    for path in left.keys() & right.keys():
        field = path.rpartition('/')[2]
        if ((field in _XML_PAD_TRACKED_FIELDS or (field in ('X', 'Y') and '/PadPoints_New[1]/' in path))
                and left[path] != right[path] and (match := _OWNER.fullmatch(path))):
            vertex = _PAD_CONTOUR_VERTEX.fullmatch(match['field'])
            if vertex is not None:
                pads[match['owner']].add(match['owner']+'/'+vertex['pad']+'/Id')
                continue
            if field not in _XML_PAD_TRACKED_FIELDS:
                continue
            pad = match['field'].rsplit('/', 1)[0]+'/Id'
            if _PAD_ID.fullmatch(pad):
                pads[match['owner']].add(match['owner']+'/'+pad)
    return pads


def pcb_xml_placement_members(before, after, left, right, load_wire, *, terminal_stacks, reported_pads=(),
                              verified_fields=(), dip_input=False):
    """Verify pad addresses, classification tables and defaults on their written owners."""
    pads = _xml_pad_address_candidates(left, right)
    via_inheritance = {owner for pad in reported_pads
                       if (owner := pad.removesuffix('/Pattern[1]/Pads[1]/Pad[1]')) != pad
                       and left.get(pad+'/Standard') == ('boolean', '', True) and right.get(pad+'/Standard') == _PCB_DISABLED}
    ordinary_inheritance = defaultdict(set)
    for pad in reported_pads:
        if (left.get(pad+'/Standard') == _PCB_DISABLED and right.get(pad+'/Standard') == ('boolean', '', True)
                and (match := _OWNER.fullmatch(pad+'/Id')) and _PAD_ID.fullmatch(match['field'])):
            ordinary_inheritance[match['owner']].add(pad)
    default_pads = set()
    for stack, match in terminal_stacks.items():
        if match['placed'] is None:
            continue
        placement = match['pattern'].removesuffix('/Pattern[1]')
        if match['pad'] is None:
            default_pads.add(placement)
        else:
            pads[placement].add(stack+'/Id')
    categories, markings, via_footprints, coordinates, mounting_holes, library_paths = set(), set(), set(), set(), set(), set()
    declared_lengths = defaultdict(set)
    fixed_markings = defaultdict(set)
    placed_holes = defaultdict(set)
    for path in left.keys() - right.keys():
        if (match := _OWNER.fullmatch(path)) is None:
            continue
        if _EMPTY_CATEGORY.get(match['field']) == left[path]:
            categories.add(match['owner'])
        if _OMITTABLE_MARKING_DEFAULTS.get(match['field']) == left[path]:
            markings.add(match['owner'])
        if _XML_VIA_EMPTY.get(match['field']) == left[path] or match['field'] in _XML_VIA_REMOVED_TABLES:
            via_footprints.add(match['owner'])
        if _EMPTY_LIBRARY_PATH.get(match['field']) == left[path]:
            mounting_holes.add(match['owner'])
            library_paths.add(match['owner'])
    for path in right.keys() - left.keys():
        if path.endswith('/'+_XML_VIA_SHIELD) and right[path] == _UNASSIGNED_SHIELD:
            if (match := _OWNER.fullmatch(path)) is not None:
                via_footprints.add(match['owner'])
    for path in left.keys() & right.keys():
        if not path.startswith('/Board[1]/Components[1]/'):
            continue
        footprint_field = path.partition('/Pattern[1]/')[2]
        marking_coordinate = path.endswith(('_SilkX', '_SilkY', '_AssyX', '_AssyY'))
        if (not marking_coordinate and footprint_field not in _XML_PLACED_LENGTH_FIELDS
                and not path.endswith(('/X', '/Y', '/OriginX', '/OriginY', '/PadHole', '/PadHoleH',
                                        '/Diam', '/HoleDiam', '/Group', *_XML_VIA_CHANGED_SUFFIXES))):
            continue
        if left[path] == right[path] or (match := _OWNER.fullmatch(path)) is None:
            continue
        if (footprint_field in _XML_PLACED_LENGTH_FIELDS and path not in verified_fields
                and left[path][:2] == right[path][:2] == _PLACEMENT_LENGTH):
            declared_lengths[match['owner']].add(footprint_field)
        if (marking_coordinate and path not in verified_fields and left[path][:2] == right[path][:2] == _PLACEMENT_LENGTH
                and (marking := _FIXED_MARKING_COORDINATE.fullmatch(match['field'])) is not None):
            fixed_markings[match['owner']].add(marking.groups())
        if (path not in verified_fields and left[path][:2] == right[path][:2] == _PLACEMENT_LENGTH
                and _PLACED_HOLE_LENGTH.fullmatch(match['field'])):
            placed_holes[match['owner']].add(path)
        if match['field'] in _TEMPLATE_PAD_DIMENSIONS or _DEFAULT_PAD_CONTOUR_VERTEX.fullmatch(match['field']):
            default_pads.add(match['owner'])
        if match['field'] in ('X', 'Y', 'Pattern[1]/OriginX', 'Pattern[1]/OriginY'):
            coordinates.add(match['owner'])
        elif match['field'] in _XML_VIA_CHANGED_FIELDS:
            via_footprints.add(match['owner'])
        elif _MOUNTING_HOLE.fullmatch(match['field']):
            mounting_holes.add(match['owner'])
    if not (pads or categories or markings or via_footprints or coordinates or default_pads or mounting_holes
            or via_inheritance or ordinary_inheritance or declared_lengths or fixed_markings or placed_holes):
        return {}

    tree = load_wire()
    if tree.metadata.get('source_version') not in LEGACY_PCB_PAD_MEMBERSHIP_PROFILES:
        ordinary_inheritance.clear()
        via_inheritance.clear()
        reported_pads = ()
    written = _xml_indexed_records(tree, '/Source/Board/Components/Component')
    source, reopened = (doc.select('/Board/Components/Component') for doc in (before, after))
    by_path = {row.path: row for row in reopened}
    old_ids, new_ids = (Counter(map(_placement_identity, rows)) for rows in (source, reopened))
    changed_targets = changed_pad_targets(left, right, (path for paths in pads.values() for path in paths)) if pads else set()
    libraries = tree.select(_LIBRARY)
    unit = tree.metadata.get('units')
    units = LengthUnits(unit) if unit in UNIT_NAMES and after.root.get('Units') == unit else None
    template_units = units is not None and len(libraries) == 1 and _xml_key(libraries[0], 'Units') == unit
    styled_vias = via_footprints | via_inheritance
    via_candidates = markings | styled_vias | coordinates | library_paths
    hole_candidates = mounting_holes | categories | markings | coordinates | declared_lengths.keys()
    via_anchors = (Counter(_xml_via_anchor(row, units) for row in source),
                   Counter(_xml_via_anchor(row) for row in reopened)) if units is not None and via_candidates else ()
    hole_anchors = (Counter(_xml_mounting_hole_anchor(row, units) for row in source),
                    Counter(_xml_mounting_hole_anchor(row) for row in reopened)) if template_units and hole_candidates else ()
    via_styles = _xml_indexed_records(tree, '/Source/Board/ViaStyles/ViaStyle') if units and styled_vias else {}
    templates = (_xml_unique_keys(tree, _LIBRARY+'/Patterns/Pattern', 'PatternStyle')
                 if template_units and (pads or coordinates or default_pads or hole_candidates or styled_vias
                                        or ordinary_inheritance or declared_lengths or fixed_markings or placed_holes) else {})
    styles = _xml_pad_styles(tree, _LIBRARY) if template_units and (pads or default_pads or styled_vias or ordinary_inheritance) else {}
    rules = {}
    remeasured = {}
    inheritance = set()
    candidates = (categories | via_candidates | pads.keys() | default_pads | mounting_holes | declared_lengths.keys()
                  | fixed_markings.keys() | ordinary_inheritance.keys() | placed_holes.keys())
    for first in source:
        if first.path not in candidates:
            continue
        last, wire = by_path.get(first.path), written.get(first.ordinal)
        identity = _placement_identity(first)
        if last is None or wire is None:
            continue
        update = _xml_key(wire, 'UpdateId')
        saved_id = update if update is not None else -1
        identifiable = identity[0] or (type(update) is int and update >= 0)
        if (identity != _placement_identity(last)
                or identity[:2] != tuple(wire.scalar(field, '') or '' for field in ('RefDes', 'Name'))
                or identity[2] != saved_id):
            continue
        named = identifiable and old_ids[identity] == new_ids[identity] == 1
        mounting = None
        if hole_anchors and first.path in hole_candidates and (first.path in mounting_holes or not named):
            written_template = templates.get(_xml_key(wire, 'PatternStyle'))
            if written_template is not None:
                mounting = _mounting_hole_fields(first, last, wire, written_template, units, hole_anchors)
        if (named or mounting is not None) and first.path in categories:
            rules.update(_classification_omitted(first, last, wire, left, right))
        if (named or mounting is not None) and first.path in markings:
            rules.update(_mounting_hole_marking_defaults(first, last, wire, left, right))
        if mounting:
            rules.update(mounting)
        static_via = (units is not None and first.path in via_candidates
                      and _matching_static_via(first, last, wire, units, via_anchors))
        has_template = wire.child('PatternStyle') is not None
        implicit_via = static_via and not has_template
        style = via_styles.get(_xml_key(wire, 'ViaStyle')) if static_via else None
        if static_via and first.path in markings:
            rules.update(_xml_hidden_marking_defaults(first, last, wire, left, right,
                                                      _STATIC_VIA_HIDDEN_MARKING_DEFAULTS))
        if static_via and first.path in library_paths:
            rules.update(_xml_empty_library_path(first, last, wire, _STATIC_VIA_EMPTY_PATH))
        if implicit_via:
            if first.path in styled_vias:
                rules.update(_implicit_via_footprint_fields(first, last, wire, style, units, left, right, reported_pads))
        elif static_via and first.path in styled_vias:
            template = templates.get(_xml_key(wire, 'PatternStyle'))
            if template is not None:
                rules.update(_explicit_via_fields(first, last, wire, template, style, styles, units, changed_targets, reported_pads))
        template = templates.get(_xml_key(wire, 'PatternStyle')) if named or mounting is not None else None
        if template is not None and first.path in declared_lengths and _xml_placement_orientation_matches(first, last, wire):
            a, b = (placement.one('Pattern') for placement in (first, last))
            fields = declared_lengths[first.path]
            projected = pcb_xml_declared_footprint_lengths(a, b, template, units, fields, cached=False)
            rules.update(projected)
            axes = {axis for axis in fields.intersection(_XML_FOOTPRINT_SIZES) if b.path+'/'+axis not in projected}
            if dip_input and axes and _xml_placement_template_matches(a, b, template):
                remeasured[first.path] = a, b, template, axes
        if template is not None and first.path in default_pads and _xml_placement_orientation_matches(first, last, wire):
            a, b = (placement.one('Pattern') for placement in (first, last))
            defaults = template.children('DefPad')
            if len(defaults) == 1 and _xml_placement_template_matches(a, b, template):
                style = styles.get(_xml_key(defaults[0], 'Style'))
                rules.update(pcb_xml_default_pad_units(a, b, style, units, _PAD_DRILL_RULE))
                if b.path in terminal_stacks:
                    rules.update(pcb_xml_pad_terminal_units(a, b, style, units))
        if first.path in coordinates and (template is not None or implicit_via):
            direct = _placement_coordinate_units(first, last, wire, template, units, implicit_via=implicit_via)
            rules.update(direct)
            if template is not None:
                translated = _compensated_xml_placement_coordinates(first, last, wire, template, units, left, right)
                for path, rule in translated.items():
                    # The exact frame already checks the pivot and origin.
                    # Fixed labels in that frame have their own presentation proof.
                    if not direct or path.startswith(last.path+'/Pattern[1]/'):
                        rules.setdefault(path, rule)
        if template is not None and first.path in fixed_markings:
            rules.update(_fixed_xml_marking_units(first, last, wire, template, units, fixed_markings[first.path]))
        if template is not None and first.path in placed_holes:
            rules.update(_placed_footprint_hole_units(first, last, wire, template, units, placed_holes[first.path]))
        if template is not None and first.path in pads:
            rules.update(_placed_pad_keys(first, last, wire, template, styles, units, pads[first.path], changed_targets,
                                          terminal_stacks))
        if template is not None and first.path in ordinary_inheritance:
            inheritance.update(_placed_default_style_inference(first, last, wire, template, styles, units,
                                                               ordinary_inheritance[first.path]))
    if remeasured:
        rules.update(pcb_xml_remeasured_placement_extents(
            before, after, left, right, remeasured, units, verified=verified_fields, rules=rules))
    if inheritance:
        unverified = set()
        for path in left.keys() | right.keys():
            if (path not in inheritance and path not in rules and path not in verified_fields and left.get(path) != right.get(path)
                    and (match := _OWNER.fullmatch(path)) and (member := _PAD_OPTION.fullmatch(match['field']))):
                unverified.add(match['owner']+'/'+member['pad']+'/Standard')
        rules.update(dict.fromkeys(inheritance - unverified, PCB_XML_PAD_INHERITANCE))
    return rules


def _asc_placed_pad_frame(wire, component, pattern, pads):
    frame = asc_placement_frame(wire, component, pattern)
    if frame is None:
        return None
    roster = asc_positional_pad_roster(wire.select('Pads/Pad'), 'Number')
    if roster is None or [row.values[1:3] for row in roster] != [(pad['StringNumber'], pad['Name']) for pad in pads]:
        return None
    position, origin = frame
    angle = component['Angle']
    rotation = _pcb_rotation(angle)
    coordinates = [tuple(map(float, row.values[3:5])) for row in roster]
    if not all(_same_pcb_world_anchor(position, _xy(component), coord, _xy(pad), rotation)
               for coord, pad in zip(coordinates, pads, strict=True)):
        return None
    return (position, origin, coordinates), roster


def _xy(row):
    return row['X'], row['Y']


def _positional_pad_frame(first, saved_angle, earlier, target, rotation, *, shifted):
    """Verify one compensated translation against the footprint's saved anchors."""
    if not shifted:
        return False
    pivot, target_origin, coordinates = target
    pattern = first.one('Pattern')
    origin = (pattern.path+'/OriginX', pattern.path+'/OriginY')
    original_origin = (pattern['OriginX'], pattern['OriginY'])
    if original_origin == target_origin:
        return False
    positions = _xy(first), pivot
    source_anchors, projected_anchors = {origin: original_origin}, {origin: target_origin}
    for row, point in zip(earlier, coordinates, strict=True):
        key = (row.path+'/X', row.path+'/Y')
        source_anchors[key], projected_anchors[key] = _xy(row), point
    points = (*positions, *source_anchors.values(), *projected_anchors.values())
    if not all(_grid_number(value) for point in points for value in point):
        return False
    exact = first['Angle'] == saved_angle and _same_pcb_world_anchor(*positions, original_origin, target_origin, rotation)
    return _projected_placement_anchors(source_anchors, projected_anchors, *positions, rotation, origin,
                                        rebased=True, exact=exact) is not None


def _stable_pad_main_geometry(old, new, verified_fields):
    stable = ('Name', 'StringNumber', 'SurfacePad', 'Sided', 'PadShape_New', 'PadHoleType')
    if any(old[field] != new[field] for field in stable):
        return False
    if old['PadAngle'] != new['PadAngle'] and verified_fields.get(new.path+'/PadAngle') != PCB_PAD_ANGLE_GRID:
        return False
    if any(not saved_pad_grid_length(old[field], new[field]) for field in _POSITIONAL_PAD_LENGTHS):
        return False
    return not any(old[field] is not None and old[field] > 0 and new[field] <= 0
                   for field in ('PadWidth_New', 'PadHeight_New'))


def pcb_asc_placed_anchors(before, after, left, right, owners, load_asc, verified):
    """Verify PCB ASC placement anchors and local shape geometry against the saved pad."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates, changed_pads, polygon_pads = set(), set(), set()
    for path in left.keys() & right.keys():
        if left[path] == right[path]:
            continue
        if (match := _ASC_ANCHOR.fullmatch(path)) is not None:
            candidates.add(match['owner'])
            if match['pad'] is not None:
                changed_pads.add(match['owner']+match['pad'])
        elif '/PadPoints_New[1]/' in path or path.endswith(('/PadWidth_New', '/PadHeight_New')):
            if ((owner := _OWNER.fullmatch(path)) is not None
                    and (pad := _PAD_OPTION.fullmatch(owner['field'])) is not None):
                candidates.add(owner['owner'])
                polygon_pads.add(owner['owner']+'/'+pad['pad'])
    if not candidates:
        return {}
    placements = '/Board/Components/Component'
    source, reopened = (doc.select(placements) for doc in (before, after))
    written = load_asc().select(placements)
    if len(source) != len(reopened) or len(source) != len(written):
        return {}
    identities = [Counter(map(_placement_identity, rows)) for rows in (source, reopened)]
    affected_pads = changed_pads | polygon_pads
    retargeted = changed_pad_targets(left, right, affected_pads) if affected_pads else set()
    rules = {}
    for first, last, wire in zip(source, reopened, written, strict=True):
        owner = first.path
        if owner not in candidates or last.path != owner or wire.path != owner:
            continue
        identity = _placement_identity(first)
        rebased = owner in owners
        if (identity != _placement_identity(last) or any(tally[identity] != 1 for tally in identities)
                or (first['Angle'] != last['Angle']
                    and verified.get(owner+'/Angle') != PCB_PLACEMENT_ANGLE_GRID)
                or any(first.get(flag) != last.get(flag) for flag in (*_SIDE_FIELDS, 'Enabled'))):
            continue
        a, b = (row.one('Pattern') for row in (first, last))
        if (a['Name'], a['Type']) != (b['Name'], b['Type']) or a['Type'] in (15, 16):
            continue
        old, new = (pattern.select('Pads/Pad') for pattern in (a, b))
        if (len(old) != len(new) or any((x['StringNumber'], x['Name']) != (y['StringNumber'], y['Name'])
                                       for x, y in zip(old, new, strict=True))):
            continue
        frame = positional_placement_frame(first, last, wire, rebased=rebased)
        pads = _asc_placed_pad_frame(wire, last, b, new)
        if frame is None or pads is None:
            continue
        old_pivot, new_pivot = _xy(first), _xy(last)
        rotation = frame[3]
        anchors_unchanged = rebased or _same_pcb_world_anchor(old_pivot, new_pivot,
            (a['OriginX'], a['OriginY']), (b['OriginX'], b['OriginY']), rotation)
        (_, _, coordinates), roster = pads
        pivot_fields = ('X', 'Y') if rebased else ('X', 'Y', 'Pattern[1]/OriginX', 'Pattern[1]/OriginY')
        for field in pivot_fields:
            path = owner+'/'+field
            if anchors_unchanged and left.get(path) != right.get(path):
                rules[path] = _ASC_REBASED_PIVOT if rebased else _ASC_REOPENED_FRAME
        for earlier, saved, coordinate, written_pad in zip(old, new, coordinates, roster, strict=True):
            if (saved.path not in affected_pads or saved.path in retargeted
                    or not _stable_pad_main_geometry(earlier, saved, verified)
                    or any(left.get(earlier.path+'/'+field) != right.get(saved.path+'/'+field)
                           for field in ('Net', 'DirectNet', 'Group', 'Id'))
                    or not positional_placement_point(frame, _xy(earlier), coordinate, _xy(saved))):
                continue
            if saved.path in polygon_pads:
                rules.update(positional_pad_contour_grid(earlier, saved, written_pad, measure_size=True))
            if saved.path not in changed_pads:
                continue
            same_anchor = anchors_unchanged and (rebased or _same_pcb_world_anchor(
                old_pivot, new_pivot, _xy(earlier), _xy(saved), rotation))
            rule = _POSITIONAL_PAD_FRAME if same_anchor else _POSITIONAL_PAD_GRID
            for field in ('X', 'Y'):
                path = saved.path+'/'+field
                if left.get(path) != right.get(path):
                    rules[path] = rule
    return rules


def _asc_detail_fields(raw, expected):
    for name, value in expected.items():
        declaration = _asc_scalar(raw, name)
        if declaration is None:
            return False
        token = declaration.arguments[0]
        if type(value) in (float, int):
            if token.kind != 'number' or token.unit:
                return False
            number = float(token.value) if type(value) is float else token.value
            if number != value:
                return False
        elif token.value != value:
            return False
    return True


def _asc_terminal_points(raw, points):
    tables = raw.children('ShapePoints')
    if not tables:
        return not points
    if len(tables) != 1 or tables[0].arguments or len(tables[0].children()) != len(points):
        return False
    return all(row.kind == 'pt' and len(row.arguments) == 2 and not row.children()
               and all(token.kind == 'number' and not token.unit for token in row.arguments)
               and tuple(map(float, row.values)) == point
               for row, point in zip(tables[0].children(), points, strict=True))


def _on_detail_grid(first, last, *, size=False):
    return (saved_pad_grid_length(first, last) and (not size or first >= 0 and (first > 0) == (last > 0)))


def _projected_terminal(old, new, raw):
    if any(old[key] != new[key] for key in _TERMINAL_SELECTORS):
        return False
    first, last = (tuple(_xy(point) for point in row.select('ShapePoints/pt')) for row in (old, new))
    if first != last or any(not _on_detail_grid(old[key], new[key], size=key.startswith('Shape'))
                            for key in _TERMINAL_LENGTHS):
        return False
    return raw is None or (_asc_detail_fields(raw, {key: new[key] for key in (*_TERMINAL_SELECTORS, *_TERMINAL_LENGTHS)})
                           and _asc_terminal_points(raw, last))


def _projected_spoke(old, new, raw):
    if any(old[key] != new[key] for key in ('Type', 'Spoke')) or not _on_detail_grid(old['Width'], new['Width'], size=True):
        return False
    layers = [row.target('Layer') for row in (old, new)]
    if ((layers[0] is None) != (layers[1] is None)
            or layers[0] is not None and (layers[0].path, layers[0]['Name']) != (layers[1].path, layers[1]['Name'])):
        return False
    return raw is None or _asc_detail_fields(raw, {
        'Type': new['Type'], 'Spoke': new['Spoke'], 'Width': new['Width'],
        'Layer': layers[1].ordinal if layers[1] is not None else -1,
    })


def pcb_positional_pad_details(before, after, left, right, accepted, *, load_asc=None):
    """Verify terminal and thermal lengths with their original placement and pad owners."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(dict)
    for path in left.keys() & right.keys():
        if (path not in accepted and left[path] != right[path] and ('/PadTerminal[' in path or '/CustomSpoke[' in path)
                and (match := _PAD_DETAIL.fullmatch(path)) is not None):
            members = candidates[match['placement']]
            detail = path.rsplit('/', 1)[0]
            members.setdefault(detail, (match, set()))[1].add(path)
    rules = {}
    for owner, members in candidates.items():
        placements = [doc.select(owner) for doc in (before, after)]
        if any(len(rows) != 1 for rows in placements):
            continue
        first, last = (rows[0] for rows in placements)
        pattern, saved_pattern = (row.one('Pattern') for row in (first, last))
        if (_placement_identity(first) != _placement_identity(last)
                or any(first.get(flag) != last.get(flag) for flag in (*_SIDE_FIELDS, 'Enabled'))
                or any(pattern.get(key) != saved_pattern.get(key) for key in ('Name', 'Type', 'PatternOrientation'))):
            continue
        raw = None
        if load_asc is not None:
            rows = load_asc().select(owner)
            if len(rows) != 1:
                continue
            raw = rows[0]
            frame = _asc_placed_pad_frame(raw, last, saved_pattern, saved_pattern.select('Pads/Pad'))
            if frame is None:
                continue
            raw_pads = frame[1]
        for detail, (match, paths) in members.items():
            earlier, saved = (doc.select(detail) for doc in (before, after))
            if len(earlier) != 1 or len(saved) != 1:
                continue
            old, new = earlier[0], saved[0]
            terminal = match['terminal'] is not None
            kind = 'PadTerminal' if terminal else 'CustomSpoke'
            count = new.parent.child_count(kind)
            if old.parent.child_count(kind) != count:
                continue
            raw_owner = raw
            if match['pad']:
                a, b = (row.parent if terminal else row.parent.parent for row in (old, new))
                keys = (a.path+'/'+key for key in ('X', 'Y', 'Id', 'Net', 'DirectNet'))
                if (not _stable_pad_main_geometry(a, b, accepted)
                        or any(left.get(path) != right.get(path) and path not in accepted for path in keys)):
                    continue
                if raw is not None:
                    raw_owner = raw_pads[b.ordinal]
            written = None
            if raw_owner is not None:
                tables = raw_owner.children('PadTerminals' if terminal else 'CustomSpokes')
                if len(tables) != 1 or tables[0].arguments:
                    continue
                rows = tables[0].children(kind)
                if len(rows) != count or len(tables[0].children()) != count:
                    continue
                written = rows[new.ordinal]
            if terminal and _projected_terminal(old, new, written):
                rules.update(dict.fromkeys(paths, _TERMINAL_GRID))
            elif not terminal and left.get(detail+'/Layer') == right.get(detail+'/Layer') and _projected_spoke(old, new, written):
                rules.update(dict.fromkeys(paths, _SPOKE_GRID))
    return rules


def _positional_pad_option_candidates(left, right, destination, reported_vias):
    candidates = defaultdict(lambda: defaultdict(set))
    for path in left.keys() ^ right.keys():
        if (match := _OWNER.fullmatch(path)) is None or (option := _PAD_OPTION.fullmatch(match['field'])) is None:
            continue
        field = option['field']
        record = field.removesuffix('/@record')
        pad = match['owner']+'/'+option['pad']
        if field == 'ShieldGroup' and destination == 'asc' and left.get(path) == _UNASSIGNED_SHIELD and path not in right:
            candidates[match['owner']][pad].add(field)
        elif record in _PCB_XML_EMPTY_PAD_TABLES and field != record and path not in left:
            if right.get(path) == ('record', '', _PCB_XML_EMPTY_PAD_TABLES[record]):
                candidates[match['owner']][pad].add(record.removesuffix('[1]'))
    if destination == 'asc':
        for pad in reported_vias:
            owner = pad.removesuffix('/Pattern[1]/Pads[1]/Pad[1]')
            path = pad+'/Standard'
            if owner != pad and left.get(path) == ('boolean', '', True) and right.get(path) == _PCB_DISABLED:
                candidates[owner][pad].add('Standard')
    return candidates


def _via_anchor(component):
    style = component.target('Via')
    return _placement_identity(component), _xy(component), style.path if style is not None else None


def _dip_mounting_hole_anchor(component):
    position = _xy(component)
    if component.one('Pattern')['Type'] == 15 and all(map(_grid_number, position)):
        return _placement_identity(component), tuple(map(_wire_grid, position))
    return None


def _same_dip_mounting_hole(first, last, old_pattern, new_pattern, anchors, left, right):
    anchor = _dip_mounting_hole_anchor(first)
    if (anchor is None or anchor != (_placement_identity(last), _xy(last))
            or any(tally[anchor] != 1 for tally in anchors)
            or not first['Enabled'] or not last['Enabled'] or first.get('Locked', False) != last.get('Locked', False)
            or first['Angle'] != last['Angle']
            or any(left.get(first.path+'/'+field) != right.get(last.path+'/'+field) for field in ('Group', 'Layer', 'Via'))):
        return False
    patterns = old_pattern, new_pattern
    if (any(pattern.select('Shapes/Shape') or any(group.child_count() for group in pattern.children('Pattern_Groups'))
            for pattern in patterns)
            or any(not saved_pad_grid_length(old_pattern[field], new_pattern[field]) for field in ('OriginX', 'OriginY'))):
        return False
    earlier, saved = (pattern.select('Holes/Hole') for pattern in patterns)
    if len(earlier) != 1 or len(saved) != 1:
        return False
    old, new = earlier[0], saved[0]
    if (not old['Enabled'] or not new['Enabled'] or old['Locked'] != new['Locked']
            or old['Group'] not in (-1, 0) or new['Group'] != old['Group']):
        return False
    if any({(ref.source.path, ref.name) for ref in a.incoming()} != {(ref.source.path, ref.name) for ref in b.incoming()}
           for a, b in ((first, last), (old, new))):
        return False
    return (all(old[field] > 0 and new[field] > 0 for field in ('Diam', 'HoleDiam'))
            and all(saved_pad_grid_length(old[field], new[field]) for field in ('X', 'Y', 'Diam', 'HoleDiam')))


def _asc_mounting_hole_matches(first, last, old_pattern, new_pattern, wire):
    hole = _asc_mounting_hole(wire)
    pads = asc_positional_pad_roster(wire.select('Pads/Pad'), 'Number')
    if hole is None or pads is None or pads:
        return False
    frame = positional_placement_frame(first, last, wire, rebased=False)
    return frame is not None and _hole_grid_values(old_pattern.one('Holes/Hole'), new_pattern.one('Holes/Hole'), frame, hole)


def _mounting_hole_extent_candidates(left, right, verified):
    candidates = defaultdict(set)
    for path in left.keys() & right.keys():
        if (path.endswith(('/Width', '/Height')) and path not in verified and left[path] != right[path]
                and left[path][:2] == right[path][:2] == ('number', 'shared length')
                and (match := _PCB_PLACED_EXTENT.fullmatch(path)) is not None):
            candidates[match['owner']].add(match['axis'])
    return candidates


def _dip_mounting_hole_extents(first, last, axes):
    try:
        original, saved = map(pattern_bounds, (first, last))
    except ValueError:
        return {}
    if original is None or saved is None:
        return {}
    for axis in _XML_FOOTPRINT_SIZES:
        old, new = (getattr(bounds, axis.lower()) for bounds in (original, saved))
        if (first[axis] != old or last[axis] != new or not _grid_number(old)
                or old <= 0 or new <= 0 or _wire_grid(old) != new):
            return {}
    return {last.path+'/'+axis: 'pcb-dip-measured-mounting-hole-grid' for axis in axes}


def _same_effective_blind_layers(old, new):
    a, b = [tuple(getattr(layer, 'path', None) for layer in pad['EffectiveBlindLayers']) for pad in (old, new)]
    return None not in a and a == b


def _keyless_through_via(first, last, earlier, saved, via_anchors):
    if len(earlier) != 1 or len(saved) != 1 or earlier[0].has('Id') or saved[0].has('Id'):
        return False
    old, new = (component.target('Via') for component in (first, last))
    return (old is not None and new is not None and old.path == new.path and old['Through'] and new['Through']
            and all(counts[_via_anchor(component)] == 1 for counts, component in zip(via_anchors, (first, last), strict=True))
            and not earlier[0]['EffectiveBlindLayers'] and not saved[0]['EffectiveBlindLayers'])


def _restored_pad_options(old, new, options, wire, left, right):
    if not options or not _same_effective_blind_layers(old, new):
        return {}
    if any(left.get(old.path+'/'+field) != right.get(new.path+'/'+field) for field in ('Net', 'DirectNet')):
        return {}
    rules = {}
    for field in options - {'Standard'}:
        if field == 'ShieldGroup':
            if wire is not None and not wire.children(field) and not new.has(field):
                rules[new.path+'/'+field] = _ASC_UNASSIGNED_PAD_SHIELD
            continue
        if old.child_count(field) or new.child_count(field) != 1 or new.one(field).child_count():
            continue
        if wire is not None:
            tables = wire.children(field)
            if len(tables) != 1 or tables[0].items:
                continue
        rules[new.path+'/'+field+'[1]/@record'] = _POSITIONAL_EMPTY_PAD_OPTIONS
    return rules


def _asc_independent_via_pad(old, new, wire):
    options = {'TopMask_State': 'DisableTopMask', 'BotMask_State': 'DisableBottomMask',
               'TopPaste_State': 'DisableTopPaste', 'BotPaste_State': 'DisableBottomPaste',
               'CustomSwell': 'CustomSwell_New', 'CustomShrink': 'CustomShrink_New'}
    return (wire is not None and all(saved_pad_grid_length(old[field], new[field]) for field in options.values())
            and _asc_detail_fields(wire, {'Standard': 'N', **{key: new[field] for key, field in options.items()}}))


def _positional_component_candidates(left, right, destination):
    if destination == 'dip':
        fields = (_EMPTY_CATEGORY | _MARKING_DEFAULTS | _METADATA_MARKING_DEFAULTS | _HIDDEN_MARKING_DEFAULTS
                  | _EMPTY_LIBRARY_PATH | _VIA_DIP_DEFAULTS)
    else:
        category = 'Component_CategoryTypes[1]/@record'
        fields = {category: _EMPTY_CATEGORY[category]} | _VIA_ASC_DEFAULTS
    candidates = defaultdict(set)
    for path in right.keys() - left.keys():
        if (match := _OWNER.fullmatch(path)) is not None and fields.get(match['field']) == right[path]:
            candidates[match['owner']].add(match['field'])
    if destination == 'asc':
        for path in left.keys() - right.keys():
            if (path.endswith('/ShieldGroup') and left[path] == _UNASSIGNED_SHIELD
                    and (match := _OWNER.fullmatch(path)) is not None and match['field'] == 'ShieldGroup'):
                candidates[match['owner']].add('ShieldGroup')
    suffixes = tuple('/'+key for key in _TEMPLATE_PAD_DIMENSIONS)
    for path in left.keys() & right.keys():
        if (path.endswith(suffixes) and left[path] != right[path] and (match := _OWNER.fullmatch(path)) is not None
                and match['field'] in _TEMPLATE_PAD_DIMENSIONS):
            candidates[match['owner']].add(match['field'])
    return candidates


def _restored_empty_metadata(first, last, candidates):
    rules = {}
    components = first, last
    if candidates & _EMPTY_LIBRARY_PATH.keys():
        if all(not component.get(field, '') for component in components for field in _EMPTY_LIBRARY_PATH):
            rules.update((last.path+'/'+field, _DIP_EMPTY_PLACEMENT_LIBRARY_PATH)
                         for field in candidates & _EMPTY_LIBRARY_PATH.keys())
    if candidates & _METADATA_MARKING_DEFAULTS.keys():
        patterns = tuple(component.one('Pattern') for component in components)
        for label, inherited in _METADATA_MARKINGS.items():
            if any(component.get(label, '') or pattern.get(inherited, '')
                   for component, pattern in zip(components, patterns, strict=True)):
                continue
            for side in ('Silk', 'Assy'):
                prefix = label+'_'+side
                offsets = {prefix+name for name in _MARKING_OFFSETS}
                if (not candidates & offsets or first.get(prefix+'Show', 0) != last.get(prefix+'Show', 0)
                        or any(component.get(name, 0) != 0 for component in components for name in offsets)):
                    continue
                rules.update((last.path+'/'+name, _DIP_EMPTY_METADATA_MARKING) for name in candidates & offsets)
    return rules


def _restored_hidden_markings(first, last, candidates):
    rules = {}
    for prefix, offsets in _HIDDEN_MARKING_FIELDS.items():
        fields = candidates & offsets.keys()
        if (fields and first.get(prefix+'Show') == last.get(prefix+'Show') == 2
                and all(part.get(field, 0) == 0 for part in (first, last) for field in offsets)):
            rules.update((last.path+'/'+field, _DIP_HIDDEN_MARKING_DEFAULTS) for field in fields)
    return rules


def _asc_empty_via_table(placement, name):
    tables = placement.children(name)
    if len(tables) != 1:
        return False
    table, = tables
    if name in ('Pattern_CategoryTypes', 'PossibleNames'):
        return table.values == (0,) and not table.arguments[0].unit and not table.children()
    rows = table.children()
    blank = asc_empty_hole_slot if name == 'Holes' else pcb_asc_empty_shape_slot
    return not table.arguments and len(rows) in (0, 2) and all(map(blank, rows))


def _restored_via_footprint(first, last, candidates, wire):
    saved = last.one('Pattern')
    rules = {}
    for field in candidates & (_VIA_DIP_DEFAULTS if wire is None else _VIA_ASC_DEFAULTS).keys():
        name = field.split('/')[1].removesuffix('[1]')
        if field.endswith('/@record'):
            if saved.child_count(name) != 1 or saved.one(name).child_count():
                continue
            if wire is not None and not _asc_empty_via_table(wire, name):
                continue
        elif any(part.get(key, default) != default for part in (first.one('Pattern'), saved)
                 for key, default in (('Pattern_CategoryName', ''), ('Pattern_CategoryIndex', -1))):
            continue
        rules[last.path+'/'+field] = _VIA_EMPTY_FOOTPRINT
    return rules


def _via_style_projection(first, last, written_styles):
    old, new = (row.target('Via') for row in (first, last))
    if (old['Name'] != new['Name'] or any((old[field] == 0) != (new[field] == 0)
            or not saved_pad_grid_length(old[field], new[field]) for field in ('Size', 'HoleSize'))):
        return None
    if written_styles is not None:
        if new.ordinal >= len(written_styles):
            return None
        wire = written_styles[new.ordinal]
        if (len(wire.arguments) != 6 or wire.children() or wire.values[:2] != (new['Name'], 'Y')
                or any(atom.kind != 'number' or atom.unit for atom in wire.arguments[2:4])
                or tuple(map(float, wire.values[2:4])) != (new['Size'], new['HoleSize'])):
            return None
    return old, new


def _via_derived_pad_grid(old, new, styles):
    a, b = styles
    return {new.path+'/'+field: _VIA_STYLE_GRID for field, attr in _VIA_PAD_DIMENSIONS.items()
            if old[field] != new[field] and old[field] == a[attr] and new[field] == b[attr]}


def _asc_template_length_matches(wire, field, value):
    row = _asc_scalar(wire, field)
    return row is not None and row.arguments[0].kind == 'number' and not row.arguments[0].unit and float(row.values[0]) == value


def _template_drills_on_grid(first, last, wire):
    if first['SurfacePad']:
        return False
    for field in _TEMPLATE_DRILLS:
        old, new = first.get(field), last.get(field)
        if old is None or new is None or not saved_pad_grid_length(old, new) or (old == 0) != (new == 0):
            return False
        if wire is not None and not _asc_template_length_matches(wire, field, new):
            return False
    return True


def _saved_template_pad_dimensions(first, last, candidates, wire):
    if any(first[field] != last[field] for field in ('PadShape', 'PadHoleType', 'SurfacePad')):
        return {}
    rules = {}
    drills = any('Pattern[1]/'+field in candidates for field in _TEMPLATE_DRILLS) and _template_drills_on_grid(first, last, wire)
    for key in candidates:
        field = key.rsplit('/', 1)[1]
        old, new = first[field], last[field]
        if old is None or new is None or old <= 0 or new <= 0 or not saved_pad_grid_length(old, new):
            continue
        if field in _TEMPLATE_DRILLS:
            if drills:
                rules[last.path+'/'+field] = _POSITIONAL_TEMPLATE_DRILL_GRID
        elif wire is None or _asc_template_length_matches(wire, field, new):
            rules[last.path+'/'+field] = _POSITIONAL_TEMPLATE_PAD_GRID
    return rules


def _restored_component_fields(first, last, candidates, wire):
    rules = {}
    types = 'Component_CategoryTypes'
    selectors = ('Component_CategoryIndex', 'Component_CategoryName')
    category_fields = candidates & _EMPTY_CATEGORY.keys()
    if category_fields:
        raw_types = wire.children(types) if wire is not None else ()
        matching_selectors = all(first.get(key, default) == last.get(key, default)
                                 for key, default in zip(selectors, (-1, ''), strict=True))
        empty_wire = len(raw_types) == 1 and raw_types[0].values == (0,) and not raw_types[0].children()
        if (not first.select(types+'/CategoryType') and last.child_count(types) == 1 and not last.one(types).child_count()
                and matching_selectors and (wire is None or empty_wire)):
            rules.update((last.path+'/'+field, _POSITIONAL_EMPTY_CLASSIFICATION) for field in category_fields)
    if candidates & _MARKING_DEFAULTS.keys():
        if all(first.get(field, False) == last.get(field, False) for field in _MARKING_DEFAULTS):
            rules.update((last.path+'/'+field, _DIP_PLACEMENT_MARKING_DEFAULTS)
                         for field in candidates & _MARKING_DEFAULTS.keys())
    if 'ShieldGroup' in candidates and wire is not None and not wire.children('ShieldGroup'):
        rules[last.path+'/ShieldGroup'] = _ASC_UNASSIGNED_COMPONENT_SHIELD
    rules.update(_restored_empty_metadata(first, last, candidates))
    if candidates & _HIDDEN_MARKING_DEFAULTS.keys():
        rules.update(_restored_hidden_markings(first, last, candidates))
    if template_dimensions := candidates & _TEMPLATE_PAD_DIMENSIONS:
        rules.update(_saved_template_pad_dimensions(first.one('Pattern'), last.one('Pattern'), template_dimensions, wire))
    return rules


def _equivalent_component_origin(first, last, early, saved, target, pivot_grid, rotation):
    origin = (early['OriginX'], early['OriginY'])
    written = target[1]
    saved_origin = (saved['OriginX'], saved['OriginY'])
    if not _same_pcb_world_anchor(target[0], _xy(last), written, saved_origin,
                                   _pcb_rotation(last['Angle'])):
        return False
    on_grid = pivot_grid and all(saved_pad_grid_length(a, b) for a, b in zip(origin, written, strict=True))
    return on_grid or (first['Angle'] == last['Angle'] and _same_pcb_world_anchor(
        _xy(first), target[0], origin, written, rotation))


def _placement_pivot_rules(first, last, early, saved, target, *, destination, shifted, announced, pivot_grid, left, right):
    if any(left.get(first.path+'/'+field) != right.get(last.path+'/'+field) for field in ('Group', 'Via', 'Layer')):
        return {}
    saved_origin = saved['OriginX'], saved['OriginY']
    pivot, origin, _ = target
    on_grid = pivot_grid and all(saved_pad_grid_length(early['Origin'+axis], value)
                                 for axis, value in zip('XY', origin, strict=True))
    if destination == 'dip':
        if announced or not on_grid:
            return {}
        rule = _DIP_PLACEMENT_GRID
    else:
        if not on_grid and not shifted:
            return {}
        rotation = _pcb_rotation(last['Angle'])
        if not _same_pcb_world_anchor(pivot, _xy(last), origin, saved_origin, rotation):
            return {}
        rule = _ASC_PLACEMENT_GRID if on_grid else _ASC_PLACEMENT_FRAME_GRID
    paths = (last.path+'/X', last.path+'/Y')
    return {path: rule for path in paths if left.get(path) != right.get(path)}


def pcb_positional_placement_members(before, after, left, right, owners, destination, load_asc, *,
                                    source, frame_owners=(), verified_fields, reported_vias=()):
    """Verify positional keys and defaults on retained placements."""
    removed = (left.keys() - right.keys()) & {owner+'/Id' for owner in owners}
    keys = _placement_pad_candidates(removed, left)
    option_defaults = source == 'dipxml' or (source, destination) == ('dip', 'asc')
    options = _positional_pad_option_candidates(left, right, destination, reported_vias) if option_defaults or reported_vias else {}
    defaults = _positional_component_candidates(left, right, destination) if option_defaults else {}
    pivots = _placement_candidates(left, right) if source == 'dipxml' else ()
    dipxml_to_dip = source == 'dipxml' and destination == 'dip'
    hole_extents = _mounting_hole_extent_candidates(left, right, verified_fields) if dipxml_to_dip else {}
    if not (keys or options or defaults or pivots or hole_extents) or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    source, reopened = (doc.select('/Board/Components/Component') for doc in (before, after))
    syntax = load_asc() if destination == 'asc' else None
    written = syntax.select('/Board/Components/Component') if syntax is not None else ()
    written_styles = syntax.select('/Board/ViaStyles/ViaStyle') if syntax is not None else None
    if len(source) != len(reopened) or (destination == 'asc' and len(source) != len(written)):
        return {}
    identities = [Counter(map(_placement_identity, rows)) for rows in (source, reopened)]
    via_anchors = [Counter(_via_anchor(row) for row in rows if row.one('Pattern')['Type'] == 16)
                   for rows in (source, reopened)] if options or defaults or pivots else ()
    mounting_hole_anchors = ()
    asc_shields = destination == 'asc' and any('ShieldGroup' in fields for fields in defaults.values())
    if hole_extents or (((dipxml_to_dip and defaults) or asc_shields)
                        and any(count > 1 for tally in identities for count in tally.values())):
        mounting_hole_anchors = tuple(Counter(map(_dip_mounting_hole_anchor, rows)) for rows in (source, reopened))
    changed_targets = changed_pad_targets(left, right, removed | {path for pads in options.values() for path in pads})
    fields = (*_PAD_IDENTITY, *(field for field in _POSITIONAL_PAD_LENGTHS if field not in _PAD_IDENTITY), 'X', 'Y')
    rules = {}
    for first, last in zip(source, reopened, strict=True):
        pad_keys, pad_options = keys.get(first.path, ()), options.get(first.path, {})
        component_defaults = defaults.get(first.path, set())
        extent_axes = hole_extents.get(first.path, ())
        pivot = first.path in pivots
        if not (pad_keys or pad_options or component_defaults or pivot or extent_axes):
            continue
        identity = _placement_identity(first)
        if (identity != _placement_identity(last) or any(first.get(flag, False) != last.get(flag, False) for flag in _SIDE_FIELDS)
                or (first['Angle'] != last['Angle']
                    and verified_fields.get(first.path+'/Angle') != PCB_PLACEMENT_ANGLE_GRID)):
            continue
        a, b = (row.one('Pattern') for row in (first, last))
        earlier, saved = (pattern.select('Pads/Pad') for pattern in (a, b))
        if ((a['Name'], a['Type']) != (b['Name'], b['Type']) or len(earlier) != len(saved)
                or any(row.has('Id') for row in saved)):
            continue
        keyless_via = (bool(pad_options or component_defaults or pivot) and a['Type'] == 16
                       and _keyless_through_via(first, last, earlier, saved, via_anchors))
        duplicate = any(tally[identity] != 1 for tally in identities)
        asc_shield = destination == 'asc' and 'ShieldGroup' in component_defaults
        duplicate_defaults = duplicate and ((dipxml_to_dip and component_defaults) or asc_shield)
        mounting_hole = (mounting_hole_anchors and not earlier and (extent_axes or duplicate_defaults)
                         and _same_dip_mounting_hole(first, last, a, b, mounting_hole_anchors, left, right))
        if mounting_hole and extent_axes:
            rules.update(_dip_mounting_hole_extents(a, b, extent_axes))
        if duplicate and not keyless_via:
            if mounting_hole and dipxml_to_dip and component_defaults:
                rules.update(_restored_component_fields(first, last, component_defaults, None))
            elif mounting_hole and asc_shield:
                raw = written[last.ordinal]
                if not raw.children('ShieldGroup') and _asc_mounting_hole_matches(first, last, a, b, raw):
                    rules[last.path+'/ShieldGroup'] = _ASC_UNASSIGNED_COMPONENT_SHIELD
            continue
        keyless_placement = option_defaults and a['Type'] != 16 and bool(pad_options)
        if not (pad_keys or keyless_via or keyless_placement or component_defaults or pivot):
            continue
        if destination == 'asc':
            raw = written[last.ordinal]
            if keyless_via and raw.scalar('ViaStyle') != last.target('Via').ordinal:
                continue
            raw_frame = _asc_placed_pad_frame(raw, last, b, saved)
            if raw_frame is None:
                continue
            target, wire_pads = raw_frame
        else:
            target = _xy(last), (b['OriginX'], b['OriginY']), list(map(_xy, saved))
            raw = None
            wire_pads = repeat(None, len(saved))
        positions = _xy(first), target[0]
        rotation = _pcb_rotation(first['Angle'])
        pivot_grid = all(saved_pad_grid_length(old, new) for old, new in zip(*positions, strict=True))
        shifted = _positional_pad_frame(first, last['Angle'], earlier, target, rotation, shifted=first.path in frame_owners)
        if pivot:
            same_pad_order = all((old['StringNumber'], old['Name']) == (new['StringNumber'], new['Name'])
                                 for old, new in zip(earlier, saved, strict=True))
            rules.update(_placement_pivot_rules(first, last, a, b, target, destination=destination,
                         shifted=shifted and same_pad_order, announced=first.path in frame_owners,
                         pivot_grid=pivot_grid, left=left, right=right))
        if not (pad_keys or pad_options or component_defaults):
            continue
        source_anchors, saved_anchors = ([tuple(row[field] for field in fields) for row in rows] for rows in (earlier, saved))
        source_counts, saved_counts = Counter(source_anchors), Counter(saved_anchors)
        proved_pad = False
        for old, new, old_anchor, saved_anchor, written_xy, wire in zip(
                earlier, saved, source_anchors, saved_anchors, target[2], wire_pads, strict=True):
            key = old.path+'/Id'
            optional_fields = pad_options.get(new.path, ())
            keyless_pad = keyless_placement and bool(optional_fields) and not old.has('Id') and not new.has('Id')
            if ((key not in pad_keys and not keyless_via and not keyless_pad) or new.path in changed_targets
                    or source_counts[old_anchor] != 1 or saved_counts[saved_anchor] != 1
                    or not _stable_pad_main_geometry(old, new, verified_fields)):
                continue
            earlier_xy = _xy(old)
            grid = pivot_grid and all(saved_pad_grid_length(x, y) for x, y in zip(earlier_xy, written_xy, strict=True))
            fixed = first['Angle'] == last['Angle'] and _same_pcb_world_anchor(*positions, earlier_xy, written_xy, rotation)
            if not (grid or fixed or shifted):
                continue
            proved_pad = True
            rules.update(_restored_pad_options(old, new, optional_fields, wire, left, right))
            if keyless_via and all(left.get(old.path+'/'+field) == right.get(new.path+'/'+field)
                                   for field in ('Net', 'DirectNet')):
                if via_styles := _via_style_projection(first, last, written_styles):
                    rules.update(_restored_via_footprint(first, last, component_defaults, raw))
                    rules.update(_via_derived_pad_grid(old, new, via_styles))
                    if 'Standard' in optional_fields and _asc_independent_via_pad(old, new, wire):
                        rules[new.path+'/Standard'] = PCB_ASC_VIA_PAD_INHERITANCE
            if key not in pad_keys:
                continue
            rules[key] = _POSITIONAL_PAD_KEY_RULE
            rules.update((field, rule) for field, rule in positional_pad_contour_grid(old, new, wire).items()
                         if field not in verified_fields)
            for field in (*_POSITIONAL_PAD_LENGTHS, 'X', 'Y'):
                path = new.path+'/'+field
                if path in verified_fields or old[field] == new[field]:
                    continue
                if field in ('X', 'Y') and (not grid or not saved_pad_grid_length(old[field], new[field])):
                    rules[path] = _POSITIONAL_PAD_FRAME
                else:
                    rules[path] = _POSITIONAL_PAD_GRID
        if component_defaults and (proved_pad or shifted or _equivalent_component_origin(
                first, last, a, b, target, pivot_grid, rotation)):
            rules.update(_restored_component_fields(first, last, component_defaults, raw))
    return rules
