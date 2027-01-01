"""User-supplied export references, without normalizing away their syntax."""
import gc
from bisect import bisect_left
from collections import ChainMap, Counter, defaultdict
from dataclasses import dataclass
from decimal import Decimal
from fractions import Fraction
from functools import cache, lru_cache, partial
from heapq import merge
from itertools import chain
import math
from operator import itemgetter
from pathlib import Path
import re
from struct import pack, unpack
from xml.parsers import expat

import diptracelib as lib
from diptracelib import _diptrace_native
from diptracelib.common import asc, xml
from diptracelib.common.measurements import LengthUnits, SHARED_PER_UNIT
from diptracelib.common.source_tree import SourceElement
from diptracelib.source_syntax import load_text_source
from ..common.cli import PROCESSING_ERRORS
from .asc_frames import asc_fields as _asc_shape_fields, asc_flat_shapes as _asc_flat_shapes
from .asc_frames import _named_number as _asc_named_number, _number as _asc_positional_number
from .asc_frames import (
    _COMPONENT_REMEASURED_SIZE, _PATTERN_REMEASURED_SIZE,
    accepted_asc_coordinate, asc_footprint_frames, asc_owner_model_agreement, asc_shape_groups,
    asc_fiducial_extents, asc_remeasured_sizes, footprint_extent_bounds, footprint_frame_origins, has_legacy_drawing_coordinates,
)
from .asc_disabled_members import retained_asc_disabled_members
from .asc_slots import (
    BOUNDARY_PAD_DEFAULTS_RULE, DETACHED_DIMENSION_RULE, DORMANT_HOLE_VACANCY_RULE, DRAWING_SLOT_RULE, EMPTY_HOLE_BOUNDARY_RULE,
    EMPTY_SYMBOL_DRAWING_RULE, HOLE_SLOT_RULE, PAD_SLOT_RULE,
    DORMANT_PAD_VACANCY_RULE, OMITTED_DIMENSION_RULE, OMITTED_SYMBOL_MEMBER_RULE,
    PCB_ASC_EMPTY_SHAPE_ROW as _PCB_ASC_EMPTY_SHAPE_ROW,
    RESERVED_PAD_CONTENT_RULE, RETAINED_DISABLED_MEMBER_RULE, SYMBOL_SLOT_RULE,
    _drawing_slots, asc_component_model_path, detached_dimension_selectors, dimension_slot_projections,
    drawing_boundary_selected, drawing_slot_projections, matched_dormant_drawing_positions,
    asc_cleared_slot_group_zero, asc_empty_hole_slot, hole_boundary_projections, pad_slot_projections,
    pcb_asc_empty_shape_slot, symbol_slot_projections,
)
from .acceptance import (
    COMPONENT_ELIXML_GEOMETRIC_FONT, UNAVAILABLE_PAD_KEY,
    LEGACY_DCHXML_LENGTH_PLACES, LIBRARY_XML_REFLECTED_STYLE_SIDE, LIBRARY_XML_STYLE_SIDE,
    PCB_ASC_CACHE_SUPPLIER_DEFAULTS, PCB_ASC_CACHE_SUPPLIER_FIELDS, PCB_ASC_PLACED_SUPPLIER_DEFAULTS,
    PCB_ASC_PLACED_SUPPLIER_FIELDS,
    PCB_GEOMETRIC_DRAWINGS, PCB_GEOMETRIC_EMPTY_LINE,
    _BINARY_COORDINATE_LIMIT, _PCB_ASC_LENGTH_STEP, _asc_scalar, _binary_degree_angle, _elixml_attachments, _wire_grid,
    dchxml_footprint_pad_projection, dchxml_positional_pad_keys, dchxml_serialized_pad_keys, elixml_serialized_pad_keys,
    equivalent_standalone_pad_style_side, reflected_surface_terminals,
    libxml_serialized_pad_keys,
    pcb_asc_class_rule_precision, pcb_asc_clearance_precision, pcb_asc_drc_size_limit_print, pcb_asc_fill_precision,
    pcb_asc_legacy_pour_regions, pcb_asc_mirrored_class_clearances,
    pcb_asc_net_rule_precision, pcb_asc_pad_angle_precision, pcb_asc_pad_corner_precision, pcb_asc_pad_endpoint_slots,
    pcb_asc_pad_size_precision, pcb_asc_round_drill_precision,
    pcb_asc_placement_angle_precision,
    pcb_asc_routing_fields,
    pcb_asc_placed_supplier_fields, pcb_asc_reference_empty_placed_suppliers, pcb_asc_teardrop_precision,
    pcb_asc_trace_precision,
    pcb_asc_unused_clearance_cells, pcb_asc_via_style_precision,
    pcb_trace_point_defaults,
    pcb_xml_board_outline_precision, pcb_xml_disabled_loop_attributes, pcb_xml_drc_size_limit_print, pcb_xml_equivalent_placement_extents,
    pcb_xml_polygon_placement_measurements, pcb_xml_pour_outline_precision,
    pcb_xml_reference_inactive_neck_default,
    pcb_xml_reference_cached_pin_labels, pcb_xml_reference_default_membership,
    pcb_xml_reference_obround_contours, pcb_xml_reference_pad_fields, pcb_xml_reference_placed_template_defaults,
    pcb_xml_reference_polygon_contours, pcb_xml_trace_defaults,
    pcb_xml_unpaired_route_indices, pcb_xml_unreferenced_pad_polygons, pcb_xml_zero_pad_delays,
    schematic_asc_inherited_pen_width, schematic_asc_placement_angle_grid, schematic_asc_vector_caption_fonts,
    schematic_dch_empty_subfolder_indices, schematic_placement_angle_grid,
    paired_standalone_xml_patterns, retained_xml_recovery_switches, standalone_xml_pad_projection,
    standalone_xml_reference_geometry, _STANDALONE_INACTIVE_CONTOUR,
    _STANDALONE_BODY,
    _LEGACY_XML_CORNER_MEMBERSHIP, _LIBXML_PAD_KEYS, _PCB_XML_POLYGON_PRECISION, _STANDALONE_CORNER_PRECISION,
    _STANDALONE_INACTIVE_DRILL, _STANDALONE_SHARED_TERMINALS, _STANDALONE_XML_INCH_PRECISION,
    ELIXML_ROUND_TERMINAL_OUTLINE,
    _standalone_pattern_identity, _standalone_unnamed_path, _standalone_xml_patterns,
    _LIBRARY_XML_CENTERED_FRAME, _LIBRARY_XML_SAVED_FRAME,
    _exact_xml_length, _xml_attribute, _xml_contents, _xml_contour_vertices, _xml_display_units, _xml_key,
    _same_pcb_xml_placement_units, _xml_measurement_prints_as, _xml_records, _xml_unique_keys, _xml_wire_pair,
)
from .cache_order import (
    _reorder, matched_schematic_reference_order, matched_schematic_supplemental_styles,
    remap_sibling_path, schematic_active_cache_order_matches, schematic_slot_order,
    verified_schematic_cache_order,
)
from .comparison import _ordered_changes, compare, compare_ordered, model_changes, model_state, status
from .component_symbol_geometry import (
    COMPONENT_ASC_SYMBOL_COORDINATE_GRID, COMPONENT_ASC_SYMBOL_FRAME, PIN_NAME_TERMINATOR,
    component_asc_relative_symbol_frame, elixml_positional_member_id,
    paired_elixml_parts, reference_component_asc_declared_extents, reference_component_asc_midpoint_fields,
    reference_component_asc_symbol_grid,
    reference_symbol_extent_bounds,
    reference_symbol_print_frame, reference_symbol_text_angle_print,
)
from .library_catalogue import (
    CATALOGUE_ORDER_NOTICE, EMPTY_CATALOGUE_ROW_RULE, UNNAMED_CATALOGUE_RULE, explicit_empty_catalogue_rows,
    reopened_catalogue_order, reopened_pattern_selection_keys,
    repeated_component_asc_classification,
)
from .elixml_footprints import (
    REMOVED_FOOTPRINT_RULE, RETAINED_PADLESS_RULE, elixml_footprint_declarations, footprint_declaration,
    named_primary_footprints, reference_elixml_retained_padless,
)
from .elixml_pins import (
    elixml_symbol_projection, elixml_symbol_save_frames, matched_native_symbol_parts, reference_elixml_retained_folders,
)
from .group_keys import footprint_group_members, standalone_group_keys
from .xml_inactive_drawings import RETAINED_INACTIVE_DRAWING, retained_xml_drawings
from .pcb_asc_saved_frames import PCB_ASC_DIP_SAVED_FRAME, PCB_ASC_SAVED_FRAME, PCB_ASC_SAVED_PAD_ANCHOR
from .pcb_classification import (
    pcb_blank_standalone_category_evidence, pcb_xml_serialized_cached_symbol_category_names,
    reference_pcb_blank_standalone_categories, reference_pcb_classification_keys,
    reference_pcb_pattern_catalogue, reference_pcb_pattern_catalogue_wire, reference_pcb_pattern_selector_keys,
)
from .pcb_design_checks import pcb_xml_design_check_fields, reference_pcb_xml_drc_clearance_print, unchanged_pcb_design_checks
from .pcb_drawing_precision import (
    PCB_ASC_BOARD_BOX_CORNERS, PCB_FILLED_BOARD_DRAWINGS, PCB_FILLED_DRAWING_STROKE, PCB_XML_BOARD_BOX_CORNERS,
    PCB_ASC_INACTIVE_DRAWING_LAYER, PCB_XML_BOARD_DRAWING_PRECISION,
    pcb_asc_bottom_silk_layer_index, pcb_asc_fixed_refdes_evidence, pcb_asc_reference_board_polygons, pcb_xml_board_outline_display,
    reference_pcb_asc_board_drawing_precision, reference_pcb_asc_board_text_precision, reference_pcb_asc_cached_footprint_vertices,
    reference_pcb_asc_cached_symbol_drawings, reference_pcb_asc_fixed_refdes_positions,
    reference_pcb_asc_generated_marking_positions,
    reference_pcb_asc_placed_drawing_precision, reference_pcb_asc_refdes_angles,
    pcb_reference_board_boxes, pcb_xml_reference_drawing_anchors, reference_pcb_placed_xml_drawings,
    reference_pcb_xml_board_drawing_precision, reference_pcb_xml_cached_footprint_vertices,
    reference_pcb_xml_cached_symbol_drawings, reference_pcb_xml_teardrop_geometry,
)
from .pcb_fill import (
    compressed_fill_rows, pcb_xml_pours_without_fill_fields, reference_fill_precision, unchanged_pcb_pours_without_fill,
)
from .pcb_generated_markings import (
    RECONSTRUCTED_REFERENCE_CAPTION, pcb_xml_reconstructed_marking_facts, pcb_xml_retained_reference_markings,
)
from .pcb_legacy_pad_styles import (
    reference_pcb_inactive_pad_contours, reference_pcb_legacy_pad_styles, reference_pcb_static_via_defaults,
    reference_pcb_static_via_template_drills, reference_pcb_via_style_lengths,
)
from .pcb_legacy_placement_options import (
    reference_pcb_legacy_grid_alignment, reference_pcb_legacy_net_teardrops,
    reference_pcb_legacy_placement_options,
)
from .pcb_placement_precision import (
    _asc_record_contents, pcb_asc_cached_extent_evidence, pcb_asc_contour_evidence, pcb_asc_placed_extent_evidence,
    pcb_pad_position_evidence, pcb_xml_pad_position_evidence,
    reference_pcb_asc_board_outline, reference_pcb_asc_cached_footprint_extents, reference_pcb_asc_pad_contours,
    reference_pcb_asc_pad_positions,
    reference_pcb_asc_mounting_hole_precision,
    reference_pcb_asc_placed_footprint_extents, reference_pcb_asc_placement_precision,
    reference_pcb_xml_mounting_hole_precision, reference_pcb_xml_pad_positions,
    reference_pcb_xml_placement_precision,
    reference_pcb_xml_retained_footprint_holes,
)
from .pcb_board_settings import (
    PCB_APPLICATION_PREFERENCES, pcb_xml_reference_group_state, reference_pcb_asc_board_setting_print,
    reference_pcb_legacy_layer_panel, reference_pcb_xml_board_setting_print, reference_pcb_xml_group_flag_defaults,
    reference_pcb_xml_table_print,
)
from .pcb_stack_precision import reference_pcb_asc_stack_precision, reference_pcb_xml_ring_print, reference_pcb_xml_stack_precision
from .pcb_trace_precision import (
    PCB_LEGACY_XML_RATLINE_PRINT_PLACES, PCB_XML_TRACE_PRECISION, pcb_asc_ratline_evidence, pcb_xml_ratline_evidence,
    reference_pcb_asc_differential_route_precision,
    reference_pcb_asc_ratline_precision,
    reference_pcb_trace_precision,
    reference_pcb_xml_differential_defaults,
    reference_pcb_xml_differential_route_precision,
    reference_pcb_xml_ratline_precision,
)
from .pcb_xml_cached_symbols import pcb_xml_cached_symbol_headers, verify_pcb_cached_symbol_headers
from .pcb_xml_placement_members import (
    PCB_ASC_VIA_PAD_INHERITANCE, PCB_XML_VIA_GENERATED_PAD_NUMBER, pcb_positional_placement_members,
    pcb_xml_placement_members,
)
from .project_xml_cached_pins import project_xml_cached_pin_fields
from .project_xml_inactive_members import asc_positional_pad_roster, reference_dch_reserved_holes
from .project_xml_positions import (
    project_xml_catalogue_ids, schematic_xml_placement_fields, schematic_xml_placement_pairs,
)
from .report_rows import difference_rows
from .schematic_classification import (
    NORMAL_SHEET_ID_NOTICE, reference_schematic_pattern_catalogue, reference_schematic_pattern_classifications,
    schematic_pattern_catalogue_wire, schematic_pattern_classification_wire,
)
from .schematic_drawing_defaults import reference_geometric_text_defaults, reference_schematic_xml_setting_widths
from .schematic_generated_labels import ASC_RULE as SCHEMATIC_ASC_MATERIALIZED_LABEL
from .schematic_generated_labels import RULE as SCHEMATIC_DCH_MATERIALIZED_LABEL
from .schematic_generated_labels import (
    binary_caption_projection, corroborated_schematic_caption_edges, corroborated_schematic_labels,
    reference_unused_asc_global_label,
)
from .schematic_extents import (
    has_legacy_schematic_drawing_coordinates, reference_dch_footprint_grid_ties, reference_dch_recovery_defaults,
    reference_dch_retained_inherited_pad, reference_dchxml_measured_extents, reference_dchxml_recomputed_extents,
    reference_legacy_asc_drawing_ties, schematic_asc_extent_declarations, schematic_asc_extent_evidence,
)
from .schematic_marking_precision import (
    reference_schematic_marking_fields, schematic_xml_angle_fields, schematic_xml_marking_model_angles, schematic_xml_text_drawing_angles,
    schematic_xml_text_drawing_model_angles,
)
from .schematic_pin_precision import (
    reference_cached_pin_label_bindings, reference_cached_xml_pin_labels,
    reference_placed_pin_bindings, reference_placed_xml_pin_print,
)
from .schematic_route_points import (
    DCH_COINCIDENT_ROUTE_POINT, ROUTE_POINT_COMPACTION, ROUTE_XML_SCALE,
    compare_point_tables, reference_route_handles,
    reference_schematic_net_class_print, unchanged_dchxml_route_prints,
)
from .schematic_xml_geometry import (
    SCHEMATIC_SYMBOL_PRINT_UNITS, reference_placed_schematic_drawings, reference_schematic_cached_geometry,
    reference_schematic_footprint_drawing_lengths, reference_schematic_footprint_settings, reference_schematic_recovery_switches,
)
from .schematic_xml_pad_keys import (compacted_pad_source_path, reference_compacted_cached_contours,
                                     reference_compacted_cached_pad_keys, reference_compacted_pad_sources)
from .schematic_xml_styles import (
    DUPLICATE_STYLE_RULE, duplicate_reference_styles, schematic_xml_active_footprint_selections,
    schematic_xml_component_pairs, schematic_xml_footprint_selections, schematic_xml_placed_pin_net_keys,
)
from .schematic_xml_footprint_frames import (
    legacy_footprint_frame_models, reference_legacy_footprint_frames, schematic_xml_footprint_model_frames,
    schematic_xml_footprint_serialized_frames,
)
from .schematic_xml_footprint_merges import MERGED_FOOTPRINT_RULE, schematic_xml_footprint_merges
from .schematic_xml_shared_symbols import (
    ACTIVE_SYMBOL_REUSE_RULE, PLACED_SELECTION_SIZE_RULE, RETAINED_ORIGIN_RULE, SHARED_SYMBOL_RULE,
    reference_schematic_hidden_origins, schematic_xml_retained_selection_sizes,
    schematic_xml_active_symbol_reuse, schematic_xml_component_style_keys, schematic_xml_shared_symbols,
    verified_hidden_origin_pin_bindings,
)
from .xml_drawing_vertices import _VERTEX_TAGS, project_xml_drawing_fields, standalone_xml_drawing_vertices
from .xml_binary_footprint_sizes import standalone_xml_first_save_sizes
from .xml_footprint_frames import standalone_xml_dimension_rules, standalone_xml_footprint_length_rules
from .xml_pad_style_fields import (
    PAD_VERTEX_RULE, empty_terminal_shape_labels, schematic_xml_round_drill_default,
    standalone_pad_style_field_projections, xml_pad_style_segment_defaults,
)
from .xml_style_keys import (
    STYLE_KEY_RULE, STYLE_MEMBERSHIP_RULE, STYLE_SPLIT_RULE, UNUSED_STYLE_RULE,
    pcb_project_pad_settings, project_xml_pad_style_matches, standalone_pad_style_matches,
)

_XML_ATTRIBUTE = re.compile(rb"""\s+([-\w:]+)\s*=\s*(?:"([^"]*)"|'([^']*)')""")
_LIBRARY_HEADER = re.compile(rb"""\A(?:\xef\xbb\xbf)?\s*(?:<\?xml[^?]*\?>\s*)?<Library(?=[\s/>])""")
_STANDALONE_TYPES = {'libxml': b'DipTrace-PatternLibrary', 'elixml': b'DipTrace-ComponentLibrary'}
_BINARY_SAVE_TOKEN = 'standalone-binary-save-token'
_XML_FOOTPRINT_PATHS = {'dchxml': '/Source/Library/Library/Patterns/Pattern',
                        'dipxml': '/Source/Library/Library/Patterns/Pattern',
                        'elixml': '/Library/Library/Patterns/Pattern',
                        'libxml': '/Library/Patterns/Pattern'}
_PCB_XML_NON_TEXT_DRAWINGS = frozenset(('Line', 'Arc', 'Rectangle', 'FillRect', 'Obround', 'FillObround',
                                       'Picture', 'Polyline', 'Polygon'))
_ASC_DRAWING_TEXT_SETTINGS = ('TextHorz', 'TextVert', 'TextAlign', 'TextAngle', 'LineSpacing')
_ASC_SYMBOL_TEXT_SETTINGS = ('VectorFont', 'FontSize', 'FontWidth', 'FontScale', 'Orientation',
                             *_ASC_DRAWING_TEXT_SETTINGS)
_ASC_FOOTPRINT_TEXT_ARGUMENTS = (10, 11, 12, 13, 14, 15, 17)
_ASC_FOOTPRINT_BOUNDARY_FIELDS = ('Width', 'Layer', 'AllLayers', 'Group', *_ASC_DRAWING_TEXT_SETTINGS)
_ASC_GEOMETRIC_TEXT_RULE = 'standalone-asc-geometric-text-settings'
_ASC_GEOMETRIC_EMPTY_LINE_RULE = 'standalone-asc-geometric-empty-line'
_ASC_BLANK_FOOTPRINT_TEXT_RULE = 'standalone-asc-blank-footprint-text-line'
_ASC_EMPTY_SHAPE_BOUNDARY_RULE = 'standalone-asc-empty-shape-boundary'
_ASC_MULTILINE_TEXT_BOX_RULE = 'pattern-asc-multiline-text-header-bounds'
_ASC_LEGACY_STROKE_RULE = 'standalone-asc-legacy-stroke-default'
_ASC_INACTIVE_TEXT_STROKE_RULE = 'standalone-asc-inactive-text-stroke'
_ASC_SYMBOL_TEXT_BOX_RULE = 'component-asc-symbol-text-compatibility-box'
_ASC_EMPTY_SYMBOL_DRAWING_DEFAULTS = 'component-asc-empty-symbol-drawing-defaults'
_ASC_EMPTY_CONTOUR_RULE = 'standalone-asc-empty-pad-contour'
_ASC_ROUNDED_PAD_CONTOUR_RULE = 'standalone-asc-rounded-pad-compatibility-grid'
_ASC_DEFAULT_PAD_TIE_RULE = 'standalone-asc-default-pad-contour-tie'
_ASC_ROTATED_OVAL_RULE = 'standalone-asc-rotated-oval-compatibility-angle'
_PCB_ASC_EMPTY_CONTOUR_RULE = 'pcb-asc-empty-cached-pad-contour'
_PCB_ASC_EMPTY_PLACED_CONTOUR_RULE = 'pcb-asc-empty-placed-pad-contour'
_PCB_ASC_CACHED_BOUNDARY_PAD = 'pcb-asc-reserved-cached-pad-defaults'
_PCB_ASC_RETIRED_CACHE_PAD = 'pcb-asc-retired-cached-pad'
_PCB_ASC_RENUMBERED_CACHE_PAD = 'pcb-asc-retired-cached-pad-position'
_PCB_ASC_BOUNDARY_PAD_FIELDS = ('cl_PadWidth', 'cl_PadHeight', 'cl_PadHole', 'cl_PadHoleH', 'cl_Standard', 'cl_Number')
_PCB_ASC_BOUNDARY_PAD_PROFILES = {(-1, -1, -1, -1, 'Y', -1), (0, 0, 0, 0, 'N', -1), (0, 0, 0, 0, 'N', 0)}
_PCB_ASC_NET_PORT_PAD_PADDING = 'pcb-asc-symbol-only-port-pad-padding'
_PCB_ASC_BLANK_PAD_FIELDS = {
    'cl_Group': (-1,),
    **dict.fromkeys(('cl_Locked', 'cl_Sided', 'cl_SurfacePad'), ('N',)),
    **dict.fromkeys(('cl_PadTerminals', 'cl_PadMask_TopSegments', 'cl_PadMask_BotSegments', 'cl_Point'), ()),
    **dict.fromkeys(('cl_TopMask_State', 'cl_BotMask_State', 'cl_TopPaste_State', 'cl_BotPaste_State',
                     'cl_PadHoleType', 'cl_PadCorner', 'cl_PadShape_X', 'cl_PadShape_Y', 'cl_PadAngle', 'cl_PadShape'), (0,)),
    **dict.fromkeys(('cl_CustomSwell', 'cl_CustomShrink', 'cl_CustomSwell_New', 'cl_CustomShrink_New'), (-1000,)),
    'cl_PadMask_Percent': (50,), 'cl_PadMask_EdgeGap': (Decimal('.9'),), 'cl_PadMask_SegmentGap': (Decimal('.6'),),
    'cl_PadMask_SegmentSide': (3,),
}
_PCB_ASC_RESERVED_SHAPE_RULE = 'pcb-asc-reserved-placed-shape'
_PCB_ASC_CACHED_BOUNDARY_DRAWING = 'pcb-asc-reserved-cached-drawing'
_PCB_ASC_CACHED_DELETED_DRAWING = 'pcb-asc-deleted-cached-drawing-slot'
_PCB_ASC_CACHED_DRAWING_POSITION = 'pcb-asc-cached-drawing-slot-position'
_PCB_ASC_CACHED_PASTE_POINT_TAG = 'pcb-asc-cached-paste-segment-tag'
_PCB_ASC_RESERVED_SHAPE_FIELDS = {
    **dict.fromkeys(('TextHorz', 'TextVert', 'TextAlign', 'Group'), (-1, 0)),
    'LineSpacing': (0, Decimal('1.2')), 'AllLayers': ('N',), 'Marking_Generated': ('N',),
}
_ASC_BOUNDARY_PAD_RULE = 'component-asc-boundary-pad'
_ASC_BOUNDARY_PAD_VALUES = {
    'Number': (-1, 0), 'Number_New': (-1, 0), 'Standard': ('N', 'Y'),
    **dict.fromkeys(('PadWidth', 'PadHeight', 'PadWidth_New', 'PadHeight_New', 'PadHole', 'PadHoleH'), (-1, 0)),
    **dict.fromkeys(('CustomSwell', 'CustomShrink', 'CustomSwell_New', 'CustomShrink_New'), (-1000, 0)),
}


def text_format(format):
    return format == 'asc' or format.endswith('xml')


def _xml_reference_units(data, format):
    class HeaderRead(Exception):
        pass

    units = None

    def start(name, attributes):
        nonlocal units
        units = attributes.get('Units')
        raise HeaderRead

    def doctype(*declaration):
        raise ValueError('DipTrace XML does not use document type declarations')

    parser = expat.ParserCreate()
    parser.StartElementHandler = start
    parser.StartDoctypeDeclHandler = doctype
    try:
        # Feed only as far as the document element. The reference comparison
        # still parses and compares the complete document.
        chunk_size = 64 * 1024
        for offset in range(0, len(data), chunk_size):
            parser.Parse(data[offset:offset+chunk_size], False)
        parser.Parse(b'', True)
    except HeaderRead:
        return units
    except expat.ExpatError as error:
        raise ValueError(f'invalid {format.upper()} at line {error.lineno}, column {error.offset}: {error}') from error


def source_document(data, *, format, family, retain_source=False):
    """Retain unknown fields and ordered values, without unused spelling spans."""
    if format == 'asc' and family in ('component', 'pattern') and not retain_source:
        return asc.load_indexed_source(data, library=True)
    return load_text_source(data, format=format, family=family, retain_source=retain_source)


def _library_save_token(document):
    if document.metadata.get('source_format') in ('elixml', 'libxml'):
        library = document.root.one('Library')
        return next((node for node in library.children('UID32') if xml.syntax_role(node) == 'attribute'), None)
    return None


def _scalar_fact(value, save_token):
    kind = 'serialized-number' if value.kind == 'number' else value.kind
    unit = value.unit or ('serialized units' if value.kind == 'number' else '')
    scalar = value.value
    # Distinguish the generated header token from malformed values or use elsewhere.
    if save_token and type(scalar) is int and 0 <= scalar <= 0xFFFFFFFF:
        kind, unit = 'save-token', ''
    return kind, unit, scalar


def _node_entries(node, path, save_token, items, *, include_children):
    entries = [(path, ('record', '', node.kind))]
    content = []
    arguments = []
    markup_counts = {}
    child_counts = {} if include_children else None
    prefix = path.rstrip('/') + '/'
    for item in items:
        if isinstance(item, SourceElement):
            role = xml.syntax_role(item)
            if role in ('comment', 'instruction'):
                position = len(content) + sum(markup_counts.values())
                ordinal = markup_counts[role] = markup_counts.get(role, 0) + 1
                # Anchor the annotation among ordinary content without
                # treating it as an ordered design record.
                fact = 'xml-comment' if role == 'comment' else 'xml-processing-instruction'
                entries.append((f'{prefix}@{fact}[{ordinal}]', (fact, '', (position, *item.values))))
            else:
                kind = item.kind
                if role != 'attribute':
                    content.append(('element', kind))
                if child_counts is not None:
                    child_counts[kind] = ordinal = child_counts.get(kind, 0) + 1
                    entries.append((f'{prefix}{kind}[{ordinal}]', item))
        else:
            content.append(('value', len(arguments)))
            arguments.append(item)
    entries.append((path+'/@content', ('order', '', tuple(content))))
    for index, value in enumerate(arguments):
        entries.append((f'{path}/@{index}', _scalar_fact(value, node is save_token)))
    return entries


def _node_facts(node, path, save_token):
    return _node_entries(node, path, save_token, node.items, include_children=False)


def source_snapshot(document):
    """Ignore spelling/indentation and attribute order; retain ordered content."""
    return dict(source_rows(document))


def source_rows(document, replaced_tables=None):
    """Yield the same lexical facts in path order, retaining only local rows.

    XML comments and instructions have their own paths, so they cannot affect
    the ordinals of elements named Comment or ProcessingInstruction.
    Sorting each node's immediate entries orders two-digit ordinals and
    argument indices correctly, without building a complete fact dictionary.
    """
    return _source_rows(document.root, '/', _library_save_token(document), replaced_tables)


def _source_rows(root, start, save_token=None, replaced_tables=None):
    stack = [iter(((start, root),))]
    while stack:
        for entry in stack[-1]:
            path, node = entry
            if not isinstance(node, SourceElement):
                yield entry
                continue
            if replaced_tables is not None and path in replaced_tables:
                stack.append(iter(replaced_tables[path]))
                break

            items = node.items
            # Leaves already have fixed path order and need no stack entry.
            if not items:
                yield path, ('record', '', node.kind)
                yield path+'/@content', ('order', '', ())
            elif len(items) == 1 and not isinstance(items[0], SourceElement):
                yield path, ('record', '', node.kind)
                yield path+'/@0', _scalar_fact(items[0], node is save_token)
                yield path+'/@content', ('order', '', (('value', 0),))
            else:
                entries = _node_entries(node, path, save_token, items, include_children=True)
                entries.sort(key=itemgetter(0))
                stack.append(iter(entries))
                break
        else:
            stack.pop()


def _catalogue_rows(table, declarations, positions, *, table_path=None):
    yield from sorted(_node_facts(table, table_path or table.path, None))
    for path, row in sorted(declarations.items()):
        rows = _source_rows(row, path)
        if (index := positions.get(row.path)) is None:
            yield from rows
        else:
            position = (path+'/@position', ('catalogue-position', '', index))
            yield from merge(rows, (position,), key=itemgetter(0))


@dataclass(frozen=True, slots=True)
class _CatalogueSourcePaths:
    prefix: str
    origins: dict
    fallback: '_CatalogueSourcePaths | None' = None

    def get(self, path):
        current = self
        while isinstance(current, _CatalogueSourcePaths):
            if path.startswith(current.prefix):
                end = path.index(']', len(current.prefix))+1
                if (source := current.origins.get(path[:end])) is not None:
                    suffix = path[end:]
                    return source+('' if suffix == '/@position' else suffix)
            current = current.fallback
        return current.get(path) if current is not None else None


def _footprint_aligned_rules(rules, targets, declaration_path=footprint_declaration):
    aligned = {}
    for key, rule in rules.items():
        before, after = (key, key) if isinstance(key, str) else key
        owner = declaration_path(after)
        if owner is None:
            aligned[key] = rule
        elif (target := targets.get(owner)) is not None and before == target+after[len(owner):]:
            aligned[before] = rule
    return aligned


def _project_catalogue_rows(first, last, old_nodes, new_nodes, existing_paths, *, kind='Pattern', include_positions=True):
    old_paths, new_paths = existing_paths or (None, None)
    prefix = first.path+f'/{kind}['
    paths = (_CatalogueSourcePaths(prefix, {path: row.path for path, row in old_nodes.items()}, old_paths),
             _CatalogueSourcePaths(prefix, {path: row.path for path, row in new_nodes.items()}, new_paths))
    old_positions, new_positions = ({row.path: index for index, row in enumerate(table.children(kind), 1)}
                                    if include_positions else {} for table in (first, last))
    return _catalogue_rows(first, old_nodes, old_positions), _catalogue_rows(last, new_nodes, new_positions), paths


def _overlay_drawing_rows(rows, tables):
    def outside_aligned_tables(path):
        parent, name, suffix = path.partition('/Shapes[1]')
        return not name or (suffix and not suffix.startswith('/')) or parent+name not in tables

    return merge((row for row in rows if outside_aligned_tables(row[0])), *tables.values(), key=itemgetter(0))


def _retained_xml_drawing_rows(layouts, new_patterns, source_paths, rules):
    old_tables, new_tables = {}, {}
    first_paths, last_paths = source_paths or (None, None)
    for layout in layouts:
        first, last = layout.before, layout.after
        pattern = first.parent.path
        # A local proof must use the same parent declaration as the outer XML comparison.
        if new_patterns is None:
            peer = pattern
        elif (aligned := new_patterns.get(pattern)) is not None:
            peer = aligned.path
        else:
            continue
        if last.parent.path != peer:
            continue
        prefix = first.path+'/Shape['
        old, new = (table.children('Shape') for table in (first, last))
        old_rows = {row.path: row for row in old}
        new_rows = {f'{prefix}{i}]': new[j] for i, j in enumerate(layout.order, 1)}
        positions = ({row.path: i for i, row in enumerate(rows, 1)} for rows in (old, new))
        a, b = positions
        old_tables[first.path] = _catalogue_rows(first, old_rows, a)
        new_tables[first.path] = _catalogue_rows(last, new_rows, b, table_path=first.path)
        last_paths = _CatalogueSourcePaths(prefix, {path: row.path for path, row in new_rows.items()}, last_paths)

        # Earlier rules were evaluated at lexical positions. Only this proof
        # supplies rules under the newly aligned drawing table.
        rules = {key: rule for key, rule in rules.items()
                 if not (key if isinstance(key, str) else key[0]).startswith(first.path+'/')}
        for key, rule in layout.wire_rules.items():
            path = key if isinstance(key, str) else key[0]
            rules[path] = rule
        rules[first.path+'/@content'] = RETAINED_INACTIVE_DRAWING
        for path, row in new_rows.items():
            rules[path+'/@position'] = RETAINED_INACTIVE_DRAWING
            if path not in old_rows:
                rules.update((field, RETAINED_INACTIVE_DRAWING) for field, _ in _source_rows(row, path))
    return (old_tables, new_tables), (first_paths or {}, last_paths or {}), rules


def _drawing_slot_path(path, slots):
    owner, marker, remainder = path.partition('/Shapes[1]/Shape[')
    if marker:
        ordinal, end, suffix = remainder.partition(']')
        original = slots.get(owner+marker+ordinal+end)
        if original is not None:
            return original+suffix
    return path


def _retained_xml_model(reference, actual, layouts):
    projected = actual.clone()
    slots, retained = {}, set()
    for layout in layouts:
        for owner in layout.owners:
            table = projected.one(owner+'/Shapes')
            original = [row.path for row in table.children('Shape')]
            _reorder(table, 'Shape', layout.order)
            for position, row in enumerate(table.children('Shape')):
                slots[row.path] = original[layout.order[position]]
                if position >= layout.first_retained:
                    retained.add(row.path)
    before, after = model_changes(reference, projected)
    prefixes = tuple(path+'/' for path in retained)
    rules = {path: RETAINED_INACTIVE_DRAWING for path in after.keys()-before.keys()
             if path in retained or path.startswith(prefixes)}
    for layout in layouts:
        rules.update(layout.model_rules)
    return before, after, rules, slots


def _unique_footprint_users(selections, *, include_ambiguous=False):
    usages = defaultdict(list)
    owners = Counter()
    for style, owner in selections:
        usages[style].append(owner)
        owners[owner] += 1
    confirmed = {style: frozenset(group) for style, group in usages.items()
                 if style is not None and all(owner is not None and owners[owner] == 1 for owner in group)}
    if include_ambiguous:
        return {style: confirmed.get(style) for style in usages if style is not None}
    return confirmed


def _pcb_footprint_placement(row):
    key, label = _xml_key(row, 'Id'), row.scalar('RefDes')
    return (key, label) if type(key) is int and key >= 0 and label else None


def _pcb_footprint_placements(document, *, include_ambiguous=False):
    selections = [(_xml_key(row, 'PatternStyle'), _pcb_footprint_placement(row))
                  for row in document.select('/Source/Board/Components/Component')]
    return _unique_footprint_users(selections, include_ambiguous=include_ambiguous)


def _cached_footprint_part(part):
    if name := part.scalar('Name'):
        # An empty label and an omitted label identify the same cached part.
        return (name, part.scalar('PartName') or '', *(_xml_key(part, field) for field in ('RefDes', 'PartType', 'Type')))
    return None


def _cached_footprint_parts(document, *, include_ambiguous=False):
    selections = []
    for part in document.select('/Source/Library/Components/Component/Part'):
        targets = part.children('Pattern')
        if len(targets) > 1:
            return None if include_ambiguous else {}
        selections.append((_xml_key(targets[0], 'Style') if targets else None, _cached_footprint_part(part)))
    return _unique_footprint_users(selections, include_ambiguous=include_ambiguous)


def _xml_patterns_by_users(document, placed, cached):
    patterns = _xml_unique_keys(document, '/Source/Library/Library/Patterns/Pattern', 'PatternStyle')
    if not patterns or placed is None or cached is None:
        return {}
    empty = frozenset()
    bound = {}
    for style, pattern in patterns.items():
        users = placed.get(style, empty), cached.get(style, empty)
        if None not in users and any(users):
            bound[users] = pattern
    return bound


def _pcb_xml_patterns_by_users(document):
    return _xml_patterns_by_users(document, _pcb_footprint_placements(document, include_ambiguous=True),
                                  _cached_footprint_parts(document, include_ambiguous=True))


def _pcb_xml_footprint_style_keys(before, after, matches):
    """Follow renumbered declarations with the same body and complete set of users."""
    candidates = []
    for first, last in matches:
        a, b = (_xml_attribute(row, 'PatternStyle') for row in (first, last))
        if a is not None and b is not None and (a.values != b.values or first.path != last.path):
            candidates.append((first, last, a, b))
    if not candidates or _same_pcb_xml_placement_units(before, after)[1] is None:
        return {}
    earlier, saved = map(_pcb_xml_patterns_by_users, (before, after))
    paired = {(earlier[key].path, saved[key].path) for key in earlier.keys() & saved.keys()}
    style_path = '/Source/Library/Library/PadStyles/PadStyle'
    styles = tuple({key: _xml_contents(row) for key, row in _xml_unique_keys(tree, style_path, 'Name').items()}
                   for tree in (before, after))
    rule = 'pcb-xml-footprint-style-keys'
    rules, renamed = {}, {}
    for first, last, a, b in candidates:
        if (first.path, last.path) not in paired:
            continue
        if _xml_contents(first, omit=('PatternStyle',)) != _xml_contents(last, omit=('PatternStyle',)):
            continue
        dependencies = {_xml_key(row, 'Style') for row in chain(first.children('DefPad'), first.select('Pads/Pad'))}
        if any(key is not None and (key not in styles[0] or styles[0][key] != styles[1].get(key)) for key in dependencies):
            continue
        if a.values != b.values:
            renamed[a.values[0]] = b.values[0]
            rules[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = rule
        if first.path != last.path:
            rules[_xml_wire_pair(first.path+'/@position', last.path+'/@position')] = rule

    if renamed:
        for scope, attribute, identity, cached in (
                ('/Source/Board/Components/Component', 'PatternStyle', _pcb_footprint_placement, False),
                ('/Source/Library/Components/Component/Part', 'Style', _cached_footprint_part, True)):
            old = {node.path: node for node in before.select(scope)}
            for node in after.select(scope):
                prior = old.get(node.path)
                if prior is None or identity(prior) != identity(node):
                    continue
                a, b = (part.child('Pattern') if cached else part for part in (prior, node))
                if a is None or b is None:
                    continue
                previous, current = (_xml_attribute(row, attribute) for row in (a, b))
                if (previous is not None and current is not None and previous.path == current.path
                        and renamed.get(previous.values[0]) == current.values[0]):
                    rules[current.path+'/@0'] = rule
    return rules


def _pcb_cached_template_owners(document):
    groups = defaultdict(list)
    for slot, component in enumerate(document.select('/Source/Library/Components/Component'), 1):
        for unit, part in enumerate(component.children('Part'), 1):
            links = part.children('Pattern')
            if len(links) == 1 and (style := _xml_key(links[0], 'Style')):
                groups[style].append(f'/Board[1]/CacheLib[1]/Slots[1]/Slot[{slot}]/Definition[{unit}]')
    return groups


def _pcb_cached_template_prefix(old, new, patterns, prefixes, left, right):
    prefix = _xml_attribute(old, 'RefDes')
    if (prefix is None or not isinstance(prefix.values[0], str) or not prefix.values[0]
            or _xml_attribute(new, 'RefDes') is not None or prefixes != {prefix.values[0]}):
        return {}, {}
    paths = [pattern.path+'/RefDes' for pattern in patterns]
    expected = 'text', '', prefix.values[0]
    if any(pattern.get('RefDes') not in (None, '') or left.get(path) != expected or path in right
           for pattern, path in zip(patterns, paths, strict=True)):
        return {}, {}
    rule = 'pcb-xml-reference-cached-template-prefix'
    return dict.fromkeys(paths, rule), dict.fromkeys((prefix.path, prefix.path+'/@0', prefix.path+'/@content'), rule)


def _reference_pcb_cached_template_metadata(before, after, left, right, input_delta, *, original):
    """Check retained settings and generated prefixes on the same cached footprints."""
    if (original is None or input_delta is None
            or any(tree.metadata.get('source_version') != '4.3.0.5' for tree in (before, after))
            or not any(path.endswith(('/Pattern[1]/RefDes', '/Pattern[1]/RecoveryCode_Generator',
                                      '/Pattern[1]/RecoveryCode_Model')) for path in left)):
        return {}, {}
    earlier, saved = map(_pcb_xml_patterns_by_users, (before, after))
    owners_before, owners_after = map(_pcb_cached_template_owners, (before, after))
    authored, reopened = input_delta
    model, syntax = {}, {}
    for users in earlier.keys() & saved.keys():
        placed, cached = users
        if placed or not cached:
            continue
        old, new = earlier[users], saved[users]
        old_key, new_key = (_xml_key(row, 'PatternStyle') for row in (old, new))
        owners = owners_before.get(old_key, ())
        if len(owners) != len(cached) or owners != owners_after.get(new_key):
            continue
        patterns = []
        prefixes = {part[2] for part in cached}
        for owner in owners:
            parts = original.select(owner+'/Part[1]')
            footprints = original.select(owner+'/Pattern[1]')
            header = ('@record', 'Name', 'PartName', 'RefDes', 'PartType', 'Type')
            fields = (owner+'/Part[1]/'+field for field in header)
            if (len(parts) != 1 or len(footprints) != 1
                    or any(left.get(p) != right.get(p) or authored.get(p) != reopened.get(p) for p in fields)):
                break
            patterns.append(footprints[0])
            prefixes.add(parts[0]['RefDes'])
        else:
            same_declaration = old.path == new.path and old_key == new_key
            modeled, wire = _pcb_cached_template_prefix(old, new, patterns, prefixes, left, right)
            model.update(modeled)
            if same_declaration:
                syntax.update(wire)
            if new.child('RecoveryCode') is not None and all(not row.get('RecoveryCode', '') for row in patterns):
                proofs = [retained_xml_recovery_switches(old, new, pattern.path, left, right, input_delta,
                                                         'pcb-xml-preserved-cached-recovery-switches') for pattern in patterns]
                if all(proofs):
                    for modeled, wire in proofs:
                        model.update(modeled)
                        if same_declaration:
                            syntax.update(wire)
    return model, syntax


def _legacy_pcb_caption_body(row, texts):
    fields = {'Id', 'Type', 'Locked', 'Layer', 'FontVector', 'FontName', 'FontSize', 'FontWidth', 'FontScale',
              'FontMono', 'LineSpacing', 'TextShow', 'HorzAlign', 'VertAlign', 'TextAlign', 'Angle', 'AllLayers'}
    _, attributes, contents = _xml_contents(row)
    if (not {field for field, _ in attributes} <= fields or _xml_key(row, 'Type') != 'Text'
            or tuple(item[0] for item in contents) != ('Lines', 'Points')):
        return False
    lines, points = (row.child(name) for name in ('Lines', 'Points'))
    if any(table.arguments or len(table.children()) != 1 for table in (lines, points)):
        return False
    line, point = lines.child('Item'), points.child('Item')
    return (line is not None and not line.children() and (line.values in ((), ('',))
            or len(line.values) == 1 and texts == {line.values[0]})
            and point is not None and not point.arguments and _xml_contents(point)[2] == ()
            and {field for field, _ in _xml_contents(point)[1]} == {'X', 'Y'})


def _pcb_retained_reference_caption_rows(before, after, pairs, verified):
    earlier, saved = map(_pcb_xml_patterns_by_users, (before, after))
    aligned = any(old.path != new.path for old, new in pairs)
    destinations = {new.path: old.path for old, new in pairs}
    placements = {(_xml_key(row, 'Id'), row.scalar('RefDes')): row.path.removeprefix('/Source[1]')
                  for row in before.select('/Source/Board/Components/Component')}
    rules = {}
    for users in earlier.keys() & saved.keys():
        old, new = earlier[users], saved[users]
        if users[1] or not users[0] or destinations.get(new.path, None if aligned else new.path) != old.path:
            continue
        a, b = old.child('Shapes'), new.child('Shapes')
        if a is None or b is None:
            continue
        first, last = (table.children('Shape') for table in (a, b))
        if len(first) <= len(last) or any((_xml_key(x, 'Type'), _xml_key(x, 'Id')) !=
                                          (_xml_key(y, 'Type'), _xml_key(y, 'Id'))
                                          for x, y in zip(first, last)):
            continue
        count = 0
        for index, row in enumerate(first[len(last):], len(last)+1):
            paths = [placements[user]+f'/Pattern[1]/Shapes[1]/Shape[{index}]' for user in users[0]]
            if all(path in verified for path in paths) and _legacy_pcb_caption_body(row, {verified[p] for p in paths}):
                rules.update((path, RECONSTRUCTED_REFERENCE_CAPTION) for path, _ in _source_rows(row, row.path))
                count += 1
        if count == len(first)-len(last) and len(a.items) == len(first) and len(b.items) == len(last):
            rules[a.path+'/@content'] = RECONSTRUCTED_REFERENCE_CAPTION
    return rules


def _schematic_xml_patterns_by_users(document):
    selections = schematic_xml_footprint_selections(document, check_pins=True)
    if selections is None:
        return {}
    placed = _unique_footprint_users(selections, include_ambiguous=True)
    cached = _unique_footprint_users(schematic_xml_active_footprint_selections(
        document, legacy_headers=document.metadata.get('source_version') == '4.3.0.5'), include_ambiguous=True)
    return _xml_patterns_by_users(document, placed, cached)


def _xml_footprint_sharing(before, after, patterns_by_users):
    """Report a change in which owners share one serialized footprint."""
    earlier, saved = (patterns_by_users(document) for document in (before, after))
    if not earlier or not saved:
        return None

    def owner_sets(patterns):
        return {pattern.path: ({('placed', owner) for owner in placed} | {('cached', owner) for owner in cached})
                for (placed, cached), pattern in patterns.items()}

    def splits(source, destination):
        owners = {owner: path for path, group in destination.items() for owner in group}
        for path, group in sorted(source.items()):
            targets = {owners.get(owner) for owner in group}
            if None in targets or len(targets) < 2:
                continue
            if set().union(*(destination[key] for key in targets)) == group:
                yield path, sorted(targets), sum(scope == 'placed' for scope, _ in group), len(group)

    first, last = owner_sets(earlier), owner_sets(saved)
    findings = []
    counts = {}
    for kind, source, destination in (('split', first, last), ('merge', last, first)):
        count = 0
        for path, targets, placements, total in splits(source, destination):
            count += 1
            if len(findings) < 20:
                left, right = ([path], targets) if kind == 'split' else (targets, [path])
                findings.append(dict(change=kind, before=left, after=right,
                                     placements=placements, cached_parts=total-placements))
        if count:
            counts[kind] = count
    return dict(counts=counts, examples=findings) if counts else None


def _design_xml_pattern_pairs(before, after, *, removed=()):
    """Align named declarations while retaining position, selectors and all body facts."""
    scope = '/Source/Library/Library/Patterns'
    tables = [tree.select(scope) for tree in (before, after)]
    if any(len(side) != 1 for side in tables):
        return None
    first, last = (side[0] for side in tables)
    earlier, saved = (table.children('Pattern') for table in (first, last))
    if first.path != last.path or any(len(table.items) != len(rows)
                                     for table, rows in zip((first, last), (earlier, saved), strict=True)):
        return None
    aliases = {row.path for row in removed}
    earlier = [row for row in earlier if row.path not in aliases]

    def unique(rows, key):
        pairs = [(key(row), row) for row in rows]
        counts = Counter(value for value, _ in pairs)
        return {value: row for value, row in pairs if value and counts[value] == 1}

    def identity(row):
        name, unique_name = _standalone_pattern_identity(row)
        return (name, unique_name) if name else None

    def shared_pairs(a, b):
        return [(a[key], b[key]) for key in a.keys() & b.keys()]

    def unused_rows(matches):
        old_matched = {a.path for a, _ in matches}
        new_matched = {b.path for _, b in matches}
        return ([row for row in earlier if row.path not in old_matched],
                [row for row in saved if row.path not in new_matched])

    def used_patterns(usage, rows, unused, name_key=identity):
        keys = Counter(_xml_key(row, 'PatternStyle') for row in rows)

        def owner_key(row):
            name, style = name_key(row), _xml_key(row, 'PatternStyle')
            if name and keys[style] == 1 and (group := usage.get(style)):
                return name, group
            return None

        return unique(unused, owner_key)

    matches = shared_pairs(unique(earlier, identity), unique(saved, identity))
    if before.metadata['source_format'] == 'dipxml':
        old_unused, new_unused = unused_rows(matches)
        matches.extend(shared_pairs(used_patterns(_pcb_footprint_placements(before), earlier, old_unused),
                                    used_patterns(_pcb_footprint_placements(after), saved, new_unused)))
    old_unused, new_unused = unused_rows(matches)
    matches.extend(shared_pairs(used_patterns(_cached_footprint_parts(before), earlier, old_unused),
                                used_patterns(_cached_footprint_parts(after), saved, new_unused)))
    old_unused, new_unused = unused_rows(matches)
    bodies = [unique(rows, lambda row: _xml_contents(row, omit=('PatternStyle',))) for rows in (old_unused, new_unused)]
    matches.extend(shared_pairs(*bodies))
    if before.metadata['source_format'] == 'dchxml':
        for selections in (schematic_xml_footprint_selections, schematic_xml_active_footprint_selections):
            old_unused, new_unused = unused_rows(matches)
            if not old_unused or not new_unused:
                break
            users = [_unique_footprint_users(selections(doc)) for doc in (before, after)]
            paired = [used_patterns(group, rows, unused, lambda row: row.scalar('Name'))
                      for group, rows, unused in zip(users, (earlier, saved), (old_unused, new_unused), strict=True)]
            matches.extend(shared_pairs(*paired))
    return first, last, matches


def _align_design_catalogue_rows(first, last, matches, rules, *, kind='Pattern', separate_unmatched=False):
    if not separate_unmatched and not any(a.path != b.path for a, b in matches):
        return None

    earlier, saved = (table.children(kind) for table in (first, last))
    old_nodes = {row.path: row for row in earlier}
    targets = {b.path: a.path for a, b in matches}
    prefix = first.path+f'/{kind}['
    # Give unmatched additions their own comparison positions. The report
    # still names the actual destination path of each declaration.
    new_nodes = {}
    for ordinal, row in enumerate(saved, len(earlier)+1):
        new_nodes[targets.get(row.path, f'{prefix}{ordinal}]')] = row

    def catalogue_path(path):
        return path[:path.index(']', len(prefix))+1] if path.startswith(prefix) else None

    return old_nodes, new_nodes, _footprint_aligned_rules(rules, targets, catalogue_path)


def _schematic_xml_net_pairs(before, after, orders):
    tables = [tree.select('/Source/Schematic/Nets') for tree in (before, after)]
    if any(len(rows) != 1 for rows in tables):
        return None
    first, last = (rows[0] for rows in tables)
    old, new = (table.children('Net') for table in (first, last))
    if len(first.items) != len(old) or len(last.items) != len(new):
        return None

    def identities(rows):
        return tuple((_xml_key(row, 'HiddenId'), row.scalar('Name') or '') for row in rows)

    if (identities(old), identities(new)) != orders:
        return None
    original = dict(zip(orders[0], old, strict=True))
    return first, last, [(original[key], row) for key, row in zip(orders[1], new, strict=True)]


_PAD_STYLE_CONTOUR_RULES = {*_STANDALONE_SHARED_TERMINALS, _STANDALONE_INACTIVE_CONTOUR, ELIXML_ROUND_TERMINAL_OUTLINE}


def _style_split_body(pair, rules):
    old, new = (dict(_source_rows(row, '')) for row in (pair.before, pair.after))
    changed = {path for path in (old.keys() | new.keys()) - {'/Name[1]/@0'} if old.get(path) != new.get(path)}
    checked = {}
    for path in changed:
        first, last = pair.before.path + path, pair.after.path + path
        if rule := rules.get(first if first == last else (first, last)):
            checked[path] = rule
    for path in changed - checked.keys():
        if not path.endswith('/@content') or path not in old or path not in new:
            continue
        points = path.removesuffix('/@content') + '/Points[1]'
        if ((points in old) != (points in new) and checked.get(points) in _PAD_STYLE_CONTOUR_RULES
                and all(part in checked for part in changed if part.startswith(points+'/'))):
            marker = ('element', 'Points')
            first, last = old[path][2], new[path][2]
            if (first.count(marker) + last.count(marker) == 1
                    and tuple(x for x in first if x != marker) == tuple(x for x in last if x != marker)):
                checked[path] = checked[points]
    if changed != checked.keys():
        return None
    contours = {path.split('/Points[1]', 1)[0]+'/Points[1]' for path, rule in checked.items()
                if rule in _PAD_STYLE_CONTOUR_RULES and '/Points[1]' in path}
    return new, checked, contours


_SHARED_POLYGON_DIMENSIONS = 'standalone-xml-shared-polygon-dimensions'
_PAD_SIZE_FIELDS = ('Width', 'Height')
_SHARED_MAIN_STACK_DIMENSIONS = 'elixml-shared-main-pad-dimensions'
_MAIN_STACK_SHAPES = {'Obround': 1, 'Rectangle': 2}
# All measured width and height variants at this distance shared a style.
_MAIN_STACK_SHARING_BOUND = Decimal('.0009')
_SHARED_TERMINAL_GEOMETRY = 'libxml-shared-rectangular-terminal-geometry'
_SHARED_COMPONENT_TERMINAL_WIDTH = 'elixml-shared-rectangular-terminal-width'
_SHARED_COMPONENT_TERMINAL_GEOMETRY = 'elixml-shared-rectangular-terminal-geometry'
_SHARED_COMPONENT_TERMINAL_DIAMETER = 'elixml-shared-round-terminal-diameter'
_TERMINAL_LENGTHS = {'X': ('X', 1), 'Y': ('Y', -1), 'Width': ('ShapeWidth', 1), 'Height': ('ShapeHeight', 1)}
# Both library editors share the measured rectangle variants on these four fields.
_TERMINAL_SHARING_BOUND = Decimal('.003')  # 0.001 mm in shared length units


def _polygon_split_selector_matches(before, after, pair, rules):
    if not _explicit_style_split_uses(before, after, pair):
        return False
    return _style_split_selector_contents(before, after, pair, rules, style_side=_xml_key(pair.after, 'Side') or 'Top')


def _style_split_selector_contents(before, after, pair, rules, *, style_side=None):
    component = before.metadata['source_format'] == 'elixml'
    for old_path, new_path in pair.uses:
        first, last = before.one(old_path).parent, after.one(new_path).parent
        if style_side is not None and ((_xml_key(first, 'Side') or 'Top') != style_side
                                       or _xml_key(last, 'Side') != _xml_key(first, 'Side')):
            return False
        a, b = (dict(_source_rows(row, '')) for row in (first, last))
        for field in (a.keys() | b.keys()) - {'/Style[1]/@0'}:
            if a.get(field) != b.get(field):
                # The ELIXML style match already followed the exact local pad
                # mapping through every attached symbol and footprint selector.
                # The raw Id comparison has a separate declaration alignment.
                if component and field == '/Id[1]/@0':
                    continue
                rule = rules.get(_xml_wire_pair(first.path+field, last.path+field))
                if (rule in (_LIBRARY_XML_CENTERED_FRAME, _LIBRARY_XML_SAVED_FRAME) and first.kind == last.kind == 'Pad'
                        and field in ('/X[1]/@0', '/Y[1]/@0')):
                    continue
                allowed = _LIBXML_PAD_KEYS if field == '/Id[1]/@0' else _STANDALONE_XML_INCH_PRECISION
                if rule != allowed:
                    return False
    return True


def _polygon_split_saved_body(source, actual, pair, canonical, tokens, vertices, units, left, right):
    verified = set()
    for owner in pair.owners:
        first, last = (doc.select(owner) for doc in (source, actual))
        if len(first) != 1 or len(last) != 1:
            return None
        old, new = first[0], last[0]
        if (any(pad['Standard'] or pad['PadShape_New'] != 3 for pad in (old, new))
                or any(old.get(field) != new.get(field) for field in ('Name', 'StringNumber', 'SurfacePad', 'Sided'))):
            return None
        for field, prior, token in zip(_PAD_SIZE_FIELDS, canonical, tokens, strict=True):
            key = 'Pad'+field+'_New'
            if not _exact_xml_length(token, old[key], new[key], units):
                return None
            path = owner+'/'+key
            expected = ('number', 'shared length', units.to_shared(prior.values[0]))
            observed = ('number', 'shared length', new[key])
            if expected != observed:
                if left.get(path) != expected or right.get(path) != observed:
                    return None
                verified.add(path)
            elif left.get(path) != right.get(path):
                return None
        a, b = (pad.select('PadPoints_New/pt') for pad in (old, new))
        if len(a) != len(b) or len(a) != len(vertices):
            return None
        for coordinates, earlier, saved in zip(vertices, a, b, strict=True):
            if not all(_exact_xml_length(token, earlier[axis], saved[axis], units, sign)
                       for token, axis, sign in zip(coordinates, 'XY', (1, -1), strict=True)):
                return None
    return verified


def _shared_polygon_style_sizes(before, after, left, right, source, actual, rules, model_rules):
    """Account for legacy XML sharing a style across preserved nominal sizes."""
    format = before.metadata.get('source_format')
    if (source is None or format not in _STANDALONE_TYPES
            or any(tuple(tree.metadata.get(key) for key in ('source_format', 'source_version', 'units'))
                   != (format, '4.3.0.5', 'inch') for tree in (before, after))):
        return {}, {}
    candidates = {path.rsplit('/', 1)[0] for path in left.keys() & right.keys()
                  if '/Pads[1]/Pad[' in path and path.endswith(('/PadWidth_New', '/PadHeight_New'))
                  and left[path] != right[path] and path not in model_rules}
    candidates = {path for path in candidates if any(pad['PadShape_New'] == 3 for pad in source.select(path))}
    if not candidates or (matches := standalone_pad_style_matches(before, after, coordinate_rules=rules)) is None:
        return {}, {}

    units = LengthUnits('inch')
    model, wire = {}, {}
    for pairs in matches[3]:
        if not any(pair.owners & candidates for pair in pairs):
            continue
        variants = (pairs[0].before, *(pair.after for pair in pairs))
        stacks = [style.children('MainStack') for style in variants]
        if any(len(rows) != 1 or _xml_key(rows[0], 'Shape') != 'Polygon' for rows in stacks):
            continue
        stacks = [rows[0] for rows in stacks]
        tokens = [tuple(_xml_attribute(stack, field) for field in _PAD_SIZE_FIELDS) for stack in stacks]
        if any(row is None or row.arguments[0].kind != 'number' or row.arguments[0].unit or row.values[0] <= 0
               for sizes in tokens for row in sizes):
            continue
        bodies = {(_xml_contents(style, ('Name',), omit_elements=('MainStack',)),
                   _xml_contents(stack, _PAD_SIZE_FIELDS))
                  for style, stack in zip(variants[1:], stacks[1:], strict=True)}
        if len(bodies) != 1:
            continue
        vertices = _xml_contour_vertices(stacks[1])
        if not vertices or len(vertices) < 3:
            continue
        canonical, *emitted = tokens
        representative = [i for i, size in enumerate(emitted) if all(
            a.values == b.values or _xml_measurement_prints_as(a.values[0], b.values[0], 6)
            for a, b in zip(canonical, size, strict=True))]
        if len(representative) != 1:
            continue

        modeled, printed = {}, {}
        for index, (pair, size) in enumerate(zip(pairs, emitted, strict=True)):
            if not _polygon_split_selector_matches(before, after, pair, rules):
                break
            verified = _polygon_split_saved_body(source, actual, pair, canonical, size, vertices, units, left, right)
            if verified is None:
                break
            if index == representative[0]:
                continue
            modeled.update(dict.fromkeys(verified, _SHARED_POLYGON_DIMENSIONS))
            for a, b in zip(canonical, size, strict=True):
                if a.values != b.values:
                    printed[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = _SHARED_POLYGON_DIMENSIONS
        else:
            checked = rules | printed
            if modeled and all(_style_split_body(pair, checked) is not None for pair in pairs):
                model.update(modeled)
                wire.update(printed)
    return model, wire


def _main_stack_dimensions(style):
    stacks = style.children('MainStack')
    if len(stacks) != 1 or _xml_key(style, 'Type') != 'Through' or _xml_key(style, 'Side') != 'Top':
        return None
    stack = stacks[0]
    shape = _MAIN_STACK_SHAPES.get(_xml_key(stack, 'Shape'))
    sizes = tuple(_xml_attribute(stack, field) for field in _PAD_SIZE_FIELDS)
    if (shape is None or any(field is None or field.arguments[0].kind != 'number' or field.arguments[0].unit
                             or field.values[0] <= 0 for field in sizes)):
        return None
    return shape, sizes


def _main_stack_owner_dimensions(group, shape, saved, canonical, source, actual, left, right, units, model_rules):
    measurements, modeled = set(), {}
    for owner in group.owners:
        earlier, written = (doc.select(owner) for doc in (source, actual))
        if len(earlier) != 1 or len(written) != 1:
            return None
        old, new = earlier[0], written[0]
        suffix = '_New' if '/Pads[1]/Pad[' in owner else ''
        if any(pad['PadShape'+suffix] != shape or pad.get('SurfacePad') or pad.get('Sided') for pad in (old, new)):
            return None
        membership = owner+'/Standard'
        if old.get('Standard') != new.get('Standard') or left.get(membership) != right.get(membership):
            if ((old.get('Standard'), new.get('Standard')) != (True, False)
                    or model_rules.get(membership) != 'elixml-legacy-default-membership'):
                return None
        dimensions = tuple('Pad'+field+suffix for field in _PAD_SIZE_FIELDS)
        measurements.add(tuple(Decimal(str(old[key])) for key in dimensions))
        for name, field, printed, reference in zip(_PAD_SIZE_FIELDS, dimensions, saved, canonical, strict=True):
            if not _exact_xml_length(printed, old[field], new[field], units):
                return None
            path = owner+'/'+field
            prior = ('number', 'shared length', units.to_shared(reference.values[0]))
            reopened = ('number', 'shared length', new[field])
            if prior != reopened:
                if (left.get(path), right.get(path)) != (prior, reopened):
                    return None
                modeled[name, path] = _SHARED_MAIN_STACK_DIMENSIONS
            elif left.get(path) != right.get(path):
                return None
    if len(measurements) != 1:
        return None
    return next(iter(measurements)), modeled


def _shared_main_stack_sizes(before, after, left, right, source, actual, rules, model_rules):
    """Follow an earlier through-hole style that supplies the editor's size print."""
    if (source is None or any(tuple(tree.metadata.get(key) for key in ('source_format', 'source_version', 'units'))
                              != ('elixml', '4.3.0.5', 'inch') for tree in (before, after))):
        return {}, {}
    candidates = {path.rsplit('/', 1)[0] for path in left.keys() & right.keys()
                  if '/Pattern[1]/' in path and path.endswith(('/PadWidth', '/PadHeight', '/PadWidth_New', '/PadHeight_New'))
                  and left[path] != right[path] and path not in model_rules}
    if not candidates or (matches := standalone_pad_style_matches(
            before, after, coordinate_rules=rules, geometry_source=source)) is None:
        return {}, {}

    positions = {style.path: i for i, style in enumerate(matches[1].children('PadStyle'))}
    units = LengthUnits('inch')
    model, wire = {}, {}
    for members in matches[3]:
        if not any(group.owners & candidates for group in members):
            continue
        pairs = sorted(members, key=lambda group: positions[group.after.path])
        stacks = [_main_stack_dimensions(style) for style in (pairs[0].before, *(pair.after for pair in pairs))]
        if None in stacks or len({shape for shape, _ in stacks}) != 1:
            continue
        shape, canonical = stacks[0]
        if not all(_xml_measurement_prints_as(a.values[0], b.values[0], 6)
                   for a, b in zip(canonical, stacks[1][1], strict=True)):
            continue

        expected, modeled, printed = None, {}, {}
        for pair, (_, saved) in zip(pairs, stacks[1:], strict=True):
            if not _style_split_selector_contents(before, after, pair, rules, style_side='Top'):
                break
            read = _main_stack_owner_dimensions(pair, shape, saved, canonical, source, actual, left, right, units,
                                                model_rules)
            if read is None:
                break
            measurements, facts = read
            if expected is None:
                expected = measurements
            delta = tuple(abs(a-b) for a, b in zip(expected, measurements, strict=True))
            if any(value > _MAIN_STACK_SHARING_BOUND for value in delta):
                break
            fields = {field for field, value in zip(_PAD_SIZE_FIELDS, delta, strict=True) if value}
            modeled.update((path, rule) for (field, path), rule in facts.items() if field in fields)
            for name, a, b in zip(_PAD_SIZE_FIELDS, canonical, saved, strict=True):
                if name in fields and a.values != b.values:
                    printed[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = _SHARED_MAIN_STACK_DIMENSIONS
        else:
            checked = rules | printed
            if modeled and all(_style_split_body(pair, checked) is not None for pair in pairs):
                model.update(modeled)
                wire.update(printed)
    return model, wire


def _shared_terminal_lengths(style, *, allow_round):
    terminals = style.children('Terminals')
    if len(terminals) != 1 or len(terminals[0].items) != 1:
        return None
    rows = terminals[0].children('Terminal')
    if len(rows) != 1 or rows[0].child('Points') is not None:
        return None
    shape = _xml_key(rows[0], 'Shape')
    round_terminal = allow_round and shape == 'Obround'
    if shape != 'Rectangle' and not round_terminal:
        return None
    fields = {name: _xml_attribute(rows[0], name) for name in _TERMINAL_LENGTHS}
    if any(field is None or field.arguments[0].kind != 'number' or field.arguments[0].unit for field in fields.values()):
        return None
    if any(fields[name].values[0] <= 0 for name in ('Width', 'Height')):
        return None
    if round_terminal and (fields['Width'].values != fields['Height'].values
                           or any(fields[name].values[0] for name in ('X', 'Y'))):
        return None
    return shape, fields


def _terminal_style_models(pair, fields, canonical, source, actual, left, right, units, terminal_type):
    measurements, verified = set(), set()
    for owner in pair.owners:
        old, new = (doc.select(owner+'/PadTerminal') for doc in (source, actual))
        if (len(old) != 1 or len(new) != 1 or any(row[0]['Type'] != terminal_type for row in (old, new))
                or any(old[0][field] != new[0][field] for field in ('Angle', 'ShapeCorner'))):
            return None
        x, y = old[0], new[0]
        values = tuple(Decimal(str(x[key])) for key, _ in _TERMINAL_LENGTHS.values())
        measurements.add(values)
        for name, (key, sign) in _TERMINAL_LENGTHS.items():
            if not _exact_xml_length(fields[name], x[key], y[key], units, sign):
                return None
            path = owner+'/PadTerminal[1]/'+key
            expected = ('number', 'shared length', sign*units.to_shared(canonical[name].values[0]))
            reopened = ('number', 'shared length', y[key])
            if expected != reopened:
                if left.get(path) != expected or right.get(path) != reopened:
                    return None
                verified.add((name, path))
            elif left.get(path) != right.get(path):
                return None
    if len(measurements) != 1:
        return None
    return next(iter(measurements)), verified


def _shared_terminal_style_geometry(before, after, left, right, source, actual, rules, model_rules):
    """Verify an editor export that prints an earlier terminal's dimensions."""
    markup = before.metadata.get('source_format')
    version = before.metadata.get('source_version')
    component = markup == 'elixml'
    versions = ('4.3.0.5', '4.9.5.0', '5.3.5.1') if component else ('4.3.0.5',)
    if (source is None or markup not in ('libxml', 'elixml') or version not in versions
            or any(tuple(tree.metadata.get(key) for key in ('source_format', 'source_version', 'units'))
                   != (markup, version, 'inch') for tree in (before, after))):
        return {}, {}
    implicit_top_side = component and version == '5.3.5.1'
    allow_round = component and version == '4.3.0.5'
    geometry_rule = _SHARED_COMPONENT_TERMINAL_GEOMETRY if component else _SHARED_TERMINAL_GEOMETRY
    model_fields = {key for key, _ in _TERMINAL_LENGTHS.values()}
    candidates = {path.rsplit('/PadTerminal[1]/', 1)[0] for path in left.keys() & right.keys()
                  if '/PadTerminal[1]/' in path and path.rsplit('/', 1)[-1] in model_fields
                  and left[path] != right[path] and path not in model_rules}
    if not candidates or (matches := standalone_pad_style_matches(
            before, after, coordinate_rules=rules, geometry_source=source if component else None)) is None:
        return {}, {}

    positions = {style.path: i for i, style in enumerate(matches[1].children('PadStyle'))}
    units = LengthUnits('inch')
    model, wire = {}, {}
    terminal_suffixes = {f'/Terminals[1]/Terminal[1]/{name}[1]/@0' for name in _TERMINAL_LENGTHS}
    for members in matches[3]:
        if not any(pair.owners & candidates for pair in members):
            continue
        pairs = sorted(members, key=lambda pair: positions[pair.after.path])
        styles = (pairs[0].before, *(pair.after for pair in pairs))
        if any(style.scalar('Side') != 'Top' and not (implicit_top_side and style.child('Side') is None)
               for style in styles):
            continue
        read = [_shared_terminal_lengths(style, allow_round=allow_round) for style in styles]
        if any(terminal is None for terminal in read):
            continue
        shapes, lengths = zip(*read)
        if len(set(shapes)) != 1:
            continue
        round_terminal = shapes[0] == 'Obround'
        terminal_type = 1 if round_terminal else 2
        canonical, representative, *variants = lengths
        if not all(_xml_measurement_prints_as(canonical[name].values[0], field.values[0], 6, include_zero=True)
                   for name, field in representative.items()):
            continue

        checked, modeled, printed = [], {}, {}
        for pair, fields in zip(pairs, (representative, *variants), strict=True):
            if not _style_split_selector_contents(before, after, pair, rules):
                break
            measured = _terminal_style_models(pair, fields, canonical, source, actual, left, right, units, terminal_type)
            if measured is None:
                break
            checked.append(measured[0])
            different = {name for name, first, last in zip(_TERMINAL_LENGTHS, checked[0], measured[0], strict=True)
                         if first != last}
            rule = _SHARED_COMPONENT_TERMINAL_WIDTH if component and different == {'Width'} else geometry_rule
            if round_terminal:
                rule = _SHARED_COMPONENT_TERMINAL_DIAMETER
            for name in different:
                a, b = canonical[name], fields[name]
                if a.values != b.values:
                    printed[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = rule
            modeled.update((path, rule) for name, path in measured[1] if name in different)
        else:
            within = all(abs(first - last) <= _TERMINAL_SHARING_BOUND for member in checked[1:]
                         for first, last in zip(checked[0], member, strict=True))
            bodies = [_style_split_body(pair, rules | printed) for pair in pairs]
            if within and modeled and all(body is not None for body in bodies):
                other_facts = [{path: value for path, value in body[0].items()
                                if path != '/Name[1]/@0' and path not in terminal_suffixes} for body in bodies]
                if all(body == other_facts[0] for body in other_facts[1:]):
                    model.update(modeled)
                    wire.update(printed)
    return model, wire


def _standalone_reference_extent_facts(before, after, bounds, owners, wire_rules):
    """Keep the measured widths and heights whose XML declarations are accounted for."""
    extents = defaultdict(dict)
    owners = owners & bounds.keys()
    if not owners:
        return extents
    earlier, saved = map(_standalone_xml_patterns, (before, after))
    for owner in owners & earlier.keys() & saved.keys():
        original, written = earlier[owner], saved[owner]
        for field in ('Width', 'Height'):
            a, b = (_xml_attribute(row, field) for row in (original, written))
            if (a is None or b is None
                    or (a.values != b.values and _xml_wire_pair(a.path+'/@0', b.path+'/@0') not in wire_rules)):
                continue
            measured = tuple(('number', '', getattr(box, field.lower())) for box in bounds[owner])
            if measured[0] != measured[1]:
                extents[owner][owner+'/'+field] = measured
    return extents


def _standalone_reference_derived_extents(left, right, extents, model_rules):
    """Check extent facts after retained and relocated body members have been compared."""
    eligible = set(extents)
    if not eligible:
        return {}
    for path in left.keys() | right.keys():
        if path not in model_rules and left.get(path) != right.get(path):
            if (match := _STANDALONE_BODY.match(path)) is not None:
                eligible.discard(match['owner'])
    return {field: 'standalone-xml-derived-extent' for owner in eligible for field, measured in extents[owner].items()
            if (left.get(field), right.get(field)) == measured}


def _style_contour_table(owner, root):
    if root == '/MainStack[1]/Points[1]':
        name = 'PadPoints_New' if '/Pads[1]/Pad[' in owner else 'PadPoints'
        return f'{owner}/{name}[1]'
    terminal = re.fullmatch(r'/Terminals\[1\]/Terminal\[(\d+)\]/Points\[1\]', root)
    if terminal:
        return f'{owner}/PadTerminal[{terminal[1]}]/ShapePoints[1]'
    return None


def _style_split_drills(pairs, bodies, model_rules):
    # A shared outline can coexist with distinct inactive drill presets.
    fields = set()
    for field in ('HoleType', 'Hole', 'HoleH'):
        path = f'/{field}[1]/@0'
        retained = [pair for pair, (_, checked, _) in zip(pairs, bodies)
                    if checked.get(path) == _STANDALONE_INACTIVE_DRILL]
        if retained and all(model_rules.get(f'{owner}/Pad{field}') == _STANDALONE_INACTIVE_DRILL
                            for pair in retained for owner in pair.owners):
            fields.add(path)
    return fields


def _style_split_signature(fields, contours, attributes, *, reflect):
    options = []
    for path, fact in fields.items():
        if path not in attributes and not any(path == root or path.startswith(root+'/') for root in contours):
            continue
        if reflect and path.endswith('/X[1]/@0'):
            fact = (*fact[:2], -fact[2])
        options.append((path, fact))
    return tuple(sorted(options))


def _reflected_style_split(pairs, bodies):
    if len(pairs) != 2 or {pair.after.scalar('Side') for pair in pairs} != {'Top', 'Bottom'}:
        return False
    if not any(checked.get('/Side[1]/@0') == LIBRARY_XML_REFLECTED_STYLE_SIDE for _, checked, _ in bodies):
        return False
    normalized = []
    for pair, (fields, _, _) in zip(pairs, bodies, strict=True):
        projected = {path: value for path, value in fields.items() if path not in ('/Name[1]/@0', '/Side[1]/@0')}
        if pair.after.scalar('Side') == 'Bottom':
            for path, fact in projected.items():
                if path.startswith('/Terminals[1]/Terminal[') and path.endswith('/X[1]/@0'):
                    coordinate = fact[2]
                    projected[path] = (*fact[:2], coordinate.copy_negate() if isinstance(coordinate, Decimal) else -coordinate)
        normalized.append(projected)
    return normalized[0] == normalized[1]


def _explicit_style_split_uses(before, after, pair):
    for paths in pair.uses:
        for tree, path in zip((before, after), paths, strict=True):
            pad = tree.one(path).parent
            if pad.kind != 'Pad' or _xml_key(pad, 'DefStyle') not in (False, None):
                return False
            default = pad.parent.parent.child('DefPad')
            if default is None or not (style := _xml_key(default, 'Style')) or style == _xml_key(pad, 'Style'):
                return False
    return bool(pair.uses)


def _style_split_proof(before, after, pairs, rules, unmatched, verified_contours, positions, model_rules):
    bodies = [_style_split_body(pair, rules) for pair in pairs]
    if any(body is None for body in bodies):
        return None
    for pair, (_, _, contours) in zip(pairs, bodies):
        if any(_style_contour_table(owner, root) not in verified_contours
               for owner in pair.owners for root in contours):
            return None
    if _reflected_style_split(pairs, bodies):
        primary = next(i for i, pair in enumerate(pairs) if pair.after.scalar('Side') == pair.before.scalar('Side'))
        extras = {pair.after.path: checked for i, (pair, (_, checked, _))
                  in enumerate(zip(pairs, bodies, strict=True)) if i != primary}
        if not any({p: value for p, value in fields.items() if p != '/Name[1]/@0'} in unmatched
                   for i, (fields, _, _) in enumerate(bodies) if i != primary):
            return pairs[primary], bodies[primary][1], extras
    roots = set().union(*(contours for _, _, contours in bodies))
    attributes = _style_split_drills(pairs, bodies, model_rules)
    corner = '/MainStack[1]/Corner[1]/@0'
    corner_variants = {
        i for i, (pair, (_, checked, _)) in enumerate(zip(pairs, bodies, strict=True))
        if checked.get(corner) == _STANDALONE_CORNER_PRECISION
        and pair.owners and (
            all(model_rules.get(owner+'/Standard') == _LEGACY_XML_CORNER_MEMBERSHIP for owner in pair.owners)
            or (all(model_rules.get(owner+'/PadCorner') == _STANDALONE_CORNER_PRECISION for owner in pair.owners)
                and _explicit_style_split_uses(before, after, pair)))
    }
    if corner_variants:
        attributes.add(corner)
    size_variants = set()
    for i, (_, checked, _) in enumerate(bodies):
        size_fields = {path for path, rule in checked.items()
                       if rule in (_SHARED_POLYGON_DIMENSIONS, _SHARED_TERMINAL_GEOMETRY,
                                   _SHARED_COMPONENT_TERMINAL_WIDTH, _SHARED_COMPONENT_TERMINAL_GEOMETRY,
                                   _SHARED_COMPONENT_TERMINAL_DIAMETER,
                                   _SHARED_MAIN_STACK_DIMENSIONS)}
        if size_fields:
            attributes.update(size_fields)
            size_variants.add(i)
    if not roots and not attributes:
        return None
    matching = [i for i, (_, _, contours) in enumerate(bodies)
                if not contours and i not in corner_variants and i not in size_variants]
    if size_variants and len(matching) != 1:
        return None
    if corner_variants and (not matching or any(
            (corner in checked) != (i in corner_variants) for i, (_, checked, _) in enumerate(bodies))):
        return None
    if not matching:
        # A reference can omit every inactive variant, including the first
        # emitted declaration that represents it in the comparison.
        original = dict(_source_rows(pairs[0].before, ''))
        if roots & original.keys():
            return None
    representative = min(matching or range(len(pairs)), key=lambda index: positions[pairs[index].after.path])
    # Compare ordered copper vertices in a common frame whenever the
    # individual pads are proven to override a style's nominal side.
    orient = (roots == {'/MainStack[1]/Points[1]'} and
              any(checked.get('/Side[1]/@0') == LIBRARY_XML_STYLE_SIDE for _, checked, _ in bodies))
    signatures = {_style_split_signature(fields, roots, attributes, reflect=orient and pair.after.scalar('Side') == 'Bottom')
                  for pair, (fields, _, _) in zip(pairs, bodies)}
    extras = {pair.after.path: checked for i, (pair, (_, checked, _)) in enumerate(zip(pairs, bodies))
              if i != representative}
    if len(signatures) != len(bodies) or any(
            {p: f for p, f in fields.items() if p != '/Name[1]/@0'} in unmatched
            for i, (fields, _, _) in enumerate(bodies) if i != representative):
        return None
    return pairs[representative], bodies[representative][1], extras


def _reflected_style_side(before, after, pair, rules):
    format = before.metadata.get('source_format')
    if (format not in ('elixml', 'libxml') or not pair.complete_uses or not pair.uses
            or any((tree.metadata.get('source_format'), tree.metadata.get('source_version'), tree.metadata.get('units'))
                   != (format, '4.3.0.5', 'inch') for tree in (before, after))):
        return False
    for old, new in pair.uses:
        terminals = reflected_surface_terminals(before.one(old).parent, after.one(new).parent,
                                                pair.before, pair.after, allow_polygon=format == 'elixml')
        if not terminals:
            return False
        for first, last in terminals:
            coords = [(_xml_attribute(first, 'X'), _xml_attribute(last, 'X'), True)]
            for a, b in zip(_xml_contour_vertices(first), _xml_contour_vertices(last), strict=True):
                coords.extend(((a[0], b[0], True), (a[1], b[1], False)))
            for a, b, reflect in coords:
                if a is None or b is None or any(node.arguments[0].kind != 'number' or node.arguments[0].unit
                                                 for node in (a, b)):
                    return False
                address = _xml_wire_pair(a.path+'/@0', b.path+'/@0')
                expected = b.values[0]
                if reflect:
                    expected = expected.copy_negate() if isinstance(expected, Decimal) else -expected
                if a.values[0] != expected and rules.get(address) != _STANDALONE_XML_INCH_PRECISION:
                    return False
    return True


def _xml_pad_style_rows(before, after, rules, model_rules, *, accept_unused_reference_styles=False,
                        footprint_matches=None, merged_footprints=False, pad_style_projection=None, correspondence=None,
                        source_paths=None, pad_style_source=None):
    format = before.metadata['source_format']
    pcb = format == 'dipxml'
    project = format in ('dchxml', 'dipxml')
    if not project:
        correspondence = standalone_pad_style_matches(before, after, accept_unused_reference_styles=accept_unused_reference_styles,
                                                       coordinate_rules=rules, include_stationary=pad_style_projection is not None,
                                                       merged_footprints=merged_footprints, geometry_source=pad_style_source)
    if correspondence is None:
        return None, None, None, {path: rule for path, rule in rules.items() if isinstance(path, str)}, None
    first, last, pairs, splits, unused = correspondence
    old_rows, new_rows = (table.children('PadStyle') for table in (first, last))
    style_sides = {}
    for pair in (() if project else chain(pairs, *splits)):
        earlier, written = (_xml_attribute(row, 'Side') for row in (pair.before, pair.after))
        if earlier is None or written is None or earlier.values == written.values:
            continue
        if all(equivalent_standalone_pad_style_side(before.one(old).parent, after.one(new).parent,
                                                   pair.before, pair.after) for old, new in pair.uses):
            rule = LIBRARY_XML_STYLE_SIDE
        elif _reflected_style_side(before, after, pair, rules):
            rule = LIBRARY_XML_REFLECTED_STYLE_SIDE
        else:
            continue
        old_path, new_path = (value.path+'/@0' for value in (earlier, written))
        style_sides[old_path if old_path == new_path else (old_path, new_path)] = rule
    rules = rules | style_sides
    approved_splits, extra_rows = [], {}
    if splits and model_rules:
        positions = {row.path: index for index, row in enumerate(new_rows)}
        contours = {path.split('/pt[', 1)[0].removesuffix('/@record') for path, rule in model_rules.items()
                    if rule in _PAD_STYLE_CONTOUR_RULES}
        matched = {pair.before.path for pair in chain(pairs, *splits)}
        unmatched = [{p: f for p, f in _source_rows(row, '') if p != '/Name[1]/@0'}
                     for row in old_rows if row.path not in matched]
        for split in splits:
            if proof := _style_split_proof(before, after, split, rules, unmatched, contours, positions, model_rules):
                representative, checked, extras = proof
                approved_splits.append((representative, checked, split))
                extra_rows.update(extras)
    if not pairs and not approved_splits:
        return None, None, None, {path: rule for path, rule in rules.items() if isinstance(path, str)}, None
    primary = pairs + [pair for pair, _, _ in approved_splits]
    new_targets = {pair.after.path: pair.before.path for pair in primary}
    old_labels = {row.path: row.scalar('Name') for row in old_rows}
    occupied = set(new_targets.values())
    extra = len(old_rows)
    for row in new_rows:
        if row.path in new_targets:
            continue
        if row.path not in extra_rows and row.path not in occupied and old_labels.get(row.path) == row.scalar('Name'):
            new_targets[row.path] = row.path
        else:
            extra += 1
            new_targets[row.path] = f'{last.path}/PadStyle[{extra}]'
    omitted = unused - set(new_targets.values())

    style_prefix = last.path + '/PadStyle['

    def style_owner(path):
        return path[:path.index(']', len(style_prefix))+1] if path.startswith(style_prefix) else None

    complete_styles = {pair.after.path for pair in pairs if pair.complete_uses} if pcb else set()
    accepted = {}
    for path, rule in rules.items():
        old, new = (path, path) if isinstance(path, str) else path
        owner = style_owner(new)
        if pcb and old != new and rule == _PCB_XML_POLYGON_PRECISION and owner not in complete_styles:
            continue
        projected = new if owner is None else new_targets.get(owner, owner) + new[len(owner):]
        if old == projected:
            accepted[old] = rule
        elif project and owner is None:
            accepted[path] = rule

    contours = {}
    profiles = tuple((doc.metadata['source_version'], doc.metadata['units']) for doc in (before, after))
    legacy_schematic = format == 'dchxml' and profiles[0] == profiles[1] and profiles[0][0] == '4.3.0.5'
    units = _xml_display_units(before, after)
    if units is not None:
        for pair in pairs:
            for path, rule in xml_pad_style_segment_defaults(pair.before, pair.after, units).items():
                accepted.setdefault(path, rule)
            if legacy_schematic:
                for path, rule in schematic_xml_round_drill_default(pair.before, pair.after).items():
                    accepted.setdefault(path, rule)
    if profiles[0] != profiles[1] and format != 'dchxml':
        tags = tuple(_VERTEX_TAGS[version] for version, _ in profiles)
        for pair in pairs:
            fields, vertices = standalone_pad_style_field_projections(pair.before, pair.after, tags, units)
            for path, rule in fields.items():
                accepted.setdefault(path, 'pcb-xml-pad-style-projection' if pcb else rule)
            if not pcb:
                contours.update(vertices)
    if pad_style_projection is not None and pairs:
        fields, vertices = pad_style_projection(before, after, pairs, units)
        for path, rule in fields.items():
            accepted.setdefault(path, rule)
        contours.update(vertices)

    def contour_rule(path):
        owner, marker, suffix = path.rpartition('/Points[1]')
        if marker and (retagged := contours.get(owner+marker)) is not None:
            if retagged or suffix.endswith(('/X[1]/@0', '/Y[1]/@0')):
                return PAD_VERTEX_RULE
        return None

    old_matched = {pair.before.path for pair in primary}
    new_matched = {pair.after.path for pair in primary} | extra_rows.keys()
    before_positions = {row.path: index for index, row in enumerate(old_rows, 1) if row.path in old_matched}
    after_positions = {row.path: index for index, row in enumerate(new_rows, 1) if row.path in new_matched}
    before_rows = {row.path: row for row in old_rows}
    after_rows = {new_targets[row.path]: row for row in new_rows}
    for path in omitted:
        accepted.update((field, UNUSED_STYLE_RULE) for field, _ in _source_rows(before_rows[path], path))
    for origin, checked in extra_rows.items():
        target = new_targets[origin]
        accepted.update((field, checked.get(field[len(target):], STYLE_SPLIT_RULE))
                        for field, _ in _source_rows(after_rows[target], target))
        accepted[target+'/@position'] = STYLE_SPLIT_RULE

    # A renamed or moved style needs the same users and an accounted-for
    # difference at every changed body field. Each field keeps its own rule.
    footprint_targets = {new.path: old.path for old, new in (footprint_matches or ())}
    footprint_prefix = first.parent.path+'/Patterns[1]/Pattern['

    def same_selector(old, new):
        if new.startswith(footprint_prefix):
            owner = new[:new.index(']', len(footprint_prefix))+1]
            if (target := footprint_targets.get(owner)) is not None:
                return old == target+new[len(owner):]
        return old == new

    key_rule = {'dipxml': 'pcb-xml-pad-style-keys', 'dchxml': 'dchxml-pad-style-keys'}.get(format, STYLE_KEY_RULE)
    selector_rule = {'dipxml': 'pcb-xml-pad-style-selector', 'dchxml': key_rule}.get(format, STYLE_KEY_RULE)
    for pair in pairs:
        path = pair.before.path
        name, position = path+'/Name[1]/@0', path+'/@position'
        rows = (_source_rows(row, path) for row in (pair.before, pair.after))
        if any(key != name and key not in accepted and contour_rule(key) is None for key, *_ in _ordered_changes(*rows)):
            continue
        if pair.complete_uses:
            accepted[name] = accepted[position] = key_rule
        use_rule = 'dchxml-pad-style-selector' if format == 'dchxml' and not pair.complete_uses else selector_rule
        for old, new in pair.uses:
            if same_selector(old, new):
                accepted[old+'/@0'] = use_rule
    for representative, checked, split in approved_splits:
        path = representative.before.path
        accepted.update((path+relative, rule) for relative, rule in checked.items())
        accepted[path+'/Name[1]/@0'] = accepted[path+'/@position'] = STYLE_SPLIT_RULE
        for pair in split:
            for old, new in pair.uses:
                if same_selector(old, new):
                    accepted[old+'/@0'] = STYLE_SPLIT_RULE
    order = first.path+'/@content'
    if extra_rows or omitted:
        retained = set(old_labels) - omitted
        justified = retained | {new_targets[path] for path in extra_rows}
        style_entry = (('element', 'PadStyle'),)
        earlier, written = (dict(_node_facts(table, table.path, None))[order][2] for table in (first, last))
        if set(new_targets.values()) == justified and earlier == style_entry*len(old_rows) and written == style_entry*len(new_rows):
            membership_rule = STYLE_SPLIT_RULE if extra_rows else UNUSED_STYLE_RULE
            accepted[order] = STYLE_MEMBERSHIP_RULE if extra_rows and omitted else membership_rule
    old_paths, new_paths = source_paths or (None, None)
    return ({first.path: _catalogue_rows(first, before_rows, before_positions)},
            {last.path: _catalogue_rows(last, after_rows, after_positions)},
            (_CatalogueSourcePaths(first.path+'/PadStyle[', {key: key for key in before_positions}, old_paths),
             _CatalogueSourcePaths(style_prefix, {target: origin for origin, target in new_targets.items()}, new_paths)),
            accepted, contour_rule if contours else None)


def footprint_xml_field_layout(before, after, format, *, footprint_matches=None, checked=None, models=None):
    scope = _XML_FOOTPRINT_PATHS.get(format)
    if scope is None:
        return {}
    accepted = {}
    rule = 'xml-empty-footprint-collection'
    versions = {tree.metadata.get('source_version') for tree in (before, after)}
    legacy_descriptions = format == 'libxml' and '4.3.0.5' in versions and versions <= {'4.3.0.5', '5.3.5.1'}
    def identity(node):
        return tuple(tuple(child.values for child in node.children(name)) for name in ('PatternStyle', 'Name'))

    unnamed = None
    if footprint_matches is None and format == 'libxml' and models is not None:
        rosters = [{row.path: row for row in tree.select(scope)} for tree in (before, after)]
        candidate = _standalone_unnamed_path(*rosters)
        if candidate is not None:
            reopened = tuple(model.select(candidate) for model in models)
            if all(len(side) == 1 and not side[0]['Name'] and not side[0]['Name_Unique'] for side in reopened):
                unnamed = candidate

    if footprint_matches is None:
        later = {node.path: node for node in after.select(scope)}
        footprint_matches = ((node, other) for node in before.select(scope)
                             if (other := later.get(node.path)) is not None and (identity(node) == identity(other)
                                 or node.path == unnamed and _xml_key(node, 'Type') == _xml_key(other, 'Type')))
    for left, right in footprint_matches:
        path = left.path
        prefixes = left.children('RefDes')
        if (format in _STANDALONE_TYPES and len(prefixes) == 1 and not right.children('RefDes')
                and xml.syntax_role(prefixes[0]) == 'attribute' and prefixes[0].values == ('',)):
            prefix_path = prefixes[0].path
            for entry in (prefix_path, prefix_path+'/@0', prefix_path+'/@content'):
                accepted[entry] = 'standalone-xml-empty-pattern-prefix'
        changed = set()
        if path == unnamed:
            earlier, saved = (row.children('Name') for row in (left, right))
            if len(earlier) + len(saved) == 1:
                name, = earlier or saved
                if xml.syntax_role(name) == 'element' and not name.items:
                    changed.add('Name')
                    accepted.update(dict.fromkeys((path+'/Name[1]', path+'/Name[1]/@content'),
                                                  'libxml-empty-footprint-name'))
        for kind in ('Pads', 'Shapes', 'Holes', 'Dimensions'):
            old, new = left.children(kind), right.children(kind)
            if len(old) + len(new) != 1:
                continue
            child, = old or new
            if child.items or xml.syntax_role(child) in ('attribute', 'comment', 'instruction'):
                continue
            changed.add(kind)
            child_path = path + child.path.removeprefix(child.parent.path)
            accepted[child_path] = accepted[child_path + '/@content'] = rule
        if changed and format == 'elixml' and checked is not None:
            if (checked.get(path+'/RecoveryCode[1]') == 'elixml-preserved-recovery-switches'
                    and not left.children('RecoveryCode') and len(right.children('RecoveryCode')) == 1):
                changed.add('RecoveryCode')
            if (checked.get(path+'/Category[1]') == 'elixml-empty-footprint-category'
                    and len(left.children('Category')) + len(right.children('Category')) == 1):
                changed.add('Category')
        has_descriptions = legacy_descriptions and left.child('Name_Unique') is not None and left.child('Value') is not None
        if changed or has_descriptions:
            def projected_order(node):
                order = next(fact[2] for _, fact in _node_facts(node, path, None) if fact[0] == 'order')
                return tuple(item for item in order if not (item[0] == 'element' and item[1] in changed))

            old_order, new_order = map(projected_order, (left, right))
            if changed and old_order == new_order:
                accepted[path + '/@content'] = 'libxml-empty-footprint-name' if changed == {'Name'} else rule
            elif has_descriptions:
                description = ('Name_Description',) if any(node.child('Name_Description') is not None
                                                          for node in (left, right)) else ()
                names = (*description, 'Name_Unique')
                headers = {tuple(('element', field) for field in order)
                           for order in (('Name', *names, 'Value'), ('Name', 'Value', *names))}
                size = len(names) + 2
                if {old_order[:size], new_order[:size]} != headers or old_order[size:] != new_order[size:]:
                    continue
                for field in ('Value', *names):
                    a, b = (node.children(field) for node in (left, right))
                    if (len(a) != 1 or len(b) != 1
                            or any(xml.syntax_role(row) != 'element' or row.children() for row in (a[0], b[0]))
                            or a[0].values != b[0].values):
                        break
                else:
                    accepted[path + '/@content'] = 'libxml-footprint-description-order'
    return accepted


def _standalone_xml_output_header(before, after, format, requested_units, requested_version):
    """Verify changed library headers against the requested output profile."""
    if format not in _STANDALONE_TYPES:
        return {}
    scopes = ('/Library', '/Library/Library') if format == 'elixml' else ('/Library',)
    headers = [[tree.select(scope) for scope in scopes] for tree in (before, after)]
    if any(len(header) != 1 for side in headers for header in side):
        return {}
    profiles = ('4.3.0.5', '4.9.5.0', '5.3.5.1')
    rules = {}
    for name, requested, permitted, rule in (
        ('Units', requested_units, SHARED_PER_UNIT, 'standalone-xml-output-display-units'),
        ('Version', requested_version, profiles, 'standalone-xml-output-version'),
    ):
        if requested not in permitted:
            continue
        old, new = ([_xml_attribute(header[0], name) for header in side] for side in headers)
        if any(field is None for field in (*old, *new)):
            continue
        original, written = old[0].values[0], new[0].values[0]
        if (original not in permitted or original == written or written != requested
                or any(field.values != (original,) for field in old)
                or any(field.values != (written,) for field in new)):
            continue
        rules.update((field.path+'/@0', rule) for field in old)
        if name != 'Version' or '5.3.5.1' not in (original, written):
            continue
        legacy, current = (before, after) if written == '5.3.5.1' else (after, before)
        token = _library_save_token(current)
        if token is not None and _library_save_token(legacy) is None:
            value, = token.values
            if type(value) is int and 0 <= value <= 0xFFFFFFFF:
                rules.update((token.path+suffix, 'standalone-xml-save-token') for suffix in ('', '/@0', '/@content'))
    return rules


def _empty_elixml_pattern_categories(before, after, declarations):
    """An empty legacy category with index -1 leaves its matched footprint unclassified."""
    profiles = tuple(tree.metadata.get('source_version') for tree in (before, after))
    legacy = ('4.3.0.5', '4.9.5.0')
    if not any(version in legacy for version in profiles):
        return {}
    pairs = declarations.matches if declarations is not None else paired_standalone_xml_patterns(before, after, 'elixml')
    accepted = {}
    rule = 'elixml-empty-footprint-category'
    for left, right in pairs:
        if not left.scalar('Name', '') or any(left.scalar(field, '') != right.scalar(field, '')
                                              for field in ('Name', 'Name_Unique', 'Type')):
            continue
        old, new = (node.children('Category') for node in (left, right))
        if len(old) + len(new) != 1 or profiles[0 if old else 1] not in legacy:
            continue
        category, = old or new
        index = _xml_attribute(category, 'Index')
        if (xml.syntax_role(category) != 'element' or len(category.items) != 1
                or index is None or index.values != (-1,) or type(index.values[0]) is not int):
            continue
        path = left.path
        accepted.update((key, rule) for key, _ in _source_rows(category, path+'/Category[1]'))
        orders = (next(fact[2] for _, fact in _node_facts(row, path, None) if fact[0] == 'order')
                  for row in (left, right))
        a, b = orders
        entry = ('element', 'Category')
        if tuple(item for item in a if item != entry) == tuple(item for item in b if item != entry):
            accepted[path+'/@content'] = rule
    return accepted


def _unnamed_xml_classification_node(category):
    def integer_key(attributes):
        if len(attributes) == 1:
            name, values = attributes[0]
            if name == 'Index' and len(values) == 1 and values[0][:2] == ('number', ''):
                key = values[0][2]
                if type(key) is int and key >= -1:
                    return key
        return None

    _, attributes, content = _xml_contents(category)
    key = integer_key(attributes) if attributes else -1
    if key is None:
        return False
    if not content:
        return key >= 0
    if len(content) != 1 or content[0][:2] != ('CategoryTypes', ()):
        return False
    entries = content[0][2]
    if not entries:
        return False
    for row in entries:
        if row[:2] != ('CategoryType', ()) or [item[0] for item in row[2]] not in (['Type'], ['Type', 'SubType']):
            return False
        for _, selection, label in row[2]:
            if integer_key(selection) is None or (label and (len(label) != 1 or label[0][:2] != ('string', ''))):
                return False
    return True


def _reopened_unnamed_catalogue(before, after, format, reopened):
    if any(tree.metadata.get('source_version') != '5.3.5.1' for tree in (before, after)):
        return {}
    component = format == 'elixml'
    pairs = paired_elixml_parts(before, after) if component else paired_standalone_xml_patterns(before, after, format)
    if not component:
        rosters = [{row.path: row for row in tree.select('/Library/Patterns/Pattern')} for tree in (before, after)]
        if unnamed := _standalone_unnamed_path(*rosters):
            pairs = chain(pairs, ((rosters[0][unnamed], rosters[1][unnamed]),))
    prefix = 'Component_' if component else 'Pattern_'
    accepted = {}
    for old, new in pairs:
        if old.path != new.path or (component and not old.path.endswith('/Part[1]')):
            continue
        previous = old.children('Category')
        if len(previous) != 1 or new.children('Category') or not _unnamed_xml_classification_node(previous[0]):
            continue
        path = old.path.removesuffix('/Part[1]') if component else old.path
        owners = reopened.select(path)
        if len(owners) != 1:
            continue
        owner = owners[0]
        if (owner['Name'] != (new.scalar('Name') or '') or owner['Category'] is not None
                or owner[prefix+'CategoryIndex'] != -1 or owner.select(prefix+'CategoryTypes/CategoryType')):
            continue
        a, b = (next(fact[2] for _, fact in _node_facts(row, row.path, None) if fact[0] == 'order')
                for row in (old, new))
        category = ('element', 'Category')
        if a.count(category) != 1 or tuple(item for item in a if item != category) != b:
            continue
        accepted[old.path+'/@content'] = UNNAMED_CATALOGUE_RULE
        accepted.update((key, UNNAMED_CATALOGUE_RULE) for key, _ in _source_rows(previous[0], previous[0].path))
    return accepted


def _elixml_member_metadata(before, after):
    """Verify optional positional IDs and the placement of an unchanged attachment element."""
    version = '5.3.5.1'
    if any(tree.metadata.get('source_version') != version for tree in (before, after)):
        return {}
    accepted = {}

    def retain_id(old, new, position, rule):
        old_fields, new_fields = (row.children('Id') for row in (old, new))
        if len(old_fields) + len(new_fields) == 1:
            owner = old if old_fields else new
            if elixml_positional_member_id(owner, version, position):
                field, = old_fields or new_fields
                accepted.update((path, rule) for path, _ in _source_rows(field, field.path))

    earlier, later = map(_elixml_attachments, (before, after))
    positions = {row.path: index for index, row in enumerate(before.select(_XML_FOOTPRINT_PATHS['elixml']))}
    stable_users = set()
    for users in earlier.keys() & later.keys():
        old, new = earlier[users][0], later[users][0]
        if (old.path == new.path and old.scalar('Name')
                and all(_xml_key(old, key) == _xml_key(new, key) for key in ('PatternStyle', 'Type'))
                and all(old.scalar(key) == new.scalar(key) for key in ('Name', 'Name_Unique'))):
            retain_id(old, new, positions[old.path], 'component-elixml-footprint-positional-id')
            stable_users.update(users)

    attachment_item = ('element', 'Pattern')
    connections = ('element', 'InternalConnections')

    def moved_to_end(first, last):
        position = len(last) - (2 if last[-1] == connections else 1)
        return (first[0] == last[position] == attachment_item
                and first[1:] == last[:position] + last[position+1:])

    for old, new in paired_elixml_parts(before, after):
        if (old.path != new.path or old.scalar('Name') != new.scalar('Name')
                or _xml_key(old, 'RefDes') != _xml_key(new, 'RefDes')):
            continue
        retain_id(old, new, old.parent.children('Part').index(old), 'component-elixml-part-positional-id')
        if old.parent.path not in stable_users:
            continue
        old_links, new_links = (row.children('Pattern') for row in (old, new))
        if len(old_links) != 1 or len(new_links) != 1 or _xml_contents(old_links[0]) != _xml_contents(new_links[0]):
            continue
        a, b = (next(fact[2] for _, fact in _node_facts(row, row.path, None) if fact[0] == 'order')
                for row in (old, new))
        if len(a) > 1 and len(b) > 1 and a != b and (moved_to_end(a, b) or moved_to_end(b, a)):
            accepted[old.path+'/@content'] = 'component-elixml-attachment-field-order'
    return accepted


def _secondary_elixml_metadata(before, after, left, right, *, source, actual):
    """Verify fields our ELIXML preserves when a Component Editor export omits them."""
    version = before.metadata.get('source_version')
    if (source is None or version not in ('4.3.0.5', '4.9.5.0', '5.3.5.1')
            or version != after.metadata.get('source_version')):
        return {}, {}
    descriptions = {'SymbolManufacturer': 'Manufacturer', 'SymbolDatasheet': 'Datasheet'}
    headers = {'SymbolName': 'Name', 'SymbolRefDes': 'RefDes'}
    scalar_fields = descriptions | headers
    scalar_paths = tuple('/'+key for key in scalar_fields)
    candidates = defaultdict(set)
    for path in right:
        if '/UserFields[1]/' in path and path not in left:
            part = path.split('/UserFields[1]/', 1)[0]
        elif path.endswith(scalar_paths) and path not in left:
            part = path.rsplit('/', 1)[0]
        else:
            continue
        if '/Parts[1]/Part[' in part:
            candidates[part].add(path)
    if not candidates:
        return {}, {}

    def identity(entry):
        primary = entry.one('Part[1]')
        return primary.scalar('Name'), _xml_key(primary, 'RefDes') or ''

    def roster(entry):
        return (identity(entry), tuple((part.scalar('PartName'), _xml_key(part, 'PartType'), _xml_key(part, 'Type'))
                                       for part in entry.children('Part')))

    def field_text(row, name):
        elements = row.children(name)
        if len(elements) == 1 and xml.syntax_role(elements[0]) == 'element' and not elements[0].children():
            values = elements[0].values
            if not values:
                return ''
            if len(values) == 1 and isinstance(values[0], str):
                return values[0]
        return None

    def matching_user_fields(old, new, parts):
        tables = new.children('AddFields')
        if old.children('AddFields') or len(tables) != 1:
            return None
        original, saved = (tuple((r['Name'], r['Value'], r['Type']) for r in part.select('UserFields/UserField'))
                           for part in parts)
        table, = tables
        fields = table.children('AddField')
        if not saved or original != saved or len(fields) != len(saved) or len(table.items) != len(fields):
            return None
        if all(len(row.items) == 3 and (field_text(row, 'Name'), field_text(row, 'Text'),
                                       {'Text': 0, 'Link': 1}.get(_xml_key(row, 'Type'))) == value
               for row, value in zip(fields, saved, strict=True)):
            return table
        return None

    scope = '/Library/Components/Component'
    entries = tuple([entry for entry in tree.select(scope) if entry.child('Part') is not None]
                    for tree in (before, after))
    counts = tuple(Counter(map(identity, rows)) for rows in entries)
    duplicates = {key for count in counts for key, total in count.items() if total > 1}
    roster_owners = tuple(defaultdict(list) for _ in entries)
    for groups, rows in zip(roster_owners, entries, strict=True):
        for entry in rows:
            if identity(entry) in duplicates:
                groups[roster(entry)].append(entry.path)

    @cache
    def footprint_names(side):
        return named_primary_footprints((before, after)[side])

    @cache
    def unique_roster_footprints(key):
        a, b = (Counter(footprint_names(side).get(path) for path in groups[key])
                for side, groups in enumerate(roster_owners))
        if None in a or None in b or a != b:
            return frozenset()
        return frozenset(name for name, count in a.items() if count == 1)

    def primary_pin_labels(entry):
        return tuple((pin.scalar('Name', ''), pin.scalar('PadNumber', ''))
                     for pin in _xml_records(entry.one('Part[1]'), 'Pins', 'Pin'))

    @cache
    def unique_roster_footprint_pins(key):
        counts = tuple(
            Counter((footprint_names(side).get(path), primary_pin_labels(tree.one(path)))
                    for path in roster_owners[side][key])
            for side, tree in enumerate((before, after)))
        if counts[0] != counts[1]:
            return frozenset()
        return frozenset((name, labels) for (name, labels), count in counts[0].items()
                         if name and any(label or number for label, number in labels) and count == 1)

    user_rule = 'component-elixml-retained-secondary-user-fields'
    description_rule = 'component-elixml-retained-secondary-description'
    header_rule = 'component-elixml-retained-secondary-header'
    modeled, serialized = {}, {}
    for old, new in paired_elixml_parts(before, after):
        native_path = asc_component_model_path(new.path)
        if native_path not in candidates or new is new.parent.child('Part'):
            continue
        footprint_name = None
        pin_labels = None
        if identity(new.parent) in duplicates:
            key = roster(new.parent)
            if roster(old.parent) != key:
                continue
            if any(len(groups[key]) != 1 for groups in roster_owners):
                footprint_name = footprint_names(0).get(old.parent.path)
                if footprint_name is None or footprint_names(1).get(new.parent.path) != footprint_name:
                    continue
                if footprint_name not in unique_roster_footprints(key):
                    # A shared footprint needs a distinct, preserved primary pin roster.
                    pin_labels = primary_pin_labels(old.parent)
                    if (pin_labels != primary_pin_labels(new.parent)
                            or (footprint_name, pin_labels) not in unique_roster_footprint_pins(key)):
                        continue
        part_name = new.scalar('PartName')
        if not part_name or any(sum(part.scalar('PartName') == part_name for part in row.parent.children('Part')) != 1
                                for row in (old, new)):
            continue
        parts = matched_native_symbol_parts(old, new, (source, actual))
        if not parts or (parts[0].parent.parent['Name'], parts[0].parent.parent['RefDes']) != identity(new.parent):
            continue
        if footprint_name is not None:
            patterns = (part.parent.parent.children('Pattern') for part in parts)
            if any(len(rows) != 1 or rows[0]['Name'] != footprint_name for rows in patterns):
                continue
        if pin_labels is not None:
            primary_pins = (part.parent.child('Part').select('Pins/Pin') for part in parts)
            if any(tuple((pin['Name'], pin['StringNumber']) for pin in pins if pin['Enabled']) != pin_labels
                   for pins in primary_pins):
                continue
        paths = candidates[native_path]
        nodes = {}
        user_paths = [path for path in paths if '/UserFields[1]/' in path]
        if user_paths and (table := matching_user_fields(old, new, parts)) is not None:
            modeled.update(dict.fromkeys(user_paths, user_rule))
            nodes[table] = user_rule
        for field, tag in scalar_fields.items():
            path = native_path+'/'+field
            if path not in paths or old.children(tag):
                continue
            retained = _xml_key(new, tag) if tag == 'RefDes' else field_text(new, tag)
            if (isinstance(retained, str) and len(new.children(tag)) == 1
                    and all(part.get(field) == retained for part in parts)):
                rule = header_rule if field in headers else description_rule
                modeled[path] = rule
                nodes[new.one(tag)] = rule
        if not nodes:
            continue
        for node, rule in nodes.items():
            serialized.update((path, rule) for path, _ in _source_rows(node, node.path))
        a, b = (next(fact[2] for _, fact in _node_facts(row, row.path, None) if fact[0] == 'order')
                for row in (old, new))
        added = {('element', node.kind): rule for node, rule in nodes.items() if xml.syntax_role(node) == 'element'}
        if added and tuple(item for item in b if item not in added) == a:
            rules = set(added.values())
            rule = rules.pop() if len(rules) == 1 else 'component-elixml-retained-secondary-field-order'
            serialized[new.path+'/@content'] = rule
    return modeled, serialized


def _asc_scalar_field(fields, name):
    rows = fields.get(name, ())
    if len(rows) == 1:
        row, = rows
        items = row.items
        if len(items) == 1 and not isinstance(items[0], SourceElement):
            return row
    return None


def _asc_shape_geometry_matches(before, after, names):
    def content(node):
        return node.kind, tuple(content(item) if isinstance(item, SourceElement) else
                                (item.kind, item.unit, item.value) for item in node.items)

    return all(tuple(map(content, before.get(name, ()))) == tuple(map(content, after.get(name, ())))
               for name in names)


def _asc_value_changed(old, new):
    return (old.kind, old.unit, old.value) != (new.kind, new.unit, new.value)


def _asc_compatibility_scalars(before, after, names, rule, *, owner=None):
    accepted = {}
    for name in names:
        old, new = (_asc_scalar_field(fields, name) for fields in (before, after))
        if old is None or new is None:
            continue
        values = old.arguments[0], new.arguments[0]
        if not _asc_value_changed(*values):
            continue
        if (all(value.value in ('Y', 'N') for value in values) if name == 'VectorFont'
                else all(value.kind == 'number' and not value.unit for value in values)):
            if owner is None:
                path = old.path
                if path != new.path:
                    continue
            else:
                path = f'{owner}/{name}[1]'
            accepted[path+'/@0'] = rule
    return accepted


def _asc_padding_facts(node, rule):
    return {path: rule for item in node.walk(include_self=True)
            for path, _ in _node_facts(item, item.path, None)}


def _asc_order_without(parent, omitted):
    return tuple(('value',) if not isinstance(item, SourceElement) else ('element', item.kind)
                 for item in parent.items if not isinstance(item, SourceElement) or item.path not in omitted)


def _asc_reordered_named_fields(first, last, *, positional, omitted=()):
    for row in (first, last):
        if len(row.arguments) != positional or any(isinstance(item, SourceElement) for item in row.items[:positional]):
            return False
    old, new = (tuple(field.kind for field in row.children() if field.path not in omitted) for row in (first, last))
    return old != new and len(old) == len(new) == len(set(old)) and set(old) == set(new)


def _pcb_serialized_application_preferences(before, after, facts, *, format, units, rule, excluded=()):
    widths = {'AssemblyWidth': 'Assembly', 'CompOutlineWidth': 'CompOutline', 'CourtyardWidth': 'Courtyard'}
    asc = format == 'asc'
    if asc:
        scopes = (('/Board/Settings', {name: name for name in ('GridSnap', *widths)}),)
        scale = 1.
    else:
        scopes = (('/Source/Board/Settings/Grid', {'GridSnap': 'Snap'}),
                  ('/Source/Board/Settings/LineWidth', widths))
        scale = SHARED_PER_UNIT.get(units)
    modeled, serialized = {}, {}
    for scope, fields in scopes:
        old, new = (tree.select(scope) for tree in (before, after))
        if len(old) != 1 or len(new) > 1 or (new and old[0].path != new[0].path):
            continue
        original = _asc_shape_fields(old[0].children())
        written = _asc_shape_fields(new[0].children()) if new else {}
        omitted = set()
        for name, tag in fields.items():
            path = '/Board[1]/Settings[1]/'+name
            fact = facts.get(path)
            if fact is None or any(path in table for table in excluded) or tag in written:
                continue
            node = _asc_scalar_field(original, tag)
            if node is None or (not asc and xml.syntax_role(node) != 'element'):
                continue
            atom, = node.arguments
            if name == 'GridSnap':
                value = atom.value == 'Y' if asc and atom.value in ('Y', 'N') else atom.value
                matches = type(value) is bool and fact == ('boolean', '', value)
            else:
                matches = (scale is not None and atom.kind == 'number' and not atom.unit
                           and (atom.value > 0 or (rule == PCB_APPLICATION_PREFERENCES and atom.value == 0))
                           and fact == ('number', 'shared length', float(atom.value)*scale))
            if matches:
                modeled[path] = rule
                serialized.update(_asc_padding_facts(node, rule))
                omitted.add(node.path)
        if omitted and new and _asc_order_without(old[0], omitted) == _asc_order_without(new[0], omitted):
            serialized[old[0].path+'/@content'] = rule
    return modeled, serialized


def pcb_reference_application_preferences(before, after, left, right, input_delta, *, format, units):
    """Account for application preferences supplied by an editor on export from DIP."""
    return _pcb_serialized_application_preferences(before, after, left, format=format, units=units,
        rule='pcb-reference-application-preferences', excluded=(right, *input_delta))


def pcb_asc_preferences_after_dip(before, after, *, lost, projection):
    """Verify the omitted ASC fields against the already measured DIP omissions."""
    _, serialized = _pcb_serialized_application_preferences(before, after, lost, format='asc', units=None,
                                                           rule=PCB_APPLICATION_PREFERENCES)
    return (projection(before, after) if projection is not None else {}) | serialized


def pcb_asc_settings_order_after_omissions(before, after, checked):
    rules = {PCB_APPLICATION_PREFERENCES, 'pcb-asc-disabled-legacy-markings', 'pcb-asc-empty-routing-copies'}
    if not any(rule in rules for rule in checked.values()) or not _pcb_asc_schema_53(before, after):
        return {}
    earlier, saved = (tree.select('/Board/Settings') for tree in (before, after))
    if len(earlier) != 1 or len(saved) != 1:
        return {}
    first, last = earlier[0], saved[0]
    items = first.children(), last.children()
    names = [set(field.kind for field in fields) for fields in items]
    if (first.arguments or last.arguments or any(len(fields) != len(unique)
            for fields, unique in zip(items, names, strict=True))):
        return {}
    omitted = {field.path: checked[field.path] for field in items[0]
               if field.kind not in names[1] and checked.get(field.path) in rules}
    if len(set(omitted.values())) > 1 and _asc_order_without(first, omitted) == _asc_order_without(last, ()):
        return {first.path+'/@content': 'pcb-asc-settings-order-after-omissions'}
    return {}


def pcb_asc_legacy_placement_clearance(before, after, left, right, input_delta, *, source_version):
    """Verify a canonical ASC zero for a DIP revision without a stored override."""
    if source_version >= 46:
        return {}, {}
    source, output = input_delta
    absent_zeroes = {path for path, fact in left.items()
                     if path.endswith('/PlacementClearance') and fact == ('number', 'shared length', 0.)
                     and all(path not in facts for facts in (right, source, output))}
    if not absent_zeroes:
        return {}, {}
    scope = '/Board/Components/Component'
    first, last = (tree.select(scope) for tree in (before, after))
    old_numbers, new_numbers = (tuple(node.scalar('Number') for node in rows) for rows in (first, last))
    if (old_numbers != new_numbers or len(set(old_numbers)) != len(old_numbers)
            or any(type(number) is not int or number < 0 for number in old_numbers)):
        return {}, {}
    modeled, serialized = {}, {}
    rule = 'pcb-asc-legacy-placement-clearance'
    for old, new in zip(first, last, strict=True):
        path = old.path+'/PlacementClearance'
        hidden_id = old.scalar('HiddenId')
        if (path not in absent_zeroes or old.path != new.path or old.values != new.values
                or hidden_id != new.scalar('HiddenId') or len(old.values) not in (1, 2)
                or new.children('PlacementClearance')):
            continue
        if (len(old.values) == 1 or old.values[1] == '') and (type(hidden_id) is not int or hidden_id < 0):
            continue
        field = _asc_scalar_field(_asc_shape_fields(old.children()), 'PlacementClearance')
        if field is None or field.arguments[0].kind != 'number' or field.arguments[0].unit or field.values[0] != 0:
            continue
        modeled[path] = rule
        serialized.update(_asc_padding_facts(field, rule))
        if _asc_order_without(old, {field.path}) == _asc_order_without(new, ()):
            serialized[old.path+'/@content'] = rule
    return modeled, serialized


def pcb_reference_legacy_silk_clearance(before, after, left, right, input_delta, *, format, units):
    """Verify the clearance supplied by an earlier editor for disabled silk checks."""
    asc = format == 'asc'
    scope = '/Board/Settings' if asc else '/Source/Board/DRC'
    check, clearance, name = (('DRC_CheckSilk', 'DRC_SilkClearance', 'DRC_Name') if asc else
                              ('CheckSilk', 'SilkClearance', 'Name'))
    disabled = 'N' if asc else False
    old, new = (tree.select(scope) for tree in (before, after))
    if len(old) != 1 or len(new) != 1:
        return {}, {}
    first, last = old[0], new[0]
    if (first.scalar(check) != disabled or last.scalar(check) != disabled
            or (first.scalar(name) or '') != (last.scalar(name) or '')):
        return {}, {}
    a, b = (_asc_scalar_field(_asc_shape_fields(row.children()), clearance) for row in (first, last))
    if a is None or b is None or a.path != b.path:
        return {}, {}
    if not asc and any(xml.syntax_role(row) != 'attribute' for row in (a, b)):
        return {}, {}
    old_value, new_value = a.arguments[0], b.arguments[0]
    if any(atom.kind != 'number' or atom.unit for atom in (old_value, new_value)):
        return {}, {}
    scale = 1. if asc else SHARED_PER_UNIT.get(units)
    if scale is None:
        return {}, {}
    older, current = Decimal('0.36'), 0.45
    if not asc:
        quantum = Decimal('0.000001') if units == 'inch' else Decimal('0.0001')
        older = (older / Decimal(str(scale))).quantize(quantum)
    if Decimal(str(old_value.value)) != older or float(new_value.value) != current / scale:
        return {}, {}
    path = '/Board[1]/DRC[1]/SilkClearance'
    original, written = input_delta
    number = 'number', 'shared length'
    if (left.get(path) != (*number, float(old_value.value)*scale)
            or right.get(path) != (*number, float(new_value.value)*scale)
            or (path in original or path in written)
            and (original.get(path) != (*number, current) or written.get(path) != right[path])):
        return {}, {}
    rule = 'pcb-reference-legacy-silk-clearance'
    return {path: rule}, {a.path+'/@0': rule}


def _asc_single_empty_line_block(before, after, *, counted):
    old, new = before.get('TextLines', ()), after.get('TextLines', ())
    if len(old) + len(new) != 1:
        return None
    block, = old or new
    lines = block.children()
    counts = (1,) if counted else ()
    if block.values != counts or len(lines) != 1 or len(block.items) != len(counts)+1:
        return None
    if counted and (type(block.arguments[0].value) is not int or block.arguments[0].unit):
        return None
    line, = lines
    if line.kind == 'pt' and len(line.items) == 1 and line.values == ('',) and line.arguments[0].kind == 'string':
        return block
    return None


def _asc_empty_geometric_line(first, last, before, after, *, other_paths=None):
    counted = other_paths is not None
    block = _asc_single_empty_line_block(before, after, counted=counted)
    if block is None or counted and block.path in other_paths[1 if 'TextLines' in before else 0]:
        # A later block can occupy this lexical address after ordinal compaction.
        return {}
    rule = _ASC_GEOMETRIC_EMPTY_LINE_RULE
    accepted = _asc_padding_facts(block, rule)
    if not counted and _asc_order_without(first, accepted) == _asc_order_without(last, accepted):
        accepted[first.path+'/@content'] = rule
    return accepted


def _asc_symbol_text_box(shape):
    tables = [field for field in shape.children() if field.kind in ('Points', 'Points_New')]
    # The current table replaces the earlier one when the editor reads it.
    if [field.kind for field in tables] != ['Points', 'Points_New'] or any(field.arguments for field in tables):
        return ()
    previous, current = (field.children() for field in tables)
    if len(previous) != 2 or not current:
        return ()
    points = (*previous, *current)
    if any(point.kind != 'pt' or point.children() or len(point.arguments) != 2
           or any(atom.kind != 'number' or atom.unit for atom in point.arguments) for point in points):
        return ()
    if any(end <= start for start, end in zip(previous[0].values, previous[1].values)):
        return ()
    return previous


def _asc_empty_symbol_drawing_defaults(first, last, old, new, owner):
    blank = _asc_single_empty_line_block(old, new, counted=False)
    fixed = dict(Enabled='Y', Locked='N', Type=0, Orientation=0, FontColor=0, FontType=0,
                 FontName='', Name='', Width=0, TextAngle=0, TextHorz=0, TextVert=0, TextAlign=0, Group=-1)
    if blank is None:
        if 'TextLines' in old or 'TextLines' in new:
            return {}
        fixed['Enabled'] = 'N'
        for field in ('Width', 'Group'):
            scalar = _asc_scalar_field(old, field)
            if scalar is None or scalar.arguments[0].kind != 'number' or scalar.arguments[0].unit:
                return {}
            fixed[field] = scalar.values[0]
        groups = tuple(_asc_shape_fields(row.parent.parent.children('Groups')) for row in (first, last))
        if type(fixed['Group']) is not int or not _asc_shape_geometry_matches(*groups, ('Groups',)):
            return {}
    fields = ('VectorFont', 'FontWidth', 'FontScale', 'FontSize', 'LineSpacing')
    expected = fixed.keys() | set(fields) | {'Points'}
    styles = []
    for row, values in ((first, old), (last, new)):
        if values.keys() - {'TextLines'} != expected:
            return {}
        points = values['Points']
        if len(points) != 1 or points[0].items:
            return {}
        for field, literal in fixed.items():
            scalar = _asc_scalar_field(values, field)
            if scalar is None or scalar.values != (literal,) or scalar.arguments[0].unit:
                return {}
        if any(link.values == row.values for link in row.parent.parent.select('Layers/Layer/Shapes/pt')):
            return {}
        style = [_asc_scalar_field(values, field) for field in fields]
        if any(scalar is None or scalar.arguments[0].unit for scalar in style):
            return {}
        styles.append(tuple(scalar.values[0] for scalar in style))
    zero = ('N', 0, 0, 0, 0)
    defaults = ('Y', -1, 1, 6, Decimal('1.2'))
    if set(styles) != {zero, defaults}:
        return {}
    rule = _ASC_EMPTY_SYMBOL_DRAWING_DEFAULTS
    if blank is None:
        if _asc_order_without(first, ()) != _asc_order_without(last, ()):
            return {}
        return _asc_compatibility_scalars(old, new, fields, rule, owner=owner)
    if ('TextLines' in old) != (styles[0] == zero) or ('TextLines' in new) != (styles[1] == zero):
        return {}
    if _asc_order_without(first, {blank.path}) != _asc_order_without(last, {blank.path}):
        return {}
    rules = _asc_compatibility_scalars(old, new, fields, rule, owner=owner)
    path = owner or first.path
    rules.update((path+field[len(blank.parent.path):], rule) for field in _asc_padding_facts(blank, rule))
    rules[path+'/@content'] = rule
    return rules


def _asc_symbol_drawing_compatibility(first, last, owner=None, *, coordinate_rules=None):
    old, new = (_asc_shape_fields(row.children()) for row in (first, last))
    kinds = tuple(_asc_scalar_field(fields, 'Type') for fields in (old, new))
    if any(node is None for node in kinds):
        return {}
    kind = kinds[0].values[0]
    if type(kind) is not int or kind < 0 or kinds[0].values != kinds[1].values:
        return {}
    if kind == 0:
        return _asc_empty_symbol_drawing_defaults(first, last, old, new, owner)
    coordinate_rules = coordinate_rules or {}
    if kind == 10:
        enabled = _asc_scalar_field(old, 'Enabled')
        active_fields = (old.keys() | new.keys()) - {'Width', 'Points', 'Points_New'}
        if (enabled is None or enabled.values != ('Y',)
                or not _asc_shape_geometry_matches(old, new, active_fields)
                or not _asc_drawing_points_match(old, new, coordinate_rules)):
            return {}
        box = {}
        if not _asc_shape_geometry_matches(old, new, ('Points',)):
            a, b = _asc_symbol_text_box(first), _asc_symbol_text_box(last)
            if not a or not b:
                return {}
            for corner, (old_point, new_point) in enumerate(zip(a, b, strict=True), 1):
                path = old_point.path if owner is None else f'{owner}/Points[1]/pt[{corner}]'
                box.update((f'{path}/@{index}', _ASC_SYMBOL_TEXT_BOX_RULE)
                           for index, (x, y) in enumerate(zip(old_point.arguments, new_point.arguments, strict=True))
                           if _asc_value_changed(x, y))
        return box | _asc_compatibility_scalars(old, new, ('Width',), _ASC_INACTIVE_TEXT_STROKE_RULE, owner=owner)
    if (not _asc_shape_geometry_matches(old, new, ('Enabled', 'Locked', 'Group', 'Width'))
            or not _asc_drawing_points_match(old, new, coordinate_rules)):
        return {}
    accepted = _asc_compatibility_scalars(old, new, _ASC_SYMBOL_TEXT_SETTINGS, _ASC_GEOMETRIC_TEXT_RULE,
                                          owner=owner)
    if all((name := _asc_scalar_field(fields, 'Name')) is not None and name.values == ('',)
           for fields in (old, new)):
        padding = _asc_empty_geometric_line(first, last, old, new)
        if owner is not None:
            order = padding.pop(first.path+'/@content', None)
            parent = first if old.get('TextLines') else last
            padding = {owner+path[len(parent.path):]: rule for path, rule in padding.items()}
            if order is not None:
                padding[owner+'/@content'] = order
        accepted.update(padding)
    return accepted


def _asc_symbol_compatibility(before, after, coordinate_rules):
    scope = '/Library/Components/Component/Part/Shapes/Shape'
    saved = {node.path: node for node in after.select(scope)}
    accepted = {}
    for first in before.select(scope):
        last = saved.get(first.path)
        if last is None or first.values != last.values or not first.values:
            continue
        accepted.update(_asc_symbol_drawing_compatibility(first, last, coordinate_rules=coordinate_rules))
    return accepted


def component_asc_elixml_font_fields(before, after, *, lost, projection):
    """Follow a verified ELIXML field loss back to the same ASC drawing."""
    accepted = {}
    defaults = {'FontName': ('',), 'FontColor': (0,)}
    for path, fact in lost.items():
        owner, field = path.rsplit('/', 1)
        wire = owner.replace('/Parts[1]/Part[', '/Part[', 1)
        a, b = (tree.select(wire) for tree in (before, after))
        if len(a) != 1 or len(b) != 1 or a[0].values != b[0].values:
            continue
        old, new = (_asc_shape_fields(rows[0].children()) for rows in (a, b))
        identity = ('Type', 'Enabled', 'Locked', 'Group', 'Width', 'Points', 'Points_New')
        if not _asc_shape_geometry_matches(old, new, identity):
            continue
        earlier, saved = (_asc_scalar_field(fields, field) for fields in (old, new))
        if (earlier is not None and saved is not None and earlier.values == (fact[2],)
                and saved.values == defaults[field] and not any(row.arguments[0].unit for row in (earlier, saved))):
            accepted[earlier.path+'/@0'] = COMPONENT_ELIXML_GEOMETRIC_FONT
    return accepted | (projection(before, after) if projection is not None else {})


def _asc_blank_shape_points(rows, *, tag='pt'):
    if len(rows) != 1 or rows[0].arguments:
        return False
    points = rows[0].children()
    return len(points) in (0, 2) and all(
        row.kind == tag and row.values == (0, 0) and not row.children()
        and all(arg.kind == 'number' and not arg.unit for arg in row.arguments)
        for row in points)


def _asc_empty_shape_boundary(shape, fields, point_tags, *, unselected=False):
    if (shape.values[0] not in (0, -1) or shape.values[1:10] != ('N', 0, 0, 0, 0, 0, 0, 0, '')
            or fields.keys() - point_tags != set(_ASC_FOOTPRINT_BOUNDARY_FIELDS)):
        return False
    if not all(_asc_blank_shape_points(fields[tag]) for tag in fields.keys() & point_tags):
        return False
    values = {name: _asc_scalar_field(fields, name) for name in _ASC_FOOTPRINT_BOUNDARY_FIELDS}
    if any(field is None for field in values.values()):
        return False
    groups = shape.parent.parent.children('Pattern_Groups')
    group = values['Group'].values
    unbound = group == (-1,) or (group == (0,) and len(groups) == 1 and not groups[0].items)
    if not unbound and unselected and group == (0,) and len(groups) == 1:
        # A cleared boundary can retain the legacy group-zero placeholder.
        unbound = (shape.values == (0, 'N', 0, 0, 0, 0, 0, 0, 0, '', '', 'N', 0, 0, 0, 0, 0, 0)
                   and not any(arg.unit for arg in shape.arguments)
                   and not fields.keys() & point_tags
                   and not any(row.arguments[0].unit for row in values.values())
                   and all(row.values == (0,) for name, row in values.items() if name not in ('Group', 'AllLayers'))
                   and asc_cleared_slot_group_zero(groups[0].children('pt')))
    return unbound and values['Layer'].values == (0,) and values['AllLayers'].values == ('N',)


def _asc_styled_closing_shape(shape, fields):
    values = shape.values
    if (values[0] not in (0, -1) or values[1] != 'N' or type(values[2]) is not int or values[2] <= 0
            or values[3:10] != (0, 0, 0, 0, 0, 0, '') or fields.keys() != set(_ASC_FOOTPRINT_BOUNDARY_FIELDS)):
        return False
    preset = {'Width': -1, 'Layer': values[2], 'Group': -1, 'AllLayers': 'N', 'TextAlign': -1,
              'TextHorz': 0, 'TextVert': 0, 'LineSpacing': Decimal('1.2'), 'TextAngle': 0}
    return all((field := _asc_scalar_field(fields, name)) is not None and field.values == (value,)
               for name, value in preset.items())


def _asc_shape_boundary_points(before, after, point_tags, saved_paths):
    accepted = {}
    for tag in point_tags:
        old, new = before.get(tag, ()), after.get(tag, ())
        if len(old) + len(new) != 1:
            continue
        block, = old or new
        if block.path not in saved_paths[1 if old else 0]:
            accepted.update(_asc_padding_facts(block, _ASC_EMPTY_SHAPE_BOUNDARY_RULE))
    return accepted


def _asc_footprint_header(shape):
    args = shape.arguments
    return (len(args) == 18 and not shape.children() and args[10].kind == 'string'
            and args[11].value in ('Y', 'N')
            and all(args[i].kind == 'number' and not args[i].unit for i in (0, 12, 13, 14, 15, 16, 17)))


def _asc_inactive_shape_style(shape, fields):
    values = shape.values
    if (not _asc_footprint_header(shape) or values[0:2] != (0, 'N')
            or type(values[2]) is not int or values[2] <= 0 or values[3:10] != (0, 0, 0, 0, 0, 0, '')
            or any(arg.kind != 'number' or arg.unit for arg in shape.arguments[2:9])
            or shape.arguments[9].kind != 'string'
            or fields.keys() != set(_ASC_FOOTPRINT_BOUNDARY_FIELDS)):
        return False
    scalars = {name: _asc_scalar_field(fields, name) for name in _ASC_FOOTPRINT_BOUNDARY_FIELDS}
    if None in scalars.values():
        return False
    if not all(row.arguments[0].kind == 'number' and not row.arguments[0].unit
               for name, row in scalars.items() if name != 'AllLayers'):
        return False
    return all(scalars[name].values == (expected,) for name, expected in (
        ('Layer', values[2]), ('AllLayers', 'N'), ('Group', -1), ('Width', values[16]), ('TextAngle', values[15])))


def _asc_pattern_multiline_box(first, last, old, new):
    """Verify the unused far corner against the matching explicit text."""
    if first.values[11] != 'N' or first.values[3:5] != last.values[3:5]:
        return
    for head, fields in ((first, old), (last, new)):
        text_rows = fields.get('TextLines', ())
        if len(text_rows) != 1:
            return
        text = text_rows[0].children()
        if (len(text) < 2 or text_rows[0].values != (len(text),)
                or any(row.kind != 'pt' or len(row.items) != 1 or len(row.arguments) != 1
                       or row.arguments[0].kind != 'string' for row in text)
                or text[0].values != head.values[9:10]):
            return
        for tag in ('Points', 'Points_New'):
            tables = fields.get(tag, ())
            if len(tables) != 1 or len(tables[0].items) != 1:
                return
            points = tables[0].children('pt')
            if (len(points) != 1 or len(points[0].items) != 2 or len(points[0].arguments) != 2
                    or any(atom.kind != 'number' or atom.unit for atom in points[0].arguments)):
                return
            if tag == 'Points' and points[0].values != head.values[3:5]:
                return
        box = head.arguments[3:7]
        if any(atom.kind != 'number' or atom.unit or atom.value % Decimal('0.0001') for atom in box):
            return
        if any(near.value >= far.value for near, far in zip(box[:2], box[2:], strict=True)):
            return
    for index in (5, 6):
        if _asc_value_changed(first.arguments[index], last.arguments[index]):
            yield first.path+f'/@{index}', last.path+f'/@{index}', _ASC_MULTILINE_TEXT_BOX_RULE


_ASC_TEXT_AUTHORED_ARGUMENTS = (0, 1, 2, 9, 10, 11, 12, 13, 14, 15, 17)


def _asc_text_anchor(fields):
    anchors = fields.get('Points_New', ())
    if len(anchors) != 1 or len(anchors[0].items) != 1 or anchors[0].arguments:
        return None
    points = anchors[0].children('pt')
    if (len(points) == 1 and len(points[0].items) == len(points[0].arguments) == 2
            and all(atom.kind == 'number' and not atom.unit for atom in points[0].arguments)):
        return points[0]
    return None


def _asc_blank_footprint_text_line(first, last, old, new, legacy_points, coordinate_rules):
    """Verify equivalent spellings of a single blank literal line."""
    if (first.values[0] != 7 or first.values[9] != '' or first.values[17] != 0
            or first.arguments[9].kind != 'string'
            or any(_asc_value_changed(first.arguments[i], last.arguments[i]) for i in _ASC_TEXT_AUTHORED_ARGUMENTS)):
        return None
    if _asc_text_anchor(old) is None or _asc_text_anchor(new) is None:
        return None
    fields = (old.keys() | new.keys()) - {'Width', 'TextLines', legacy_points, 'Points_New'}
    if not (_asc_shape_geometry_matches(old, new, fields) and _asc_drawing_points_match(old, new, coordinate_rules)):
        return None
    return _asc_single_empty_line_block(old, new, counted=True)


def _asc_vector_text_height(first, last, old, new, footprint, saved_footprint, coordinate_rules, *, blank_line=False):
    """Verify the far edge of an unchanged single-line vector drawing."""
    ignored_arguments = {3, 4, 5, 6, 16} if blank_line else {3, 4, 6, 16}
    if (first.values[0] != 7 or first.values[11] != 'Y'
            or (not blank_line and (not first.values[9] or 'TextLines' in old or 'TextLines' in new))
            or any(ch in first.values[9] for ch in '\r\n')
            or first.values[15] != 0 or first.values[6] == last.values[6]
            or 'FontMono' in old or 'FontMono' in new
            or any(_asc_value_changed(first.arguments[i], last.arguments[i])
                   for i in range(18) if i not in ignored_arguments)):
        return None
    fields = (old.keys() | new.keys()) - {'Width'}
    if blank_line:
        # The line proof verified the authored anchor and settings. The
        # unrotated height uses its Y coordinate independently of X.
        fields -= {'Point', 'Points', 'Points_New', 'TextLines'}
    else:
        for tag in ('Point', 'Points'):
            if tag in fields and _asc_normalized_drawing_ties(first, last, old, new, tag, coordinate_rules):
                fields.remove(tag)
    if not _asc_shape_geometry_matches(old, new, fields):
        return None
    align = [_asc_scalar_field(old, name) for name in ('TextAngle', 'TextHorz', 'TextVert')]
    if any(row is None or row.arguments[0].kind != 'number' or row.arguments[0].unit for row in align):
        return None
    angle, horizontal, vertical = (row.values[0] for row in align)
    if angle != 0 or horizontal >= 0 or vertical >= 0:
        return None
    anchor, saved_anchor = _asc_text_anchor(old), _asc_text_anchor(new)
    if anchor is None or saved_anchor is None:
        return None
    try:
        extent, _ = _asc_named_number(footprint, 'Height')
        saved_extent, height_path = _asc_named_number(saved_footprint, 'Height')
        y, _ = _asc_positional_number(anchor, 1)
        saved_y, _ = _asc_positional_number(saved_anchor, 1)
        near, _ = _asc_positional_number(first, 4)
        saved_near, _ = _asc_positional_number(last, 4)
        earlier_far, _ = _asc_positional_number(first, 6)
        current_far, _ = _asc_positional_number(last, 6)
        half_tick = Fraction(1, 20_000)
        measured_sizes = (_COMPONENT_REMEASURED_SIZE, _PATTERN_REMEASURED_SIZE)
        if not blank_line and _asc_value_changed(first.arguments[3], last.arguments[3]):
            width, _ = _asc_named_number(footprint, 'Width')
            saved_width, width_path = _asc_named_number(saved_footprint, 'Width')
            x, _ = _asc_positional_number(anchor, 0)
            old_edge, _ = _asc_positional_number(first, 3)
            new_edge, _ = _asc_positional_number(last, 3)
            if (min(width, saved_width) <= 0 or width == saved_width
                    or coordinate_rules.get(width_path) not in measured_sizes
                    or any(edge % (2 * half_tick) or abs(edge - x / size) > half_tick
                           for edge, size in ((old_edge, width), (new_edge, saved_width)))):
                return None
        if (min(extent, saved_extent) <= 0 or y != saved_y
                or (extent != saved_extent and coordinate_rules.get(height_path) not in measured_sizes)
                or abs(near - y / extent) > half_tick or abs(saved_near - saved_y / saved_extent) > half_tick
                or any(value % (2 * half_tick) for value in (near, saved_near, earlier_far, current_far))):
            return None
        heights = _diptrace_native._asc_vector_line_heights(float(first.values[12]), float(first.values[14]))
    except (OverflowError, LookupError, ValueError):
        return None
    for bound, height, size in zip((earlier_far, current_far), heights, (extent, saved_extent), strict=True):
        if abs(bound - (y + Fraction(height)) / size) > half_tick:
            return None
    return first.path+'/@6', last.path+'/@6', 'standalone-asc-vector-text-bounds-profile'


def _asc_text_span(header, anchor, axis, field):
    """Recover the physical span interval from the corner opposite the anchor."""
    extent, _ = _asc_named_number(header.parent.parent, field)
    position, _ = _asc_positional_number(anchor, axis)
    corners = [_asc_positional_number(header, index + axis) for index in (3, 5)]
    low, high = (value for value, _ in corners)
    tick = Fraction(1, 10_000)
    radius = tick/2
    if extent <= 0 or low >= high or any(value % tick for value in (extent, position, low, high)):
        return None
    anchored = [index for index, (value, _) in enumerate(corners) if abs(value-position/extent) <= radius]
    if len(anchored) != 1:
        return None
    side, = anchored
    far, address = corners[1-side]
    span = far*extent-position if side == 0 else position-far*extent
    return extent, side, far, address, (span-radius*extent, span+radius*extent)


def _asc_reframed_text_bounds(first, last, old, new):
    """Compare the redundant far corner after confirming matching text and anchors."""
    label = first.values[9]
    orientation = first.values[15]
    if (not isinstance(label, str) or not label or any(char in label for char in '\r\n')
            or type(orientation) is not int or orientation not in range(4)
            or 'TextLines' in old or 'TextLines' in new):
        return
    settings = [_asc_scalar_field(old, name) for name in ('TextAngle', 'TextHorz', 'TextVert')]
    angle = (0, Decimal('1.5708'), Decimal('3.1416'), Decimal('4.7124'))[orientation]
    if (any(row is None or row.arguments[0].kind != 'number' or row.arguments[0].unit for row in settings)
            or tuple(row.values[0] for row in settings) != (angle, -1, -1)):
        return
    tables = [fields.get('Points_New', ()) for fields in (old, new)]
    if any(len(side) != 1 or len(side[0].items) != 1 for side in tables):
        return
    anchors = [side[0].child('pt') for side in tables]
    if any(point is None or len(point.items) != 2 or len(point.arguments) != 2 for point in anchors):
        return
    for axis, field in enumerate(('Width', 'Height')):
        try:
            a, b = (_asc_text_span(header, anchor, axis, field)
                    for header, anchor in zip((first, last), anchors, strict=True))
        except (IndexError, LookupError, TypeError, ValueError):
            continue
        if a is None or b is None:
            continue
        old_extent, old_side, old_far, old_path, (old_low, old_high) = a
        new_extent, new_side, new_far, new_path, (new_low, new_high) = b
        if (old_extent != new_extent and old_side == new_side and old_far != new_far
                and 0 < max(old_low, new_low) <= min(old_high, new_high)):
            yield old_path, new_path, 'standalone-asc-text-bounds-frame'


def _asc_footprint_text_fields(first, last, old, new, legacy_points, coordinate_rules, *, blank_line=False):
    """Compare redundant geometry on the same live text drawing."""
    if last.values[0] != 7:
        return
    if any(_asc_value_changed(first.arguments[i], last.arguments[i]) for i in _ASC_TEXT_AUTHORED_ARGUMENTS):
        return
    fields = (old.keys() | new.keys()) - {'Width', legacy_points, 'Points_New'}
    if blank_line:
        fields.discard('TextLines')
    if ('Points_New' not in old or not _asc_shape_geometry_matches(old, new, fields)
            or not _asc_drawing_points_match(old, new, coordinate_rules)):
        return
    if legacy_points == 'Points' and _asc_shape_geometry_matches(old, new, ('Points_New',)):
        yield from _asc_pattern_multiline_box(first, last, old, new)
    for a, b in _asc_normalized_drawing_ties(first, last, old, new, legacy_points, coordinate_rules):
        yield a, b, 'standalone-asc-normalized-drawing-tie'
    yield from _asc_reframed_text_bounds(first, last, old, new)
    if _asc_value_changed(first.arguments[16], last.arguments[16]):
        yield first.path+'/@16', last.path+'/@16', _ASC_INACTIVE_TEXT_STROKE_RULE
    a, b = (_asc_scalar_field(side, 'Width') for side in (old, new))
    if a is not None and b is not None:
        x, y = a.arguments[0], b.arguments[0]
        if x.kind == y.kind == 'number' and not (x.unit or y.unit) and _asc_value_changed(x, y):
            yield a.path+'/@0', b.path+'/@0', _ASC_INACTIVE_TEXT_STROKE_RULE


def _asc_shape_scalar_pairs(before, after, names):
    for name in names:
        a, b = (_asc_scalar_field(side, name) for side in (before, after))
        if a is None or b is None:
            continue
        x, y = a.arguments[0], b.arguments[0]
        if x.kind == y.kind == 'number' and not (x.unit or y.unit) and _asc_value_changed(x, y):
            yield a.path+'/@0', b.path+'/@0'


def _asc_boundary_shape_fields(first, last, old, new):
    for i in (0, 2, *_ASC_FOOTPRINT_TEXT_ARGUMENTS, 16):
        if _asc_value_changed(first.arguments[i], last.arguments[i]):
            yield first.path+f'/@{i}', last.path+f'/@{i}'
    yield from _asc_shape_scalar_pairs(old, new, ('Width', 'Layer', 'Group', *_ASC_DRAWING_TEXT_SETTINGS))


def _asc_drawing_points_match(old, new, coordinate_rules, *, table='Points_New'):
    if _asc_shape_geometry_matches(old, new, (table,)):
        return True
    before, after = (fields.get(table, ()) for fields in (old, new))
    if len(before) != 1 or len(after) != 1:
        return False
    a, b = before[0].children(), after[0].children()
    if len(a) != len(b) or len(a) != len(before[0].items) or len(b) != len(after[0].items):
        return False
    for x, y in zip(a, b, strict=True):
        if any(point.kind != 'pt' or len(point.items) != 2 or len(point.arguments) != 2 for point in (x, y)):
            return False
        for i, (first, last) in enumerate(zip(x.arguments, y.arguments, strict=True)):
            if not _asc_value_changed(first, last):
                continue
            old_path, new_path = x.path+f'/@{i}', y.path+f'/@{i}'
            verified_symbol = old_path == new_path and coordinate_rules.get(old_path) in (
                COMPONENT_ASC_SYMBOL_COORDINATE_GRID, COMPONENT_ASC_SYMBOL_FRAME)
            if not (verified_symbol or accepted_asc_coordinate(coordinate_rules, old_path, new_path)):
                return False
    return True


def _same_asc_geometric_drawing(first, last, old, new, coordinate_rules):
    kind = first.values[0]
    if (type(kind) is not int or kind < 0 or kind == 7 or first.values[:3] != last.values[:3]
            or not _asc_shape_geometry_matches(old, new, ('Group', 'Layer', 'AllLayers', 'Width'))):
        return False
    if kind == 0:
        points = old.get('Points_New', ())
        if len(points) != 1 or points[0].arguments:
            return False
        vertices = points[0].children()
        return (len(vertices) == len(points[0].items) and any(row.values != (0, 0) for row in vertices)
                and all(row.kind == 'pt' and len(row.items) == len(row.arguments) == 2
                        and all(arg.kind == 'number' and not arg.unit for arg in row.arguments) for row in vertices)
                and _asc_shape_geometry_matches(old, new, ('Points_New',)))
    return _asc_drawing_points_match(old, new, coordinate_rules)


def _asc_stored_minimum_span(span, points, vertices, axis, tick):
    if span != tick:
        return span
    # Older exports can use the binary32 span immediately above the
    # four-place minimum even when the footprint header prints the minimum.
    bits, = unpack('<I', pack('<f', float(span)))
    earlier_span = Fraction(unpack('<f', pack('<I', bits+1))[0])
    for point, vertex in zip(points, vertices, strict=True):
        normalized = _asc_positional_number(point, axis)[0]
        absolute = _asc_positional_number(vertex, axis)[0]
        if abs(normalized - absolute / earlier_span) > tick/2:
            return span
    return earlier_span


def _asc_normalized_drawing_ties(first, last, old, new, legacy_points, coordinate_rules, *, reference_frame=None):
    """Verify normalized points against already matched explicit geometry."""
    legacy = (old.get(legacy_points, ()), new.get(legacy_points, ()))
    current = (old.get('Points_New', ()), new.get('Points_New', ()))
    if any(len(rows) != 1 or rows[0].arguments for rows in (*legacy, *current)):
        return []
    point_tables = (legacy_points, 'Points_New')
    if first.values[0] in (8, 9) and any(
            tuple(name for name in fields if name in point_tables) != point_tables for fields in (old, new)):
        return []
    earlier, later, actual, generated = (rows[0].children() for rows in (*legacy, *current))
    count = len(earlier)
    if not (count == len(later) == len(actual) == len(generated)):
        return []
    text = first.values[0] == 7
    if (text and count != 1) or (not text and count < 2):
        return []
    if all(a.values == b.values for a, b in zip(earlier, later, strict=True)):
        return []
    try:
        extents = [tuple(_asc_named_number(header.parent.parent, name)[0] for name in ('Width', 'Height'))
                   for header in (first, last)]
        if reference_frame is not None:
            extents[0], reference_points = reference_frame
            if len(reference_points) != count:
                return []
        if any(value <= 0 for sizes in extents for value in sizes):
            return []
        tick = Fraction(1, 10_000)
        if first.values[0] == 0 and reference_frame is None:
            extents = [tuple(_asc_stored_minimum_span(span, points, vertices, axis, tick)
                             for axis, span in enumerate(sizes))
                       for sizes, points, vertices in zip(extents, (earlier, later), (actual, generated), strict=True)]
        matches = []
        for i, (a, b, x, y) in enumerate(zip(earlier, later, actual, generated, strict=True)):
            if any(row.kind != 'pt' or len(row.arguments) != 2 or row.children() for row in (a, b, x, y)):
                return []
            for axis, (old_span, new_span) in enumerate(zip(*extents, strict=True)):
                old_point, old_path = _asc_positional_number(a, axis)
                new_point, new_path = _asc_positional_number(b, axis)
                old_vertex, old_vertex_path = _asc_positional_number(x, axis)
                new_vertex, new_vertex_path = _asc_positional_number(y, axis)
                if (old_span != new_span and old_vertex != new_vertex
                        and not accepted_asc_coordinate(coordinate_rules, old_vertex_path, new_vertex_path)):
                    return []
                if reference_frame is not None:
                    authored = reference_points[i][axis]
                    if (old_vertex/tick).denominator != 1 or abs(old_vertex-authored) > tick/2:
                        return []
                    old_vertex = authored
                if any(value % tick for value in (old_point, new_point)) or abs(new_point-new_vertex/new_span) > tick/2:
                    return []
                if abs(old_point-old_vertex/old_span) > tick/2:
                    # The editor can normalize from the unprinted coordinate
                    # before rounding its separately stored physical vertex.
                    if (reference_frame is not None or old_span != new_span or old_vertex != new_vertex
                            or old_vertex % tick or abs(old_point-new_point) != tick
                            or abs(old_point*old_span-old_vertex) > (old_span+1)*tick/2):
                        return []
                if old_point == new_point:
                    continue
                matches.append((old_path, new_path))
                # The text anchor can appear at either box corner when rotated.
                indices = (3+axis, 5+axis) if text else (3+i*2+axis,) if i < 3 else ()
                for index in indices:
                    earlier_header = _asc_positional_number(first, index)
                    later_header = _asc_positional_number(last, index)
                    if (earlier_header[0], later_header[0]) == (old_point, new_point):
                        matches.append((earlier_header[1], later_header[1]))
        return matches
    except (IndexError, LookupError, TypeError, ValueError):
        return []


def _asc_footprint_drawing_fields(first, last, old, new, legacy_points, coordinate_rules, *, blank_line=False):
    if not (_asc_footprint_header(first) and _asc_footprint_header(last)):
        return
    if first.values[0] == 7:
        yield from _asc_footprint_text_fields(first, last, old, new, legacy_points, coordinate_rules, blank_line=blank_line)
        return
    if not _same_asc_geometric_drawing(first, last, old, new, coordinate_rules):
        return
    for i in _ASC_FOOTPRINT_TEXT_ARGUMENTS:
        if _asc_value_changed(first.arguments[i], last.arguments[i]):
            yield first.path+f'/@{i}', last.path+f'/@{i}', _ASC_GEOMETRIC_TEXT_RULE
    for a, b in _asc_shape_scalar_pairs(old, new, _ASC_DRAWING_TEXT_SETTINGS):
        yield a, b, _ASC_GEOMETRIC_TEXT_RULE
    for a, b in _asc_normalized_drawing_ties(first, last, old, new, legacy_points, coordinate_rules):
        # Keep the more specific proof when the original native geometry is available.
        if (a, b) not in coordinate_rules:
            yield a, b, 'standalone-asc-normalized-drawing-tie'
    width = _asc_scalar_field(old, 'Width')
    if (width is not None and not width.arguments[0].unit
            and isinstance(width.values[0], (int, Decimal)) and width.values[0] < 0
            and _asc_value_changed(first.arguments[16], last.arguments[16])
            and all(isinstance(row.values[16], (int, Decimal)) and row.values[16] >= 0 for row in (first, last))):
        yield first.path+'/@16', last.path+'/@16', _ASC_LEGACY_STROKE_RULE


def reference_pattern_asc_footprint_ratios(before, after, source, model_agrees):
    """Verify an earlier ASC normalized with the unrounded LIB footprint extent."""
    if not _standalone_asc_header_matches(before, after, 'pattern'):
        return {}
    scope = '/Library/Patterns/Pattern'
    saved = {table.path: table for table in after.select(scope+'/Shapes')}
    patterns = {row.path: row for row in source.select(scope)}
    tick = Fraction(1, 10_000)
    rules = {}
    for table in before.select(scope+'/Shapes'):
        current = saved.get(table.path)
        owner = table.parent.path
        authored = patterns.get(owner)
        if current is None or authored is None or table.parent.values != current.parent.values:
            continue
        if table.parent.values[:1] != (authored['Name'],):
            continue
        try:
            declared, written = (tuple(_asc_named_number(row, field)[0] for field in ('Width', 'Height'))
                                 for row in (table.parent, current.parent))
            spans = tuple(Fraction(str(authored[field])) for field in ('Width', 'Height'))
        except (LookupError, TypeError, ValueError):
            continue
        if declared != written or spans == written or any(
                span <= 0 or value <= 0 or (value/tick).denominator != 1 or abs(span-value) > tick/2
                for span, value in zip(spans, written, strict=True)):
            continue
        if not model_agrees(owner):
            continue
        bounds = lib.pattern_bounds(authored)
        if bounds is None or spans != tuple(Fraction(str(value)) for value in (bounds.width, bounds.height)):
            continue
        earlier, later = (_drawing_slots(rows) for rows in (table, current))
        if earlier is None or later is None:
            continue
        old, new = ([slot for slot in side if slot.active] for side in (earlier, later))
        shapes = [shape for shape in authored.select('Shapes/Shape') if shape['Type'] > 0]
        if ([slot.nodes[0].values[:3] for slot in old] != [slot.nodes[0].values[:3] for slot in new]
                or [slot.nodes[0].values[0] for slot in old] != [shape['Type'] for shape in shapes]):
            continue
        center = tuple(Fraction(str(value)) for value in bounds.center)
        for first, last, shape in zip(old, new, shapes, strict=True):
            a, *old_fields = first.nodes
            b, *new_fields = last.nodes
            previous, generated = map(_asc_shape_fields, (old_fields, new_fields))
            if (_asc_shape_geometry_matches(previous, generated, ('Points',))
                    or not _asc_footprint_header(a) or not _asc_footprint_header(b)
                    or not _same_asc_geometric_drawing(a, b, previous, generated, {})):
                continue
            points = [tuple(Fraction(str(point[axis]))-shift for axis, shift in zip('XY', center, strict=True))
                      for point in shape.select('Points_New/pt')]
            for pair in _asc_normalized_drawing_ties(
                    a, b, previous, generated, 'Points', {}, reference_frame=(spans, points)):
                rules[pair] = 'standalone-asc-normalized-source-geometry'
    return rules


def _asc_slot_rows(slot, *, flattened, implicit_position):
    head, *fields = slot.nodes
    extra = []
    if flattened:
        extra.append((slot.path+'/@fields', ('order', '', tuple(field.kind for field in fields))))
    if implicit_position:
        extra.append((slot.path+'/@slot', ('serialized-number', '', slot.position)))
    yield from merge(_source_rows(head, slot.path), extra, key=itemgetter(0))
    if flattened:
        # A flattened drawing header is scalar. Its named records follow it.
        for prefix, field in sorted(_asc_drawing_field_addresses(fields, slot.path), key=itemgetter(0)):
            yield from _source_rows(field, prefix)


def _asc_drawing_field_addresses(fields, owner):
    counts = Counter()
    for field in fields:
        counts[field.kind] += 1
        yield f'{owner}/{field.kind}[{counts[field.kind]}]', field


def _asc_drawing_field_rows(head, fields, owner):
    yield owner+'/@fields', ('order', '', tuple(node.kind for node in fields)), head.path
    for prefix, field in _asc_drawing_field_addresses(fields, owner):
        old = field.path
        for path, fact in _source_rows(field, prefix):
            yield path, fact, old + path[len(prefix):]


class _AscPathTable:
    """Keep record addresses relative to their shared table prefix."""

    __slots__ = ('path', 'flattened', 'implicit_position', 'grouped', 'lexical')

    def __init__(self, path, *, flattened, implicit_position):
        self.path = path
        self.flattened = flattened
        self.implicit_position = implicit_position
        self.grouped = {}
        self.lexical = {}

    def register(self, path, node, suffixes, *, header=False):
        grouped = path[len(self.path):]
        lexical = node.path[len(self.path):]
        if grouped != lexical:
            grouped = suffixes.setdefault(grouped, grouped)
            lexical = suffixes.setdefault(lexical, lexical)
            address = grouped, lexical, node, header
            self.grouped[grouped] = self.lexical[lexical] = address
        elif header and (self.flattened or self.implicit_position):
            grouped = suffixes.setdefault(grouped, grouped)
            self.grouped[grouped] = grouped, grouped, node, True


class _AscPathMap:
    """Translate addresses in both directions and check that each fact exists."""

    def __init__(self):
        self.tables = {}
        # Consecutive detailed differences in a polygon can name many of its
        # vertices. Keep a small, local index for those repeated lookups.
        self._children = lru_cache(maxsize=8)(lambda node, kind: node.children(kind))

    def get(self, path, default=None):
        return self._translate(path, default, projected=False)

    def project(self, path):
        return self._translate(path, path, projected=True)

    def _translate(self, path, default, *, projected):
        table_path = path
        while table_path:
            if (table := self.tables.get(table_path)) is not None:
                break
            table_path = table_path.rpartition('/')[0]
        else:
            return default
        addresses = table.lexical if projected else table.grouped
        relative = path[len(table_path):]
        root = relative
        while root:
            if (record := addresses.get(root)) is not None:
                grouped, lexical, node, header = record
                suffix = relative[len(root):]
                # The two synthetic facts are stored on the drawing header.
                if not projected and header and (
                        (suffix == '/@fields' and table.flattened)
                        or (suffix == '/@slot' and table.implicit_position)):
                    return table_path + lexical
                if not suffix or self._contains(node, suffix[1:]):
                    return table_path + (grouped if projected else lexical) + suffix
                return default
            root = root.rpartition('/')[0]
        return default

    def _contains(self, node, suffix):
        record, _, field = suffix.rpartition('/')
        if not field.startswith('@'):
            record, field = suffix, ''
        if record:
            for step in record.split('/'):
                kind, open_bracket, ordinal = step.partition('[')
                index = ordinal.removesuffix(']')
                if not open_bracket or not ordinal.endswith(']') or not index.isdecimal():
                    return False
                position = int(index)
                children = self._children(node, kind)
                if not 1 <= position <= len(children):
                    return False
                node = children[position-1]
        return (field in ('', '@content')
                or (field[1:].isdecimal() and int(field[1:]) < len(node.arguments)))


@dataclass(frozen=True, slots=True)
class _AscTableRows:
    table: SourceElement
    slots: list
    flattened: bool
    implicit_position: bool

    def __iter__(self):
        yield from sorted(_node_facts(self.table, self.table.path, None))
        for slot in self.slots:
            yield from _asc_slot_rows(slot, flattened=self.flattened, implicit_position=self.implicit_position)


@dataclass(frozen=True, slots=True)
class _AscComparisonRules:
    """Keep the original rule precedence without expanding verified subtrees."""

    projected: dict
    fields: dict
    subtrees: dict

    def get(self, path, default=None):
        if path in self.fields:
            return self.fields[path]
        if self.subtrees:
            owner = path
            while owner:
                if owner in self.subtrees:
                    return self.subtrees[owner]
                owner = owner.rpartition('/')[0]
        return self.projected.get(path, default)


def _standalone_asc_rows(before, after, scope, family, rules, *, model_equal, model_agrees=None, unattached=(),
                         omitted_asc_slots=None):
    def boundary(shape, nodes, point_tags, *, unselected=False):
        return _asc_footprint_header(shape) and _asc_empty_shape_boundary(
            shape, _asc_shape_fields(nodes), point_tags, unselected=unselected)

    tables = [{}, {}]
    source_paths = [_AscPathMap(), _AscPathMap()]
    suffixes = {}
    slot_rules = {}
    subtree_rules = {}
    shifted_references = []
    current_dialect = _standalone_asc_header_matches(before, after, family)
    legacy_points = 'Point' if family == 'component' else 'Points'

    def inactive_style(shape, nodes):
        return current_dialect and _asc_inactive_shape_style(shape, _asc_shape_fields(nodes))

    def same_footprint(owner):
        return model_equal or (model_agrees is not None and model_agrees(owner))

    def same_inactive_geometry(first, last):
        a, *old = first
        b, *new = last
        return (a.values[0] == b.values[0] == 0 and _asc_footprint_header(a) and _asc_footprint_header(b)
                and _same_asc_geometric_drawing(a, b, _asc_shape_fields(old), _asc_shape_fields(new), rules))

    def register_tables(first, last, a, b, *, flattened=False, implicit_position=True, omitted=(),
                        omission_rule=DRAWING_SLOT_RULE, reserved=(), vacancies=(), vacancy_rule=DORMANT_PAD_VACANCY_RULE,
                        positions_verified=True, omitted_fields=(frozenset(), frozenset())):
        order_rule = omission_rule if omitted else vacancy_rule if vacancies else None
        for index, (table, slots) in enumerate(((first, a), (last, b))):
            table_path = table.path
            addresses = source_paths[index].tables[table_path] = _AscPathTable(
                table_path, flattened=flattened, implicit_position=implicit_position)
            tables[index][table_path] = _AscTableRows(
                table, sorted(slots, key=lambda slot: slot.path), flattened, implicit_position)
            for slot in slots:
                head, *fields = slot.nodes
                addresses.register(slot.path, head, suffixes, header=True)
                if flattened:
                    for path, field in _asc_drawing_field_addresses(fields, slot.path):
                        addresses.register(path, field, suffixes)
                slot_rule = (omission_rule if slot.path in omitted else vacancy_rule if slot.path in vacancies else
                             RESERVED_PAD_CONTENT_RULE if slot.path in reserved else None)
                if implicit_position:
                    position = slot.path+'/@slot'
                    position_rule = order_rule if order_rule and positions_verified else slot_rule
                    if position_rule is not None:
                        slot_rules[position] = position_rule
                if slot_rule is not None:
                    subtree_rules[slot.path] = slot_rule
        if omitted or vacancies or any(omitted_fields):
            ignored = set(omitted).union(vacancies)
            slots = [[(slot.path, tuple(node.kind for node in slot.nodes if node.path not in padding)) for slot in side
                      if slot.path not in ignored] for side, padding in zip((a, b), omitted_fields, strict=True)]
            if slots[0] == slots[1]:
                slot_rules.setdefault(first.path+'/@content', order_rule or _ASC_BLANK_FOOTPRINT_TEXT_RULE)

    for first, last, a, b, omitted, links, verified, omission_rule in drawing_slot_projections(
            before, after, scope, family, model_equal=model_equal, model_agrees=model_agrees, empty_boundary=boundary,
            inactive_style=inactive_style, same_inactive_geometry=same_inactive_geometry):
        omitted_fields = (set(), set())
        shifted_references.extend((old, new, DRAWING_SLOT_RULE) for old, new in links)
        if current_dialect:
            active = ([slot for slot in side if slot.active] for side in (a, b))
            for left, right in zip(*active):
                old_head, *old_fields = left.nodes
                new_head, *new_fields = right.nodes
                old, new = map(_asc_shape_fields, (old_fields, new_fields))
                empty_line = None
                matched_headers = _asc_footprint_header(old_head) and _asc_footprint_header(new_head)
                if matched_headers:
                    empty_line = _asc_blank_footprint_text_line(old_head, new_head, old, new, legacy_points, rules)
                if empty_line is not None:
                    rule = _ASC_BLANK_FOOTPRINT_TEXT_RULE
                    omitted_fields[0 if 'TextLines' in old else 1].add(empty_line.path)
                    subtree_rules[left.path+'/TextLines[1]'] = rule
                    if [field.kind for field in old_fields if field is not empty_line] == [
                            field.kind for field in new_fields if field is not empty_line]:
                        slot_rules[left.path+'/@fields'] = rule
                shifted_references.extend(_asc_footprint_drawing_fields(
                    old_head, new_head, old, new, legacy_points, rules, blank_line=empty_line is not None))
                if verified and matched_headers:
                    if projection := _asc_vector_text_height(old_head, new_head, old, new, first.parent, last.parent,
                                                             rules, blank_line=empty_line is not None):
                        shifted_references.append(projection)
            inactive = {slot.path: slot.nodes for slot in b if not slot.active and slot.nodes[0].values[0] == 0}
            for slot in a:
                if slot.nodes[0].values[0] != 0 or slot.path not in inactive:
                    continue
                old_head, *old_fields = slot.nodes
                new_head, *new_fields = inactive[slot.path]
                old, new = map(_asc_shape_fields, (old_fields, new_fields))
                shifted_references.extend(_asc_footprint_drawing_fields(
                    old_head, new_head, old, new, legacy_points, rules))
            if a and b:
                point_tags = {legacy_points, 'Points_New'}
                padding = (set(), set())
                for left, right in ((a[0], b[0]), (a[-1], b[-1])):
                    if left.path != right.path:
                        continue
                    old_head, *old_fields = left.nodes
                    new_head, *new_fields = right.nodes
                    old, new = map(_asc_shape_fields, (old_fields, new_fields))
                    unselected = not (
                        drawing_boundary_selected(first.parent, left.position)
                        or drawing_boundary_selected(last.parent, right.position))
                    if not (_asc_footprint_header(old_head) and _asc_footprint_header(new_head)
                            and _asc_empty_shape_boundary(old_head, old, point_tags, unselected=unselected)
                            and _asc_empty_shape_boundary(new_head, new, point_tags, unselected=unselected)):
                        continue
                    pairs = _asc_boundary_shape_fields(old_head, new_head, old, new)
                    shifted_references.extend((x, y, _ASC_EMPTY_SHAPE_BOUNDARY_RULE) for x, y in pairs)
                    if verified:
                        missing = {tag for tag in point_tags if len(old.get(tag, ())) + len(new.get(tag, ())) == 1}
                        for tag in missing:
                            block, = old.get(tag, ()) or new[tag]
                            padding[0 if tag in old else 1].add(block.path)
                            subtree_rules[left.path+f'/{tag}[1]'] = _ASC_EMPTY_SHAPE_BOUNDARY_RULE
                        if missing and [f.kind for f in old_fields if f.kind not in missing] == [
                            f.kind for f in new_fields if f.kind not in missing
                        ]:
                            slot_rules[left.path+'/@fields'] = _ASC_EMPTY_SHAPE_BOUNDARY_RULE
                if any(padding) and _asc_order_without(first, padding[0]) == _asc_order_without(last, padding[1]):
                    slot_rules[first.path+'/@content'] = _ASC_EMPTY_SHAPE_BOUNDARY_RULE
                # The table can lose both inactive slots and verified boundary fields.
                for fields, cleared in zip(omitted_fields, padding, strict=True):
                    fields.update(cleared)
        register_tables(first, last, a, b, flattened=True, omitted=omitted, omission_rule=omission_rule,
                        positions_verified=verified, omitted_fields=omitted_fields)
    for first, last, a, b, omitted in dimension_slot_projections(
            before, after, scope, omitted_asc_slots=omitted_asc_slots):
        layout = (omitted_asc_slots or {}).get(first.path)
        reference_omission = layout is not None and layout.compacted_first
        if omitted and not reference_omission and (model_agrees is None or not model_agrees(first.parent.path)):
            omitted = set()
        rule = RETAINED_DISABLED_MEMBER_RULE if reference_omission else OMITTED_DIMENSION_RULE
        register_tables(first, last, a, b, omitted=omitted, omission_rule=rule)
        peers = {slot.path: slot.nodes[0] for slot in b}
        for slot in a:
            if (peer := peers.get(slot.path)) is not None:
                shifted_references.extend((old, new, DETACHED_DIMENSION_RULE)
                                          for old, new in detached_dimension_selectors(slot.nodes[0], peer))
    if current_dialect:
        for first, last, a, b, boundaries, disabled, vacancies, groups, links, moved in hole_boundary_projections(
                before, after, scope, model_equal=model_equal, model_agrees=model_agrees,
                coordinate_agrees=partial(accepted_asc_coordinate, rules),
                omitted_asc_slots=omitted_asc_slots):
            rule = RETAINED_DISABLED_MEMBER_RULE if disabled else EMPTY_HOLE_BOUNDARY_RULE
            register_tables(first, last, a, b, implicit_position=moved, omitted=boundaries | disabled,
                            omission_rule=rule, vacancies=vacancies,
                            vacancy_rule=DORMANT_HOLE_VACANCY_RULE)
            subtree_rules.update((path, EMPTY_HOLE_BOUNDARY_RULE) for path in boundaries)
            shifted_references.extend((old, new, EMPTY_HOLE_BOUNDARY_RULE) for old, new in groups)
            shifted_references.extend((old, new, HOLE_SLOT_RULE) for old, new in links)
        for first, last, a, b, omitted, reserved, links, defaults, vacancies, omission_rule, verified in pad_slot_projections(
                before, after, scope, family, model_equal=model_equal, model_agrees=model_agrees, unattached=unattached,
                omitted_asc_slots=omitted_asc_slots):
            register_tables(first, last, a, b, implicit_position=False, omitted=omitted,
                            omission_rule=omission_rule, reserved=reserved, vacancies=vacancies)
            shifted_references.extend((old, new, PAD_SLOT_RULE) for old, new in links)
            shifted_references.extend((old, new, BOUNDARY_PAD_DEFAULTS_RULE) for old, new in defaults)
            if verified:
                saved_pads = {slot.path: slot.nodes[0] for slot in b if slot.active}
                for slot in a:
                    if not slot.active or (new := saved_pads.get(slot.path)) is None:
                        continue
                    old, = slot.nodes
                    if old.values[1:] == new.values[1:]:
                        contour = _asc_rounded_pad_compatibility_grid(old, new, legacy_points)
                        contour.update(_asc_rotated_oval_compatibility(old, new, legacy_points, same_footprint))
                        shifted_references.extend((path, new.path+path.removeprefix(old.path), rule)
                                                  for path, rule in contour.items())
            if family == 'component' and (links or reserved) and a and b:
                for old, new in ((a[0], b[0]), (a[-1], b[-1])):
                    pairs = _asc_boundary_pad_compatibility(old.nodes[0], new.nodes[0], old.position, new.position)
                    shifted_references.extend((x, y, _ASC_BOUNDARY_PAD_RULE) for x, y in pairs)
        if family == 'component':
            for first, last, a, b, members, changed, omitted, binary_omitted in symbol_slot_projections(
                    before, after, model_equal=model_equal, model_agrees=model_agrees, omitted_asc_slots=omitted_asc_slots):
                omission_rule = OMITTED_SYMBOL_MEMBER_RULE if binary_omitted else EMPTY_SYMBOL_DRAWING_RULE
                layout = (omitted_asc_slots or {}).get(asc_component_model_path(first.path))
                if binary_omitted and layout.compacted_first:
                    omission_rule = RETAINED_DISABLED_MEMBER_RULE
                register_tables(first, last, a, b, implicit_position=False, omitted=omitted | binary_omitted,
                                omission_rule=omission_rule)
                subtree_rules.update((path, EMPTY_SYMBOL_DRAWING_RULE) for path in omitted)
                if members is not None:
                    (old, old_rows), (new, new_rows) = members
                    register_tables(old, new, old_rows, new_rows, implicit_position=False)
                    subtree_rules.update((table.path, SYMBOL_SLOT_RULE) for table in (old, new))
                    slot_rules.update((path, SYMBOL_SLOT_RULE) for path in changed)
                    if first.kind == 'Shapes':
                        active = ([slot for slot in side if slot.active] for side in (a, b))
                        for old, new in zip(*active, strict=True):
                            slot_rules.update(_asc_symbol_drawing_compatibility(old.nodes[0], new.nodes[0], old.path))
    # A prior syntax rule maps to a grouped fact only when both of its
    # lexical addresses still refer to the same field.
    suffixes.clear()
    accepted = {}
    first_paths, last_paths = source_paths
    for field, rule in rules.items():
        old, new = field if isinstance(field, tuple) else (field, field)
        path = first_paths.project(old)
        if path == last_paths.project(new):
            accepted[path] = rule
    for old, new, rule in shifted_references:
        path = first_paths.project(old)
        if path == last_paths.project(new):
            slot_rules[path] = rule
    for addresses in source_paths:
        for table in addresses.tables.values():
            table.lexical.clear()
    return (*tables, source_paths, _AscComparisonRules(accepted, slot_rules, subtree_rules))


def _asc_footprint_drawings(before, after, scope, family, coordinate_rules, model_agrees):
    """Keep inactive drawing fields separate from the authored drawing geometry."""
    accepted = {}
    scope += '/Shapes'
    legacy_points = 'Point' if family == 'component' else 'Points'
    point_tags = {'Points_New', legacy_points}
    saved = {node.path: node for node in after.select(scope)}
    for table in before.select(scope):
        destination = saved.get(table.path)
        if destination is None or destination.parent.values != table.parent.values:
            continue
        a, b = _asc_flat_shapes(table), _asc_flat_shapes(destination)
        if len(a) != len(b):
            continue
        footprint_agrees = model_agrees(table.parent.path) if family == 'pattern' else None
        text_rows = tuple({row.path for row in owner.children('TextLines')} for owner in (table, destination))
        point_rows = tuple({row.path for row in owner.children() if row.kind in point_tags}
                           for owner in (table, destination))
        dormant = None
        padding = {}
        for i, ((first, old), (last, new)) in enumerate(zip(a, b)):
            if not _asc_footprint_header(first) or not _asc_footprint_header(last):
                continue
            boundary = i in (0, len(a)-1)
            unselected = boundary and not any(drawing_boundary_selected(parent, i)
                                               for parent in (table.parent, destination.parent))
            closing = i > 0 and i == len(a)-1 and unselected
            empty = (boundary and _asc_empty_shape_boundary(first, old, point_tags, unselected=unselected)
                     and _asc_empty_shape_boundary(last, new, point_tags, unselected=unselected))
            if closing and not empty and family == 'pattern':
                empty = all(_asc_empty_shape_boundary(head, fields, point_tags, unselected=True)
                            or _asc_styled_closing_shape(head, fields) for head, fields in ((first, old), (last, new)))
            if (family == 'pattern' and 0 < i < len(a)-1 and first.values[0] == last.values[0] == 0
                    and not (old.keys() | new.keys()) & point_tags
                    and _asc_empty_shape_boundary(first, old, point_tags)
                    and _asc_empty_shape_boundary(last, new, point_tags)
                    and old['Group'][0].values == new['Group'][0].values == (-1,)):
                if dormant is None:
                    dormant = matched_dormant_drawing_positions(table, destination) if footprint_agrees else set()
                if i in dormant:
                    accepted.update((x, 'standalone-asc-dormant-drawing-style')
                                    for x, y in _asc_boundary_shape_fields(first, last, old, new) if x == y)
            if empty:
                accepted.update((a, _ASC_EMPTY_SHAPE_BOUNDARY_RULE)
                                for a, b in _asc_boundary_shape_fields(first, last, old, new) if a == b)
                padding.update(_asc_shape_boundary_points(old, new, point_tags, point_rows))
                continue
            empty_line = _asc_blank_footprint_text_line(first, last, old, new, legacy_points, coordinate_rules)
            if empty_line is not None and empty_line.path not in text_rows[1 if 'TextLines' in old else 0]:
                padding.update(_asc_padding_facts(empty_line, _ASC_BLANK_FOOTPRINT_TEXT_RULE))
            accepted.update((a, rule) for a, b, rule in _asc_footprint_drawing_fields(
                first, last, old, new, legacy_points, coordinate_rules, blank_line=empty_line is not None) if a == b)
            if projection := _asc_vector_text_height(first, last, old, new, table.parent, destination.parent,
                                                     coordinate_rules, blank_line=empty_line is not None):
                if footprint_agrees is None:
                    footprint_agrees = model_agrees(table.parent.path)
                old_path, new_path, rule = projection
                if footprint_agrees and old_path == new_path:
                    accepted[old_path] = rule
            if ('TextLines' in old or 'TextLines' in new) and first.values[9] == last.values[9] == '' and (
                    _same_asc_geometric_drawing(first, last, old, new, coordinate_rules)):
                padding.update(_asc_empty_geometric_line(first, last, old, new, other_paths=text_rows))
        accepted.update(padding)
        if padding and _asc_order_without(table, padding) == _asc_order_without(destination, padding):
            rules = set(padding.values())
            if len(rules) == 1:
                accepted[table.path+'/@content'] = rules.pop()
    return accepted


def _asc_empty_pad_contour(first, last, legacy):
    if not all(len(rows := owner.children(legacy)) == 1 and not rows[0].items for owner in (first, last)):
        return {}
    old, new = (owner.children('PadPoints_New') for owner in (first, last))
    if len(old) + len(new) != 1:
        return {}
    block, = old or new
    if block.items:
        return {}
    accepted = _asc_padding_facts(block, _ASC_EMPTY_CONTOUR_RULE)
    if _asc_order_without(first, accepted) == _asc_order_without(last, accepted):
        accepted[first.path+'/@content'] = _ASC_EMPTY_CONTOUR_RULE
    return accepted


def _asc_pad_outline(owner, name):
    rows = owner.children(name)
    if len(rows) != 1:
        return None
    points = rows[0].children()
    if len(points) != len(rows[0].items) or any(
            point.kind != 'pt' or len(point.arguments) != 2 or len(point.items) != 2
            or any(arg.kind != 'number' or arg.unit for arg in point.arguments) for point in points):
        return None
    return points


def _asc_rounded_pad_outlines(first, last, legacy):
    current = [_asc_pad_outline(pad, 'PadPoints_New') for pad in (first, last)]
    if None in current or [row.values for row in current[0]] != [row.values for row in current[1]]:
        return None
    point_lists = tuple(_asc_pad_outline(pad, legacy) for pad in (first, last))
    if all(points is not None and len(points) == 28 for points in point_lists):
        return point_lists
    return None


def _asc_default_pad_contour_ties(first, last, model_agrees):
    fields = ('PadShape', 'PadShape_New', 'PadAngle', 'PadWidth_New', 'PadHeight_New', 'PadCorner')
    owners = [_asc_shape_fields(owner.children()) for owner in (first, last)]
    settings = [[_asc_scalar_field(owner, field) for field in fields] for owner in owners]
    if any(row is None or row.arguments[0].kind != 'number' or row.arguments[0].unit
           for side in settings for row in side):
        return {}
    old_settings, new_settings = ([row.values[0] for row in side] for side in settings)
    if old_settings != new_settings or old_settings[:3] != [3, 2, 0]:
        return {}
    width, height, corner = (Fraction(value) for value in old_settings[3:])
    if min(width, height) <= 0 or not 0 < corner <= 50:
        return {}
    outlines = _asc_rounded_pad_outlines(first, last, 'PadPoints')
    if outlines is None or first.parent.values != last.parent.values or not model_agrees(first.path):
        return {}

    # Tangencies and the half-radius coordinates at 30 and 60 degrees
    # follow from the saved dimensions and radius using rational arithmetic.
    x, y = width / 2, height / 2
    radius = min(width, height) * corner / 100
    u, v = x - radius, y - radius
    # A capsule keeps both ends of a straight segment even when it has zero length.
    duplicates = (() if u else ((0, 1), (14, 15))) + (() if v else ((7, 8), (21, 22)))
    if any(len({point.values for point in rows}) != len(rows) - len(duplicates)
           or any(rows[a].values != rows[b].values for a, b in duplicates) for rows in outlines):
        return {}
    half_x, half_y = u + radius / 2, v + radius / 2
    positions = {0: (-u, -y), 1: (u, -y), 3: (half_x, None), 5: (None, -half_y),
                 7: (x, -v), 8: (x, v), 10: (None, half_y), 12: (half_x, None),
                 14: (u, y), 15: (-u, y), 17: (-half_x, None), 19: (None, half_y),
                 21: (-x, v), 22: (-x, -v), 24: (None, -half_y), 26: (-half_x, None)}
    tick = Fraction(1, 10_000)
    accepted = {}
    for index, (old, new) in enumerate(zip(*outlines, strict=True)):
        measured = positions.get(index, (None, None))
        for axis, (a, b, expected) in enumerate(zip(old.values, new.values, measured, strict=True)):
            if expected is None:
                if a != b:
                    return {}
                continue
            a, b = Fraction(a), Fraction(b)
            if max(abs(a - expected), abs(b - expected)) > tick / 2:
                return {}
            if a != b:
                if abs(a - b) != tick or a % tick or a + b != 2 * expected:
                    return {}
                accepted[old.path+f'/@{axis}'] = _ASC_DEFAULT_PAD_TIE_RULE
    return accepted


def _asc_rounded_pad_compatibility_grid(first, last, legacy):
    # The explicit current contour stays authoritative, including when empty.
    # The regenerated older polygon can round one tick apart.
    point_lists = _asc_rounded_pad_outlines(first, last, legacy)
    if point_lists is None:
        return {}
    fields = ('PadShape', 'PadShape_New', 'PadWidth_New', 'PadHeight_New', 'PadAngle', 'PadCorner', 'Inverted',
              'PadShape_X', 'PadShape_Y')
    settings = [tuple(pad.scalar(field) for field in fields) for pad in (first, last)]
    if (settings[0] != settings[1] or settings[0][:2] != (3, 2)
            or any(not isinstance(value, (Decimal, int)) or value <= 0 for value in (
                settings[0][2], settings[0][3], settings[0][5]))):
        return {}
    tick = Decimal('0.0001')
    accepted = {}
    for old, new in zip(*point_lists, strict=True):
        for i, (a, b) in enumerate(zip(old.arguments, new.arguments, strict=True)):
            if a.value != b.value:
                if abs(a.value-b.value) != tick or a.value % tick:
                    return {}
                accepted[old.path+f'/@{i}'] = _ASC_ROUNDED_PAD_CONTOUR_RULE
    # The extent and both endpoints are printed independently. Their span
    # bounds the extent to one tick on the same four-place grid.
    for axis, field in enumerate(('PadWidth', 'PadHeight')):
        a, b = (pad.children(field) for pad in (first, last))
        if (len(a) != 1 or len(b) != 1 or any(len(row.arguments) != 1 or row.children()
                                             for row in (a[0], b[0]))):
            continue
        x, y = a[0].arguments[0], b[0].arguments[0]
        if x.kind != 'number' or y.kind != 'number' or x.unit or y.unit or abs(x.value-y.value) != tick:
            continue
        bounds = [tuple(bound(row.values[axis] for row in points) for bound in (min, max)) for points in point_lists]
        (_, edge), (_, current_edge) = bounds
        same_edge = edge > 0 and edge == current_edge and not edge % tick and 2*edge in (x.value, y.value)
        residuals = [width-(high-low) for width, (low, high) in zip((x.value, y.value), bounds, strict=True)]
        measured_span = (bounds[0] != bounds[1]
                         and all(low < 0 < high and not low % tick and not high % tick
                                 and abs(low+high) <= tick for low, high in bounds)
                         and 0 in residuals and all(abs(residual) <= tick for residual in residuals))
        if same_edge or measured_span:
            accepted[a[0].path+'/@0'] = 'standalone-asc-rounded-pad-compatibility-size'
    return accepted


def _asc_oval_compatibility_projection(width, height, angle, inverted):
    # The legacy outline samples each cap at eight angles in pad coordinates.
    radius = min(width, height) / 2
    offset = abs(width - height) / 2
    horizontal = width > height
    start = math.pi / 2 if horizontal else math.pi
    angle = math.remainder(angle, math.tau) - (math.pi / 2 if inverted else 0.)
    cosine, sine = math.cos(angle), math.sin(angle)
    points = []
    for cap, direction in enumerate((1, -1)):
        for sample in range(8):
            bearing = start + (cap - sample / 7) * math.pi
            x = radius * math.cos(bearing) + (direction * offset if horizontal else 0.)
            y = radius * math.sin(bearing) + (0. if horizontal else direction * offset)
            points.append((x * cosine + y * sine, y * cosine - x * sine))
    extents = tuple(Decimal(str(_wire_grid(2 * max(point[axis] for point in points)))) for axis in (0, 1))
    vertices = [tuple(Decimal(str(_wire_grid(value))) for value in point) for point in points]
    return vertices, extents


def _asc_rotated_oval_compatibility(first, last, legacy, model_agrees):
    if len(first.values) != 5 or first.scalar('PadShape_New') != 1:
        return {}
    if any(len(pad.values) != 5 or type(pad.values[0]) is not int or pad.values[0] <= 0
           or pad.scalar('Number_New') != pad.values[0] for pad in (first, last)):
        return {}
    names = ('PadShape', 'PadShape_New', 'PadAngle', 'PadWidth_New', 'PadHeight_New', 'Inverted')
    fields = tuple(_asc_shape_fields(pad.children()) for pad in (first, last))
    settings = [[_asc_scalar_field(side, name) for name in names] for side in fields]
    if any(row is None or row.arguments[0].unit for side in settings for row in side):
        return {}
    earlier, saved = (tuple(row.values[0] for row in side) for side in settings)
    if earlier != saved or earlier[:2] != (3, 1) or earlier[-1] not in ('Y', 'N'):
        return {}
    angle, width, height = earlier[2:5]
    if not all(isinstance(value, (Decimal, int)) and abs(value) <= _BINARY_COORDINATE_LIMIT
               for value in (angle, width, height)):
        return {}
    if not min(width, height) > 0 or width == height:
        return {}
    current = tuple(_asc_pad_outline(pad, 'PadPoints_New') for pad in (first, last))
    if any(points is None or points for points in current):
        return {}
    outlines = [_asc_pad_outline(pad, legacy) for pad in (first, last)]
    if any(points is None or len(points) != 16 for points in outlines):
        return {}
    widths = [tuple(_asc_scalar_field(side, name) for name in ('PadWidth', 'PadHeight')) for side in fields]
    if any(row is None or row.arguments[0].kind != 'number' or row.arguments[0].unit for side in widths for row in side):
        return {}
    rows = (tuple(zip(*outlines, strict=True)), tuple(zip(*widths, strict=True)))
    if (all(old.values == new.values for pairs in rows for old, new in pairs)
            or not model_agrees(first.parent.parent.path)):
        return {}
    full_angle = _binary_degree_angle(float(angle))
    if full_angle == float(angle) or Decimal(str(_wire_grid(full_angle))) != angle:
        return {}
    for nominal, vertices, dimensions in zip((full_angle, float(angle)), outlines, widths, strict=True):
        positions, extents = _asc_oval_compatibility_projection(float(width), float(height), nominal, earlier[-1] == 'Y')
        if [row.values for row in vertices] != positions or tuple(row.values[0] for row in dimensions) != extents:
            return {}
    return {f'{old.path}/@{axis}': _ASC_ROTATED_OVAL_RULE for pairs in rows for old, new in pairs
            for axis, (a, b) in enumerate(zip(old.values, new.values, strict=True)) if a != b}


def _asc_boundary_pad_compatibility(first, last, old_position, new_position):
    if first.values != (old_position, '', '', 0, 0) or last.values != (new_position, '', '', 0, 0):
        return
    old, new = (_asc_shape_fields(row.children()) for row in (first, last))
    for fields in (old, new):
        for name, values in {'Number_New': (-1, 0), 'Group': (-1,), 'PadTerminalCount': (0,)}.items():
            field = _asc_scalar_field(fields, name)
            if field is None or field.values[0] not in values or field.arguments[0].unit:
                return
        points = fields.get('Point', ())
        if len(points) != 1 or points[0].items or any(row.items for row in fields.get('PadPoints_New', ())):
            return
    for name, values in (*_ASC_BOUNDARY_PAD_VALUES.items(), ('Inverted', ('N', 'Y'))):
        a, b = (_asc_scalar_field(fields, name) for fields in (old, new))
        if (a is not None and b is not None and a.values[0] in values
                and b.values[0] in values and not (a.arguments[0].unit or b.arguments[0].unit)
                and _asc_value_changed(a.arguments[0], b.arguments[0])):
            yield a.path+'/@0', b.path+'/@0'
    yield from _asc_shape_scalar_pairs(old, new, ('PadAngle',))


def _standalone_asc_header_matches(before, after, family):
    header = ('DipTrace-ComLibrary', 24) if family == 'pattern' else ('DipTrace-ElementLibrary', 31)
    identifiers = (document.root.children('Source') for document in (before, after))
    return all(len(rows) == 1 and rows[0].values == header for rows in identifiers)


def unattached_component_footprints(before, after):
    scope = '/Library/Components/Component'
    absent = [{entry.path: (entry['Name'], entry['RefDes']) for entry in document.select(scope)
               if not entry.select('Pattern')} for document in (before, after)]
    return {path+'/Pattern[1]' for path, identity in absent[0].items() if absent[1].get(path) == identity}


def _standalone_asc_unattached_defaults(before, after, owners):
    """Verify named placeholder values when neither model has the footprint."""
    accepted = {}
    rule = 'component-asc-unattached-footprint-defaults'

    def scalar_pair(old, new, name, kind='number'):
        a, b = (pattern.children(name) for pattern in (old, new))
        if len(a) == len(b) == 1 and all(len(row.arguments) == 1 and not row.children() for row in (a[0], b[0])):
            fields = a[0], b[0]
            if all(row.arguments[0].kind == kind and not row.arguments[0].unit for row in fields):
                return fields
        return ()

    def accept_defaults(old, new, fields, variants):
        pairs = tuple(scalar_pair(old, new, field, kind) for field, kind in fields)
        if all(pairs) and {tuple(row.values[0] for row in side) for side in zip(*pairs, strict=True)} == variants:
            accepted.update((pair[0].path+'/@0', rule) for pair in pairs)

    for path in sorted(owners):
        try:
            old, new = (document.one(path) for document in (before, after))
        except LookupError:
            continue
        if old.values != ('',) or new.values != ('',):
            continue
        width, height = (scalar_pair(old, new, field) for field in ('Width', 'Height'))
        for rows in (width, height):
            if rows and {row.values[0] for row in rows} == {0, Decimal('.0001')}:
                accepted[rows[0].path+'/@0'] = rule
        if width and height and all(x.values == y.values for x, y in zip(width, height, strict=True)):
            extents = {row.values[0] for row in width}
            if extents in ({-19995, 0}, {-19995, Decimal('.0001')}):
                accepted.update((rows[0].path+'/@0', rule) for rows in (width, height))
            if extents <= {-19995, 0, Decimal('.0001')}:
                # The two observed vacant presets write the pad dimensions and
                # inactive origin setup together. Check the complete tuples.
                pad_fields = ('PadWidth', 'PadHeight', 'PadWidth_New', 'PadHeight_New', 'PadHole', 'PadHoleH')
                accept_defaults(old, new, ((name, 'number') for name in pad_fields), {(-1,)*6, (0,)*6})
                accept_defaults(old, new, (('Origin_Cross', 'string'), ('Origin_Circle', 'string'),
                                           ('Origin_Common', 'number')), {('N', 'N', 0), ('Y', 'Y', 1)})
        categories = [pattern.children('CategoryTypes') for pattern in (old, new)]
        if (all(pattern.scalar('CategoryName') == '' for pattern in (old, new))
                and all(len(rows) == 1 and rows[0].values == (0,) and not rows[0].children() for rows in categories)):
            for field in ('CategoryIndex', 'Mounting'):
                rows = scalar_pair(old, new, field)
                if rows and {row.values[0] for row in rows} == {-1, 0}:
                    accepted[rows[0].path+'/@0'] = rule

        models = [pattern.children('Model3D') for pattern in (old, new)]
        if any(len(side) != 1 for side in models):
            continue
        a, b = (side[0] for side in models)
        if any(row.values != ('',) for model in (a, b) for name in ('Model3DFile', 'Model3DFile_Variable')
               for row in model.children(name)):
            continue
        rows = [model.children('pt') for model in (a, b)]
        if any(len(items) != 1 or len(items[0].arguments) != 18 or items[0].children() for items in rows):
            continue
        x, y = (items[0] for items in rows)

        def exact(indexes, values):
            return (all(row.arguments[i].kind == 'number' and not row.arguments[i].unit for row in (x, y) for i in indexes)
                    and {tuple(row.values[i] for i in indexes) for row in (x, y)} == values)

        if exact((11,), {(-1,), (0,)}):
            accepted[x.path+'/@11'] = rule
        if exact((6, 7, 8), {(0, 0, 0), (1, 1, 1)}):
            accepted.update((x.path+f'/@{i}', rule) for i in (6, 7, 8))
            if exact((6, 7, 8, 15), {(0, 0, 0, 0), (1, 1, 1, 0x4B4B4B)}):
                accepted[x.path+'/@15'] = rule
    return accepted


def _asc_empty_extent_fields(footprint):
    fields = {field for field in ('Width', 'Height') if footprint.get(field) == 0.0001}
    if fields and (lib.pattern_bounds(footprint) is not None
                   or _diptrace_native._standalone_asc_footprint_bounds(footprint) is not None):
        return set()
    return fields


def _standalone_asc_empty_extent_defaults(before, after, *, saved_model, model_agrees,
                                          source_model=None, source_extents=None):
    """Verify the minimum printed extent of a retained footprint without geometry."""
    scope = '/Library/Components/Component/Pattern'
    saved = {owner.path: owner for owner in after.select(scope)}
    minimum = Fraction(1, 10_000)
    rules = {}
    for previous in before.select(scope):
        path = previous.path
        current = saved.get(path)
        if current is None or previous.values != current.values:
            continue
        if source_extents is not None and path not in source_extents:
            continue
        candidates = {}
        for field in ('Width', 'Height'):
            try:
                old, _ = _asc_named_number(previous, field)
                new, address = _asc_named_number(current, field)
            except (LookupError, TypeError, ValueError):
                continue
            if {old, new} == {0, minimum}:
                candidates[field] = address
        if not candidates or not model_agrees(path):
            continue
        current_footprints = saved_model.select(path)
        if len(current_footprints) != 1:
            continue
        if source_extents is None:
            original_footprints = source_model.select(path)
            if len(original_footprints) != 1:
                continue
            earlier = _asc_empty_extent_fields(original_footprints[0])
        else:
            earlier = source_extents[path]
        measured = earlier & _asc_empty_extent_fields(current_footprints[0])
        rules.update((candidates[field], 'component-asc-empty-extent-defaults') for field in candidates.keys() & measured)
    return rules


def standalone_asc_compatibility(before, after, family, coordinate_rules, model_agrees):
    if not _standalone_asc_header_matches(before, after, family):
        return {}
    component = family == 'component'
    scope = '/Library/Components/Component/Pattern' if component else '/Library/Patterns/Pattern'
    accepted = {}
    if component:
        accepted.update(component_asc_relative_symbol_frame(before, after))
        combined = coordinate_rules | accepted if accepted else coordinate_rules
        accepted.update(_asc_symbol_compatibility(before, after, combined))
    accepted.update(_asc_footprint_drawings(before, after, scope, family, coordinate_rules, model_agrees))
    saved = {row.path: row for row in after.select(scope)}
    for first in before.select(scope):
        last = saved.get(first.path)
        if last is None or first.values != last.values:
            continue
        accepted.update(_asc_empty_pad_contour(first, last, 'PadPoints'))
        accepted.update(_asc_default_pad_contour_ties(first, last, model_agrees))
        old_dimensions, new_dimensions = (pattern.select('Dimensions/Dimension') for pattern in (first, last))
        if len(old_dimensions) == len(new_dimensions):
            for old, new in zip(old_dimensions, new_dimensions, strict=True):
                accepted.update((a, DETACHED_DIMENSION_RULE) for a, b in detached_dimension_selectors(old, new) if a == b)
        a, b = (pattern.select('Pads/Pad') for pattern in (first, last))
        if len(a) != len(b):
            continue
        for i, (old, new) in enumerate(zip(a, b)):
            if old.values != new.values:
                continue
            legacy = 'Point' if component else 'Points'
            accepted.update(_asc_empty_pad_contour(old, new, legacy))
            accepted.update(_asc_rounded_pad_compatibility_grid(old, new, legacy))
            accepted.update(_asc_rotated_oval_compatibility(old, new, legacy, model_agrees))
            if component and len(a) >= 2 and i in (0, len(a)-1):
                accepted.update((x, _ASC_BOUNDARY_PAD_RULE) for x, y in _asc_boundary_pad_compatibility(old, new, i, i)
                                if x == y)
    return accepted


def pcb_asc_serialized_supplier_defaults(before, after, *, cached=True, placements=()):
    """Verify blank supplier fields explicitly initialized by the ASC writer."""
    scope = '/Board/CacheLib/cl_Components/cl_Component/cl_Part'
    original = {node.path: node for node in before.select(scope)} if cached else {}
    accepted = {}
    rule = PCB_ASC_CACHE_SUPPLIER_DEFAULTS

    def content(node, omitted=()):
        order = next(fact[2] for _, fact in _node_facts(node, node.path, None) if fact[0] == 'order')
        return tuple(item for item in order if not (item[0] == 'element' and item[1] in omitted))

    for new in after.select(scope) if cached else ():
        old = original.get(new.path)
        if old is None or len(old.values) != 2 or old.values != new.values:
            continue
        old_block, new_block = old.children('Suppliers'), new.children('Suppliers')
        if len(new_block) != 1 or len(old_block) > 1:
            continue
        supplier, = new_block
        fields = supplier.children()
        if supplier.arguments or tuple(field.kind for field in fields) != PCB_ASC_CACHE_SUPPLIER_FIELDS:
            continue
        old_fields = {field.kind for field in old_block[0].children()} if old_block else set()
        blanks = {field.kind for field in fields
                  if field.kind not in old_fields and field.values == ('',) and not field.children()}
        for field in fields:
            if field.kind in blanks:
                accepted.update(dict.fromkeys((path for path, _ in _node_facts(field, field.path, None)), rule))
        if old_block and blanks and content(old_block[0]) == content(supplier, blanks):
            accepted[supplier.path+'/@content'] = rule
        if not old_block and len(blanks) == len(fields):
            accepted[supplier.path] = accepted[supplier.path+'/@content'] = rule
            if content(old) == content(new, ('Suppliers',)):
                accepted[new.path+'/@content'] = rule
    if placements:
        scope = '/Board/Components/Component'
        original = {row.path: row for row in before.select(scope) if row.path in placements}
        rule = PCB_ASC_PLACED_SUPPLIER_DEFAULTS
        for new in after.select(scope):
            old = original.get(new.path)
            if old is None or old.values != new.values:
                continue
            earlier, saved = (_asc_scalar(row, 'Number') for row in (old, new))
            if earlier is None or saved is None or type(earlier.values[0]) is not int or earlier.values != saved.values:
                continue
            fields = pcb_asc_placed_supplier_fields(new)
            old_sections = old.children('Suppliers')
            if tuple(fields) != PCB_ASC_PLACED_SUPPLIER_FIELDS or len(old_sections) > 1:
                continue
            supplier = fields['MainSupplier'].parent
            made = {name for name, field in fields.items()
                    if (not old_sections or not old_sections[0].children(name))
                    and field.values == (('N',) if name == 'MainSupplier' else ('',))}
            if old_sections:
                for name in made:
                    field = fields[name]
                    accepted.update(dict.fromkeys((path for path, _ in _source_rows(field, field.path)), rule))
                if made and content(old_sections[0]) == content(supplier, made):
                    accepted[supplier.path+'/@content'] = rule
            elif made == fields.keys():
                accepted.update(dict.fromkeys((path for path, _ in _source_rows(supplier, supplier.path)), rule))
                if content(old) == content(new, ('Suppliers',)):
                    accepted[new.path+'/@content'] = rule
    return accepted


def pcb_asc_serialized_board_drawing_compatibility(before, after):
    """Account for verified compatibility fields on matched board drawings."""
    def identity(shape):
        fields = {}
        for key in ('OldNumber', 'ShapeType', 'Type', 'Layer', 'Enabled', 'Group', 'NetNumber', 'Name'):
            nodes = shape.children(key)
            if not nodes:
                continue
            if len(nodes) != 1 or len(nodes[0].arguments) != 1 or nodes[0].children():
                return None
            fields[key] = nodes[0].values[0]
        return fields

    scope = '/Board/Shapes/Shape'
    original = {node.path: node for node in before.select(scope)}
    accepted = {}
    layer_selectors = _pcb_asc_schema_53(before, after) and before.root.scalar('Units') == after.root.scalar('Units')
    for new in after.select(scope):
        old = original.get(new.path)
        if old is None:
            continue
        if (layer_selectors and (path := pcb_asc_bottom_silk_layer_index(old, new)) is not None
                and _xml_contents(old, omit_elements=('Layer',)) == _xml_contents(new, omit_elements=('Layer',))):
            accepted[path] = PCB_ASC_INACTIVE_DRAWING_LAYER
        left, right = old.child('TextLines'), new.child('TextLines')
        if left is None or right is None or left.arguments or right.items:
            continue
        lines = left.children()
        if len(lines) != 1 or lines[0].kind != 'TextLine' or lines[0].values != ('',) or lines[0].children():
            continue
        fields = identity(old)
        if (fields is None or fields.get('ShapeType') not in PCB_GEOMETRIC_DRAWINGS
                or type(fields.get('OldNumber')) is not int or fields.get('Name') != '' or fields != identity(new)):
            continue
        blank, = lines
        accepted[left.path+'/@content'] = PCB_GEOMETRIC_EMPTY_LINE
        accepted.update(dict.fromkeys((path for path, _ in _node_facts(blank, blank.path, None)), PCB_GEOMETRIC_EMPTY_LINE))
    return accepted


def pcb_serialized_filled_drawing_strokes(before, after, *, format, checked=None):
    """Account for an inactive width on the same saved filled board drawing."""
    checked = checked or {}
    xml_format = format == 'dipxml'
    prefix = '/Source' if xml_format else ''
    scope = prefix+'/Board/Shapes/Shape'
    width = 'LineWidth' if xml_format else 'PenWidth'
    kind = 'Type' if xml_format else 'ShapeType'
    identity = 'Id' if xml_format else 'OldNumber'
    filled = PCB_FILLED_BOARD_DRAWINGS.values() if xml_format else PCB_FILLED_BOARD_DRAWINGS
    field = _xml_attribute if xml_format else _asc_scalar

    def scalar(row, key):
        value = field(row, key)
        return value.values[0] if value is not None else None

    old, new = (tree.select(scope) for tree in (before, after))
    if len(old) != len(new):
        return {}
    corner_rule = PCB_XML_BOARD_BOX_CORNERS if xml_format else PCB_ASC_BOARD_BOX_CORNERS
    reordered_boxes = {path.partition('/Points[1]/')[0] for path, rule in checked.items() if rule == corner_rule}
    verified_points = defaultdict(set)
    if xml_format:
        for path, rule in checked.items():
            if rule != PCB_XML_BOARD_DRAWING_PRECISION:
                continue
            owner, points, coordinate = path.partition('/Points[1]/Item[')
            if points and coordinate.endswith(('/X[1]/@0', '/Y[1]/@0')):
                verified_points[owner].add(path.removesuffix('/@0'))
    keys = None
    accepted = {}
    for a, b in zip(old, new, strict=True):
        shape = scalar(a, kind)
        if shape not in filled or scalar(b, kind) != shape:
            continue
        first, last = (row.children(width) for row in (a, b))
        if xml_format and len(first) + len(last) != 1:
            continue
        if not xml_format and (len(first) != 1 or len(last) != 1 or first[0].values == last[0].values):
            continue
        key = scalar(a, identity)
        if type(key) is not int or key < 0 or scalar(b, identity) != key or a.path != b.path:
            continue
        if keys is None:
            keys = [Counter(scalar(row, identity) for row in rows) for rows in (old, new)]
        if any(counts[key] != 1 for counts in keys):
            continue
        if xml_format:
            width_token = _xml_attribute(a if first else b, width)
            omit = ('Points',) if a.path in reordered_boxes else ()
            coordinates = verified_points.get(a.path, ())
            if (scalar(a, 'Enabled') is False or width_token is None
                    or width_token.arguments[0].kind != 'number' or width_token.arguments[0].unit
                    or _xml_contents(a, omit=(width,), omit_elements=omit, omit_paths=coordinates)
                    != _xml_contents(b, omit=(width,), omit_elements=omit, omit_paths=coordinates)):
                continue
            accepted.update(dict.fromkeys((path for path, _ in _source_rows(width_token, width_token.path)),
                                          PCB_FILLED_DRAWING_STROKE))
        elif (-1,) in (first[0].values, last[0].values):
            omit = [width]
            if a.path in reordered_boxes:
                omit.append('Points')
            if checked.get(a.path+'/TextLines[1]/@content') == PCB_GEOMETRIC_EMPTY_LINE:
                omit.append('TextLines')
            if ((a.children('Enabled') and scalar(a, 'Enabled') != 'Y')
                    or any(len(node.arguments) != 1 or node.arguments[0].kind != 'number' or node.arguments[0].unit
                           or node.children() for node in (*first, *last))
                    or _xml_contents(a, omit_elements=omit) != _xml_contents(b, omit_elements=omit)):
                continue
            accepted[first[0].path+'/@0'] = PCB_FILLED_DRAWING_STROKE
    return accepted


def _pcb_asc_schema_53(*documents):
    return all(tuple(node.values for node in doc.root.children('Source')) == (('DipTrace-PCBN', 53),)
               for doc in documents)


def _pcb_asc_omitted_scalars(owners, defaults, rule):
    accepted = {}
    for name, value in defaults.items():
        fields = tuple(field for owner in owners for field in owner.children(name))
        if len(fields) != 1:
            continue
        field, = fields
        if field.children() or len(field.arguments) != 1:
            continue
        atom, = field.arguments
        if not atom.unit and atom.value == value and (type(value) is str or atom.kind == 'number'):
            accepted.update(_asc_padding_facts(field, rule))
    return accepted


def _pcb_asc_omitted_board_bounds(boards, roots, rule):
    names = ('Xmin', 'Ymin', 'Xmax', 'Ymax')
    declarations = [board for board in boards if any(board.children(name) for name in names)]
    if len(declarations) != 1:
        return {}
    fields = tuple(_asc_scalar(declarations[0], name) for name in names)
    if any(field is None or field.arguments[0].kind != 'number' or field.arguments[0].unit
           or not Decimal(field.values[0]).is_finite() for field in fields):
        return {}
    for owners, keys in ((boards, ('Enabled', 'Points')), (roots, ('Scale', 'Xpos', 'Ypos'))):
        for key in keys:
            old, new = (tuple(_xml_contents(row) for row in owner.children(key)) for owner in owners)
            if old != new or len(old) > 1:
                return {}
    return {path: matched for field in fields for path, matched in _asc_padding_facts(field, rule).items()}


def pcb_asc_legacy_empty_board_fields(before, after):
    """Verify legacy PCB ASC bounds, empty resources and display defaults."""
    if not _pcb_asc_schema_53(before, after) or before.root.scalar('Units') != after.root.scalar('Units'):
        return {}
    tables = tuple(doc.select('/Board') for doc in (before, after))
    if any(len(rows) != 1 for rows in tables):
        return {}
    boards = tuple(rows[0] for rows in tables)
    old, new = boards
    resources = 'pcb-asc-empty-board-resource'
    markings = 'pcb-asc-disabled-legacy-markings'
    bounds = 'pcb-asc-legacy-board-bounds'
    accepted = _pcb_asc_omitted_board_bounds(boards, (before.root, after.root), bounds)
    panels = tuple(panel for board in boards for panel in board.children('LayerPanel_NonSignal'))
    if len(panels) == 1 and not panels[0].items:
        lists = tuple(board.children('NonSignals') for board in boards)
        if all(len(rows) == 1 and not rows[0].items for rows in lists):
            accepted.update(_asc_padding_facts(panels[0], resources))

    pictures = _pcb_asc_omitted_scalars(boards, {'PictureCount': 0}, resources)
    if pictures:
        shapes = tuple(board.children('Shapes') for board in boards)
        if all(len(rows) == 1 and not rows[0].arguments and all(
                type(kind := shape.scalar('ShapeType')) is int and 0 <= kind <= 10 and kind != 7
                and shape.scalar('BitmapIndex', -1) == -1 and shape.scalar('RasterIndex', -1) == -1
                and not shape.scalar('Picture_File') and not shape.scalar('Picture_File_Variable')
                for shape in rows[0].children('Shape')) for rows in shapes):
            accepted.update(pictures)

    fields = [f'{label}_Global_{side}{field}' for label in ('Name', 'RefDes')
              for side in ('Silk', 'Assy') for field in ('Show', 'Align')]
    if all(type(value := old.scalar(name)) is int and new.scalar(name) == value for name in fields):
        defaults = dict.fromkeys(('ShowText', 'TextAlign', 'ShowText2', 'TextAlign2'), 0)
        accepted.update(_pcb_asc_omitted_scalars(boards, defaults, markings))
        settings = tuple(board.children('Settings') for board in boards)
        if all(len(rows) == 1 for rows in settings):
            first, last = (rows[0] for rows in settings)
            assembly = _pcb_asc_omitted_scalars((first, last), {'AssyPatMarkings': 'N'}, markings)
            if assembly and _asc_order_without(first, assembly) == _asc_order_without(last, assembly):
                assembly[first.path+'/@content'] = markings
            accepted.update(assembly)

    if accepted and _asc_order_without(old, accepted) == _asc_order_without(new, accepted):
        accepted[old.path+'/@content'] = next(rule for rule in (resources, markings, bounds) if rule in accepted.values())
    return accepted


def pcb_asc_zero_class_length_fields(before, after):
    """Match zero legacy limits on the same class with length checking disabled."""
    if not _pcb_asc_schema_53(before, after):
        return {}
    classes = tuple(doc.select('/Board/NetClasses/NetClass') for doc in (before, after))
    earlier, written = (tuple(row.values for row in rows) for rows in classes)
    if earlier != written or len(set(earlier)) != len(earlier):
        return {}
    rule = 'pcb-asc-zero-class-length-fields'
    accepted = {}
    for old, new in zip(*classes, strict=True):
        if not all(row.scalar('CheckLength') == 'N' for row in (old, new)):
            continue
        zeros = _pcb_asc_omitted_scalars((old, new), {'MinLength': 0, 'MaxLength': 0}, rule)
        if zeros and _asc_order_without(old, zeros) == _asc_order_without(new, zeros):
            zeros[old.path+'/@content'] = rule
        accepted.update(zeros)
    return accepted


def pcb_asc_empty_routing_copies(before, after):
    """Verify zero routing compatibility copies on a board without net classes."""
    if not _pcb_asc_schema_53(before, after):
        return {}
    classes = [tree.select('/Board/NetClasses') for tree in (before, after)]
    if any(len(rows) != 1 or rows[0].items for rows in classes):
        return {}
    settings = [tree.select('/Board/Settings') for tree in (before, after)]
    if any(len(rows) != 1 or rows[0].arguments for rows in settings):
        return {}
    first, last = (rows[0] for rows in settings)
    rule = 'pcb-asc-empty-routing-copies'
    accepted = _pcb_asc_omitted_scalars((first, last), {'TraceWidth': 0, 'TraceClearance': 0}, rule)
    if accepted and _asc_order_without(first, accepted) == _asc_order_without(last, accepted):
        accepted[first.path+'/@content'] = rule
    return accepted


def _pcb_asc_matching_placements(before, after):
    scope = '/Board/Components/Component'
    original, written = (doc.select(scope) for doc in (before, after))
    if len(original) == len(written):
        for first, last in zip(original, written):
            if len(first.values) == 2 and first.values == last.values and first.values[1]:
                yield first, last


def _pcb_asc_dimension_selections(dimensions, mode):
    return ((dimension, side) for dimension in dimensions for side in (1, 2)
            if dimension.scalar(f'Connected{side}') == mode)


def _pcb_asc_reserved_shape(head, rows, *, cached=False):
    if (not _asc_footprint_header(head) or head.values[:10] != _PCB_ASC_EMPTY_SHAPE_ROW[:10]
            or head.values[15] != 0 or head.values[16] not in (-1, 0) or head.values[17] != 0
            or any(arg.unit for arg in head.arguments)):
        return False
    prefix, point_tag = ('cl_', 'Point') if cached else ('', 'Points')
    fields = defaultdict(list)
    for row in rows:
        if not row.kind.startswith(prefix):
            return False
        fields[row.kind.removeprefix(prefix)].append(row)
    if len(fields) != len(rows) or fields.keys() - (_PCB_ASC_RESERVED_SHAPE_FIELDS.keys() | {point_tag, 'TextLines'}):
        return False
    for name in fields.keys() & _PCB_ASC_RESERVED_SHAPE_FIELDS.keys():
        field = _asc_scalar_field(fields, name)
        if field is None or field.values[0] not in _PCB_ASC_RESERVED_SHAPE_FIELDS[name] or field.arguments[0].unit:
            return False
    if point_tag in fields and not _asc_blank_shape_points(fields[point_tag], tag=prefix+'pt'):
        return False
    if 'TextLines' in fields:
        lines, = fields['TextLines']
        text = lines.children()
        if lines.arguments or (text and (len(text) != 1 or text[0].kind != prefix+'TextLine'
                                        or text[0].values != ('',) or text[0].children())):
            return False
    return True


def _pcb_asc_leading_layout(text, first, following):
    """Keep syntax that can change how the editor reads a leading slot."""
    head, fields = first
    if head.values[0] != 0 or not fields:
        return ()

    def line_boundary(start, end):
        return max(text.rfind('\r', start, end), text.rfind('\n', start, end))

    # A packed slot on one line reopens as a blank slot. Compacting only a
    # nested declaration in a multiline slot can hide the following drawings.
    record = text[head.source.start:following.source.start].rstrip()
    if '\r' not in record and '\n' not in record:
        return ()
    rows = []
    counts = Counter()
    for field in fields:
        counts[field.kind] += 1
        if field.kind not in ('Points', 'TextLines') or not field.children():
            continue
        start, close = field.source.start, field.source.end - 1
        boundary = line_boundary(start, close)
        if boundary == -1:
            layout = 'inline container'
        elif field.kind == 'Points' and text[boundary + 1:close].strip():
            layout = 'closing delimiter shares the final point line'
        else:
            continue
        path = f'{head.path}/{field.kind}[{counts[field.kind]}]/@line-layout'
        rows.append((path, ('asc-layout', '', layout), field.path))
    return rows


def _pcb_asc_placed_drawing_rows(before, after, texts):
    """Compare placed drawing fields at their header's existing position."""
    tables, original_paths = [{}, {}], [{}, {}]
    accepted = {}
    if not _pcb_asc_schema_53(before, after):
        return (*tables, original_paths, accepted)

    def groups(table):
        rows = table.children()
        if not rows or rows[0].kind != 'Shape' or len(rows) != len(table.items):
            return ()
        shapes = asc_shape_groups(table)
        if any(len(head.arguments) != 18 or head.children() or type(head.values[0]) is not int
               for head, _ in shapes):
            return ()
        return shapes

    def fields_without(fields, omitted):
        return tuple(field.kind for field in fields if field is not omitted)

    board_dimensions = chain.from_iterable(doc.select('/Board/Dimensions/Dimension') for doc in (before, after))
    drawing_owners = {row.scalar(f'Object{side}') for row, side in _pcb_asc_dimension_selections(board_dimensions, 1)}
    rule = 'pcb-asc-redundant-placed-drawing-width'
    for first, last in _pcb_asc_matching_placements(before, after):
        shape_tables = tuple(node.children('Shapes') for node in (first, last))
        if any(len(nodes) != 1 for nodes in shape_tables):
            continue
        numbers = tuple(node.children('Number') for node in (first, last))
        if (len(numbers[0]) > 1 or len(numbers[1]) > 1
                or [node.values for node in numbers[0]] != [node.values for node in numbers[1]]):
            continue
        old, new = (nodes[0] for nodes in shape_tables)
        old_shapes, new_shapes = groups(old), groups(new)
        if (old.path != new.path or not old_shapes
                or [head.values[0] for head, _ in old_shapes] != [head.values[0] for head, _ in new_shapes]):
            continue
        layouts = [_pcb_asc_leading_layout(text, shapes[0], shapes[1][0]) if len(shapes) > 1 else ()
                   for text, shapes in zip(texts, (old_shapes, new_shapes))]
        reserved = set()
        numbered = all(len(nodes) == 1 and not nodes[0].children() and len(nodes[0].arguments) == 1
                       and type(nodes[0].values[0]) is int and nodes[0].values[0] >= 0
                       and not nodes[0].arguments[0].unit for nodes in numbers)
        if numbered and any(head.values[0] > 0 for head, _ in old_shapes):
            for index in (0, -1):
                if index == 0 and any(layouts):
                    continue
                if all(_pcb_asc_reserved_shape(*shapes[index]) for shapes in (old_shapes, new_shapes)):
                    reserved.add(old_shapes[index][0].path)
        elif (numbered and len(old_shapes) == 2 and not any(layouts)
                and first.scalar('Type') in (14, 15, 16) and first.scalar('Type') == last.scalar('Type')
                and first.scalar('Pattern') == last.scalar('Pattern') and numbers[0][0].values[0] not in drawing_owners
                and not any(_pcb_asc_dimension_selections(chain(first.select('Dimensions/Dimension'),
                                                                last.select('Dimensions/Dimension')), 1))
                and all(_pcb_asc_reserved_shape(*slot) for slot in (*old_shapes, *new_shapes))):
            reserved.update(head.path for head, _ in old_shapes)
        # Preserve the shape order at table level and field order within each
        # shape. The two levels together describe the original flat stream.
        for side, (table, shapes) in enumerate(((old, old_shapes), (new, new_shapes))):
            rows = [(table.path, ('record', '', table.kind)),
                    (table.path+'/@content', ('order', '', (('element', 'Shape'),)*len(shapes)))]
            for head, fields in shapes:
                start = len(rows)
                rows.extend(_source_rows(head, head.path))
                for path, fact, lexical in _asc_drawing_field_rows(head, fields, head.path):
                    rows.append((path, fact))
                    original_paths[side][path] = lexical
                if head.path in reserved:
                    accepted.update((path, _PCB_ASC_RESERVED_SHAPE_RULE) for path, _ in rows[start:])
            for path, fact, lexical in layouts[side]:
                rows.append((path, fact))
                original_paths[side][path] = lexical
            tables[side][table.path] = sorted(rows)

        for (a, old_fields), (b, new_fields) in zip(old_shapes, new_shapes):
            if a.values[0] <= 0 or a.values[:3] != b.values[:3]:
                continue
            widths = [field for field in chain(old_fields, new_fields) if field.kind == 'Width']
            if len(widths) != 1:
                continue
            block, = widths
            if block.children() or len(block.arguments) != 1:
                continue
            values = a.arguments[16], b.arguments[16], block.arguments[0]
            if all(value.kind == 'number' and not value.unit and value.value == values[0].value for value in values):
                accepted.update((path, rule) for path, _ in _source_rows(block, a.path+'/Width[1]'))
                if fields_without(old_fields, block) == fields_without(new_fields, block):
                    accepted[a.path+'/@fields'] = rule
    return (*tables, original_paths, accepted)


def _pcb_asc_deleted_cached_drawing(slot):
    head, *children = slot.nodes
    fields = _asc_shape_fields(children)
    if (head.values[:2] != (-1, 'N') or not _asc_footprint_header(head)
            or any(atom.unit for atom in head.arguments) or len(fields) != len(children)
            or fields.keys() - {'cl_TextHorz', 'cl_TextVert', 'cl_TextAlign', 'cl_LineSpacing', 'cl_AllLayers',
                                'cl_Group', 'cl_Point', 'cl_TextLines'}):
        return False
    group = _asc_scalar_field(fields, 'cl_Group')
    if group is None or group.values != (-1,) or group.arguments[0].unit:
        return False
    for kind, (row,) in fields.items():
        if kind == 'cl_Point':
            if row.arguments or any(point.kind != 'cl_pt' or len(point.arguments) != 2 or point.children()
                                    or any(atom.kind != 'number' or atom.unit for atom in point.arguments)
                                    for point in row.children()):
                return False
        elif kind == 'cl_TextLines':
            if row.arguments or any(line.kind != 'cl_TextLine' or len(line.arguments) != 1
                                    or line.arguments[0].kind != 'string' or line.children()
                                    for line in row.children()):
                return False
        else:
            if _asc_scalar_field(fields, kind) is None or row.arguments[0].unit:
                return False
            if kind == 'cl_AllLayers' and row.values != ('N',):
                return False
            if kind != 'cl_AllLayers' and row.arguments[0].kind != 'number':
                return False
    return True


def _pcb_asc_cached_drawing_targets(pattern, slots):
    tables = pattern.children('cl_Dimensions')
    if len(tables) != 1 or tables[0].arguments or any(row.kind != 'cl_Dimension' for row in tables[0].children()):
        return None
    targets = {}
    for row in tables[0].children():
        for side in ('1', '2'):
            field = 'cl_Connected'+side
            mode = _asc_scalar(row, field)
            if mode is None:
                if row.children(field):
                    return None
                continue
            if mode.arguments[0].unit or type(mode.values[0]) is not int:
                return None
            if mode.values != (1,):
                continue
            selector = _asc_scalar(row, 'cl_SubObject'+side)
            if selector is None or selector.arguments[0].unit or type(selector.values[0]) is not int:
                return None
            index = selector.values[0]
            if not 0 <= index < len(slots) or not slots[index].active:
                return None
            targets[selector.path+'/@0'] = (
                index, (slots[index].path, row.scalar('cl_Enabled', 'Y'), row.scalar('cl_Type'),
                        row.scalar('cl_Object'+side), row.scalar('cl_Point'+side)))
    return targets


def _pcb_asc_matching_cached_footprints(before, after):
    scope = '/Board/CacheLib/cl_Components/cl_Component/cl_Pattern'
    saved = {owner.path: owner for owner in after.select(scope)}
    for first in before.select(scope):
        last = saved.get(first.path)
        if (last is not None and first.values and first.values == last.values
                and first.scalar('cl_Type') == last.scalar('cl_Type')
                and [row.values for row in first.parent.children('cl_Part')] ==
                    [row.values for row in last.parent.children('cl_Part')]):
            yield first, last


def _pcb_asc_cached_paste_segments(first, last):
    rules = {}
    for kind in ('cl_PadMask_TopSegments', 'cl_PadMask_BotSegments'):
        sections = [owner.children(kind) for owner in (first, last)]
        if any(len(side) != 1 for side in sections):
            continue
        a, b = (side[0] for side in sections)
        old, new = (node.children() for node in (a, b))
        if (not old or len(old) != len(new) or a.values != b.values
                or any(table.arguments and (len(table.arguments) != 1 or table.arguments[0].unit
                           or type(table.values[0]) is not int or table.values[0] != len(old)) for table in (a, b))
                or any(point.kind not in ('pt', 'cl_pt') or len(point.arguments) != 4 or point.children()
                       or any(atom.kind != 'number' or atom.unit for atom in point.arguments)
                       for point in (*old, *new))):
            continue
        if (tuple(point.values for point in old) != tuple(point.values for point in new)
                or all(x.kind == y.kind for x, y in zip(old, new, strict=True))):
            continue
        for node in (a, b):
            rules.update(_asc_padding_facts(node, _PCB_ASC_CACHED_PASTE_POINT_TAG))
    return rules


def _pcb_asc_cached_paste_point_tags(before, after):
    """Verify equivalent spellings for ordered apertures on the same cache owner."""
    if not _pcb_asc_schema_53(before, after) or before.root.scalar('Units') != after.root.scalar('Units'):
        return {}
    rules = {}
    for first, last in _pcb_asc_matching_cached_footprints(before, after):
        rules.update(_pcb_asc_cached_paste_segments(first, last))
        tables = [root.children('cl_Pads') for root in (first, last)]
        if any(len(side) != 1 or side[0].arguments for side in tables):
            continue
        rows = [side[0].children() for side in tables]
        if len(rows[0]) != len(rows[1]) or any(row.kind != 'cl_Pad' for side in rows for row in side):
            continue
        rosters = [asc_positional_pad_roster(side, 'cl_Number') for side in rows]
        if (None in rosters or any(active and active[-1] is side[-1] for active, side in zip(rosters, rows, strict=True))
                or [row.values[:3] for row in rosters[0]] != [row.values[:3] for row in rosters[1]]):
            continue
        for a, b in zip(*rosters, strict=True):
            if (a.path == b.path and a.values == b.values and all(_asc_scalar(row, 'cl_Number') is not None
                    for row in (a, b)) and a.scalar('cl_Group') == b.scalar('cl_Group')):
                rules.update(_pcb_asc_cached_paste_segments(a, b))
    return rules


def _pcb_asc_boundary_pad(row, index):
    if (row.values != (index, '', '', 0, 0) or type(row.values[0]) is not int
            or tuple(atom.kind for atom in row.arguments) != ('number', 'string', 'string', 'number', 'number')
            or any(atom.unit for atom in row.arguments)):
        return None
    children = row.children()
    fields = _asc_shape_fields(children)
    group = _asc_scalar_field(fields, 'cl_Group')
    empty = ('cl_Point', 'cl_PadTerminals', 'cl_PadMask_TopSegments', 'cl_PadMask_BotSegments')
    if (len(children) != len(fields) or group is None or group.values != (-1,) or group.arguments[0].unit
            or any(field.children() or (field.kind in empty and field.arguments) for field in children)):
        return None
    columns = [_asc_scalar_field(fields, name) for name in _PCB_ASC_BOUNDARY_PAD_FIELDS]
    if (any(field is None or field.arguments[0].unit for field in columns)
            or tuple(field.values[0] for field in columns) not in _PCB_ASC_BOUNDARY_PAD_PROFILES):
        return None
    return fields, columns


def _pcb_asc_cached_boundary_pad_defaults(before, after):
    """Compare only the known geometry defaults on unused cache pad boundaries."""
    rules = {}
    if not _pcb_asc_schema_53(before, after):
        return rules
    for first, last in _pcb_asc_matching_cached_footprints(before, after):
        tables = [pattern.children('cl_Pads') for pattern in (first, last)]
        if any(len(rows) != 1 or rows[0].arguments for rows in tables):
            continue
        old, new = (rows[0].children() for rows in tables)
        if len(old) != len(new) or len(old) < 2:
            continue
        boundaries = (0, len(old)-1)
        changed = [index for index in boundaries if any(old[index].scalar(name) != new[index].scalar(name)
                                                         for name in _PCB_ASC_BOUNDARY_PAD_FIELDS)]
        if not changed:
            continue
        if any(a.kind != 'cl_Pad' or b.kind != 'cl_Pad' or len(a.values) != 5 or len(b.values) != 5
               or a.values[:3] != b.values[:3] or a.values[0] != index
               or (0 < index < len(old)-1 and (a.scalar('cl_Number'), b.scalar('cl_Number')) != (index, index))
               for index, (a, b) in enumerate(zip(old, new, strict=True))):
            continue
        for index in changed:
            earlier, written = _pcb_asc_boundary_pad(old[index], index), _pcb_asc_boundary_pad(new[index], index)
            if earlier is None or written is None:
                continue
            old_fields, old_columns = earlier
            new_fields, new_columns = written
            if (old_fields.keys() != new_fields.keys() or not _asc_shape_geometry_matches(
                    old_fields, new_fields, old_fields.keys() - _PCB_ASC_BOUNDARY_PAD_FIELDS)):
                continue
            for a, b in zip(old_columns, new_columns, strict=True):
                if _asc_value_changed(a.arguments[0], b.arguments[0]):
                    rules[b.path+'/@0'] = _PCB_ASC_CACHED_BOUNDARY_PAD
    return rules


def _pcb_asc_symbol_only_port_pad_padding(before, after):
    """Account for reserved pad rows on an otherwise empty net port footprint."""
    if not _pcb_asc_schema_53(before, after) or before.root.scalar('Units') != after.root.scalar('Units'):
        return {}
    rule = _PCB_ASC_NET_PORT_PAD_PADDING
    accepted = {}
    for first, last in _pcb_asc_matching_cached_footprints(before, after):
        if first.values != ('',):
            continue
        tables = []
        for footprint in (first, last):
            parts = footprint.parent.children('cl_Part')
            part_type = _asc_scalar(parts[0], 'cl_PartType') if len(parts) == 1 else None
            if part_type is None or part_type.values != (2,) or part_type.arguments[0].unit:
                break
            pins = parts[0].children('cl_Pins')
            if (len(pins) != 1 or pins[0].arguments
                    or any(pin.kind != 'cl_Pin' or (number := _asc_scalar(pin, 'cl_Number')) is None
                           or number.values != (-1,) or number.arguments[0].unit for pin in pins[0].items)):
                break
            names = ('cl_Shapes', 'cl_Holes', 'cl_Dimensions', 'cl_InternalConnections')
            if any(len(rows) != 1 or rows[0].items for rows in map(footprint.children, names)):
                break
            pads = footprint.children('cl_Pads')
            if len(pads) != 1 or pads[0].arguments:
                break
            tables.append(pads[0])
        if sorted(len(table.items) for table in tables) != [0, 2]:
            continue
        padded = max(tables, key=lambda row: len(row.items))
        rows = padded.children('cl_Pad')
        if len(rows) != 2:
            continue
        for index, row in enumerate(rows):
            boundary = _pcb_asc_boundary_pad(row, index)
            fields = row.children()
            if (boundary is None or boundary[1][-1].values != (-1,)
                    or any(atom.unit for field in fields for atom in field.arguments)
                    or {field.kind: field.values for field in fields if field.kind not in _PCB_ASC_BOUNDARY_PAD_FIELDS}
                    != _PCB_ASC_BLANK_PAD_FIELDS):
                break
        else:
            accepted.update(_asc_padding_facts(padded, rule))
    return accepted


def _pcb_asc_retired_pad(row):
    """Recognize a blank inactive slot whose only payload is its pad geometry."""
    if row.values[1:3] != ('', '') or row.scalar('cl_Number') != -1:
        return False
    dimensions = {'cl_PadWidth', 'cl_PadHeight', 'cl_PadHole', 'cl_PadHoleH'}
    children = row.children()
    fields = {child.kind: child for child in children}
    if len(fields) != len(children) or fields.keys() != _PCB_ASC_BLANK_PAD_FIELDS.keys() | dimensions | {'cl_Number', 'cl_Standard'}:
        return False
    for name, child in fields.items():
        if child.children() or any(atom.unit for atom in child.arguments):
            return False
        if name in dimensions:
            if len(child.arguments) != 1 or child.arguments[0].kind != 'number' or child.values[0] < 0:
                return False
        elif name in ('cl_Standard', 'cl_SurfacePad'):
            if child.values not in (('Y',), ('N',)):
                return False
        elif name == 'cl_PadShape':
            if child.values not in ((0,), (1,), (2,)):
                return False
        elif name != 'cl_Number' and child.values != _PCB_ASC_BLANK_PAD_FIELDS[name]:
            return False
    return True


def _pcb_asc_same_live_pad_location(first, last):
    if first.values[1:3] != last.values[1:3]:
        return False
    step = _PCB_ASC_LENGTH_STEP
    for a, b in zip(first.values[3:], last.values[3:], strict=True):
        a, b = Fraction(a), Fraction(b)
        if a != b and ((a/step).denominator != 1 or 2*abs(a-b) > step):
            return False
    return True


def _pcb_asc_retired_pad_targets(patterns, slots):
    """Reject references to retired slots and verify the corresponding live selections."""
    rules = {}
    parts = tuple(pattern.parent.children('cl_Part') for pattern in patterns)
    for old_part, new_part in zip(*parts, strict=True):
        old, new = (part.select('cl_Pins/cl_Pin') for part in (old_part, new_part))
        if len(old) != len(new):
            return None
        for a, b in zip(old, new, strict=True):
            if (a.path != b.path or a.values != b.values or any(
                    a.scalar(name) != b.scalar(name) for name in ('cl_Enabled', 'cl_Name', 'cl_StringNumber'))):
                return None
            previous, written = (_asc_scalar(row, 'cl_Number') for row in (a, b))
            if any(row is None or row.arguments[0].unit or type(row.values[0]) is not int for row in (previous, written)):
                return None
            first, last = previous.values[0], written.values[0]
            if (first, last) == (-1, -1):
                continue
            if slots.get(first) != last:
                return None
            if first != last:
                rules[previous.path+'/@0'] = _PCB_ASC_RENUMBERED_CACHE_PAD
    for pattern in patterns:
        if len(dimensions := pattern.children('cl_Dimensions')) != 1 or dimensions[0].items:
            return None
    sections = tuple(pattern.children('cl_InternalConnections') for pattern in patterns)
    if any(len(side) != 1 or side[0].arguments for side in sections):
        return None
    earlier, saved = (side[0].children('cl_IntCon') for side in sections)
    if len(earlier) != len(saved) or any(len(side) != len(rows[0].items) for side, rows in zip((earlier, saved), sections)):
        return None
    for a, b in zip(earlier, saved, strict=True):
        if any(len(row.values) != 2 or row.children() or any(
                atom.unit or type(atom.value) is not int for atom in row.arguments) for row in (a, b)):
            return None
        if tuple(slots.get(index) for index in a.values) != b.values:
            return None
        for index, (first, last) in enumerate(zip(a.values, b.values, strict=True)):
            if first != last:
                rules[a.path+f'/@{index}'] = _PCB_ASC_RENUMBERED_CACHE_PAD
    return rules


def _pcb_asc_cached_pad_table_pairs(before, after, *, editor_reference=False):
    """Follow the same active pad rows when unused slots fall out of an ASC table."""
    if not _pcb_asc_schema_53(before, after):
        return
    for first, last in _pcb_asc_matching_cached_footprints(before, after):
        tables = [pattern.children('cl_Pads') for pattern in (first, last)]
        if any(len(side) != 1 or side[0].arguments for side in tables):
            continue
        old, new = (side[0] for side in tables)
        rows = [table.children('cl_Pad') for table in (old, new)]
        if any(len(side) < 2 or len(side) != len(table.items) for table, side in zip((old, new), rows, strict=True)):
            continue
        if any(len(row.arguments) != 5 or type(row.values[0]) is not int or row.arguments[0].unit
                or any(atom.kind != 'string' for atom in row.arguments[1:3])
                or (number := _asc_scalar(row, 'cl_Number')) is None
                or type(number.values[0]) is not int or number.arguments[0].unit
                for side in rows for row in side):
            continue
        active = [asc_positional_pad_roster(side, 'cl_Number') for side in rows]
        if any(roster is None or side[-1] in roster for side, roster in zip(rows, active, strict=True)):
            continue
        a, b = rows
        live_a, live_b = active
        active_a, active_b = ({row.values[0] for row in roster} for roster in active)
        if len(a) == len(b) and active_a == active_b:
            continue
        identities = [tuple(row.values[1:] for row in roster) for roster in active]
        retired = tuple(row for row in a[1:-1] if row.values[0] not in active_a)
        if (editor_reference and before.root.scalar('Units') == after.root.scalar('Units')
                and retired and len(b) == len(live_b)+2 and len(live_a) == len(live_b)
                and all(len(set(side)) == len(side) for side in identities)
                and all(_pcb_asc_retired_pad(row) for row in retired)
                and all(_pcb_asc_boundary_pad(row, index) is not None
                        for side in rows for index, row in ((0, side[0]), (len(side)-1, side[-1])))
                and all(_pcb_asc_same_live_pad_location(x, y) for x, y in zip(live_a, live_b, strict=True))):
            live = tuple(zip(live_a, live_b, strict=True))
            slots = {x.values[0]: y.values[0] for x, y in live}
            checked = _pcb_asc_retired_pad_targets((first, last), slots)
            if checked is not None:
                for row in retired:
                    checked.update(_asc_padding_facts(row, _PCB_ASC_RETIRED_CACHE_PAD))
                for x, y in live:
                    if x.values[0] != y.values[0]:
                        for path in (x.path+'/@0', x.one('cl_Number').path+'/@0'):
                            checked[path] = _PCB_ASC_RENUMBERED_CACHE_PAD
                if a[-1].values[0] != b[-1].values[0]:
                    checked[a[-1].path+'/@0'] = _PCB_ASC_RENUMBERED_CACHE_PAD
                checked[old.path+'/@content'] = _PCB_ASC_RETIRED_CACHE_PAD
                yield old, new, [(a[0], b[0]), *live, (a[-1], b[-1])], checked
                continue
        if identities[0] != identities[1] or len(set(identities[0])) != len(live_a):
            continue
        # Match boundaries by role and unchanged inactive slots by their
        # stored position. A populated slot that disappears stays in review.
        inactive = {row.values: row for row in b[1:-1] if row.values[0] not in active_b}
        retained = [(row, inactive[row.values]) for row in a[1:-1]
                    if row.values[0] not in active_a and row.values in inactive]
        matches = [(a[0], b[0]), *zip(live_a, live_b, strict=True), *retained, (a[-1], b[-1])]
        yield old, new, matches, {}


def _pcb_asc_cached_drawing_rows(before, after, existing):
    """Keep the geometry and properties of each cached drawing together."""
    tables, source_paths, accepted = [{}, {}], [{}, {}], {}
    if not _pcb_asc_schema_53(before, after):
        return (*tables, source_paths, accepted)
    for first, last in _pcb_asc_matching_cached_footprints(before, after):
        candidates = [owner.children('cl_Shapes') for owner in (first, last)]
        if any(len(rows) != 1 or rows[0].arguments for rows in candidates):
            continue
        old, new = (rows[0] for rows in candidates)
        a, b = (_drawing_slots(table, tag='cl_Shape') for table in (old, new))
        if None in (a, b):
            continue
        layouts = [tuple((slot.path, tuple(node.kind for node in slot.nodes[1:])) for slot in slots) for slots in (a, b)]
        if [slot.nodes[0].values[:3] for slot in a if slot.active] != [slot.nodes[0].values[:3] for slot in b if slot.active]:
            continue
        old_targets, new_targets = (_pcb_asc_cached_drawing_targets(owner, slots)
                                    for owner, slots in ((first, a), (last, b)))
        same_targets = (None not in (old_targets, new_targets) and old_targets.keys() == new_targets.keys()
                        and all(old_targets[path][1] == new_targets[path][1] for path in old_targets))
        slots_by_side = [{slot.path: slot for slot in slots} for slots in (a, b)]
        omitted = slots_by_side[0].keys() ^ slots_by_side[1].keys()
        inactive = {}
        if same_targets:
            for slots in (a, b):
                for position, slot in enumerate(slots):
                    if slot.active:
                        continue
                    if (position in (0, len(slots)-1)
                            and _pcb_asc_reserved_shape(slot.nodes[0], slot.nodes[1:], cached=True)):
                        inactive.setdefault(slot.path, _PCB_ASC_CACHED_BOUNDARY_DRAWING)
                    elif slot.path in omitted and _pcb_asc_deleted_cached_drawing(slot):
                        inactive[slot.path] = _PCB_ASC_CACHED_DELETED_DRAWING
            for path in inactive.keys() - omitted:
                if not all(_pcb_asc_reserved_shape(slots[path].nodes[0], slots[path].nodes[1:], cached=True)
                           for slots in slots_by_side):
                    inactive.pop(path)
        if layouts[0] == layouts[1]:
            # With unchanged slots, keep the ordinary record paths and order.
            # A reserved row can still have different arguments or blank text.
            for path, rule in inactive.items():
                original, written = (slots[path].nodes for slots in slots_by_side)
                for earlier, saved in zip(original, written, strict=True):
                    if _asc_record_contents(earlier) != _asc_record_contents(saved):
                        for row in (earlier, saved):
                            accepted.update(_asc_padding_facts(row, rule))
            continue
        positions_verified = same_targets and omitted <= inactive.keys()
        if positions_verified:
            for path, (index, _) in old_targets.items():
                if index != new_targets[path][0]:
                    accepted[path] = _PCB_ASC_CACHED_DRAWING_POSITION
            if len(a) != len(b):
                accepted[old.path+'/@content'] = _PCB_ASC_CACHED_DRAWING_POSITION
        paths = [{}, {}]
        for side, (table, slots) in enumerate(((old, a), (new, b))):
            rows = [(table.path, ('record', '', table.kind)),
                    (table.path+'/@content', ('order', '', (('element', 'cl_Shape'),)*len(slots)))]
            for slot in slots:
                head, *fields = slot.nodes
                begin = len(rows)
                for path, fact in _source_rows(head, slot.path):
                    rows.append((path, fact))
                    paths[side][path] = head.path+path[len(slot.path):]
                position = slot.path+'/@slot'
                rows.append((position, ('serialized-number', '', slot.position)))
                paths[side][position] = head.path
                if positions_verified and slot.path not in omitted:
                    accepted[position] = _PCB_ASC_CACHED_DRAWING_POSITION
                for path, fact, lexical in _asc_drawing_field_rows(head, fields, slot.path):
                    rows.append((path, fact))
                    paths[side][path] = lexical
                if (rule := inactive.get(slot.path)) is not None:
                    accepted.update((path, rule) for path, _ in rows[begin:])
            tables[side][table.path] = sorted(rows)
            source_paths[side].update(paths[side])
        for path in paths[0].keys() & paths[1].keys():
            earlier, written = paths[0][path], paths[1][path]
            rule = existing.get(earlier if earlier == written else (earlier, written))
            if rule is not None:
                accepted.setdefault(path, rule)
    return (*tables, source_paths, accepted)


def pcb_asc_inactive_placed_footprint_rows(before, after):
    """Account for paired inactive rows on placed footprints."""
    if not _pcb_asc_schema_53(before, after):
        return {}

    def reserved_pad(row, index):
        numbers = row.children('Number')
        if (len(row.arguments) != 5 or type(row.values[0]) is not int or row.values[0] != index
                or row.arguments[0].unit or len(numbers) != 1):
            return False
        number, = numbers
        return (not number.children() and len(number.arguments) == 1 and not number.arguments[0].unit
                and type(number.values[0]) is int and number.values[0] in (-1, 0))

    board_dimensions = [dimension for doc in (before, after) for dimension in doc.select('/Board/Dimensions/Dimension')]
    board_hole_owners = {row.scalar(f'Object{side}') for row, side in _pcb_asc_dimension_selections(board_dimensions, 2)}
    board_drawing_owners = {row.scalar(f'Object{side}') for row, side in _pcb_asc_dimension_selections(board_dimensions, 1)}
    accepted = {}
    for first, last in _pcb_asc_matching_placements(before, after):
        key = first.scalar('Number')
        if type(key) is not int or key < 0 or key != last.scalar('Number'):
            continue
        kind = first.scalar('Type')
        a, b = (placement.child('Pads') for placement in (first, last))
        if a is not None and b is not None:
            old, new = (node.children('Pad') for node in (a, b))
            if len(old) == len(new) and len(old) >= 2:
                for index in (0, len(old)-1):
                    rows = old[index], new[index]
                    if all(reserved_pad(row, index) for row in rows):
                        for row in rows:
                            accepted.update(_asc_padding_facts(row, 'pcb-asc-reserved-placed-pad'))
        first_tables, last_tables = (placement.children('Holes') for placement in (first, last))
        if len(first_tables) == len(last_tables) == 1:
            a, b = first_tables[0], last_tables[0]
            old, new = (node.children('Hole') for node in (a, b))
            if len(old) == len(new):
                for rows in zip(old, new):
                    if all(not row.children() and len(row.arguments) == 7 and row.values[0] == 'N' for row in rows):
                        for row in rows:
                            accepted.update(_asc_padding_facts(row, 'pcb-asc-disabled-placed-hole'))
            elif (kind in (14, 16) and kind == last.scalar('Type') and key not in board_hole_owners
                    and not a.arguments and not b.arguments and a.children() == old and b.children() == new
                    and not (old and new) and len(old or new) == 2
                    and all(map(asc_empty_hole_slot, old or new))
                    and not any(_pcb_asc_dimension_selections(chain(first.select('Dimensions/Dimension'),
                                                                    last.select('Dimensions/Dimension')), 2))):
                rule = 'pcb-asc-empty-standalone-hole-table'
                accepted[a.path+'/@content'] = rule
                for row in old or new:
                    accepted.update(_asc_padding_facts(row, rule))
        if kind in (14, 15, 16) and kind == last.scalar('Type') and key not in board_drawing_owners:
            a, b = (placement.child('Shapes') for placement in (first, last))
            if a is None or b is None or a.arguments or b.arguments:
                continue
            old, new = a.children(), b.children()
            if (len(old) + len(new) == 2 and not (old and new)
                    and all(map(pcb_asc_empty_shape_slot, old or new))
                    and not any(_pcb_asc_dimension_selections(chain(first.select('Dimensions/Dimension'),
                                                                    last.select('Dimensions/Dimension')), 1))):
                rule = 'pcb-asc-empty-standalone-shape-table'
                accepted[a.path+'/@content'] = rule
                for row in old or new:
                    accepted.update(_asc_padding_facts(row, rule))
    return accepted


def pcb_asc_inactive_cache_links(before, after):
    """Account for saved capacity beyond the board's unchanged active link prefix."""
    if not _pcb_asc_schema_53(before, after):
        return {}

    def integer(row):
        return (row.values[0] if len(row.arguments) == 1 and not row.arguments[0].unit
                and type(row.values[0]) is int else None)

    def directory(tree):
        counts = tree.select('/Board/DesignCache_Count')
        tables = tree.select('/Board/DesignCache_Links')
        if len(counts) != 1 or len(tables) != 1 or counts[0].children():
            return None
        table, = tables
        last, capacity = integer(counts[0]), integer(table)
        rows = table.children()
        if capacity != len(rows) or last is None or not -1 <= last < capacity:
            return None
        if last >= 0 and len(tree.select('/Board/CacheLib')) != 1:
            return None
        if any(row.kind != 'Link' or row.children() or integer(row) is None for row in rows):
            return None
        return table, last+1, rows

    old, new = (directory(tree) for tree in (before, after))
    if old is None or new is None:
        return {}
    first, active, earlier = old
    last, generated_active, later = new
    if (first.path != last.path or active != generated_active
            or [row.values for row in earlier[:active]] != [row.values for row in later[:active]]):
        return {}
    rule = 'pcb-asc-inactive-cache-link-capacity'
    accepted = {}
    for row in chain(earlier[active:], later[active:]):
        accepted.update(_asc_padding_facts(row, rule))
    if len(earlier) != len(later):
        accepted[first.path+'/@0'] = accepted[first.path+'/@content'] = rule
    return accepted


def pcb_asc_placed_pad_field_order(before, after, accepted):
    """Account for declaration order of unique named fields on a matched pad."""
    if not _pcb_asc_schema_53(before, after):
        return {}
    rules = {}
    for first, last in _pcb_asc_matching_placements(before, after):
        key = first.scalar('Number')
        if (type(key) is not int or key < 0 or key != last.scalar('Number')
                or any(row.scalar('Enabled', 'Y') != 'Y' for row in (first, last))):
            continue
        a, b = (placement.child('Pads') for placement in (first, last))
        if a is None or b is None:
            continue
        old, new = (node.children('Pad') for node in (a, b))
        if len(old) != len(new):
            continue
        for earlier, later in zip(old[1:-1], new[1:-1]):
            key = earlier.scalar('Number')
            if (type(key) is not int or key < 0 or key != later.scalar('Number')
                    or earlier.path != later.path or len(earlier.arguments) != 5 or len(later.arguments) != 5
                    or earlier.values[:3] != later.values[:3]
                    or any(earlier.values[i] != later.values[i]
                           and accepted.get(f'{later.path}/@{i}') not in (
                               PCB_ASC_SAVED_FRAME, PCB_ASC_SAVED_PAD_ANCHOR, PCB_ASC_DIP_SAVED_FRAME)
                           for i in (3, 4))):
                continue
            omitted = {field.path for row in (earlier, later) for field in row.children('PadPoints')
                       if accepted.get(field.path) == _PCB_ASC_EMPTY_PLACED_CONTOUR_RULE}
            if _asc_reordered_named_fields(earlier, later, positional=5, omitted=omitted):
                rules[earlier.path+'/@content'] = 'pcb-asc-placed-pad-field-order'
    return rules


def pcb_asc_placed_model_declarations(before, after):
    """Account for declaration order and an unused units value on a static via."""
    if not _pcb_asc_schema_53(before, after):
        return {}
    rules = {}
    for first, last in _pcb_asc_matching_placements(before, after):
        number, kind = first.scalar('Number'), first.scalar('Type')
        if (type(number) is not int or number < 0 or number != last.scalar('Number')
                or kind != last.scalar('Type') or any(row.scalar('Enabled', 'Y') != 'Y' for row in (first, last))):
            continue
        if _asc_reordered_named_fields(first, last, positional=2):
            rules[first.path+'/@content'] = 'pcb-asc-placement-field-order'

        original, written = (row.children('Model3D') for row in (first, last))
        if len(original) != 1 or len(written) != 1:
            continue
        a, b = original[0], written[0]
        if _asc_reordered_named_fields(a, b, positional=0):
            rules[a.path+'/@content'] = 'pcb-asc-model3d-field-order'

        if kind != 16 or any(row.arguments or row.scalar('ModelType') != 0 or row.scalar('AutoHeight', 0) != 0
                             or row.scalar('Model3DFile', '') or row.scalar('Model3DFile_Variable', '') for row in (a, b)):
            continue
        old, new = (row.children('pt') for row in (a, b))
        if len(old) != 1 or len(new) != 1:
            continue
        neutral = (0, 0, 0, 0, 0, 0, 1, 1, 1, 'N', 'N')
        if all(not frame.children() and frame.values[:-1] == neutral and type(frame.values[-1]) is int
               and not any(atom.unit for atom in frame.arguments) for frame in (old[0], new[0])):
            if {old[0].values[-1], new[0].values[-1]} == {-1, 0}:
                rules[old[0].path+'/@11'] = 'pcb-asc-static-via-model-units'
    return rules


def pcb_asc_route_and_check_field_order(before, after):
    """Verify reordered, otherwise identical named fields on route and check rows."""
    if not _pcb_asc_schema_53(before, after):
        return {}
    scopes = {
        '/Board/DifferentialPairs/DifferentialPair/Segments/Segment/CenterPoints/CenterPoint':
            'pcb-asc-differential-centre-field-order',
        '/Board/DesignErrors/DesignError': 'pcb-asc-design-check-field-order',
    }
    rules = {}
    for scope, rule in scopes.items():
        old, new = (tree.select(scope) for tree in (before, after))
        if len(old) != len(new):
            continue
        for first, last in zip(old, new, strict=True):
            if first.path != last.path or not _asc_reordered_named_fields(first, last, positional=0):
                continue
            a, b = (dict((field.kind, _asc_record_contents(field)) for field in row.children()) for row in (first, last))
            if a == b:
                rules[last.path+'/@content'] = rule
    return rules


def pcb_asc_repeated_uniform_clearance_tables(before, after):
    """Verify redundant copies of the active clearance matrix on a uniform class."""
    if not _pcb_asc_schema_53(before, after):
        return {}
    layers = [tuple((row.values, row.scalar('Number')) for row in tree.select('/Board/Layers/Name'))
              for tree in (before, after)]
    units = [tuple(row.values for row in tree.select('/Units')) for tree in (before, after)]
    if len(layers[0]) < 2 or layers[0] != layers[1] or len(units[0]) != 1 or units[0] != units[1]:
        return {}
    classes = [tree.select('/Board/NetClasses/NetClass') for tree in (before, after)]
    names = [tuple(row.values for row in group) for group in classes]
    if names[0] != names[1] or len(set(names[0])) != len(names[0]):
        return {}
    rules = {}
    for first, last in zip(*classes, strict=True):
        if (first.path != last.path or any(row.scalar('AllLayers') != 'Y' for row in (first, last))
                or any(first.scalar(key) != last.scalar(key) for key in ('Type', 'HiddenID'))):
            continue
        old, new = (row.select('LayProperties/LayProperty') for row in (first, last))
        if len(old) != len(layers[0]) or len(new) != 1 or old[0].path != new[0].path:
            continue
        active = [row.children('ClearDetails') for row in (old[0], new[0])]
        if any(len(side) != 1 for side in active):
            continue
        a, b = (side[0] for side in active)
        expected = _asc_record_contents(a)
        cells = a.children()
        if (a.arguments or len(cells) != 4 or any(row.kind != 'pt' or row.children() or len(row.arguments) != 5
                or any(atom.kind != 'number' or atom.unit for atom in row.arguments) for row in cells)
                or _asc_record_contents(b) != expected):
            continue
        for layer in old[1:]:
            tables = layer.children('ClearDetails')
            if len(tables) == 1 and _asc_record_contents(tables[0]) == expected:
                rules.update(_asc_padding_facts(tables[0], 'pcb-asc-repeated-uniform-clearance-table'))
    return rules


def pcb_asc_serialized_empty_pad_contour(before, after):
    """Account for an empty outline on a matched cached or placed ASC pad."""
    scopes = [('/Board/CacheLib/cl_Components/cl_Component/cl_Pattern/cl_Pads/cl_Pad',
               'cl_Number', 'cl_Point', _PCB_ASC_EMPTY_CONTOUR_RULE)]
    if _pcb_asc_schema_53(before, after):
        scopes.append(('/Board/Components/Component/Pads/Pad', 'Number', 'PadPoints',
                       _PCB_ASC_EMPTY_PLACED_CONTOUR_RULE))
    accepted = {}
    for scope, number, outline, rule in scopes:
        placed = rule == _PCB_ASC_EMPTY_PLACED_CONTOUR_RULE
        header_size = 3 if placed else 5
        original = {pad.path: pad for pad in before.select(scope)}
        for new in after.select(scope):
            old = original.get(new.path)
            if (old is None or len(old.values) != len(new.values) or len(old.values) != 5
                    or old.values[:header_size] != new.values[:header_size]
                    or old.parent.parent.values != new.parent.parent.values):
                continue
            old_number, new_number = (_asc_scalar_field({number: pad.children(number)}, number)
                                      for pad in (old, new))
            if old_number is None or new_number is None or old_number.values != new_number.values:
                continue
            if placed:
                key, = old_number.values
                names = ('PadShape', 'PadShape_New', 'NetNumber')
                if (type(key) is not int or key < 0 or not _asc_shape_geometry_matches(
                        {name: old.children(name) for name in names},
                        {name: new.children(name) for name in names}, names)):
                    continue
            first, last = (pad.children(outline) for pad in (old, new))
            if len(first) + len(last) != 1:
                continue
            contour, = first or last
            if contour.items:
                continue
            padding = _asc_padding_facts(contour, rule)
            accepted.update(padding)
            if _asc_order_without(old, padding) == _asc_order_without(new, padding):
                accepted[old.path+'/@content'] = rule
    return accepted


def pcb_xml_preserved_drawing_lines(before, after, left, right, input_delta):
    """Account for original board drawing lines omitted by a canonical export."""
    scope = '/Source/Board/Shapes/Shape'
    original = {node.path: node for node in before.select(scope)}
    source, output = input_delta
    rule = 'pcb-xml-preserved-drawing-lines'
    modeled, serialized = {}, {}

    def attribute(node, name):
        matching = [item for item in node.children(name) if xml.syntax_role(item) == 'attribute']
        return matching[0].values[0] if len(matching) == 1 and len(matching[0].values) == 1 else None

    def content(node):
        return next(fact[2] for _, fact in _node_facts(node, node.path, None) if fact[0] == 'order')

    for saved in after.select(scope):
        blocks = saved.children('TextLines')
        if len(blocks) != 1 or (old := original.get(saved.path)) is None or old.children('TextLines'):
            continue
        key, kind, layer = (attribute(old, name) for name in ('Id', 'Type', 'Layer'))
        if type(key) is not int or kind not in _PCB_XML_NON_TEXT_DRAWINGS or layer is None:
            continue
        if (key, kind, layer) != tuple(attribute(saved, name) for name in ('Id', 'Type', 'Layer')):
            continue
        block, = blocks
        lines = block.children()
        if block.arguments or not lines or any(line.kind != 'TextLine' or line.children() or len(line.arguments) > 1 for line in lines):
            continue
        owner = saved.path.removeprefix('/Source[1]')
        identities = [owner+field for field in ('/@record', '/Type', '/Layer')]
        if any(path in left or path in right or path in source or path in output for path in identities):
            continue
        facts = {}
        for index, line in enumerate(lines, 1):
            path = f'{owner}/TextLine[1]/pt[{index}]'
            facts[path+'/@record'] = ('record', '', 'TextLine')
            facts[path+'/Text'] = ('text', '', line.values[0] if line.arguments else '')
        if any(path in left or path in source or path in output or right.get(path) != value
               for path, value in facts.items()):
            continue
        modeled.update(dict.fromkeys(facts, rule))
        for node in block.walk(include_self=True):
            serialized.update(dict.fromkeys((path for path, _ in _node_facts(node, node.path, None)), rule))
        if content(old) == tuple(item for item in content(saved) if item != ('element', 'TextLines')):
            serialized[saved.path+'/@content'] = rule
    return modeled, serialized


def library_token_span(data, format):
    """Find a plain unsigned save-token attribute in a standalone XML header."""
    header = _LIBRARY_HEADER.match(data)
    if header is None:
        return None
    names = set()
    token = library_type = None
    end = header.end()
    while attr := _XML_ATTRIBUTE.match(data, end):
        name = attr[1]
        if name in names:
            return None
        names.add(name)
        quoted_value = 2 if attr[2] is not None else 3
        value = attr[quoted_value]
        if name == b'Type':
            library_type = value
        elif name == b'UID32' and len(value) <= 10 and value.isdigit() and int(value) <= 0xffffffff:
            token = (*attr.span(quoted_value), int(value))
        end = attr.end()
    if library_type != _STANDALONE_TYPES[format] or data[end:end + 2].lstrip()[:1] not in (b'>', b'/'):
        return None
    return token


def standalone_token_rows(before, after, format):
    first, second = library_token_span(before, format), library_token_span(after, format)
    if first is None or second is None:
        return None
    start, end, value = first
    other_start, other_end, other_value = second
    left, right = memoryview(before), memoryview(after)
    if left[:start] != right[:other_start] or left[end:] != right[other_end:]:
        return None
    path = '/Library[1]/UID32[1]/@0'
    return ((path, ('save-token', '', value)),), ((path, ('save-token', '', other_value)),)


def reuse_standalone_token_comparison(baseline, previous, current, format, comparison):
    """Reuse a compact comparison when its one reported save token changes value."""
    if (format not in _STANDALONE_TYPES or 'differences' in comparison
            or comparison['accepted'].get('standalone-xml-save-token') != 1):
        return None
    anchor = library_token_span(baseline, format)
    if anchor is None or (rows := standalone_token_rows(previous, current, format)) is None:
        return None
    (path, old), = rows[0]
    (_, new), = rows[1]
    if anchor[2] in (old[2], new[2]):
        return None  # Equality with save one changes the number of difference rows.
    examples = [dict(row, after=new[2]) if row['path'] == path and row['kind'] == 'save-token' else row
                for row in comparison['examples']]
    return dict(comparison, examples=examples)


def describe_binary_change(before, after, span, *, accepted_by=None):
    a, b, c, d = span
    before_hex = before[a:min(a+24, b)].hex(' ')
    after_hex = after[c:min(c+24, d)].hex(' ')
    kind = ('save-token' if accepted_by == _BINARY_SAVE_TOKEN
            else 'binary-compatibility' if accepted_by else 'binary-content')
    return dict(path=f'bytes [0x{a:x}, 0x{b:x}) to [0x{c:x}, 0x{d:x})', kind=kind, unit='bytes',
                before=before_hex, after=after_hex, delta=None,
                before_type='bytes', after_type='bytes',
                before_range=(a, b), after_range=(c, d), accepted_by=accepted_by)


def compare_binary(before, after, *, model_equal=False, include_differences=False, examples=20, dch_extents=(),
                   verified_content_rule=None):
    """Keep byte locations even when reopening both inputs yields identical models."""
    identical = before == after
    options = dict(dch_extents=dch_extents) if dch_extents else {}
    count, ranges, accepted, recognized = (0, (), {}, ()) if identical else _diptrace_native._binary_differences(
        before, after, None if include_differences else examples, model_equal=model_equal, **options)
    if verified_content_rule and count:
        accepted[verified_content_rule] = count
        recognized = tuple(recognized) + tuple((span, verified_content_rule) for span in ranges)
        count, ranges = 0, ()
    differences = difference_rows(include_differences)
    sample = []
    for row in chain((describe_binary_change(before, after, span) for span in ranges),
                     (describe_binary_change(before, after, span, accepted_by=rule) for span, rule in recognized)):
        if len(sample) < examples:
            sample.append(row)
        elif differences is None:
            break
        if differences is not None:
            differences.append(row)
    counts = {'binary-content': count} if count else {}
    tokens = accepted.get(_BINARY_SAVE_TOKEN, 0)
    if tokens:
        counts['save-token'] = tokens
    compatibility = sum(accepted.values()) - tokens
    if compatibility:
        counts['binary-compatibility'] = compatibility
    result = dict(counts=counts, accepted=accepted, unexplained=count, needs_review=bool(count),
                  examples=sample, bytes_equal=identical, maximum_numeric_delta_by_unit={},
                  before_bytes=len(before), after_bytes=len(after))
    if differences is not None:
        result['differences'] = differences
    return result


def schematic_unchanged_xml_route_fields(before, after, *, reopened, original=None, repeated=False, reopen_rules=None):
    @lru_cache(maxsize=1)
    def unchanged_owner():
        if original is None:
            return asc_owner_model_agreement(())
        left, right = model_changes(original, reopened)
        return asc_owner_model_agreement(path for path in left.keys() | right.keys() if left.get(path) != right.get(path))

    def route_agrees(owner, reconciled, *, targets=None, **requirements):
        if reconciled or any(requirements.values()) or not unchanged_owner()(owner.partition('/Lines[1]/')[0]):
            return False
        rows = reopened.select(owner)
        if len(rows) != 1:
            return False
        values = {field: rows[0].get(field) for field in targets or ()}
        return all(getattr(value, 'path', value) == targets[field] for field, value in values.items())

    rules, compacted = unchanged_dchxml_route_prints(before, after, route_agrees,
                                                   reopened_repeat=reopened if repeated else None)
    for first, last, rule in compacted:
        a, b = (dict(_source_rows(table, table.path)) for table in (first, last))
        rules.update((path, rule) for path in a.keys() | b.keys() if a.get(path) != b.get(path))
    if repeated and reopen_rules is not None:
        reopen_rules.update(rules)
    return rules


def compare_serializations(before, after, *, format, family, tolerance, include_differences=False, model_equal=False,
                           projection=None, model_agrees=None, dch_extents=(), model_rules=None,
                           accept_unused_reference_styles=False, asc_after_binary_omission=None, fill_projection=None,
                           unattached_asc=(), schematic_binary_reference=False, pad_style_projection=None,
                           requested_units=None, requested_version=None, requested_application=None,
                           first_save_models=None, reopened_repeat=None,
                           omitted_asc_slots=None, reopened_asc=None, reopen_rules=None, schematic_net_order=None,
                           pcb_caption_proof=None, catalogue_equal=False, pad_style_source=None, retained_drawings=None,
                           binary_footprint_projection=None, eli_pin_key_projection=None, pcb_editor_reference=False):
    """Compare content directly and retain evidence of changes in presentation."""
    if not text_format(format):
        rule = None
        if (format == 'eli' and eli_pin_key_projection is not None
                and not compare_binary(eli_pin_key_projection, after)['unexplained']):
            rule = UNAVAILABLE_PAD_KEY
        return compare_binary(before, after, model_equal=model_equal, include_differences=include_differences,
                              dch_extents=dch_extents, verified_content_rule=rule)
    identical = before == after
    expected = generated = ()
    rules = None
    original_paths = None
    path_projection = None
    footprint_sharing = None
    declared_units = None
    drawing_tables = None
    if not identical:
        tokens = standalone_token_rows(before, after, format) if format in _STANDALONE_TYPES else None
        if tokens is None:
            pcb_asc = (family, format) == ('pcb', 'asc')
            if pcb_asc:
                texts = tuple(asc.decode_text(data)[0] for data in (before, after))
                original, written = (asc.load_source(text, retain_source=False,
                                     retain_record_spans={'Shape', 'Points', 'TextLines'}) for text in texts)
            else:
                original, written = (source_document(data, format=format, family=family) for data in (before, after))
            if format.endswith('xml'):
                earlier_units, saved_units = (doc.metadata.get('units') for doc in (original, written))
                if earlier_units != saved_units:
                    declared_units = dict(before=earlier_units, after=saved_units)
            rules = ({} if format == 'elixml' else
                     footprint_xml_field_layout(original, written, format, models=first_save_models))
            if scope := _XML_FOOTPRINT_PATHS.get(format):
                rules.update(empty_terminal_shape_labels(original, written, scope.removesuffix('/Patterns/Pattern')))
            if requested_units is not None or requested_version is not None:
                rules.update(_standalone_xml_output_header(original, written, format, requested_units, requested_version))
            duplicate_footprints, duplicate_components = (), ()
            if format == 'dchxml':
                rules.update(dchxml_serialized_pad_keys(original, written))
                rules.update(schematic_xml_angle_fields(original, written))
                rules.update(schematic_xml_placement_fields(original, written))
                if schematic_binary_reference:
                    declarations, paths = duplicate_reference_styles(original, written)
                    duplicate_footprints = tuple(row for row in declarations if row.kind == 'Pattern')
                    duplicate_components = tuple(row.path for row in declarations if row.kind == 'Component')
                    rules.update(dict.fromkeys(paths, DUPLICATE_STYLE_RULE))
                    for row in declarations:
                        rules.update((path, DUPLICATE_STYLE_RULE) for path, _ in _source_rows(row, row.path))
            elif format == 'libxml':
                rules.update(libxml_serialized_pad_keys(original, written))
            elif format == 'dipxml':
                rules.update(pcb_xml_trace_defaults(original, written))
                if family == 'pcb':
                    for path in pcb_xml_disabled_loop_attributes(original, written):
                        rules.update((path+suffix, 'pcb-xml-disallow-loops-default') for suffix in ('', '/@0', '/@content'))
                    rules.update(pcb_xml_zero_pad_delays(original, written))
                    rules.update(pcb_xml_serialized_cached_symbol_category_names(original, written))
                    if first_save_models is not None:
                        checks = unchanged_pcb_design_checks(*first_save_models)
                        rules.update(pcb_xml_design_check_fields(original, written, checks))
                        pours = unchanged_pcb_pours_without_fill(*first_save_models)
                        rules.update(pcb_xml_pours_without_fill_fields(original, written, pours))
                    if model_equal:
                        rules.update(pcb_xml_equivalent_placement_extents(original, written, reopened=reopened_repeat))
            if (family, format) == ('schematic', 'asc'):
                rules.update(schematic_asc_inherited_pen_width(original, written))
            if (family, format) == ('pcb', 'asc'):
                rules.update(pcb_asc_legacy_empty_board_fields(original, written))
                rules.update(pcb_asc_zero_class_length_fields(original, written))
                rules.update(pcb_asc_empty_routing_copies(original, written))
                rules.update(pcb_asc_unused_clearance_cells(original, written))
                for pair in pcb_asc_mirrored_class_clearances(original, written):
                    for row in pair:
                        rules.update((path, 'pcb-asc-class-clearance-mirror') for path, _ in _source_rows(row, row.path))
                rules.update(pcb_asc_serialized_board_drawing_compatibility(original, written))
                rules.update(pcb_asc_serialized_empty_pad_contour(original, written))
                rules.update(pcb_asc_placed_model_declarations(original, written))
                rules.update(pcb_asc_route_and_check_field_order(original, written))
                rules.update(pcb_asc_repeated_uniform_clearance_tables(original, written))
                rules.update(pcb_asc_inactive_placed_footprint_rows(original, written))
                rules.update(_pcb_asc_cached_boundary_pad_defaults(original, written))
                rules.update(pcb_asc_inactive_cache_links(original, written))
                rules.update(pcb_asc_pad_endpoint_slots(original, written))
            elif format == 'asc' and family in ('component', 'pattern'):
                if family == 'component':
                    for row in repeated_component_asc_classification(original, written):
                        rules.update((path, 'component-asc-repeated-part-classification')
                                     for path, _ in _source_rows(row, row.path))
                changed_model_paths = ()
                if model_equal and projection is None:
                    _, accepted = asc_footprint_frames(original, written, {}, {}, {}, attached=family == 'component')
                    rules.update(accepted)
                elif first_save_models is not None:
                    source, result = first_save_models
                    earlier, saved = model_changes(source, result)
                    changed_model_paths = earlier.keys() | saved.keys()
                    origins = footprint_frame_origins(source, result, earlier, saved)
                    bounds = footprint_extent_bounds(source, result, earlier, saved, lib.pattern_bounds)
                    modeled, accepted = asc_footprint_frames(original, written, earlier, saved, origins,
                                                            attached=family == 'component', extent_bounds=bounds)
                    rules.update(accepted)
                    if model_agrees is None:
                        model_agrees = asc_owner_model_agreement(changed_model_paths - modeled.keys())
                if (first_save_models is not None and _standalone_asc_header_matches(original, written, family)
                        and (family == 'pattern' or requested_application in (None, '4.3.0.5'))):
                    def measure(owner):
                        return tuple(lib.pattern_bounds(document.one(owner)) for document in first_save_models)

                    rules.update(asc_remeasured_sizes(original, written, attached=family == 'component',
                        model_agrees=asc_owner_model_agreement(changed_model_paths), measure=measure))
            if format in _STANDALONE_TYPES or (format == 'asc' and family in ('component', 'pattern')):
                rules.update(standalone_group_keys(original, written, format=format, family=family))
            if format in _STANDALONE_TYPES:
                catalogue_rules = {}
                if hasattr(reopened_repeat, 'select'):
                    catalogue_rules.update(_reopened_unnamed_catalogue(original, written, format, reopened_repeat))
                if first_save_models is not None:
                    for former, saved in explicit_empty_catalogue_rows(original, written, first_save_models, format):
                        old, new = (dict(_source_rows(row, row.path)) for row in (former, saved))
                        catalogue_rules.update((path, EMPTY_CATALOGUE_ROW_RULE) for path in old.keys() | new.keys()
                                               if old.get(path) != new.get(path))
                reopened = first_save_models[1] if first_save_models is not None else reopened_repeat
                if (model_equal or catalogue_equal) and hasattr(reopened, 'select'):
                    tables, selectors = reopened_catalogue_order(original, written, reopened, format)
                    catalogue_rules.update(selectors)
                    if tables:
                        old_catalogue, new_catalogue = (dict(_source_rows(table, table.path)) if table is not None else {}
                                                        for table in tables)
                        catalogue_rules.update((path, CATALOGUE_ORDER_NOTICE)
                                               for path in old_catalogue.keys() | new_catalogue.keys()
                                               if old_catalogue.get(path) != new_catalogue.get(path))
                        if tables[0] is None:
                            a, b = (tree.select('/Library')[0] for tree in (original, written))
                            old_order, new_order = (dict(_node_facts(row, row.path, None))[row.path+'/@content'][2]
                                                    for row in (a, b))
                            category = ('element', 'Categories')
                            if new_order.count(category) == 1 and tuple(part for part in new_order if part != category) == old_order:
                                catalogue_rules[a.path+'/@content'] = CATALOGUE_ORDER_NOTICE
                    if format == 'libxml':
                        catalogue_rules.update(reopened_pattern_selection_keys(original, written, reopened))
                rules.update(catalogue_rules)
                if reopen_rules is not None:
                    reopen_rules.update(catalogue_rules)
            if projection is not None:
                rules.update(projection(original, written))
            if family == 'pcb' and format in ('asc', 'dipxml'):
                rules.update(pcb_serialized_filled_drawing_strokes(original, written, format=format, checked=rules))
            declarations = elixml_footprint_declarations(original, written) if format == 'elixml' else None
            if binary_footprint_projection is not None:
                rules.update(binary_footprint_projection(original, written, declarations=declarations, checked=rules))
            if (family, format) == ('pcb', 'dipxml'):
                printed = {path for path, rule in rules.items() if rule == PCB_XML_TRACE_PRECISION}
                rules.update(pcb_xml_unpaired_route_indices(original, written, printed_positions=printed))
            if format == 'elixml':
                rules.update(elixml_serialized_pad_keys(original, written, coordinate_rules=rules))
            if (family, format) == ('schematic', 'asc'):
                rules.update(reference_unused_asc_global_label(original, written))
            if (family, format) == ('pcb', 'asc'):
                rules.update(pcb_asc_settings_order_after_omissions(original, written, rules))
                rules.update(pcb_asc_placed_pad_field_order(original, written, rules))
                rules.update(pcb_asc_routing_fields(original, written, point_rules=rules))
                rules.update(_pcb_asc_cached_paste_point_tags(original, written))
                rules.update(_pcb_asc_symbol_only_port_pad_padding(original, written))
            old_tables = new_tables = None
            if (family, format) == ('pcb', 'asc'):
                old_tables, new_tables, original_paths, drawing_rules = _pcb_asc_placed_drawing_rows(original, written, texts)
                rules.update(drawing_rules)
                old_cache, new_cache, cache_paths, cache_rules = _pcb_asc_cached_drawing_rows(original, written, rules)
                old_tables.update(old_cache)
                new_tables.update(new_cache)
                for paths, cache in zip(original_paths, cache_paths, strict=True):
                    paths.update(cache)
                rules.update(cache_rules)
                for first, last, matches, checked in _pcb_asc_cached_pad_table_pairs(
                        original, written, editor_reference=pcb_editor_reference):
                    old_nodes, new_nodes, rules = _align_design_catalogue_rows(
                        first, last, matches, rules, kind='cl_Pad', separate_unmatched=True)
                    rules.update(checked)
                    old_rows, new_rows, original_paths = _project_catalogue_rows(
                        first, last, old_nodes, new_nodes, original_paths, kind='cl_Pad', include_positions=False)
                    old_tables[first.path], new_tables[last.path] = old_rows, new_rows
            elif (family, format) == ('pcb', 'dipxml'):
                old_tables, new_tables, fill_rules = compressed_fill_rows(original, written, projection=fill_projection)
                rules.update(fill_rules)
                footprint_sharing = _xml_footprint_sharing(original, written, _pcb_xml_patterns_by_users)
            elif format == 'asc' and family in ('component', 'pattern'):
                if family == 'component' and _standalone_asc_header_matches(original, written, family):
                    if first_save_models is not None:
                        unattached_asc = unattached_component_footprints(*first_save_models)
                    if unattached_asc:
                        rules.update(_standalone_asc_unattached_defaults(original, written, unattached_asc))
                def same_footprint(owner):
                    return model_equal or (model_agrees is not None and model_agrees(owner))

                if (family == 'component' and first_save_models is not None
                        and _standalone_asc_header_matches(original, written, family)):
                    rules.update(_standalone_asc_empty_extent_defaults(
                        original, written, source_model=first_save_models[0], saved_model=first_save_models[1],
                        model_agrees=same_footprint))
                rules.update(standalone_asc_compatibility(original, written, family, rules, same_footprint))
                if reopened_asc is not None and _standalone_asc_header_matches(original, written, family):
                    def measure_fiducial_extent(owner):
                        footprint = reopened_asc.one(owner)
                        mask = _diptrace_native._standalone_xml_footprint_bounds(footprint, attached=True)
                        body = lib.pattern_bounds(footprint)
                        return (mask, body) if mask is not None and body is not None else None

                    # The verified mask envelope explains these extents more
                    # specifically than matching the earlier stored size.
                    rules.update(asc_fiducial_extents(
                        original, written, attached=family == 'component', model_agrees=same_footprint,
                        measure=measure_fiducial_extent, omitted_asc_slots=omitted_asc_slots))
                scope = ('/Library/Components/Component/Pattern' if family == 'component'
                         else '/Library/Patterns/Pattern')
                old_tables, new_tables, original_paths, rules = _standalone_asc_rows(
                    original, written, scope, family, rules,
                    model_equal=model_equal or (model_agrees is not None and model_agrees()), model_agrees=model_agrees,
                    unattached=unattached_asc, omitted_asc_slots=omitted_asc_slots)
            elif format in _STANDALONE_TYPES:
                footprint_matches = declarations.matches if declarations is not None else None
                retained = {path for path, rule in rules.items() if rule == RETAINED_PADLESS_RULE
                            and isinstance(path, str) and footprint_declaration(path) == path}
                if declarations is not None:
                    first, last = declarations.before, declarations.after
                    old_nodes, new_nodes, rules = _align_design_catalogue_rows(
                        first, last, declarations.matches, rules, separate_unmatched=True)
                if format == 'elixml':
                    rules.update(_empty_elixml_pattern_categories(original, written, declarations))
                    rules.update(footprint_xml_field_layout(original, written, format, footprint_matches=footprint_matches,
                                                            checked=rules))
                    rules.update(_elixml_member_metadata(original, written))
                old_tables, new_tables, original_paths, rules, style_contours = _xml_pad_style_rows(
                    original, written, rules, model_rules, accept_unused_reference_styles=accept_unused_reference_styles,
                    footprint_matches=footprint_matches, merged_footprints=bool(declarations and declarations.omitted),
                    pad_style_projection=pad_style_projection, pad_style_source=pad_style_source)
                for path, rule in standalone_xml_footprint_length_rules(
                        original, written, format, footprint_matches=footprint_matches).items():
                    rules.setdefault(path, rule)
                if first_save_models is not None:
                    rules.update(standalone_xml_first_save_sizes(original, written, models=first_save_models,
                                                                 checked=rules, declarations=declarations))
                    rules.update(standalone_xml_dimension_rules(original, written, format, models=first_save_models,
                                                                footprint_matches=footprint_matches))
                symbol_save_frames = (elixml_symbol_save_frames(original, written, first_save_models)
                                      if format == 'elixml' else ())
                vertices = standalone_xml_drawing_vertices(original, written, format, footprint_matches=footprint_matches,
                                                           checked=rules, symbol_save_frames=symbol_save_frames,
                                                           verified_pad_keys=(declarations.verified_pad_keys
                                                                              if declarations else frozenset()))
                symbols = (elixml_symbol_projection(original, written, models=first_save_models,
                                                    save_frames=symbol_save_frames, checked=rules)
                           if format == 'elixml' else None)
                pads = standalone_xml_pad_projection(original, written, format, footprint_matches=footprint_matches)
                if declarations is not None:
                    old_rows, new_rows, original_paths = _project_catalogue_rows(first, last, old_nodes, new_nodes,
                                                                                 original_paths)
                    old_tables = {**(old_tables or {}), first.path: old_rows}
                    new_tables = {**(new_tables or {}), last.path: new_rows}
                    rules.update(declarations.rules)
                    for target, row in new_nodes.items():
                        if target not in old_nodes and row.path in retained:
                            rules.update((path, RETAINED_PADLESS_RULE) for path, _ in _source_rows(row, target))
                            rules[target+'/@position'] = RETAINED_PADLESS_RULE
                elif retained:
                    for path in retained - {row.path for row in original.select('/Library/Library/Patterns/Pattern')}:
                        rules.update((key, RETAINED_PADLESS_RULE) for key, _ in _source_rows(written.one(path), path))

                proofs = tuple(proof for proof in (pads, vertices, symbols, style_contours) if proof is not None)
                if declarations is not None or proofs:
                    def path_projection(path):
                        if declarations is not None and footprint_declaration(path) in declarations.omitted:
                            return REMOVED_FOOTPRINT_RULE
                        for proof in proofs:
                            if rule := proof(path):
                                return rule
                if retained_drawings:
                    drawing_tables, original_paths, rules = _retained_xml_drawing_rows(
                        retained_drawings, new_nodes if declarations is not None else None, original_paths, rules)
            if format in ('dchxml', 'dipxml'):
                if format == 'dchxml':
                    footprint_sharing = _xml_footprint_sharing(original, written, _schematic_xml_patterns_by_users)
                rules.update(project_xml_cached_pin_fields(original, written, models=first_save_models))
                rules.update(project_xml_catalogue_ids(original, written))
                placements = schematic_xml_placement_pairs(original, written) if format == 'dchxml' else None
                components = (schematic_xml_component_pairs(original, written, placement_pairs=placements[2] if placements else ())
                              if format == 'dchxml' else None)
                catalogue = _design_xml_pattern_pairs(original, written, removed=duplicate_footprints)
                patterns = catalogue[2] if catalogue else ()
                legacy_schematic = (format == 'dchxml' and all(
                    tree.metadata.get('source_version') == '4.3.0.5' for tree in (original, written)))
                legacy_schematic_reference = legacy_schematic and schematic_binary_reference
                legacy_aliases, footprint_redirects = (), ()
                if legacy_schematic and components is not None:
                    legacy_aliases, redirects, footprint_redirects = schematic_xml_active_symbol_reuse(
                        original, written, *components, patterns, legacy_proofs=rules, already_compared=duplicate_components)
                    rules.update(redirects)
                    if first_save_models is not None:
                        retained_sizes, selectors = schematic_xml_retained_selection_sizes(
                            original, written, *components, patterns, first_save_models, proofs=rules)
                        rules.update(retained_sizes)
                        footprint_redirects = (*footprint_redirects, *selectors)
                if catalogue:
                    first, last, patterns = catalogue
                    removed = [(row, DUPLICATE_STYLE_RULE) for row in duplicate_footprints]
                    if format == 'dipxml':
                        rules.update(_pcb_xml_footprint_style_keys(original, written, patterns))
                    if format == 'dchxml':
                        matches, shared, merge_rules = schematic_xml_footprint_merges(
                            original, written, first, last, patterns, components[2] if components else (),
                            proofs=rules, footprint_redirects=footprint_redirects)
                        patterns.extend(matches)
                        removed.extend((row, MERGED_FOOTPRINT_RULE) for row in shared)
                        rules.update(merge_rules)
                        rules.update(schematic_xml_footprint_serialized_frames(original, written, patterns))
                    if aligned := _align_design_catalogue_rows(first, last, patterns, rules, separate_unmatched=bool(removed)):
                        old_nodes, new_nodes, rules = aligned
                        old_rows, new_rows, original_paths = _project_catalogue_rows(first, last, old_nodes, new_nodes,
                                                                                     original_paths)
                        old_tables = {**(old_tables or {}), first.path: old_rows}
                        new_tables = {**(new_tables or {}), last.path: new_rows}
                        for row, rule in removed:
                            rules.update((path, rule) for path, _ in _source_rows(row, row.path))
                            rules[row.path+'/@position'] = rule
                if styles := project_xml_pad_style_matches(
                        original, written, patterns, complete_only=format == 'dchxml' and not legacy_schematic_reference,
                        verified_keys=rules if legacy_schematic_reference else None):
                    old_styles, new_styles, original_paths, rules, _ = _xml_pad_style_rows(
                        original, written, rules, model_rules, footprint_matches=patterns,
                        correspondence=styles, source_paths=original_paths)
                    old_tables = {**(old_tables or {}), **old_styles}
                    new_tables = {**(new_tables or {}), **new_styles}
                if format == 'dipxml':
                    if pcb_caption_proof:
                        rules.update(_pcb_retained_reference_caption_rows(original, written, patterns, pcb_caption_proof))
                    rules.update(pcb_project_pad_settings(original, written, patterns, models=first_save_models))
                    if first_save_models is not None:
                        _, outline = pcb_xml_board_outline_display(*first_save_models, source_wire=original, saved_wire=written)
                        rules.update(outline)
                path_projection, drawing_fields = project_xml_drawing_fields(original, written, patterns,
                                                                            models=first_save_models)
                rules.update(drawing_fields)
                if format == 'dchxml' and components is None:
                    rules.update(schematic_xml_text_drawing_angles(original, written))
                elif components is not None:
                    first, last, matches = components
                    removed = [(row, ACTIVE_SYMBOL_REUSE_RULE) for row in legacy_aliases]
                    retained = {row.path: rules[row.path] for row in last.children('Component')
                                if rules.get(row.path) in (RETAINED_ORIGIN_RULE, PLACED_SELECTION_SIZE_RULE)}
                    if retained:
                        matches = [(old, new) for old, new in matches if new.path not in retained]
                    if original.metadata.get('source_version') == '5.3.5.1':
                        extra, shared, selectors = schematic_xml_shared_symbols(
                            original, written, first, last, matches, patterns)
                        matches.extend(extra)
                        rules.update(selectors)
                        active_aliases, redirects, _ = schematic_xml_active_symbol_reuse(
                            original, written, first, last, matches, patterns)
                        rules.update(redirects)
                        removed.extend((row, SHARED_SYMBOL_RULE) for row in shared)
                        removed.extend((row, ACTIVE_SYMBOL_REUSE_RULE) for row in active_aliases)
                    elif legacy_schematic and (legacy_schematic_reference or first_save_models is not None):
                        rules.update(schematic_xml_component_style_keys(
                            original, written, matches, patterns, footprint_proofs=rules, models=first_save_models))
                    moved = bool(removed or retained) or any(a.path != b.path for a, b in matches)
                    rules.update(schematic_xml_text_drawing_angles(original, written, matches if moved else None))
                    if moved:
                        old_nodes, new_nodes, rules = _align_design_catalogue_rows(
                            first, last, matches, rules, kind='Component', separate_unmatched=bool(removed or retained))
                        old_rows, new_rows, original_paths = _project_catalogue_rows(first, last, old_nodes, new_nodes,
                                                                                     original_paths, kind='Component')
                        old_tables = {**(old_tables or {}), first.path: old_rows}
                        new_tables = {**(new_tables or {}), last.path: new_rows}
                        for row, rule in removed:
                            rules.update((path, rule) for path, _ in _source_rows(row, row.path))
                            rules[row.path+'/@position'] = rule
                        added = {path: row for path, row in new_nodes.items() if row.path in retained}
                        for path, row in added.items():
                            rule = retained[row.path]
                            rules.update((field, rule) for field, _ in _source_rows(row, path))
                            rules[path+'/@position'] = rule
                        added_rules = {retained[row.path] for row in added.values()}
                        if len(added_rules) == 1 and set(new_nodes) == old_nodes.keys() | added.keys():
                            rules[first.path+'/@content'], = added_rules
                if placements:
                    first, last, matches = placements
                    if matches:
                        rules.update(schematic_xml_placed_pin_net_keys(original, written, matches))
                    if aligned := _align_design_catalogue_rows(first, last, matches, rules, kind='Part'):
                        old_nodes, new_nodes, rules = aligned
                        old_rows, new_rows, original_paths = _project_catalogue_rows(first, last, old_nodes, new_nodes,
                                                                                     original_paths, kind='Part')
                        old_tables = {**(old_tables or {}), first.path: old_rows}
                        new_tables = {**(new_tables or {}), last.path: new_rows}
            if schematic_net_order is not None and (nets := _schematic_xml_net_pairs(original, written, schematic_net_order)):
                first, last, matches = nets
                if aligned := _align_design_catalogue_rows(first, last, matches, rules, kind='Net'):
                    old_nodes, new_nodes, rules = aligned
                    old_rows, new_rows, original_paths = _project_catalogue_rows(first, last, old_nodes, new_nodes,
                                                                                 original_paths, kind='Net')
                    old_tables = {**(old_tables or {}), first.path: old_rows}
                    new_tables = {**(new_tables or {}), last.path: new_rows}
            asc_route_comparison = (family, format) == ('schematic', 'asc') and model_agrees is None
            verified_repeat = asc_route_comparison and model_equal and hasattr(reopened_repeat, 'select')
            if asc_route_comparison and (first_save_models is not None or verified_repeat):
                reopened = first_save_models[1] if first_save_models is not None else reopened_repeat

                @lru_cache(maxsize=1)
                def asc_routes_agree():
                    if model_equal:
                        return asc_owner_model_agreement(())
                    a, b = model_changes(*first_save_models)
                    return asc_owner_model_agreement(path for path in a.keys() | b.keys() if a.get(path) != b.get(path))

                def model_agrees(owner, reconciled=None, *, targets=None, **requirements):
                    if reconciled or requirements or not asc_routes_agree()(owner):
                        return False
                    matches = reopened.select(owner)
                    return len(matches) == 1 and all(getattr(matches[0].get(field), 'path', None) == target
                                                    for field, target in (targets or {}).items())

            if family == 'schematic' and model_agrees is not None:
                for first, last, table_rule, modeled, saved, selectors in compare_point_tables(
                        original, written, format, model_agrees, verified_repeat=verified_repeat):
                    if model_rules is not None:
                        rule = ROUTE_XML_SCALE if table_rule in (None, ROUTE_POINT_COMPACTION) else table_rule
                        model_rules.update(dict.fromkeys(modeled, rule))
                    for path, rule in selectors:
                        rules.setdefault(path, rule)
                    if table_rule:
                        a, b = (dict(_source_rows(table, table.path)) for table in (first, last))
                        for path in a.keys() | b.keys():
                            if a.get(path) != b.get(path):
                                rules.setdefault(path, table_rule)
                    else:
                        for index, field in saved:
                            rules.setdefault(f'{last.path}/Point[{index}]/{field}[1]/@0', ROUTE_XML_SCALE)
            elif (family, format) == ('schematic', 'dchxml') and (
                    first_save_models is not None or (model_equal and hasattr(reopened_repeat, 'select'))):
                reopened = first_save_models[1] if first_save_models is not None else reopened_repeat
                original_model = None if model_equal else first_save_models[0]
                route_rules = schematic_unchanged_xml_route_fields(
                    original, written, reopened=reopened, original=original_model,
                    repeated=reopened_repeat is not None, reopen_rules=reopen_rules)
                for path, rule in route_rules.items():
                    rules.setdefault(path, rule)
            expected, generated = source_rows(original, old_tables), source_rows(written, new_tables)
            if drawing_tables is not None:
                expected, generated = (_overlay_drawing_rows(expected, drawing_tables[0]),
                                       _overlay_drawing_rows(generated, drawing_tables[1]))
        else:
            expected, generated = tokens
    exact_projection_rule = None
    if (asc_after_binary_omission is not None and after == asc_after_binary_omission
            and format == 'asc' and family in ('component', 'pattern')):
        exact_projection_rule = 'standalone-asc-carried-binary-omission'
    result = compare_ordered(expected, generated, tolerance=tolerance, include_differences=include_differences,
                             projection_rules=rules, source_paths=original_paths, exact_projection_rule=exact_projection_rule,
                             path_projection=path_projection)
    result['bytes_equal'] = identical
    if declared_units is not None:
        result['declared_units'] = declared_units
    if footprint_sharing is not None:
        result['footprint_sharing'] = footprint_sharing
    if not identical and not result['counts']:
        result['byte_difference_accepted_by'] = 'equivalent-text-presentation'
    return result


class ReferenceHeaderError(ValueError):
    def __init__(self, message, identity):
        super().__init__(message)
        self.reference_identity = identity


@dataclass
class Reference:
    path: Path
    format: str
    version: int | str
    declaration: int | str
    candidates: tuple
    units: str | None
    data: bytes
    application: str | None = None

    @classmethod
    def load(cls, path, *, family, version=None, api=lib):
        path = Path(path)
        data = path.read_bytes()
        identity = api.input_identity(data)
        if identity.family is None or identity.format is None or identity.version is None:
            raise ReferenceHeaderError('could not identify the DipTrace reference format or version', identity)
        if identity.family != family:
            raise ValueError(f'{path}: reference family {identity.family!r} differs from {family!r}')
        capabilities = api.format_capabilities(identity.format, family=family)
        candidates = capabilities.output_versions_for(identity.version)
        if identity.format == 'asc' and version in capabilities.asc_application_versions:
            selected = capabilities.default_write_version
        else:
            selected = max(candidates) if version is None else capabilities.output_version(version)
        if selected not in candidates:
            raise ValueError(f'{path}: output schema {selected} does not match '
                             f'reference version {identity.version!r}')
        if not text_format(identity.format):
            return cls(path, identity.format, selected, identity.version, candidates, None, data)
        # Standalone ASC has fixed shared units rather than a display-unit
        # declaration. XML and placed-design ASC carry their chosen units.
        fixed_units = identity.format == 'asc' and family in ('pattern', 'component')
        if fixed_units:
            return cls(path, identity.format, selected, identity.version, candidates, None, data)
        try:
            units = (asc.top_level_arguments(data, 'Units') if identity.format == 'asc'
                     else (_xml_reference_units(data, identity.format),))
        except LookupError as error:
            # Keep the ASC lookup error available to direct Reference.load callers.
            error.reference_identity = identity
            raise
        except ValueError as error:
            raise ReferenceHeaderError(str(error), identity) from error
        if len(units) != 1 or not isinstance(units[0], str):
            raise ReferenceHeaderError('reference must declare its display units', identity)
        return cls(path, identity.format, selected, identity.version, candidates, units[0], data)

    def context(self, family, *, text_layout=None, project_dir=None, target_application=None, api=lib):
        # Match the reference's declared display units, without borrowing its
        # design data or substituting it for the supplied source model.
        settings = {}
        if self.units is not None:
            settings['units'] = self.units
        if text_layout is not None:
            settings['text_layout'] = text_layout
        if project_dir is not None:
            settings['project_dir'] = project_dir
        if target_application is not None:
            if self.format != 'asc' or family not in ('component', 'pattern'):
                raise ValueError('a reference application applies to component and pattern ASC exports')
            supported = api.format_capabilities(self.format, family=family).asc_application_versions
            if target_application not in supported:
                raise ValueError(f'unsupported {family} ASC reference application {target_application!r}')
            settings['target_application'] = target_application
        return api.export_context(self.format, family=family, **settings) if settings else None

    def check(self, generated, *, actual, family, tolerance, source_tolerance, report,
              include_differences=False, read_context=None, input_delta=None, project_dir=None,
              target_application=None, legacy_footprint_grid=None, legacy_footprint_frames=None,
              input_identity=None, input_data=None,
              measure_source=None, source_model=None, input_path=None, stable_legacy_schematic=False,
              first_save_labels=None, label_source_text=(), pin_label_notices=(), via_pad_notices=(), api=lib):
        # Share the source grid across the model and serialized comparisons.
        if legacy_footprint_grid is not None:
            legacy_footprint_grid = cache(legacy_footprint_grid)
        gc.collect()
        model, error = None, None
        left, right = {}, {}
        model_rules = {}
        source_paths = None
        labels = {}
        omitted_asc_slots = None
        retained_drawings = []
        verified_footprint_extents = {}
        inactive_candidates, drawing_reference = set(), None
        component_asc_midpoints = {}
        component_asc_empty_extents = {}
        frame_origins = {}
        unattached = set()
        positioned_groups = {}
        extent_bounds = {}
        symbol_extents = {}
        unreferenced_polygons = ()
        polygon_placement_measurements = {}
        pattern_catalogue = None
        pcb_blank_standalone_categories = None
        pcb_cached_headers = {}
        pcb_groups = {}
        pcb_checks = ()
        pcb_pours = ()
        pcb_caption_candidates = {}
        pcb_caption_proof = {}
        pcb_caption_frames = set()
        pcb_drawing_anchors = {}
        pcb_board_boxes = {}
        pcb_board_polygons = {}
        pcb_ratlines = ()
        pcb_asc_contour_proof = ()
        pcb_asc_pad_positions = {}
        pcb_xml_pad_positions = {}
        pcb_asc_cached_extents = {}
        pcb_asc_placed_extents = {}
        pcb_asc_fixed_refdes = {}
        pcb_xml_ratlines = ()
        schematic_categories = {}
        schematic_catalogue = None
        schematic_extents = {}
        schematic_asc_extents = {}
        schematic_legacy_frames = {}
        schematic_pins = {}
        schematic_pin_labels = {}
        origin_pin_bindings = set()
        schematic_net_order = None
        style_order = ()
        native_schematic = input_identity is not None and input_identity.format == 'dch'
        standalone_asc = self.format == 'asc' and family in ('component', 'pattern')
        legacy_component_asc = (standalone_asc and family == 'component' and input_identity is not None
                                and input_identity.format == 'eli'
                                and (self.application or target_application) == '4.3.0.5')
        standalone_xml = self.format in _STANDALONE_TYPES
        schematic_text = family == 'schematic' and self.format in ('asc', 'dchxml')
        pcb_dip_input = (family == 'pcb' and input_identity is not None
                         and (input_identity.family, input_identity.format) == ('pcb', 'dip')
                         and isinstance(input_identity.version, int))
        try:
            reference = api.parse(self.data, format=self.format, context=read_context, report=report,
                                  source=self.path, label=str(self.path))
            reference.validate()
            modern_schematic_xml = self.format == 'dchxml' and self.declaration == '5.3.5.1'
            align_order = family == 'schematic' and native_schematic and (self.format == 'dch' or modern_schematic_xml)
            matched, orders = (matched_schematic_reference_order(source_model, reference, actual)
                               if align_order else (reference, ()))
            if self.format == 'dchxml' and hasattr(matched, 'clone') and hasattr(actual, 'select'):
                matched, style_order = matched_schematic_supplemental_styles(matched, actual)
                orders = (*orders, *style_order)
            before = model_state(matched)
            del matched
            left, right = model_changes(before, actual)
            if standalone_xml and source_model is not None:
                inactive_candidates = {path.partition('/Shapes[1]/Shape[')[0] for path, fact in right.items()
                                       if path.endswith('/Type') and '/Pattern[' in path
                                       and '/Shapes[1]/Shape[' in path and fact == ('integer', '', 0)}
                if inactive_candidates:
                    drawing_reference = reference
            if orders:
                original_paths = {}
                paths = left.keys() | right.keys()
                paths.update(fact[2] for fact in left.values() if fact[0] == 'reference')
                for table, original, saved, to_reference in orders:
                    path = table+'/@order'
                    left[path], right[path] = ('order', '', original), ('order', '', saved)
                    original_paths.update((p, old) for p in paths if (old := remap_sibling_path(p, to_reference, table)) != p)
                    if modern_schematic_xml and table == '/Schematic[1]/Nets[1]':
                        schematic_net_order = original, saved
                source_paths = (original_paths, {})
            if standalone_asc and target_application == '5.3.5.1' and (left or right):
                retained, omitted_asc_slots = retained_asc_disabled_members(source_model, reference, actual,
                                                                             input_delta, family=family)
                model_rules.update(retained)
            if standalone_asc and family == 'component':
                load_wire = cache(lambda: asc.load_indexed_source(generated, library=True))
                symbol_rules, component_asc_midpoints = reference_component_asc_symbol_grid(
                    source_model, reference, actual, left, right, input_delta, load_wire,
                    load_reference=(lambda: asc.load_indexed_source(self.data, library=True)) if legacy_component_asc else None)
                model_rules.update(symbol_rules)
                load_wire.cache_clear()
            if family == 'schematic':
                model_rules.update(schematic_placement_angle_grid(left, right))
                if self.format == 'asc':
                    schematic_asc_extents = schematic_asc_extent_evidence(before, actual, left, right)
                if first_save_labels is not None and self.format == 'dch':
                    materialized, fonts = corroborated_schematic_labels(source_model, actual, input_delta, (left, right),
                        vector_font_default=self.version == 52 and reference.one('/Schematic')['PartFontVector'],
                        reference_model=before, reuse_empty_slots=True)
                    labels.update(dict.fromkeys(materialized, SCHEMATIC_DCH_MATERIALIZED_LABEL))
                    if input_identity is not None and input_identity.format == 'dch':
                        labels.update(corroborated_schematic_caption_edges(
                            source_model, actual, input_delta, (left, right), reference_model=before))
                    model_rules.update(fonts)
                if self.format == 'asc' and input_identity is not None and input_identity.format == 'dch':
                    model_rules.update(reference_route_handles(reference, actual, left, right, input_delta,
                                                               rule=ROUTE_POINT_COMPACTION))
                if self.format == 'dch' and input_identity is not None:
                    if input_identity.format == 'dch' and self.version >= 40 and source_model is not None:
                        model_rules.update(binary_caption_projection(before, actual, left, right,
                                                                     reference_source=source_model))
                        if has_legacy_schematic_drawing_coordinates(input_identity):
                            model_rules.update(reference_dch_footprint_grid_ties(actual, left, right, input_delta,
                                                                                input_data, legacy_source=source_model))
                    if input_identity.format in ('asc', 'dchxml'):
                        model_rules.update(reference_route_handles(reference, actual, left, right, input_delta,
                                                                   rule=DCH_COINCIDENT_ROUTE_POINT))
                    if input_identity.format == 'dchxml':
                        legacy_dch_reference = input_identity.version == '4.3.0.5' and self.version == 46
                        if legacy_dch_reference:
                            model_rules.update(reference_dch_retained_inherited_pad(
                                source_model, reference, actual, left, right, input_delta))
                        if input_data is not None:
                            model_rules.update(reference_dch_reserved_holes(source_model, reference, actual, left, right,
                                legacy_closing_slot=legacy_dch_reference,
                                load_wire=lambda: load_text_source(input_data, format='dchxml', family='schematic',
                                                                   retain_source=False)))
                        model_rules.update(
                            schematic_dch_empty_subfolder_indices(source_model, reference, actual, left, right, input_delta))
                        model_rules.update(reference_geometric_text_defaults(reference, actual, left, right, input_delta,
                                                                               input_data))
                        model_rules.update(reference_dch_recovery_defaults(reference, actual, left, right, input_delta,
                                                                          input_data, self.version))
                        if self.version >= 40:
                            model_rules.update(reference_dch_footprint_grid_ties(actual, left, right, input_delta, input_data))
            if self.format == 'dchxml':
                model_rules.update(dchxml_positional_pad_keys(before, actual, left, right))
                model_rules.update(schematic_xml_marking_model_angles(left, right))
                model_rules.update(schematic_xml_text_drawing_model_angles(before, actual, left, right))
                if native_schematic and self.declaration == '4.3.0.5':
                    origin_pin_bindings = verified_hidden_origin_pin_bindings(source_model, reference, actual, left, right)
                    if pin_label_notices:
                        schematic_pin_labels = reference_cached_pin_label_bindings(reference, left, right)
                    if input_delta is not None and source_model is not None:
                        schematic_legacy_frames = legacy_footprint_frame_models(reference, actual, left, right)
                    if self.units in LEGACY_DCHXML_LENGTH_PLACES:
                        schematic_extents = reference_dchxml_measured_extents(source_model, reference, actual, left, right)
                        schematic_pins = reference_placed_pin_bindings(source_model, reference, actual, left, right)
                    sheet_id_notices = {path for notice in getattr(report, 'notices', ())
                                        if notice.rule == NORMAL_SHEET_ID_NOTICE and notice.operation == 'export'
                                        and notice.format == 'dchxml' for path in notice.paths}
                    modeled, schematic_categories = reference_schematic_pattern_classifications(
                        source_model, reference, actual, left, right, sheet_id_notices=sheet_id_notices)
                    schematic_catalogue = reference_schematic_pattern_catalogue(
                        source_model, reference, actual, left, right, modeled)
                    model_rules.update(modeled)
                if self.version == 52:
                    model_rules.update(schematic_xml_footprint_model_frames(before, actual, left, right))
            if self.format == 'dipxml':
                model_rules.update(pcb_trace_point_defaults(left, right, 'dipxml', 'dipxml'))
                pcb_checks = unchanged_pcb_design_checks(reference, actual)
                pcb_pours = unchanged_pcb_pours_without_fill(reference, actual)
                if pcb_dip_input:
                    pcb_cached_headers = verify_pcb_cached_symbol_headers(source_model, reference, actual, left, right)
            if standalone_asc or (standalone_xml and self.units == 'inch' and input_delta is not None):
                frame_origins = footprint_frame_origins(before, actual, left, right)
            if standalone_xml and self.units == 'inch' and input_delta is not None:
                positioned_groups = footprint_group_members(reference, actual, left, right)
            if (standalone_asc and legacy_footprint_grid is not None) or (standalone_xml and self.units == 'inch'):
                extent_bounds = footprint_extent_bounds(reference, actual, left, right, api.pattern_bounds)
            if self.format == 'elixml' and self.units == 'inch':
                symbol_extents = reference_symbol_extent_bounds(reference, actual, source_model, left, right)
            if standalone_asc and family == 'component' and hasattr(actual, 'select'):
                unattached = unattached_component_footprints(reference, actual)
                component_asc_empty_extents = {
                    row.path: fields for row in reference.select('/Library/Components/Component/Pattern')
                    if (fields := _asc_empty_extent_fields(row))
                }
            if pcb_dip_input and self.format == 'dipxml' and self.declaration == '4.3.0.5':
                pcb_groups = pcb_xml_reference_group_state(source_model, reference, actual)
                unreferenced_polygons = pcb_xml_unreferenced_pad_polygons(left, right, source_model, reference, actual)
                polygon_placement_measurements = pcb_xml_polygon_placement_measurements(
                    source_model, reference, actual, left, right)
                model_rules.update(reference_pcb_classification_keys(source_model, reference, actual, left, right))
                pattern_catalogue = reference_pcb_pattern_catalogue(source_model, reference, actual, left, right)
                pcb_blank_standalone_categories = pcb_blank_standalone_category_evidence(source_model, reference, actual, right)
                if source_model is not None and input_delta is not None:
                    if self.units in ('mm', 'mil'):
                        pcb_xml_pad_positions = pcb_xml_pad_position_evidence(source_model, reference, actual, left, right)
                    pcb_caption_candidates = pcb_xml_retained_reference_markings(
                        source_model, reference, actual, left, right, getattr(read_context, 'font_layout', None))
                    if self.units in PCB_LEGACY_XML_RATLINE_PRINT_PLACES:
                        @cache
                        def generated_via_labels():
                            load_wire = lambda: load_text_source(generated, format='dipxml', family='pcb', retain_source=False)
                            placed = pcb_xml_placement_members(source_model, actual, *input_delta, load_wire,
                                                               terminal_stacks={}, dip_input=True)
                            return {path for path, rule in placed.items() if rule == PCB_XML_VIA_GENERATED_PAD_NUMBER}

                        pcb_xml_ratlines = pcb_xml_ratline_evidence(
                            source_model, reference, actual, left, right, input_delta, generated_via_labels)
            if pcb_dip_input and self.format == 'dipxml' and source_model is not None and input_delta is not None:
                pcb_drawing_anchors = pcb_xml_reference_drawing_anchors(reference, left, right)
                if self.declaration == '4.3.0.5' and self.units in ('mm', 'mil'):
                    pcb_board_boxes = pcb_reference_board_boxes(reference, left, right)
            if (pcb_dip_input and self.format == 'asc' and self.version == 53
                    and self.application == '4.3.0.5' and source_model is not None):
                pcb_board_boxes = pcb_reference_board_boxes(reference, left, right)
                pcb_board_polygons = pcb_asc_reference_board_polygons(source_model, reference, actual, left, right)
                pcb_ratlines = pcb_asc_ratline_evidence(source_model, reference, actual, left, right, input_delta,
                                                        getattr(report, 'notices', ()))
                pcb_asc_contour_proof = pcb_asc_contour_evidence(source_model, reference, actual, left, right)
                pcb_asc_pad_positions = pcb_pad_position_evidence(source_model, reference, actual, left, right)
                pcb_asc_cached_extents = pcb_asc_cached_extent_evidence(source_model, reference, actual, left, right)
                pcb_asc_placed_extents = pcb_asc_placed_extent_evidence(source_model, reference, actual, left, right)
                pcb_asc_fixed_refdes = pcb_asc_fixed_refdes_evidence(source_model, reference, actual, left, right)
            del reference, before
        except PROCESSING_ERRORS as failure:
            # Unsupported reference content is itself useful evidence. Keep
            # its direct syntax comparison even when model import cannot finish.
            error = str(failure)

        projection = None
        if (family, self.format) == ('schematic', 'asc'):
            def projection(original, written):
                modeled, serialized = schematic_asc_vector_caption_fonts(original, written, left, right)
                model_rules.update(modeled)
                serialized.update(schematic_asc_placement_angle_grid(original, written))
                modeled, wire = schematic_asc_extent_declarations(original, written, schematic_asc_extents,
                                                                    version=self.version)
                model_rules.update(modeled)
                serialized.update(wire)
                if (error is None and input_delta is not None and source_model is not None and stable_legacy_schematic
                        and has_legacy_schematic_drawing_coordinates(input_identity)):
                    modeled, wire = reference_legacy_asc_drawing_ties(original, written, left, right, input_delta,
                                                                      source_model)
                    model_rules.update(modeled)
                    serialized.update(wire)
                    if modeled:
                        extents = schematic_asc_extent_evidence(source_model, actual, left, right,
                                                                legacy_drawing_ties=modeled)
                        modeled, wire = schematic_asc_extent_declarations(original, written, extents,
                                                                            version=self.version)
                        model_rules.update(modeled)
                        serialized.update(wire)
                return serialized
        compare_saved = ()
        legacy_dip = False
        check_schematic_cache_print = False
        schematic_cache_aligned = False
        schematic_authored = source_model
        fill_projection = None
        if self.format == 'dchxml':
            def schematic_footprint_pads(original, written, left, right, input_delta):
                return dchxml_footprint_pad_projection(original, written, left, right, input_delta,
                                                       native_input=native_schematic, cached_aligned=schematic_cache_aligned)

            def schematic_footprint_drawings(original, written, left, right, input_delta):
                return reference_schematic_footprint_drawing_lengths(original, written, left, right, input_delta,
                                                                     cached_aligned=schematic_cache_aligned)

            def schematic_footprint_settings(original, written, left, right, input_delta):
                return reference_schematic_footprint_settings(original, written, left, right, input_delta,
                                                              models=(schematic_authored, actual),
                                                              cached_aligned=schematic_cache_aligned)

            def schematic_recovery_switches(original, written, left, right, input_delta):
                return reference_schematic_recovery_switches(original, written, left, right, input_delta,
                                                              cached_aligned=schematic_cache_aligned)

            def schematic_footprint_extents(original, written, left, right, input_delta):
                return reference_dchxml_recomputed_extents(original, written, left, right, schematic_extents, model_rules,
                                                           cached_aligned=schematic_cache_aligned)

            def schematic_footprint_pad_keys(original, written, left, right, input_delta):
                if not schematic_cache_aligned:
                    return {}, {}
                return reference_compacted_cached_pad_keys(original, written, left, right,
                                                            authored=schematic_authored, actual=actual)

            def schematic_cached_geometry(original, written, left, right, input_delta):
                return reference_schematic_cached_geometry(original, written, left, right, input_delta, actual=actual,
                                                           cached_aligned=schematic_cache_aligned)

            def schematic_cached_pin_labels(original, written, left, right, _):
                if not schematic_cache_aligned:
                    return {}, {}
                return reference_cached_xml_pin_labels(original, written, left, right, authored=schematic_authored,
                                                       actual=actual, bindings=schematic_pin_labels,
                                                       notices=pin_label_notices, input_path=input_path)

            compare_saved = (schematic_footprint_pads,)
            if native_schematic:
                compare_saved += (partial(reference_schematic_xml_setting_widths, original=source_model),)
            if native_schematic and self.declaration == '4.3.0.5':
                compare_saved += (partial(reference_schematic_hidden_origins, pin_matches=origin_pin_bindings),
                                  partial(reference_schematic_net_class_print, original=source_model, actual=actual),
                                  schematic_footprint_drawings, schematic_footprint_settings, schematic_footprint_extents,
                                  schematic_recovery_switches,
                                  schematic_footprint_pad_keys,
                                  schematic_cached_pin_labels,
                                  partial(reference_schematic_marking_fields, source_model=source_model, actual=actual),
                                  partial(reference_placed_xml_pin_print, source_model=source_model, actual=actual,
                                          verified=schematic_pins))
            if native_schematic and self.units in SCHEMATIC_SYMBOL_PRINT_UNITS.get(self.declaration, ()):
                compare_saved += (partial(reference_placed_schematic_drawings, source_model=source_model, actual=actual,
                                          pin_matches=origin_pin_bindings),
                                  schematic_cached_geometry)
                check_schematic_cache_print = True
        elif self.format == 'dipxml':
            if pcb_dip_input:
                compare_saved = (partial(pcb_xml_reference_placed_template_defaults, original=source_model),
                                 partial(_reference_pcb_cached_template_metadata, original=source_model))
            compare_saved += (
                pcb_xml_preserved_drawing_lines, partial(pcb_xml_reference_pad_fields, native_input=pcb_dip_input,
                                                         verified_templates=model_rules),
                partial(pcb_xml_reference_default_membership, original=source_model, actual=actual,
                        verified_pad_fields=model_rules),
                partial(reference_pcb_trace_precision, native_input=pcb_dip_input),
            )
            if pcb_xml_pad_positions:
                compare_saved += (partial(reference_pcb_xml_pad_positions, evidence=pcb_xml_pad_positions,
                                          verified=model_rules),)
            if pcb_blank_standalone_categories is not None:
                compare_saved += (partial(reference_pcb_blank_standalone_categories, evidence=pcb_blank_standalone_categories),)
            if pcb_dip_input:
                compare_saved += (pcb_xml_reference_inactive_neck_default, pcb_xml_pour_outline_precision,
                                  pcb_xml_board_outline_precision, pcb_xml_drc_size_limit_print,
                                  reference_pcb_xml_drc_clearance_print,
                                  partial(reference_pcb_xml_ratline_precision, evidence=pcb_xml_ratlines),
                                  reference_pcb_xml_differential_route_precision,
                                  reference_pcb_xml_differential_defaults,
                                  partial(reference_pcb_xml_board_drawing_precision, original=source_model,
                                          actual=actual, reference_boxes=pcb_board_boxes),
                                  reference_pcb_xml_cached_footprint_vertices,
                                  reference_pcb_xml_cached_symbol_drawings, reference_pcb_xml_teardrop_geometry,
                                  reference_pcb_xml_placement_precision, reference_pcb_xml_stack_precision,
                                  reference_pcb_xml_board_setting_print, reference_pcb_xml_ring_print,
                                  reference_pcb_xml_table_print,
                                  partial(reference_pcb_xml_group_flag_defaults, groups=pcb_groups),
                                  reference_pcb_xml_mounting_hole_precision,
                                  partial(reference_pcb_xml_retained_footprint_holes, original=source_model, actual=actual),
                                  partial(pcb_xml_reference_cached_pin_labels, original=source_model, actual=actual),
                                  partial(pcb_xml_reference_obround_contours, original=source_model),
                                  partial(pcb_xml_reference_polygon_contours, original=source_model,
                                          verified_templates=model_rules,
                                          unreferenced=unreferenced_polygons,
                                          placement_measurements=polygon_placement_measurements),
                                  partial(reference_pcb_inactive_pad_contours, original=source_model, verified=model_rules),
                                  partial(reference_pcb_placed_xml_drawings, original=source_model, actual=actual,
                                          anchors=pcb_drawing_anchors,
                                          caption_owners={path.partition('/Pattern[1]/')[0] for path in pcb_caption_candidates},
                                          caption_frames=pcb_caption_frames),
                                  reference_pcb_legacy_placement_options,
                                  partial(reference_pcb_legacy_grid_alignment, original=source_model),
                                  reference_pcb_legacy_net_teardrops,
                                  partial(reference_pcb_via_style_lengths, original=source_model, actual=actual),
                                  partial(reference_pcb_static_via_template_drills, original=source_model, actual=actual),
                                  partial(reference_pcb_static_via_defaults, original=source_model, actual=actual,
                                          verified=model_rules),
                                  partial(reference_pcb_legacy_pad_styles, verified_labels=model_rules))
                if error is None and input_delta is not None and self.declaration == '5.3.5.1':
                    def fill_projection(old, new, first, saved):
                        modeled, serialized = reference_fill_precision(old, new, first, saved, left, right, input_delta)
                        model_rules.update(modeled)
                        return serialized
        elif self.format == 'asc' and family == 'pcb' and self.version == 53:
            compare_saved = (pcb_asc_pad_angle_precision, pcb_asc_clearance_precision,
                             pcb_asc_fill_precision,
                             partial(pcb_asc_trace_precision, legacy_tuning=pcb_dip_input and self.application == '4.3.0.5'),
                             pcb_asc_teardrop_precision,
                             pcb_asc_placement_angle_precision, pcb_asc_reference_empty_placed_suppliers)
            legacy_dip = pcb_dip_input and input_identity.version < 38
            if pcb_dip_input:
                compare_saved += (reference_pcb_asc_differential_route_precision,
                                  partial(pcb_asc_net_rule_precision, actual=actual),
                                  partial(pcb_asc_legacy_placement_clearance, source_version=input_identity.version))
                if self.application in ('4.3.0.5', '4.9.5.0', '5.3.5.1'):
                    compare_saved += (partial(reference_pcb_asc_cached_symbol_drawings,
                                              original=source_model if self.application == '4.3.0.5' else None),
                                      reference_pcb_asc_cached_footprint_vertices)
                if self.application in ('4.3.0.5', '5.3.5.1'):
                    compare_saved += (partial(reference_pcb_asc_generated_marking_positions,
                                              original=source_model, actual=actual),)
                if self.application == '4.3.0.5':
                    def compare_pad_sizes(old, new, first, saved, delta):
                        independent_vias = set()
                        if via_pad_notices and source_model is not None:
                            proven = pcb_positional_placement_members(
                                source_model, actual, *delta, (), 'asc', lambda: new, source='dip',
                                verified_fields={}, reported_vias=via_pad_notices)
                            independent_vias = {path.removesuffix('/Standard') for path, rule in proven.items()
                                                if rule == PCB_ASC_VIA_PAD_INHERITANCE}
                        return pcb_asc_pad_size_precision(old, new, first, saved, delta, verified=model_rules,
                                                          independent_vias=independent_vias)

                    compare_saved += (pcb_asc_drc_size_limit_print, pcb_asc_class_rule_precision,
                                      partial(reference_pcb_asc_board_setting_print, actual=actual, verified=model_rules),
                                      compare_pad_sizes,
                                      partial(pcb_asc_round_drill_precision, verified=model_rules),
                                      partial(pcb_asc_pad_corner_precision, verified=model_rules),
                                      pcb_asc_via_style_precision, reference_pcb_asc_board_outline,
                                      partial(reference_pcb_asc_board_drawing_precision, original=source_model,
                                              actual=actual, reference_boxes=pcb_board_boxes,
                                              reference_polygons=pcb_board_polygons),
                                      partial(reference_pcb_asc_board_text_precision, original=source_model),
                                      partial(reference_pcb_asc_refdes_angles, original=source_model),
                                      partial(reference_pcb_asc_placement_precision, verified=model_rules),
                                      reference_pcb_asc_mounting_hole_precision, reference_pcb_asc_stack_precision,
                                      partial(reference_pcb_asc_placed_drawing_precision,
                                              original=source_model, actual=actual))
                    if pcb_asc_contour_proof:
                        compare_saved += (partial(reference_pcb_asc_pad_contours,
                                                  evidence=pcb_asc_contour_proof, verified=model_rules),)
                    if pcb_asc_pad_positions:
                        compare_saved += (partial(reference_pcb_asc_pad_positions, original=source_model,
                                                  actual=actual, evidence=pcb_asc_pad_positions, verified=model_rules),)
                    if pcb_asc_cached_extents:
                        compare_saved += (partial(reference_pcb_asc_cached_footprint_extents, original=source_model,
                                                  actual=actual, evidence=pcb_asc_cached_extents),)
                    if pcb_asc_fixed_refdes:
                        compare_saved += (partial(reference_pcb_asc_fixed_refdes_positions, original=source_model,
                                                  actual=actual, evidence=pcb_asc_fixed_refdes, verified=model_rules),)
                    if pcb_asc_placed_extents:
                        compare_saved += (partial(reference_pcb_asc_placed_footprint_extents, evidence=pcb_asc_placed_extents,
                                                  verified=model_rules),)
                    if pcb_ratlines:
                        compare_saved += (partial(reference_pcb_asc_ratline_precision, evidence=pcb_ratlines),)
        elif standalone_xml:
            compare_geometry = partial(standalone_xml_reference_geometry, frame_origins=frame_origins,
                                       positioned_groups=positioned_groups,
                                       native_input=input_identity is not None and input_identity.format in ('lib', 'eli'),
                                       extent_bounds=extent_bounds,
                                       measure_generated=lambda owner: api.pattern_bounds(actual.one(owner)),
                                       legacy_grid=legacy_footprint_grid, measure_source=measure_source,
                                       legacy_frames=legacy_footprint_frames, source_model=source_model,
                                       normalized_vertices=(input_identity is not None
                                                            and has_legacy_drawing_coordinates(input_identity)),
                                       symbol_extents=symbol_extents)
            compare_saved = (compare_geometry,)
            if self.format == 'elixml' and input_identity is not None and input_identity.format == 'eli':
                truncated_names = {path for notice in report.notices
                                   if notice.operation == 'export' and notice.format == 'elixml'
                                   and notice.rule == PIN_NAME_TERMINATOR for path in notice.paths}

                def truncated_name(path):
                    return (input_path(path) if input_path is not None else path) in truncated_names

                def component_xml_reference(original, written, left, right, input_delta):
                    fields, serialized_fields = _secondary_elixml_metadata(
                        original, written, left, right, source=source_model, actual=actual)
                    prefixes = {path for path in fields if path.endswith('/SymbolRefDes')}
                    modeled, printed = compare_geometry(original, written, left, right, input_delta,
                                                        retained_secondary_prefixes=prefixes)
                    frame, wire = reference_symbol_print_frame(original, written, left, right, input_delta,
                                                               source=source_model, saved=actual, covered=modeled.keys(),
                                                               truncated_name=truncated_name)
                    return frame | modeled | fields, wire | printed | serialized_fields

                compare_saved = (component_xml_reference,
                                 partial(reference_elixml_retained_padless, source=source_model, actual=actual))
            if self.format == 'elixml' and source_model is not None:
                compare_saved += (
                    partial(reference_elixml_retained_folders, source=source_model, actual=actual),
                    partial(reference_symbol_text_angle_print, source=source_model, saved=actual),
                )
        if pcb_dip_input and self.format in ('asc', 'dipxml'):
            compare_saved += (partial(pcb_reference_application_preferences, format=self.format, units=self.units),)
            application = self.application if self.format == 'asc' else self.declaration
            if application == '4.3.0.5':
                compare_saved += (partial(reference_pcb_legacy_layer_panel, format=self.format,
                                          source_version=input_identity.version),)
            if input_identity.version < 47 and application in ('4.3.0.5', '4.9.5.0'):
                compare_saved += (partial(pcb_reference_legacy_silk_clearance, format=self.format, units=self.units),)

        if error is None and (standalone_asc or pattern_catalogue is not None or pcb_cached_headers or pcb_checks or pcb_pours
                              or (input_delta is not None and compare_saved)):
            def projection(original, written):
                nonlocal input_delta, input_path, schematic_cache_aligned, schematic_authored
                pad_sources, contour_sources = {}, {}
                serialization_rules = pcb_xml_design_check_fields(original, written, pcb_checks)
                if drawing_reference is not None:
                    retained_drawings.extend(retained_xml_drawings(original, written, drawing_reference, actual,
                                                                   source_model, inactive_candidates))
                if component_asc_midpoints:
                    serialization_rules.update(reference_component_asc_midpoint_fields(original, written, component_asc_midpoints))
                if (legacy_component_asc and source_model is not None
                        and _standalone_asc_header_matches(original, written, family)):
                    agrees = asc_owner_model_agreement(path for path in left.keys() | right.keys()
                                                       if left.get(path) != right.get(path))
                    serialization_rules.update(reference_component_asc_declared_extents(
                        original, written, source=source_model, generated=actual, agrees=agrees))
                if component_asc_empty_extents and _standalone_asc_header_matches(original, written, family):
                    serialization_rules.update(_standalone_asc_empty_extent_defaults(
                        original, written, source_extents=component_asc_empty_extents, saved_model=actual,
                        model_agrees=model_agrees))
                if (standalone_asc and family == 'pattern' and target_application == '4.3.0.5'
                        and source_model is not None and input_identity is not None and input_identity.format == 'lib'):
                    serialization_rules.update(reference_pattern_asc_footprint_ratios(
                        original, written, source_model, model_agrees))
                serialization_rules.update(pcb_xml_pours_without_fill_fields(original, written, pcb_pours))
                if pcb_cached_headers:
                    modeled, wire = pcb_xml_cached_symbol_headers(original, written, pcb_cached_headers)
                    model_rules.update(modeled)
                    serialization_rules.update(wire)
                if schematic_categories:
                    serialization_rules.update(schematic_pattern_classification_wire(original, written, schematic_categories))
                if schematic_catalogue is not None:
                    declarations, modeled = schematic_catalogue
                    if wire := schematic_pattern_catalogue_wire(original, written, declarations):
                        model_rules.update(modeled)
                        serialization_rules.update(wire)
                if pattern_catalogue is not None:
                    declarations, saved, rule, modeled, implicit_vias = pattern_catalogue
                    if proof := reference_pcb_pattern_catalogue_wire(original, written, declarations, saved, implicit_vias):
                        tables, order = proof
                        model_rules.update(modeled)
                        for table in tables:
                            serialization_rules.update((path, rule) for path, _ in _source_rows(table, table.path))
                        if order is not None:
                            serialization_rules[order] = rule
                        if saved:
                            old, new = (_pcb_xml_patterns_by_users(tree) for tree in (original, written))
                            pairs = ((old[users], new[users]) for users in old.keys() & new.keys())
                            serialization_rules.update(reference_pcb_pattern_selector_keys(pairs, declarations, saved))
                if (family == 'schematic' and self.format == 'dchxml' and source_model is not None
                        and input_delta is not None and (left or right)):
                    alignment = verified_schematic_cache_order(source_model, actual, generated)
                    if alignment is not None:
                        projected, order_path, _, _, slots = alignment
                        schematic_authored = projected
                        input_delta = model_changes(projected, actual)
                        input_path = partial(remap_sibling_path, slots={new: old for old, new in slots.items()},
                                             table=order_path.removesuffix('/@order'))
                    if check_schematic_cache_print:
                        schematic_cache_aligned = alignment is not None or schematic_active_cache_order_matches(
                            source_model, actual)
                if native_schematic and self.format == 'dchxml' and input_delta is not None and source_model is not None:
                    input_delta, pad_sources = reference_compacted_pad_sources(
                        written, left, right, input_delta, authored=schematic_authored, actual=actual,
                        cached_aligned=schematic_cache_aligned)
                    modeled, wire = reference_legacy_footprint_frames(
                        original, written, left, right, authored=schematic_authored, readbacks=schematic_legacy_frames,
                        cached_aligned=schematic_cache_aligned)
                    model_rules.update(modeled)
                    serialization_rules.update(wire)
                if standalone_asc:
                    def generated_extent(owner):
                        return _diptrace_native._standalone_asc_footprint_bounds(actual.one(owner))

                    legacy_attached = (family == 'component' and input_identity is not None
                                       and has_legacy_drawing_coordinates(input_identity))
                    modeled, serialized = asc_footprint_frames(original, written, left, right, frame_origins,
                                                              attached=family == 'component',
                                                              legacy_grid=legacy_footprint_grid,
                                                              extent_bounds=extent_bounds,
                                                              measure_generated=generated_extent,
                                                              measure_source=measure_source, source_model=source_model,
                                                              legacy_attached=legacy_attached,
                                                              omitted_asc_slots=omitted_asc_slots,
                                                              legacy_frames=legacy_footprint_frames)
                    model_rules.update(modeled)
                    serialization_rules.update(serialized)
                if input_delta is not None:
                    for compare_projection in compare_saved:
                        modeled, serialized = compare_projection(original, written, left, right, input_delta)
                        model_rules.update(modeled)
                        serialization_rules.update(serialized)
                    if pcb_caption_candidates:
                        for path, text in pcb_caption_candidates.items():
                            owner = path.partition('/Pattern[1]/')[0]
                            if owner in pcb_caption_frames or all(
                                    left.get(field) == right.get(field) or field in model_rules
                                    for field in (owner+'/'+axis for axis in ('X', 'Y', 'Angle'))):
                                pcb_caption_proof[path] = text
                        caption_rules = dict.fromkeys(pcb_caption_proof, RECONSTRUCTED_REFERENCE_CAPTION)
                        model_rules.update(pcb_xml_reconstructed_marking_facts(
                            left, right, caption_rules, rule=RECONSTRUCTED_REFERENCE_CAPTION))
                    if input_identity is not None and (input_identity.format, self.format) in (
                            ('lib', 'libxml'), ('eli', 'elixml')):
                        modeled, serialized = _shared_polygon_style_sizes(original, written, left, right, source_model,
                                                                           actual, serialization_rules, model_rules)
                        model_rules.update(modeled)
                        serialization_rules.update(serialized)
                        stack_sizes, serialized = _shared_main_stack_sizes(original, written, left, right, source_model,
                                                                          actual, serialization_rules, model_rules)
                        model_rules.update(stack_sizes)
                        serialization_rules.update(serialized)
                        terminals, serialized = _shared_terminal_style_geometry(original, written, left, right, source_model,
                                                                                 actual, serialization_rules, model_rules)
                        model_rules.update(terminals)
                        serialization_rules.update(serialized)
                        if self.declaration == '4.3.0.5' and self.units == 'inch':
                            owners = {match['owner'] for path in terminals.keys() | stack_sizes.keys()
                                      if (match := _STANDALONE_BODY.match(path)) is not None}
                            owners.update(owner for layout in retained_drawings for owner in layout.owners)
                            verified_footprint_extents.update(_standalone_reference_extent_facts(
                                original, written, extent_bounds, owners, serialization_rules))
                    if schematic_cache_aligned:
                        modeled, serialized, contour_sources = reference_compacted_cached_contours(
                            original, written, left, right, authored=schematic_authored, actual=actual)
                        model_rules.update(modeled)
                        serialization_rules.update(serialized)
                        if contour_sources:
                            native, saved = map(dict.copy, input_delta)
                            for path, (_, fact) in contour_sources.items():
                                native.pop(path, None)
                                saved.pop(path, None)
                                if fact != right[path]:
                                    if fact is not None:
                                        native[path] = fact
                                    saved[path] = right[path]
                            input_delta = native, saved

                    if pad_sources or contour_sources:
                        def input_path(path, slot_path=input_path):
                            source = (contour_sources[path][0] if path in contour_sources
                                      else compacted_pad_source_path(path, pad_sources))
                            return slot_path(source) if slot_path is not None else source
                    if legacy_dip:
                        modeled, serialized = pcb_asc_legacy_pour_regions(original, written, left, right,
                                                                          input_delta, model_rules)
                        model_rules.update(modeled)
                        serialization_rules.update(serialized)
                return serialization_rules

        changed_paths = None

        def model_agrees(owner=None, reconciled=None, *, required=(), pins=(), targets=None, independent_fields=()):
            nonlocal changed_paths
            if changed_paths is None:
                changed_paths = sorted(path for path in left.keys() | right.keys()
                                       if left.get(path) != right.get(path))
            if owner is None:
                return all(path in model_rules for path in changed_paths)
            if required and any(reconciled[path] != (left.get(path), right.get(path)) for path in required):
                return False
            # ASC places symbol parts directly inside the component.
            prefix = asc_component_model_path(owner) + '/'
            start = bisect_left(changed_paths, prefix)
            # Coordinate and other model proofs can be added after the first
            # agreement query during the serialized comparison.
            # Separate symbol labels remain reviewable without preventing
            # correspondence of otherwise unchanged pins and drawing slots.
            while start < len(changed_paths) and changed_paths[start].startswith(prefix):
                path = changed_paths[start]
                if (path not in model_rules
                        and path[len(prefix):] not in ('SymbolName', 'SymbolRefDes', *independent_fields)
                        and (reconciled is None or reconciled.get(path) != (left.get(path), right.get(path)))):
                    return False
                start += 1
            if not schematic_text:
                return True
            matches = actual.select(owner)
            if not matches:
                return False
            record = matches[0]
            return (all(getattr(record.get(field), 'type', None) == 'Pin' for field in pins)
                    and all(getattr(record.get(field), 'path', None) == target for field, target in (targets or {}).items()))

        structure, structure_error, byte_fallback = None, None, None
        rules_without_structure = model_rules.copy()
        pad_style_source = (source_model if error is None and self.format == 'elixml'
                            and input_identity is not None and input_identity.format == 'eli' else None)
        try:
            structure = compare_serializations(self.data, generated, format=self.format, family=family,
                                               tolerance=source_tolerance, include_differences=include_differences,
                                               model_equal=error is None and left == right, projection=projection,
                                               model_agrees=model_agrees if error is None and (standalone_asc or schematic_text) else None,
                                               model_rules=model_rules, accept_unused_reference_styles=standalone_xml and error is None,
                                               fill_projection=fill_projection, unattached_asc=unattached,
                                               omitted_asc_slots=omitted_asc_slots,
                                               schematic_net_order=schematic_net_order,
                                               pcb_caption_proof=pcb_caption_proof,
                                               pcb_editor_reference=(error is None and pcb_dip_input
                                                   and self.application in ('4.3.0.5', '5.3.5.1')),
                                               pad_style_source=pad_style_source,
                                               retained_drawings=retained_drawings,
                                               reopened_asc=actual if error is None and self.format == 'asc'
                                               and family in ('component', 'pattern') else None,
                                               schematic_binary_reference=(error is None and self.format == 'dchxml'
                                                   and input_identity is not None and input_identity.format == 'dch'))
        except (ValueError, LookupError) as failure:
            if not text_format(self.format):
                raise
            structure_error = str(failure)
            model_rules = rules_without_structure
            # A damaged text body can still be located in the original bytes.
            # Keep those offsets separate from a completed syntax comparison.
            byte_fallback = compare_binary(self.data, generated, include_differences=include_differences)
        if error is None:
            try:
                if retained_drawings and structure_error is None:
                    a, b, retained_rules, slots = _retained_xml_model(drawing_reference, actual, retained_drawings)
                    model_rules = {path: rule for path, rule in model_rules.items()
                                   if (left.get(path), right.get(path)) == (a.get(path), b.get(path))}
                    model_rules.update(retained_rules)
                    left, right = a, b
                    paths = right.keys() | {fact[2] for fact in right.values() if fact[0] == 'reference'}
                    source_paths = {}, {p: original for p in paths if (original := _drawing_slot_path(p, slots)) != p}
                    if input_delta is not None:
                        reverse = {original: mapped for mapped, original in slots.items()}
                        input_delta = tuple({_drawing_slot_path(p, reverse):
                                             (*v[:2], _drawing_slot_path(v[2], reverse)) if v[0] == 'reference' else v
                                             for p, v in facts.items()} for facts in input_delta)

                    def input_path(path, prior=input_path):
                        original = _drawing_slot_path(path, slots)
                        return prior(original) if prior is not None else original

                if structure_error is None and verified_footprint_extents:
                    model_rules.update(_standalone_reference_derived_extents(
                        left, right, verified_footprint_extents, model_rules))
                if style_order and input_delta is not None and source_model is not None:
                    table = style_order[0][0]
                    path = table+'/@order'
                    roster = schematic_slot_order(source_model, table)
                    original_order = {path: ('order', '', roster)} if roster else {}
                    original, written = input_delta
                    input_delta = ChainMap(original_order, original), ChainMap({path: right[path]}, written)
                model = compare(left, right, tolerance=tolerance, include_differences=include_differences,
                                input_delta=input_delta, input_path=input_path, source_paths=source_paths,
                                projection_rules=model_rules)
            except PROCESSING_ERRORS as failure:
                error = str(failure)
        if first_save_labels is not None:
            if error is not None or structure_error is not None:
                labels = {}
            elif self.format == 'asc':
                fonts = {path for path, rule in model_rules.items() if rule == 'schematic-asc-vector-caption-font'}
                materialized, _ = corroborated_schematic_labels(source_model, actual, input_delta, (left, right),
                    asc_reference=True, verified_fonts=fonts, projected_source_text=label_source_text)
                labels = dict.fromkeys(materialized, SCHEMATIC_ASC_MATERIALIZED_LABEL)
            first_save_labels.append(labels)
        comparison = dict(path=str(self.path), format=self.format, version=self.version,
                          reference_version=self.declaration, matching_versions=self.candidates, reference_units=self.units,
                          model=model, model_error=error, serialized=structure,
                          bytes_equal=(structure or byte_fallback)['bytes_equal'],
                          status='review' if error is not None or structure_error is not None else status((model, structure)))
        if structure_error is not None:
            comparison.update(serialized_error=structure_error, byte_fallback=byte_fallback)
        if self.application is not None:
            comparison['reference_application'] = self.application
        context = {key: value for key, value in (('project_dir', project_dir), ('target_application', target_application))
                   if value is not None}
        if context:
            comparison['export_context'] = context
        return comparison
