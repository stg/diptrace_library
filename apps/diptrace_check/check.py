"""Check design conversions against supplied exports and repeated saves."""
import argparse
from contextlib import nullcontext
from dataclasses import replace
from decimal import Decimal, InvalidOperation
from functools import cache, partial
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory, TemporaryFile

import diptracelib as lib
from diptracelib import _diptrace_native
from diptracelib.common import asc
from diptracelib.source_syntax import load_text_source
from ..common.cli import Console, PROCESSING_ERRORS, add_report_argument, version_argument
from ..common.paths import require_distinct_paths
from .acceptance import (
    CACHED_LABEL_OPTIONS,
    COMPONENT_DISABLED_SYMBOL_NOTICE, COMPONENT_ELIXML_GEOMETRIC_FONT, COMPONENT_SYMBOL_HEADER_NOTICE,
    ELIXML_SAVED_EXTENT_PROFILES,
    FOOTPRINT_DISABLED_DIMENSION_NOTICE, FOOTPRINT_DISABLED_GROUP_NOTICE,
    FOOTPRINT_DISABLED_HOLE_NOTICE,
    NET_ID_OMISSION_NOTICES,
    NON_TEXT_DRAWING_CONTENT,
    PATTERN_LIB_PAD_DEFAULT_NOTICE, PATTERN_PARAMETER_OPTIONS, STANDALONE_ASC_PAD_DEFAULT_NOTICE, XML_PAD_DEFAULT_NOTICE,
    PCB_ASC_CACHE_SUPPLIER_DEFAULTS, PCB_ASC_PLACED_SUPPLIER_DEFAULTS, PCB_ASC_SECONDARY_DATASHEET,
    PCB_ASC_TITLE_BLOCKS_NOTICE, PCB_BINARY_DEFAULT_NOTICES,
    PCB_CONNECTED_LAYER_OMISSION, PCB_DIP_FILL_UNAVAILABLE,
    PCB_DRC_PROFILE_NAME, PCB_PREVIOUS_RULE_OMISSIONS,
    ACTIVE_ROUTE_SELECTION, CACHED_PIN_DELAY, PCB_ASC_CACHED_PIN_OPTIONS, PCB_DEFAULT_VIA_STYLE, PCB_XML_DEFAULT_NET_CLASS,
    PCB_GEOMETRIC_EMPTY_LINE, PCB_PLACED_PATTERN_PREFIX_DEFAULT,
    PCB_XML_ASSEMBLY_DEFAULT_NOTICE, PCB_XML_EMPTY_CACHED_SYMBOL_NOTICE, PCB_XML_FILL_RECALCULATION,
    SUPPLIER_PREFERENCE,
    RECONSTRUCTED_PATTERN_CATALOGUE, SCHEMATIC_ASC_CACHED_DATASHEET, SCHEMATIC_ASC_TITLE_BLOCKS_NOTICE,
    SCHEMATIC_INACTIVE_PAD_ASSIGNMENT, SCHEMATIC_PIN_LABEL_CONFLICT, SCHEMATIC_RESOURCE_OMISSIONS,
    SCHEMATIC_SUPPLIER_DEFAULT, SCHEMATIC_XML_ACTIVE_VIEWPORT, SCHEMATIC_XML_BASE_NAME, SCHEMATIC_XML_EMPTY_SUBFOLDER_INDEX,
    UNAVAILABLE_PAD_KEY, XML_VERIFICATION_NOTICES,
    asc_projected_text, component_asc_mirrored_header_text, component_symbol_header_omissions,
    dchxml_positional_pad_keys, disabled_library_projection,
    footprint_disabled_dimension_omissions,
    legacy_datasheet_styles, legacy_xml_default_membership,
    omitted_net_ids, omitted_schematic_resources,
    pcb_active_route_projection, pcb_asc_cache_supplier_defaults, pcb_asc_cached_datasheets, pcb_asc_placed_supplier_defaults,
    pcb_assembly_defaults,
    pcb_binary_projections, pcb_board_text_angle_grid, pcb_dip_secondary_datasheet_defaults,
    pcb_cached_label_omissions, pcb_cached_pin_delays, pcb_calculated_placement_extents,
    pcb_class_inheritance, pcb_default_via_style, pcb_dip_unavailable_fill, pcb_empty_cached_groups, pcb_empty_member_tables,
    pcb_xml_default_net_class,
    pcb_inherited_placement_clearance,
    pcb_omitted_drc_profile_name, pcb_omitted_geometric_line, pcb_omitted_placed_pattern_prefix, pcb_omitted_previous_rules,
    pcb_pad_angle_grid, pcb_placement_defaults, pcb_supplier_defaults, pcb_title_block_projection,
    pcb_dip_net_flag_defaults, pcb_positional_net_rule_grid, pcb_trace_point_defaults, pcb_unlinked_net_defaults,
    pcb_placement_angle_grid,
    pcb_xml_empty_cached_symbol_state, pcb_xml_empty_suppliers, pcb_xml_length_units, pcb_xml_marking_font_default,
    pcb_xml_omitted_calculated_fill, pcb_xml_omitted_connected_layer,
    pcb_xml_placed_template_metadata, pcb_xml_pour_outline_units, pcb_xml_repeated_placement_units,
    reconstructed_pattern_catalogue,
    schematic_active_sheet, schematic_asc_cached_datasheet, schematic_asc_empty_prices, schematic_asc_placement_angle_grid,
    schematic_asc_title_blocks, schematic_cached_pin_delays, schematic_inch_pin_length, schematic_pin_label_projection,
    schematic_placement_angle_grid,
    schematic_supplier_default, schematic_xml_active_viewport, schematic_xml_empty_subfolder_fields,
    schematic_xml_empty_subfolder_indices, viewport_scale_grid,
    schematic_xml_supplier_preferences,
    schematic_xml_base_name_projection,
    standalone_asc_footprint_grid, standalone_pad_default_membership,
    standalone_xml_drawing_omissions, standalone_xml_initial_footprint_geometry, standalone_xml_length_units,
    unavailable_pad_assignment,
    xml_footprint_parameter_omissions, xml_verification_omissions,
)
from .asc_frames import has_legacy_drawing_coordinates
from .cache_order import (
    PCB_XML_ACTIVE_CACHE_ORDER, SCHEMATIC_XML_ACTIVE_CACHE_ORDER, remap_sibling_path,
    PCB_XML_CACHE_SELECTION_NOTICE, pcb_xml_declaration_cache_links,
    schematic_xml_empty_cache_link_capacity, verified_pcb_cache_order, verified_schematic_cache_order,
)
from .comparison import compare, compare_models, model_changes, model_state
from .group_keys import PCB_XML_GROUP_ANCHOR, footprint_disabled_group_omissions, pcb_xml_group_anchors
from .component_symbol_geometry import (
    COMPONENT_XML_PIN_NAME_NOTICES, component_asc_symbol_grid, component_symbol_projection, elixml_repeated_symbol_models,
    library_xml_measured_save_fields,
)
from .coverage import reference_coverage
from .library_catalogue import (
    CATALOGUE_ORDER_NOTICE, CATALOGUE_RESOLUTION_NOTICES, catalogue_models_agree, projected_catalogue_selections,
)
from .library_dimensions import footprint_disabled_dimension_projection
from .library_holes import footprint_disabled_hole_omissions
from .pcb_asc_cache import SECONDARY_PATTERN_NOTICE, pcb_asc_secondary_patterns
from .pcb_asc_saved_frames import pcb_asc_saved_frames
from .pcb_board_dimensions import PCB_ASC_DIMENSION_MONOSPACE, PCB_ASC_DIMENSION_SELECTION, pcb_positional_board_dimensions
from .pcb_board_settings import (
    PCB_APPLICATION_PREFERENCES, PCB_ASC_BOARD_OMISSION_NOTICES, PCB_ASC_BORDER_ZONES, PCB_ASC_VIEWPORT,
    PCB_DIP_PANEL_SIDE_GAPS, PCB_NET_CLASS_PRIORITY, PCB_XML_OUTLINE_VISIBILITY, PCB_XML_ROUTING_OPTIONS,
    pcb_asc_board_setting_omissions, pcb_default_marking_axes, pcb_dip_application_preference_omissions,
    pcb_dip_board_defaults, pcb_dip_grid_ratio,
    pcb_dip_routing_defaults, pcb_dip_table_coordinate_grid, pcb_dip_through_via_style_grid,
    pcb_net_class_priority_projection, pcb_positional_board_lengths, pcb_positional_empty_board_tables,
    pcb_positional_panel_grid,
    pcb_xml_table_fields,
    pcb_positional_viewport,
    pcb_xml_board_selector_defaults, pcb_xml_empty_board_members, pcb_xml_omitted_outline_visibility,
    pcb_xml_omitted_routing_preferences, pcb_xml_panel_gap_defaults, pcb_xml_routing_setting_units,
    pcb_xml_sheet_length_units, pcb_xml_viewport_units,
)
from .pcb_classification import (
    PCB_INDEPENDENT_LIBRARY_NOTICE, omitted_pcb_pattern_catalogue, pcb_dip_empty_cache,
    pcb_xml_cached_symbol_category_names, pcb_xml_empty_catalogues, pcb_xml_inline_catalogues,
    pcb_xml_inline_classification_keys,
)
from .pcb_design_checks import (
    pcb_asc_drc_limit_grid, pcb_dip_empty_class_length_results,
    pcb_positional_design_check_grid, pcb_xml_design_check_units, pcb_xml_signed_drc_clearance_units,
)
from .pcb_footprint_metadata import (
    CACHED_PATTERN_METADATA, PLACED_PATTERN_METADATA, pcb_cached_footprint_metadata, pcb_placed_footprint_metadata,
)
from .pcb_drawing_precision import (
    PCB_ASC_CACHED_DRAWING_ANGLE, PCB_ASC_CACHED_TEXT_ANGLE, PCB_XML_BOARD_DRAWING_OPTIONS,
    PCB_XML_BOARD_DRAWING_RETURN_GRID,
    pcb_asc_cached_drawing_grid, pcb_asc_cached_symbol_drawing_grid, pcb_dip_cached_drawing_angle_grid,
    pcb_dip_board_drawing_grid,
    pcb_cached_symbol_drawing_geometry, pcb_placed_drawing_first_save, pcb_positional_board_drawings, pcb_positional_board_outline_grid,
    pcb_positional_placed_drawing_precision, pcb_positional_pour_fields, pcb_positional_teardrop_grid,
    pcb_xml_board_drawing_projection, pcb_xml_board_drawing_return, pcb_xml_board_outline_display, pcb_xml_placed_drawing_projection,
    pcb_xml_pour_settings, verified_dip_board_drawing_fields, verified_dip_drawing_vertices,
)
from .pcb_placement_precision import (
    ASC_FRAME_NOTICE, DIP_FRAME_NOTICE, pcb_asc_measured_save_extents, pcb_dip_ipc_anchor_grid, pcb_dip_pad_local_grid,
    pcb_dip_placement_frames,
    pcb_measured_placement_extents,
    pcb_positional_fixed_marking_grid, pcb_positional_footprint_lengths_grid, pcb_positional_model_offset_grid,
    pcb_positional_placed_holes, pcb_positional_placement_origins, pcb_xml_placement_return,
)
from .pcb_xml_placement_members import (
    PCB_ASC_VIA_PAD_INHERITANCE, PCB_XML_VIA_GENERATED_PAD_NUMBER, PCB_XML_PAD_INHERITANCE, pcb_asc_placed_anchors, pcb_positional_pad_details,
    pcb_positional_placement_members, pcb_xml_placement_members,
)
from .project_xml_cached_pins import (
    PCB_XML_UNAVAILABLE_PIN_PAD, pcb_xml_cached_symbol_lengths, pcb_xml_unavailable_pin_reprints,
)
from .project_xml_positions import SCHEMATIC_XML_PLACEMENT_FIELD_NOTICES, schematic_xml_omitted_placement_fields
from .pcb_fill import binary_fill_grid, fill_display_unit_projection, pcb_xml_empty_fill_segment_tables
from .pcb_generated_markings import (
    REFDES_POSITION as PCB_REFDES_POSITION, RULE as PCB_CALCULATED_MARKING_GEOMETRY,
    VECTOR_PROFILE_POSITION as PCB_VECTOR_PROFILE_POSITION,
    pcb_explicit_marking_defaults, pcb_materialized_markings, pcb_rebuilt_refdes_positions, pcb_vector_profile_positions,
)
from .pcb_stack_precision import pcb_asc_stack_material_grid, pcb_positional_layer_ring_grid
from .pcb_trace_precision import (
    initial_pcb_asc_differential_shields, initial_pcb_asc_net_defaults,
    initial_pcb_positional_trace_grid, initial_pcb_xml_differential_units,
    initial_pcb_xml_net_settings, initial_pcb_xml_trace_units,
    pcb_positional_ratline_grid, pcb_xml_ratline_units,
)
from .reference import (
    Reference, compare_serializations, component_asc_elixml_font_fields,
    pcb_asc_preferences_after_dip, pcb_asc_serialized_supplier_defaults, reuse_standalone_token_comparison,
    schematic_unchanged_xml_route_fields, text_format,
)
from .report_rows import DifferenceSpool, write_spooled_json
from .schematic_asc_cache import (
    FOOTPRINT_VARIANTS, SECONDARY_EMPTY_FOOTPRINT, SECONDARY_PAD_ASSIGNMENT, schematic_asc_secondary_cache,
)
from .schematic_asc_text_boxes import schematic_asc_text_box_projection
from .schematic_classification import NORMAL_SHEET_ID_NOTICE, schematic_xml_inline_catalogues, schematic_xml_normal_sheet_ids
from .schematic_drawing_defaults import (
    initial_dch_sheet_drawing_grid, initial_dch_symbol_drawing_grid, schematic_text_angle_grid,
    schematic_xml_setting_widths, xml_geometric_drawing_projection, xml_sheet_drawing_projections,
)
from .schematic_extents import (
    ASC_PAD_STANDARD_ORIENTATION, DEFAULT_PAD_SIDE, dchxml_blank_pad_boundaries, dchxml_default_pad_side,
    has_legacy_schematic_drawing_coordinates, initial_dch_footprint_grid, initial_dch_pad_projection, initial_dch_placed_symbol_grid,
    schematic_asc_placed_pad_boundaries, schematic_asc_saved_extents, schematic_default_pad_side_omissions,
    schematic_pad_grid_projection,
)
from .schematic_generated_labels import RULE as SCHEMATIC_DCH_MATERIALIZED_LABEL
from .schematic_generated_labels import (
    XML_MARKING_ATTRIBUTES, binary_caption_projection, binary_marking_family_projection,
    corroborated_schematic_caption_edges, corroborated_schematic_labels,
    dch_label_reference_coverage, has_dch_label_changes, reconstructed_schematic_xml_labels,
)
from .schematic_marking_precision import (
    SCHEMATIC_ANGLE_NORMALIZATION, initial_dch_marking_grid, schematic_xml_marking_model_angles,
    schematic_xml_text_drawing_model_angles,
)
from .schematic_pin_precision import (
    initial_dch_pin_grid, schematic_asc_pin_label_fields, schematic_asc_pin_label_return,
    schematic_dch_pin_label_receipts,
)
from .schematic_route_points import (
    XML_FREE_ENDPOINT, XML_REGION_OMISSION, initial_dch_route_geometry, initial_dchxml_route_units, projected_free_endpoints,
    schematic_xml_active_route_omissions, schematic_xml_net_class_lengths, schematic_xml_region_omissions,
)
from .schematic_xml_footprint_frames import (
    schematic_xml_footprint_model_frames, schematic_xml_measured_save_extents, schematic_xml_model_path_defaults,
)
from .schematic_xml_styles import schematic_xml_derived_hierarchy_targets, schematic_xml_non_block_ids
from .project_xml_inactive_members import (
    EMPTY_DRAWING_NOTICE, NOTICE as XML_INACTIVE_MEMBERS, PCB_POSITIONAL_CACHED_PAD_NOTICES,
    SCHEMATIC_BOUNDARY_HOLE,
    pcb_positional_cached_pad_keys, pcb_xml_cached_drawing_projection, pcb_xml_cached_footprint_projection,
    pcb_xml_terminal_stacks, project_xml_inactive_members, schematic_xml_hole_projections,
)
from .schematic_xml_pad_keys import (
    INACTIVE_CACHED_PAD_NOTICE, PAD_STANDARD_STYLE_NOTICE, dchxml_compacted_cache_pads, dchxml_unavailable_pin_keys,
    initial_dchxml_pad_geometry,
)
from .stability import (
    CycleStability, PCB_DIP_PLACEMENT_PROOFS, PCB_XML_MIXED_PLACEMENT,
    _standalone_binary_grid_rules,
    component_binary_pin_key_stability,
    pcb_placement_transition, pcb_wire_stability, repeated_pcb_placement_projection,
    schematic_asc_pin_label_stability, schematic_extent_stability,
    schematic_xml_grid_stability, standalone_grid_stability, standalone_asc_after_binary_options,
    standalone_asc_omission_stability, standalone_asc_restored_footprint_grid,
    standalone_xml_after_binary_options,
)


DEFAULT_TOLERANCE = Decimal(0)
_MEASURED_EXTENT_FORMATS = ('elixml', 'libxml')
_PCB_XML_MAIN_PAD_FALLBACK = 'xml-unnamed-pad-shape'


class CheckOptionsError(ValueError):
    """The selected output format/version is an invalid command option."""


def nonnegative(value):
    try:
        number = Decimal(value)
    except InvalidOperation as error:
        raise argparse.ArgumentTypeError('expected a finite nonnegative number') from error
    if not number.is_finite() or number < 0:
        raise argparse.ArgumentTypeError('expected a finite nonnegative number')
    return number


def output_capabilities(api, format, family):
    try:
        return api.format_capabilities(format, family=family)
    except (ValueError, NotImplementedError) as error:
        raise CheckOptionsError(str(error)) from error


def output_version(capabilities, version):
    try:
        return capabilities.output_version(version)
    except ValueError as error:
        raise CheckOptionsError(str(error)) from error


def output_profile(capabilities, requested):
    profile = dict(format=capabilities.format)
    if capabilities.format == 'asc' and requested in capabilities.asc_application_versions:
        profile.update(version=capabilities.default_write_version, target_application=requested)
    else:
        profile['version'] = output_version(capabilities, requested)
    return profile


def sequence_profiles(sequence, family, api):
    profiles = []
    for item in sequence.split(','):
        format, separator, version = item.strip().partition('@')
        if not format or (separator and (not version or '@' in version)):
            raise CheckOptionsError('use --cycle FORMAT[@VERSION],FORMAT[@VERSION]')
        capabilities = output_capabilities(api, format, family)
        requested = version_argument(version) if separator else None
        profiles.append(output_profile(capabilities, requested))
    if len({step['format'] for step in profiles}) < 2:
        raise CheckOptionsError('--cycle requires at least two different formats')
    return profiles


def save_and_reopen(current, previous, *, api, format, version, context, read_context, report, label,
                    first_conversion, wire_anchor=None):
    # Keep an independent guard for the writer. On the native path the guard
    # is another compact document rather than a full Python fact dictionary.
    guard = previous if isinstance(previous, dict) else current.clone()
    notice_start = len(report.notices)
    data = api.serialize(current, format=format, version=version, context=context, report=report, label=label)
    # Release a duplicate output buffer before reopening large exact repeats.
    if wire_anchor is not None and data == wire_anchor:
        data = wire_anchor
    before, after = model_changes(guard, model_state(current))
    if before != after:
        raise ValueError(f'{format}: saving modified the source model')
    del guard, before, after
    rebuilt = api.parse(data, format=format, context=read_context, report=report, label=label)
    rebuilt.validate()
    notice_owners = {}
    if first_conversion:
        repaired = {}
        import_rules = {PCB_REFDES_POSITION: PCB_REFDES_POSITION,
                        'pcb-generated-refdes-auto-position': PCB_VECTOR_PROFILE_POSITION,
                        PCB_NET_CLASS_PRIORITY: PCB_NET_CLASS_PRIORITY}
        for notice in report.notices[notice_start:]:
            if notice.format != format:
                continue
            if notice.operation == 'import' and (rule := import_rules.get(notice.rule)):
                paths = (path.removesuffix('/PriorityValue') for path in notice.paths) if rule == PCB_NET_CLASS_PRIORITY else notice.paths
                repaired.setdefault(rule, set()).update(paths)
            known_export = notice.operation == 'export' and (
                notice.rule in ('asc-text-sanitization', 'asc-text-encoding',
                                COMPONENT_SYMBOL_HEADER_NOTICE, FOOTPRINT_DISABLED_GROUP_NOTICE,
                                FOOTPRINT_DISABLED_HOLE_NOTICE, PCB_ASC_TITLE_BLOCKS_NOTICE, PCB_ASC_BORDER_ZONES,
                                PCB_ASC_SECONDARY_DATASHEET, PCB_NET_CLASS_PRIORITY,
                                *SCHEMATIC_XML_PLACEMENT_FIELD_NOTICES.values(),
                                *COMPONENT_XML_PIN_NAME_NOTICES, *PCB_ASC_BOARD_OMISSION_NOTICES,
                                *PCB_BINARY_DEFAULT_NOTICES)
                or (notice.severity == 'warning' and (notice.rule in (
                    'unresolved-pad-assignment', 'unresolved-cache-pin', 'unresolved-cached-pin', UNAVAILABLE_PAD_KEY,
                    INACTIVE_CACHED_PAD_NOTICE,
                    CACHED_LABEL_OPTIONS, SCHEMATIC_PIN_LABEL_CONFLICT, SCHEMATIC_INACTIVE_PAD_ASSIGNMENT,
                    COMPONENT_DISABLED_SYMBOL_NOTICE, COMPONENT_ELIXML_GEOMETRIC_FONT, FOOTPRINT_DISABLED_DIMENSION_NOTICE,
                    PCB_DRC_PROFILE_NAME, *PCB_PREVIOUS_RULE_OMISSIONS.values(),
                    SCHEMATIC_ASC_CACHED_DATASHEET, SCHEMATIC_ASC_TITLE_BLOCKS_NOTICE,
                    DEFAULT_PAD_SIDE, CACHED_PIN_DELAY, PCB_ASC_CACHED_PIN_OPTIONS, XML_INACTIVE_MEMBERS,
                    XML_PAD_DEFAULT_NOTICE, NORMAL_SHEET_ID_NOTICE, XML_REGION_OMISSION, XML_MARKING_ATTRIBUTES,
                    PCB_CONNECTED_LAYER_OMISSION, PCB_XML_OUTLINE_VISIBILITY, PCB_XML_ROUTING_OPTIONS, PATTERN_PARAMETER_OPTIONS,
                    PCB_XML_BOARD_DRAWING_OPTIONS,
                    FOOTPRINT_VARIANTS, SECONDARY_PAD_ASSIGNMENT, _PCB_XML_MAIN_PAD_FALLBACK,
                    PCB_INDEPENDENT_LIBRARY_NOTICE, PCB_APPLICATION_PREFERENCES, PCB_DIP_PANEL_SIDE_GAPS, PCB_XML_GROUP_ANCHOR,
                    PCB_ASC_DIMENSION_MONOSPACE, PCB_ASC_CACHED_TEXT_ANGLE, PCB_XML_PAD_INHERITANCE,
                    CACHED_PATTERN_METADATA, PLACED_PATTERN_METADATA, SECONDARY_PATTERN_NOTICE)
                    or (format in ('dchxml', 'dipxml', *_MEASURED_EXTENT_FORMATS) and notice.rule == NON_TEXT_DRAWING_CONTENT)
                    or (format == 'dchxml' and notice.rule == PAD_STANDARD_STYLE_NOTICE)
                    or notice.rule == CATALOGUE_RESOLUTION_NOTICES.get(format)
                    or notice.rule in NET_ID_OMISSION_NOTICES.values()
                    or notice.rule in SCHEMATIC_RESOURCE_OMISSIONS
                    or notice.rule in XML_VERIFICATION_NOTICES))
                or (notice.severity == 'info' and notice.rule in (
                    *PCB_PREVIOUS_RULE_OMISSIONS.values(), ACTIVE_ROUTE_SELECTION, PCB_ASC_CACHE_SUPPLIER_DEFAULTS,
                    PCB_ASC_PLACED_SUPPLIER_DEFAULTS, SECONDARY_EMPTY_FOOTPRINT, PCB_ASC_CACHED_DRAWING_ANGLE,
                    PCB_DEFAULT_VIA_STYLE, PCB_XML_DEFAULT_NET_CLASS, PCB_PLACED_PATTERN_PREFIX_DEFAULT,
                    PCB_XML_ASSEMBLY_DEFAULT_NOTICE, PCB_GEOMETRIC_EMPTY_LINE,
                    PCB_XML_ACTIVE_CACHE_ORDER, PCB_XML_CACHE_SELECTION_NOTICE,
                    PCB_XML_EMPTY_CACHED_SYMBOL_NOTICE, PCB_XML_FILL_RECALCULATION, PCB_XML_OUTLINE_VISIBILITY,
                    SUPPLIER_PREFERENCE, *PCB_POSITIONAL_CACHED_PAD_NOTICES.values(),
                    PCB_DIP_FILL_UNAVAILABLE, PCB_CALCULATED_MARKING_GEOMETRY, PCB_REFDES_POSITION,
                    PCB_VECTOR_PROFILE_POSITION,
                    RECONSTRUCTED_PATTERN_CATALOGUE, STANDALONE_ASC_PAD_DEFAULT_NOTICE, SCHEMATIC_ANGLE_NORMALIZATION,
                    SCHEMATIC_SUPPLIER_DEFAULT, SCHEMATIC_XML_ACTIVE_VIEWPORT, SCHEMATIC_XML_BASE_NAME,
                    SCHEMATIC_XML_EMPTY_SUBFOLDER_INDEX, SCHEMATIC_BOUNDARY_HOLE,
                    ASC_PAD_STANDARD_ORIENTATION, EMPTY_DRAWING_NOTICE, PCB_ASC_VIA_PAD_INHERITANCE,
                    ASC_FRAME_NOTICE, DIP_FRAME_NOTICE, PCB_ASC_DIMENSION_SELECTION, PCB_ASC_VIEWPORT)))
            lib_import = (notice.operation == 'import' and notice.severity == 'info'
                          and ((format == 'lib' and notice.rule == PATTERN_LIB_PAD_DEFAULT_NOTICE)
                               or (format in CATALOGUE_RESOLUTION_NOTICES and notice.rule == CATALOGUE_ORDER_NOTICE)))
            pcb_pin_import = (format == 'dipxml' and notice.operation == 'import' and notice.severity == 'warning'
                              and notice.rule == PCB_XML_UNAVAILABLE_PIN_PAD)
            if known_export or lib_import or pcb_pin_import:
                notice_owners.setdefault(notice.rule, set()).update(notice.paths)
        for rule in repaired.keys() & notice_owners.keys():
            notice_owners[rule].difference_update(repaired[rule])
    return data, rebuilt, model_state(rebuilt), notice_owners


def source_serialization(input_identity, input_data, format, version):
    if format == input_identity.format and (text_format(format) or version == input_identity.version):
        return input_data
    return None


def compare_step_serializations(expected, data, *, family, format, model_equal, options,
                                projection=None, repeated=None, phase=0, accept_unused_reference_styles=False,
                                pad_style_projection=None, binary_footprint_projection=None, output_context=None, requested_version=None,
                                first_save_models=None, reopened_repeat=None, model_agrees=None, omitted_asc_slots=None,
                                reopened_asc=None, reopen_rules=None, catalogue_equal=False, unattached_asc=(),
                                projection_model_rules=None):
    if expected is None:
        return None
    agreement = model_equal, catalogue_equal
    if repeated is not None and (last := repeated.get(phase)) is not None:
        baseline, saved, previous_agreement, comparison, verified_reopens, model_rules = last
        if expected is baseline and previous_agreement == agreement:
            reused = (comparison if saved == data else
                      reuse_standalone_token_comparison(expected, saved, data, format, comparison))
            if reused is not None:
                if reopen_rules is not None:
                    reopen_rules.update(verified_reopens)
                if projection_model_rules is not None:
                    projection_model_rules.update(model_rules)
                return reused
    settings = getattr(output_context, 'adapter_options', None) or {}
    requested_units = settings.get('units', 'mm') if format in _MEASURED_EXTENT_FORMATS else None
    comparison = compare_serializations(expected, data, format=format, family=family,
                                        model_equal=model_equal, projection=projection,
                                        pad_style_projection=pad_style_projection,
                                        binary_footprint_projection=binary_footprint_projection,
                                        accept_unused_reference_styles=accept_unused_reference_styles,
                                        requested_units=requested_units, requested_version=requested_version,
                                        requested_application=settings.get('target_application'),
                                        first_save_models=first_save_models, reopened_repeat=reopened_repeat,
                                        model_agrees=model_agrees, omitted_asc_slots=omitted_asc_slots, catalogue_equal=catalogue_equal,
                                        reopen_rules=reopen_rules, unattached_asc=unattached_asc,
                                        reopened_asc=reopened_asc, **options)
    # Keep one comparison per phase. Every save is still reopened and checked
    # independently, including when its text or bytes exactly repeat.
    if repeated is not None and not comparison['bytes_equal']:
        repeated[phase] = expected, data, agreement, comparison, reopen_rules or {}, projection_model_rules or {}
    return comparison


def measured_library_xml_projection(original, current, reopen_rules, **options):
    def measure(before, after):
        selectors = (path.removesuffix('/@0') for path, rule in reopen_rules.items()
                     if rule == CATALOGUE_ORDER_NOTICE and path.endswith('/Index[1]/@0'))
        return library_xml_measured_save_fields(before, after, original=original, current=current,
                                                catalogue_indices=selectors, **options)

    return measure


def pcb_pin_reopen_projection(models, warned, projection, *, reopen_rules=None):
    def project(before, after):
        verified = pcb_xml_unavailable_pin_reprints(before, after, models=models, warned=warned)
        if reopen_rules is not None:
            reopen_rules.update(verified)
        return (projection(before, after) if projection is not None else {}) | verified
    return project


def first_text_projection(family, format, notice_owners, saved_frames=None, pin_labels=None):
    if (family, format) == ('schematic', 'dchxml') and (owners := notice_owners.get(SCHEMATIC_XML_EMPTY_SUBFOLDER_INDEX)):
        return partial(schematic_xml_empty_subfolder_fields, owners=owners)
    if (family, format) == ('schematic', 'asc'):
        if saved_frames or pin_labels:
            def project(before, after):
                labels = schematic_asc_pin_label_fields(before, after, pin_labels) if pin_labels else {}
                return schematic_asc_placement_angle_grid(before, after) | (saved_frames or {}) | labels

            return project
        return schematic_asc_placement_angle_grid
    if (family, format) == ('pcb', 'asc'):
        cached = PCB_ASC_CACHE_SUPPLIER_DEFAULTS in notice_owners
        placements = notice_owners.get(PCB_ASC_PLACED_SUPPLIER_DEFAULTS, ())
        if cached or placements or saved_frames:
            def project(before, after):
                suppliers = (pcb_asc_serialized_supplier_defaults(before, after, cached=cached, placements=placements)
                             if cached or placements else {})
                return suppliers | (saved_frames or {})

            return project
    return None


def pcb_xml_return_after_dip(before, after, *, original, binary, reopened):
    models = dict(original=original, binary=binary, reopened=reopened)
    drawing_fields = pcb_xml_board_drawing_return(before, after, **models)
    return dict.fromkeys(drawing_fields, PCB_XML_BOARD_DRAWING_RETURN_GRID) | pcb_xml_placement_return(before, after, **models)


def _record_cache_order(alignment, left, right):
    _, order_path, original, written, slots = alignment
    left[order_path], right[order_path] = ('order', '', original), ('order', '', written)
    table = order_path.removesuffix('/@order')
    reverse = {new: old for old, new in slots.items()}
    paths = left.keys() | right.keys()
    paths.update(fact[2] for fact in left.values() if fact[0] == 'reference')
    paths = {path: old for path in paths if (old := remap_sibling_path(path, reverse, table)) != path}
    return (paths, {}), reverse


def compare_conversion(before, after, data, *, projection, version, notice_owners=None, changed_facts=None,
                       verified_labels=(), font_layout=None, return_geometry=None, source_asc=None,
                       saved_asc_frames=None, dip_frame_paths=None, projection_rules_only=False,
                       asc_binary_return=None, pin_key_proofs=None, repaired_input_refdes=(), **options):
    family, source, destination = projection
    alignment = None
    if family == 'pcb' and destination == 'dipxml' and (owners := (notice_owners or {}).get(PCB_XML_ACTIVE_CACHE_ORDER)):
        alignment = verified_pcb_cache_order(before, after, data, owners)
        order_rule = PCB_XML_ACTIVE_CACHE_ORDER
    elif family == 'schematic' and destination == 'dchxml':
        alignment = verified_schematic_cache_order(before, after, data)
        order_rule = SCHEMATIC_XML_ACTIVE_CACHE_ORDER
    if alignment is not None:
        before, order_path, _, _, slots = alignment
        table = order_path.removesuffix('/@order')
        changed_facts = None
        notice_owners = {rule: {remap_sibling_path(path, slots, table) for path in paths}
                         for rule, paths in (notice_owners or {}).items()}
    left, right = model_changes(before, after) if changed_facts is None else changed_facts
    rules = {}
    if source_asc is not None and data and projection == ('pcb', 'asc', 'asc') and version == 53:
        modeled, serialized = pcb_asc_saved_frames(source_asc, data, before, after, left, right,
                                                   repaired_refdes=repaired_input_refdes)
        rules.update(modeled)
        if saved_asc_frames is not None:
            saved_asc_frames.update(serialized)
    asc_text = cache(lambda: asc_projected_text(left, right, notice_owners or {}))
    pin_labels = {}
    if family == 'schematic' and destination in ('dch', 'dchxml'):
        owners = (notice_owners or {}).get(SCHEMATIC_PIN_LABEL_CONFLICT, ())
        if owners:
            pin_labels = schematic_pin_label_projection(
                before, after, left, right, owners, destination,
                inactive_assignments=notice_owners.get(SCHEMATIC_INACTIVE_PAD_ASSIGNMENT, ()))
            rules.update(pin_labels)
    load_asc = (cache(lambda: load_text_source(data, format='asc', family='pcb', retain_source=False))
                if family == 'pcb' and destination == 'asc' else None)
    if family == 'pcb' and destination == 'dipxml':
        if owners := (notice_owners or {}).get(PCB_XML_CACHE_SELECTION_NOTICE):
            rules.update(pcb_xml_declaration_cache_links(before, after, left, right, data, version, owners))
        rules.update(pcb_xml_placed_template_metadata(before, after, left, right))
        rules.update(pcb_xml_omitted_connected_layer(
            before, after, left, right, (notice_owners or {}).get(PCB_CONNECTED_LAYER_OMISSION, ())))
        if source in ('dip', 'asc'):
            rules.update(pcb_xml_empty_catalogues(after, left, right))
            rules.update(pcb_xml_inline_catalogues(before, after, left, right))
        for owner in (notice_owners or {}).get(_PCB_XML_MAIN_PAD_FALLBACK, ()):
            for field in ('PadShape', 'PadShape_New'):
                path = owner+'/'+field
                if left.get(path) == ('integer', '', 10) and right.get(path) == ('integer', '', 0):
                    rules[path] = _PCB_XML_MAIN_PAD_FALLBACK
    elif family == 'pcb' and source == 'dipxml' and destination in ('dip', 'asc'):
        rules.update(pcb_xml_empty_catalogues(before, right, left))
    source_paths = None
    exposed = {}
    member_projections = []
    if alignment is not None:
        source_paths, reverse = _record_cache_order(alignment, left, right)
        rules[order_path] = order_rule
    if family == 'schematic':
        rules.update(schematic_active_sheet(before, after, left, right, destination))
        placement_angles = schematic_placement_angle_grid(left, right)
        rules.update(placement_angles)
        if destination in ('dch', 'asc'):
            rules.update(schematic_default_pad_side_omissions(left, right, (notice_owners or {}).get(DEFAULT_PAD_SIDE, ())))
        if destination == 'dch':
            rules.update(binary_marking_family_projection(after, left, right))
            rules.update(viewport_scale_grid(left, right, family='schematic', destination='dch'))
        if destination == 'asc':
            owners = (notice_owners or {}).get(ASC_PAD_STANDARD_ORIENTATION, ())
            pad_angles = schematic_pad_grid_projection(before, after, left, right, destination, owners)
            rules.update(pad_angles)
            if source_asc is not None and data:
                modeled, serialized = schematic_asc_saved_extents(source_asc, data, before, after, left, right,
                    version=version, placement_angles=placement_angles, pad_angles=pad_angles)
                rules.update(modeled)
                if saved_asc_frames is not None and source == 'asc':
                    saved_asc_frames.update(serialized)
            if data:
                load_wire = cache(lambda: asc.load_indexed_source(data))
                rules.update(viewport_scale_grid(left, right, family='schematic', destination='asc', load_asc=load_wire))
                rules.update(schematic_asc_secondary_cache(before, after, left, right, notice_owners or {}, load_wire=load_wire))
                rules.update(schematic_asc_placed_pad_boundaries(before, after, left, right, load_wire=load_wire))
        if destination == 'asc' and source in ('dch', 'dchxml'):
            rules.update(schematic_asc_empty_prices(after, left, right))
        elif source == 'asc' and destination in ('dch', 'dchxml'):
            rules.update(schematic_asc_empty_prices(before, right, left))
        if destination == 'dch' and source == 'asc' and version >= 40:
            rules.update(schematic_pad_grid_projection(before, after, left, right, destination))
        if (source == 'dch' and destination == 'asc'
                or source == 'asc' and destination == 'dch' and version >= 40):
            names = asc_text() if destination == 'asc' else {}
            rules.update(schematic_text_angle_grid(before, after, left, right, destination, placement_angles, names))
        if source == 'dchxml' and destination in ('dch', 'asc'):
            inch_lengths = schematic_inch_pin_length(before, left, right)
            if destination == 'dch' and version >= 40:
                pins = initial_dch_pin_grid(before, after, left, right, placement_angles)
                rules.update((path, inch_lengths.get(path, rule)) for path, rule in pins.items())
            else:
                rules.update(inch_lengths)
            rules.update(schematic_cached_pin_delays(left, right,
                                                    (notice_owners or {}).get(CACHED_PIN_DELAY, ())))
        if destination == 'dch' and source in ('dch', 'dchxml') and version >= 40:
            rules.update(initial_dch_route_geometry(before, after, left, right, verify_grid=source == 'dchxml'))
            rules.update(initial_dch_footprint_grid(left, right, documents=(before, after)))
            placement_grid = initial_dch_placed_symbol_grid(left, right, placement_angles)
            rules.update(placement_grid)
            rules.update(initial_dch_marking_grid(left, right, placement_grid, placement_angles))
            rules.update(initial_dch_symbol_drawing_grid(before, after, left, right))
            rules.update(initial_dch_sheet_drawing_grid(before, after, left, right))
            if source == 'dch':
                rules.update(initial_dch_pin_grid(before, after, left, right, placement_angles))
                rules.update(binary_caption_projection(before, after, left, right))
        if source == 'dchxml' and destination == 'dch' and version >= 40:
            rules.update(initial_dch_pad_projection(before, after, left, right))
        if destination in ('asc', 'dch') and verified_labels:
            rules.update(verified_labels)
    if family == 'schematic' and destination == 'dchxml':
        rules.update(schematic_xml_supplier_preferences(left, right, (notice_owners or {}).get(SUPPLIER_PREFERENCE, ())))
        if version == 46:
            rules.update(schematic_xml_empty_subfolder_indices(
                before, after, left, right, (notice_owners or {}).get(SCHEMATIC_XML_EMPTY_SUBFOLDER_INDEX, ())))
        sheet_ids = {}
        rules.update(schematic_xml_empty_cache_link_capacity(before, after, data, left, right))
        if version < 52:
            sheet_ids = schematic_xml_normal_sheet_ids(before, after, left, right,
                                                       (notice_owners or {}).get(NORMAL_SHEET_ID_NOTICE, ()))
            rules.update(sheet_ids)
        if source in ('dch', 'asc'):
            omitted_sheets = {path.removesuffix('/PageHiddenId') for path in sheet_ids}
            rules.update(schematic_xml_inline_catalogues(before, after, left, right, omitted_sheets))
        pad_geometry, independent_pad_fields = {}, set()
        if data:
            load_wire = cache(lambda: load_text_source(data, format='dchxml', family='schematic', retain_source=False))
            rules.update(schematic_xml_non_block_ids(before, after, left, right, load_wire))
            rules.update(schematic_xml_derived_hierarchy_targets(before, after, left, right, load_wire))
            announced = notice_owners or {}
            rules.update(schematic_xml_hole_projections(before, after, left, right,
                         set(announced.get(SCHEMATIC_BOUNDARY_HOLE, ())), load_wire=load_wire))
            if owners := announced.get(SCHEMATIC_XML_ACTIVE_VIEWPORT):
                rules.update(schematic_xml_active_viewport(before, after, left, right, owners, load_wire=load_wire))
            rules.update(schematic_xml_omitted_placement_fields(before, after, left, right, announced, version, load_wire))
            pad_geometry, independent_pad_fields = initial_dchxml_pad_geometry(
                before, after, left, right, load_wire=load_wire, notices=announced)
            rules.update(dchxml_blank_pad_boundaries(before, after, left, right, load_wire=load_wire))
            rules.update(schematic_xml_model_path_defaults(before, after, left, right, load_wire=load_wire))
            rules.update(dchxml_unavailable_pin_keys(
                before, after, (notice_owners or {}).get(UNAVAILABLE_PAD_KEY, ()),
                load_wire=load_wire, verified_labels=pin_labels))
            inactive = set(announced.get(XML_INACTIVE_MEMBERS, ()))
            inactive.update(announced.get(EMPTY_DRAWING_NOTICE, ()))
            inactive.update(announced.get(FOOTPRINT_DISABLED_HOLE_NOTICE, ()))
            member_projections.append(project_xml_inactive_members(
                before, after, left, right, inactive, family=family, load_wire=load_wire,
                verified_labels=pin_labels, notices=announced))
            member_projections.append(dchxml_compacted_cache_pads(
                before, after, left, right, announced, load_wire=load_wire, verified_labels=pin_labels))
            if source in ('dch', 'asc'):
                rules.update(dchxml_default_pad_side(before, after, left, right, load_wire=load_wire))
            rules.update(xml_sheet_drawing_projections(before, after, left, right, load_wire=load_wire,
                omitted_text=announced.get(NON_TEXT_DRAWING_CONTENT, ()), binary_input=source == 'dch'))
            if source == 'dch':
                member_projections.append(reconstructed_schematic_xml_labels(
                    before, after, left, right, version=version, font_layout=font_layout,
                    attribute_owners=announced.get(XML_MARKING_ATTRIBUTES, ())))
        rules.update(pad_geometry)
        rules.update(dchxml_positional_pad_keys(before, after, left, right, verified_fields=pad_geometry,
                                              independent_fields=independent_pad_fields))
        if data:
            rules.update(schematic_xml_setting_widths(left, right, load_wire))
            rules.update(xml_geometric_drawing_projection(before, after, left, right, data,
                source=source, load_wire=load_wire, verified_fields=rules,
                announced_inactive_drawings=announced.get(XML_INACTIVE_MEMBERS, ())))
        if version == 52:
            rules.update(schematic_xml_base_name_projection(
                before, after, left, right, (notice_owners or {}).get(SCHEMATIC_XML_BASE_NAME, ())))
        if source == 'dchxml':
            rules.update(schematic_xml_marking_model_angles(left, right))
            rules.update(schematic_xml_text_drawing_model_angles(
                before, after, left, right, (notice_owners or {}).get(SCHEMATIC_ANGLE_NORMALIZATION, ())))
            if version == 52:
                rules.update(schematic_xml_footprint_model_frames(before, after, left, right))
        rules.update(projected_free_endpoints(left, right, (notice_owners or {}).get(XML_FREE_ENDPOINT, ())))
        rules.update(schematic_xml_active_route_omissions(left, right, (notice_owners or {}).get(ACTIVE_ROUTE_SELECTION, ())))
        if data:
            rules.update(initial_dchxml_route_units(before, after, left, right, load_wire, rules))
            rules.update(schematic_xml_net_class_lengths(before, after, left, right, load_wire))
        rules.update(schematic_xml_region_omissions(left, right, (notice_owners or {}).get(XML_REGION_OMISSION, ()), rules))
        if version < 52:
            rules.update(legacy_datasheet_styles(before, after, left, right, data))
    if (family, destination) in (('pattern', 'lib'), ('component', 'eli')):
        pad_default_owners = (notice_owners or {}).get(PATTERN_LIB_PAD_DEFAULT_NOTICE, ())
        rules.update(_standalone_binary_grid_rules(before, after, left, right, pad_default_owners=pad_default_owners))
    if data and destination == 'asc' and family in ('component', 'pattern'):
        @cache
        def asc_wire():
            return asc.load_indexed_source(data, library=True)

        rules.update(standalone_asc_footprint_grid(before, after, left, right, asc_wire, attached=family == 'component'))
        if family == 'component':
            rules.update(component_asc_symbol_grid(before, after, left, right, asc_wire))
            rules.update(component_asc_mirrored_header_text(before, after, left, right, asc_text(), asc_wire))
        asc_wire.cache_clear()
    # The extent proof below requires each changed body member to be accounted for.
    membership_rules = {}
    load_library_xml = None
    if (destination in ('libxml', 'elixml', 'dipxml', 'dchxml')
            and (owners := (notice_owners or {}).get(XML_PAD_DEFAULT_NOTICE))):
        membership_rules = legacy_xml_default_membership(before, after, left, right, owners, data,
                                                        family=family, format=destination)
        rules.update(membership_rules)
    if (family, destination) in (('pattern', 'libxml'), ('component', 'elixml')):
        if destination == 'elixml' and (notice_owners or {}).get(UNAVAILABLE_PAD_KEY):
            load_library_xml = cache(lambda: load_text_source(data, format=destination, family=family, retain_source=False))
        if version == '5.3.5.1':
            reports = notice_owners or {}
            catalogue = reports.get(CATALOGUE_RESOLUTION_NOTICES[destination], ())
            rules.update(projected_catalogue_selections(before, after, left, right, data, family, catalogue,
                                                        reports.get(CATALOGUE_ORDER_NOTICE, ())))
        dimensions = (notice_owners or {}).get(FOOTPRINT_DISABLED_DIMENSION_NOTICE, set())
        holes = (notice_owners or {}).get(FOOTPRINT_DISABLED_HOLE_NOTICE, set())
        if dimensions:
            member_projections.append(footprint_disabled_dimension_projection(
                before, after, left, right, data, dimensions, family=family, format=destination, holes=holes))
        if holes:
            verified, exposed, shifted = footprint_disabled_hole_omissions(before, after, left, right, data, holes,
                                                                          family=family, format=destination)
            rules.update(verified)
            if shifted:
                source_paths = shifted, {}
        if groups := (notice_owners or {}).get(FOOTPRINT_DISABLED_GROUP_NOTICE):
            verified, group_changes, shifted = footprint_disabled_group_omissions(before, after, left, right, groups)
            rules.update(verified)
            exposed.update(group_changes)
            if shifted:
                source_paths = (source_paths[0] | shifted if source_paths else shifted), {}
        rules.update(standalone_xml_length_units(after, left, right, data, verified_membership=membership_rules))
        lines = (notice_owners or {}).get(NON_TEXT_DRAWING_CONTENT, ())
        rules.update(standalone_xml_initial_footprint_geometry(before, after, left, right, data, family=family,
                                                              format=destination, accounted=rules, omitted=dimensions | holes,
                                                              drawing_lines=lines, load_wire=load_library_xml))
    if family == 'component' and destination in ('eli', 'elixml'):
        notices = notice_owners or {}
        owners = notices.get(COMPONENT_DISABLED_SYMBOL_NOTICE, ())
        names, lines, fonts = {}, (), ()
        if destination == 'elixml':
            names = {path: rule for rule in COMPONENT_XML_PIN_NAME_NOTICES for path in notices.get(rule, ())}
            lines = notices.get(NON_TEXT_DRAWING_CONTENT, ())
            fonts = notices.get(COMPONENT_ELIXML_GEOMETRIC_FONT, ())
        verified, symbol_changes, shifted = component_symbol_projection(
            before, after, left, right, data, owners, destination, pin_names=names, drawing_lines=lines, drawing_fonts=fonts,
            unavailable_pins=notices.get(UNAVAILABLE_PAD_KEY, ()) if destination == 'elixml' else (),
            load_wire=load_library_xml if data else None)
        if load_library_xml is not None:
            load_library_xml.cache_clear()
        rules.update(verified)
        exposed.update(symbol_changes)
        if shifted:
            source_paths = (source_paths[0] | shifted if source_paths else shifted), {}
    if exposed:
        # The reference check still uses the original positional delta.
        left, right = left.copy(), right.copy()
        for path, (a, b) in exposed.items():
            for facts, value in ((left, a), (right, b)):
                if value is None:
                    facts.pop(path, None)
                else:
                    facts[path] = value
    if family == 'pcb' and source == 'asc' and destination in ('dip', 'dipxml'):
        rules.update(pcb_default_marking_axes(left, right))
    if family == 'pcb' and destination in ('dip', 'asc'):
        if destination == 'asc':
            rules.update(pcb_board_text_angle_grid(before, left, right))
        owners = notice_owners or {}
        if (destination == 'dip' and version is not None and version >= 42) or (destination == 'asc' and data):
            rules.update(pcb_positional_viewport(left, right, load_asc=load_asc,
                                                 owners=owners.get(PCB_ASC_VIEWPORT, ())))
        frame = DIP_FRAME_NOTICE if destination == 'dip' else ASC_FRAME_NOTICE
        rules.update(pcb_materialized_markings(
            before, after, left, right, owners.get(PCB_CALCULATED_MARKING_GEOMETRY, ()),
            destination=destination, version=version, frame_owners=owners.get(frame, ()), font_layout=font_layout,
            load_asc=load_asc if data else None))
        rules.update(pcb_rebuilt_refdes_positions(
            before, after, left, right, owners.get(PCB_REFDES_POSITION, ()),
            destination=destination, frame_owners=owners.get(frame, ()), load_asc=load_asc if data else None))
        if destination == 'dip':
            rules.update(pcb_vector_profile_positions(
                before, after, left, right, owners.get(PCB_VECTOR_PROFILE_POSITION, ()), version=version,
                frame_owners=owners.get(frame, ()), font_layout=font_layout))
    if family == 'pcb' and destination == 'dip':
        binary = pcb_binary_projections(before, after, left, right, notice_owners, version)
        rules.update(binary)
        rules.update(pcb_board_text_angle_grid(before, left, right, geometric_defaults=binary if version >= 47 else None))
        if source == 'asc':
            rules.update(pcb_dip_secondary_datasheet_defaults(before, after, left, right))
        if data and version is not None and version >= 46:
            rules.update(pcb_dip_grid_ratio(left, right))
        rules.update(pcb_dip_board_drawing_grid(before, after, left, right))
        if version >= 47:
            rules.update(pcb_dip_cached_drawing_angle_grid(before, left, right, rules))
        rules.update(pcb_calculated_placement_extents(before, after, left, right, format=destination))
        rules.update(pcb_dip_unavailable_fill(
            before, left, right, (notice_owners or {}).get(PCB_DIP_FILL_UNAVAILABLE, ())))
        rules.update(binary_fill_grid(before, after, left, right))
        if version >= 39:
            rules.update(pcb_dip_empty_cache(after, left, right))
        if version is not None and version >= 56:
            rules.update(pcb_unlinked_net_defaults(left, right))
        if source == 'dipxml':
            rules.update(pcb_dip_net_flag_defaults(left, right))
            rules.update(pcb_dip_through_via_style_grid(before, after, left, right))
    if family == 'pcb' and destination == 'asc' and version == 53:
        if source == 'dip':
            rules.update(initial_pcb_asc_differential_shields(left, right))
        rules.update(pcb_asc_cached_datasheets(
            before, after, left, right, (notice_owners or {}).get(PCB_ASC_SECONDARY_DATASHEET, ())))
        if data:
            rules.update(pcb_asc_secondary_patterns(
                before, after, left, right, (notice_owners or {}).get(SECONDARY_PATTERN_NOTICE, ()), load_asc=load_asc))
            rules.update(pcb_asc_stack_material_grid(before, after, left, right, load_asc=load_asc))
            rules.update(initial_pcb_asc_net_defaults(before, after, left, right, load_asc))
        rules.update(pcb_empty_cached_groups(left, right, destination))
        rules.update(pcb_pad_angle_grid(left, right))
        rules.update(pcb_placement_angle_grid(left, right))
        rules.update(pcb_calculated_placement_extents(before, after, left, right, format=destination))
    if family == 'pcb' and destination == 'dipxml':
        rules.update(pcb_inherited_placement_clearance(left, right))
        rules.update(pcb_empty_cached_groups(left, right, destination))
        rules.update(pcb_xml_empty_suppliers(left, right, (notice_owners or {}).get(SUPPLIER_PREFERENCE, ())))
        delay_defaults = pcb_cached_pin_delays(left, right, destination, notice_owners or {})
        rules.update(delay_defaults)
        if version is not None and version >= 58:
            rules.update(pcb_unlinked_net_defaults(left, right))
        rules.update(pcb_xml_marking_font_default(left, right, data, version))
        rules.update(pcb_xml_length_units(after, left, right))
        if data:
            load_wire = cache(lambda: load_text_source(data, format='dipxml', family='pcb', retain_source=False))
            rules.update(pcb_xml_omitted_routing_preferences(left, right, notice_owners or {}, load_wire=load_wire))
            rules.update(pcb_xml_routing_setting_units(before, after, left, right, load_wire=load_wire))
            rules.update(pcb_xml_signed_drc_clearance_units(before, after, left, right, load_wire))
            rules.update(pcb_xml_sheet_length_units(after, left, right, load_wire=load_wire))
            rules.update(pcb_xml_table_fields(before, after, left, right, load_wire))
            rules.update(pcb_xml_board_selector_defaults(left, right, load_wire=load_wire))
            rules.update(pcb_xml_empty_board_members(before, after, left, right, load_wire=load_wire))
            rules.update(pcb_xml_panel_gap_defaults(before, after, left, right, load_wire=load_wire))
            rules.update(pcb_xml_viewport_units(left, right, load_wire=load_wire))
            rules.update(pcb_xml_omitted_outline_visibility(left, right, notice_owners or {}, load_wire=load_wire))
            if source in ('dip', 'asc'):
                rules.update(pcb_xml_inline_classification_keys(before, after, left, right, load_wire))
                rules.update(pcb_xml_cached_symbol_category_names(before, after, left, right, load_wire))
            if owners := (notice_owners or {}).get(PCB_XML_GROUP_ANCHOR):
                rules.update(pcb_xml_group_anchors(before, after, left, right, owners, load_wire))
            rules.update(initial_pcb_xml_net_settings(before, after, left, right, load_wire))
            rules.update(initial_pcb_xml_trace_units(after, left, right, load_wire))
            rules.update(initial_pcb_xml_differential_units(after, left, right, load_wire))
            rules.update(pcb_xml_pour_settings(before, after, left, right, load_wire))
            if any(path.startswith('/Board[1]/Points[1]/') and left[path] != right.get(path) for path in left):
                coordinates, _ = pcb_xml_board_outline_display(before, after, saved_wire=load_wire())
                rules.update(coordinates)
            if source in ('dip', 'asc', 'dipxml'):
                rules.update(pcb_xml_board_drawing_projection(before, after, left, right, load_wire,
                    verify_defaults=source != 'dipxml',
                    color_omissions=(notice_owners or {}).get(PCB_XML_BOARD_DRAWING_OPTIONS, ())))
            member_projections.append(pcb_xml_placed_drawing_projection(
                before, after, left, right, load_wire=load_wire, font_layout=font_layout, version=version))
            inactive = set((notice_owners or {}).get(XML_INACTIVE_MEMBERS, ()))
            inactive.update((notice_owners or {}).get(EMPTY_DRAWING_NOTICE, ()))
            inactive.update((notice_owners or {}).get(FOOTPRINT_DISABLED_DIMENSION_NOTICE, ()))
            inactive.update((notice_owners or {}).get(FOOTPRINT_DISABLED_HOLE_NOTICE, ()))
            cache_members = project_xml_inactive_members(
                before, after, left, right, inactive,
                family=family, load_wire=load_wire, checked_delays=delay_defaults)
            member_projections.append(cache_members)
            if source in ('dip', 'asc'):
                rules.update(pcb_xml_cached_drawing_projection(before, after, left, right, load_wire,
                    verified_omissions=cache_members[0], omitted_text=(notice_owners or {}).get(NON_TEXT_DRAWING_CONTENT, ())))
        rules.update(pcb_xml_pour_outline_units(after, left, right))
        rules.update(pcb_xml_omitted_calculated_fill(
            left, right, (notice_owners or {}).get(PCB_XML_FILL_RECALCULATION, ()), rules))
        rules.update(pcb_calculated_placement_extents(before, after, left, right, format=destination))
        if version == 62:
            fill_units = fill_display_unit_projection(after, left, right)
            rules.update(fill_units)
            if data:
                rules.update(pcb_xml_empty_fill_segment_tables(before, after, left, right, fill_units, load_wire=load_wire))
    if family == 'pcb' and destination in ('dip', 'asc'):
        rules.update(pcb_placed_drawing_first_save(before, left, right, rules, destination=destination, version=version))
        if source == 'dipxml' and (destination == 'dip' or data):
            rules.update(pcb_positional_net_rule_grid(after, left, right, destination, load_asc))
    if family == 'pcb':
        rules.update(pcb_title_block_projection(before, after, left, right, destination,
                                               (notice_owners or {}).get(PCB_ASC_TITLE_BLOCKS_NOTICE, ())))
        rules.update(pcb_placement_defaults(before, after, left, right, destination, version))
        rules.update(pcb_supplier_defaults(before, after, left, right, destination, version))
        rules.update(pcb_active_route_projection(left, right, (notice_owners or {}).get(ACTIVE_ROUTE_SELECTION, ()),
                                                 source, destination))
        if destination != 'dipxml':
            rules.update(pcb_cached_pin_delays(left, right, destination, notice_owners or {}))
        rules.update(pcb_class_inheritance(left, right, source, destination))
        rules.update(pcb_empty_member_tables(before, after, left, right, destination, version))
        units = after.root.get('Units') if destination == 'dipxml' and hasattr(after, 'root') else None
        trace_grid = {}
        if ((source == 'dipxml' and destination == 'dip')
                or (source in ('dip', 'dipxml') and (destination, version) == ('asc', 53) and data)):
            trace_grid = initial_pcb_positional_trace_grid(before, after, left, right, load_asc=load_asc)
            rules.update(trace_grid)
            if source == 'dipxml':
                rules.update(pcb_positional_teardrop_grid(before, after, left, right, load_asc=load_asc))
                rules.update(pcb_positional_ratline_grid(before, after, left, right, load_asc=load_asc))
                rules.update(pcb_positional_board_outline_grid(before, after, left, right, load_asc=load_asc))
            rules.update(pcb_positional_board_drawings(before, after, left, right, rules, load_asc=load_asc))
            rules.update(pcb_positional_pour_fields(before, after, left, right, rules, load_asc=load_asc))
            if destination == 'asc' and source == 'dipxml':
                rules.update(pcb_asc_drc_limit_grid(before, after, left, right, load_asc=load_asc))
        rules.update(pcb_trace_point_defaults(left, right, source, destination, units=units, verified_geometry=trace_grid))
        rules.update(pcb_assembly_defaults(left, right, source, destination,
            (notice_owners or {}).get(PCB_XML_ASSEMBLY_DEFAULT_NOTICE, ())))
    if notice_owners:
        rules.update(omitted_net_ids(left, right, notice_owners, family, destination))
        if family == 'schematic' and destination in ('dch', 'asc'):
            rules.update(omitted_schematic_resources(left, right, notice_owners))
            rules.update(schematic_supplier_default(left, right, notice_owners.get(SCHEMATIC_SUPPLIER_DEFAULT, ()),
                                                    destination))
        if destination in ('asc', 'dch', 'dip') and (owners := notice_owners.get(RECONSTRUCTED_PATTERN_CATALOGUE)):
            rules.update(reconstructed_pattern_catalogue(left, right, owners, family, destination))
        if family == 'pcb' and destination in ('dip', 'asc') and (owners := notice_owners.get(PCB_INDEPENDENT_LIBRARY_NOTICE)):
            rules.update(omitted_pcb_pattern_catalogue(before, after, left, right, owners))
        rules.update(xml_verification_omissions(before, after, left, right, notice_owners, destination, data=data))
        rules.update(xml_footprint_parameter_omissions(
            before, after, left, right, notice_owners.get(PATTERN_PARAMETER_OPTIONS, ())))
        if family == 'component':
            rules.update(component_symbol_header_omissions(
                before, after, left, right, notice_owners.get(COMPONENT_SYMBOL_HEADER_NOTICE, ())))
        if (family in ('component', 'pattern') and
                (destination, version) in (('eli', 33), ('lib', 26))):
            rules.update(footprint_disabled_dimension_omissions(
                before, left, right, notice_owners.get(FOOTPRINT_DISABLED_DIMENSION_NOTICE, ())))
        if family == 'pcb':
            default_class_rules = {}
            if destination == 'dipxml' and (owners := notice_owners.get(PCB_XML_DEFAULT_NET_CLASS)):
                default_class_rules = pcb_xml_default_net_class(before, after, left, right, owners, version)
                rules.update(default_class_rules)
            if owners := notice_owners.get(PCB_DEFAULT_VIA_STYLE):
                rules.update(pcb_default_via_style(before, after, left, right, owners,
                                                   default_class_rules=default_class_rules))
        if (family == 'pcb' and destination in ('dip', 'asc')
                and (owners := notice_owners.get(PCB_PLACED_PATTERN_PREFIX_DEFAULT))):
            rules.update(pcb_omitted_placed_pattern_prefix(left, right, owners))
        if family == 'pcb' and (destination == 'dip' or (destination == 'asc' and data)):
            if owners := notice_owners.get(CACHED_PATTERN_METADATA):
                rules.update(pcb_cached_footprint_metadata(before, after, left, right, owners, load_asc=load_asc))
            if owners := notice_owners.get(PLACED_PATTERN_METADATA):
                rules.update(pcb_placed_footprint_metadata(before, after, left, right, owners, load_asc=load_asc))
        if (family == 'pcb' and destination in ('dip', 'dipxml')
                and (owners := notice_owners.get(CACHED_LABEL_OPTIONS))):
            rules.update(pcb_cached_label_omissions(left, right, owners))
        if family == 'pcb' and (owners := notice_owners.get(PCB_GEOMETRIC_EMPTY_LINE)):
            rules.update(pcb_omitted_geometric_line(before, after, left, right, owners, destination))
        if family == 'pcb' and destination == 'dipxml' and (owners := notice_owners.get(PCB_XML_EMPTY_CACHED_SYMBOL_NOTICE)):
            rules.update(pcb_xml_empty_cached_symbol_state(after, left, right, owners))
        if family == 'pcb' and destination == 'dipxml' and (owners := notice_owners.get(PCB_DRC_PROFILE_NAME)):
            rules.update(pcb_omitted_drc_profile_name(left, right, owners))
        if family in ('pattern', 'component') and destination == 'asc':
            rules.update(standalone_pad_default_membership(before, after, left, right,
                notice_owners.get(STANDALONE_ASC_PAD_DEFAULT_NOTICE, ()), destination))
        if destination == 'asc':
            rules.update(asc_text())
            if family == 'schematic' and (owners := notice_owners.get(SCHEMATIC_ASC_CACHED_DATASHEET)):
                rules.update(schematic_asc_cached_datasheet(before, after, left, right, owners))
            if family == 'schematic' and (owners := notice_owners.get(SCHEMATIC_ASC_TITLE_BLOCKS_NOTICE)):
                rules.update(schematic_asc_title_blocks(before, after, left, right, owners))
        if family == 'schematic' and destination in ('asc', 'dch'):
            rule = 'unresolved-pad-assignment'
            rules.update(unavailable_pad_assignment(
                before, after, left, right, notice_owners.get(rule, ()), rule, verified_labels=pin_labels))
        if family == 'pcb' and destination in ('asc', 'dip', 'dipxml'):
            rule = 'unresolved-cache-pin' if destination == 'dip' else 'unresolved-cached-pin'
            rules.update(unavailable_pad_assignment(before, after, left, right, notice_owners.get(rule, ()), rule))
        if family == 'pcb' and destination == 'asc' and (owners := notice_owners.get(PCB_ASC_CACHE_SUPPLIER_DEFAULTS)):
            rules.update(pcb_asc_cache_supplier_defaults(left, right, owners))
        if family == 'pcb' and destination == 'asc' and (owners := notice_owners.get(PCB_ASC_PLACED_SUPPLIER_DEFAULTS)):
            rules.update(pcb_asc_placed_supplier_defaults(left, right, owners, load_asc, projected_text=asc_text()))
        if family == 'pcb' and destination in ('asc', 'dipxml'):
            rules.update(pcb_omitted_previous_rules(before, after, left, right, notice_owners, rules, destination=destination))
    if family == 'pcb' and destination in ('dip', 'dipxml'):
        rules.update(pcb_net_class_priority_projection(
            before, after, left, right, (notice_owners or {}).get(PCB_NET_CLASS_PRIORITY, ()), version))
    if family == 'pcb' and destination == 'dip':
        rules.update(pcb_dip_pad_local_grid(before, after, left, right, rules))
        rules.update(pcb_dip_empty_class_length_results(before, after, left, right))
    if any(changes for _, changes, _ in member_projections):
        left, right = left.copy(), right.copy()
    for member_rules, member_changes, original_paths in member_projections:
        if member_changes:
            for path, (a, b) in member_changes.items():
                # Previously identical slot values can belong to different members.
                rules.pop(path, None)
                for facts, value in ((left, a), (right, b)):
                    if value is None:
                        facts.pop(path, None)
                    else:
                        facts[path] = value
            names, written = source_paths or ({}, {})
            if alignment is not None:
                original_paths = {path: remap_sibling_path(value, reverse, table) for path, value in original_paths.items()}
            source_paths = names | original_paths, written
        rules.update(member_rules)
    if family == 'pcb' and destination == 'dipxml' and data:
        terminal_stacks = pcb_xml_terminal_stacks(left, right)
        rules.update(pcb_xml_design_check_units(before, after, load_wire))
        rules.update(pcb_xml_cached_footprint_projection(before, after, left, right, load_wire,
                                                        terminal_stacks=terminal_stacks, verified_fields=rules))
        reported_pads = (notice_owners or {}).get(PCB_XML_PAD_INHERITANCE, ())
        placed = pcb_xml_placement_members(before, after, left, right, load_wire, terminal_stacks=terminal_stacks,
                                           reported_pads=reported_pads, verified_fields=rules, dip_input=source == 'dip')
        rules.update(placed)
        via_labels = {path for path, rule in placed.items() if rule == PCB_XML_VIA_GENERATED_PAD_NUMBER}
        rules.update(pcb_xml_ratline_units(before, after, left, right, load_wire, projected_pad_labels=via_labels))
    if family == 'pcb' and destination in PCB_POSITIONAL_CACHED_PAD_NOTICES and data:
        if owners := (notice_owners or {}).get(PCB_POSITIONAL_CACHED_PAD_NOTICES[destination]):
            rules.update(pcb_positional_cached_pad_keys(before, after, left, right, owners, destination, load_asc,
                                                       verified_fields=rules))
        owners = (notice_owners or {}).get('pad-persistent-key', ())
        via_defaults = (notice_owners or {}).get(PCB_ASC_VIA_PAD_INHERITANCE, ())
        positional_defaults = source == 'dipxml' or (source == 'dip' and (destination, version) == ('asc', 53))
        if owners or positional_defaults or via_defaults:
            frame = DIP_FRAME_NOTICE if destination == 'dip' else ASC_FRAME_NOTICE
            rules.update(pcb_positional_placement_members(before, after, left, right, owners, destination, load_asc,
                source=source, frame_owners=(notice_owners or {}).get(frame, ()), verified_fields=rules, reported_vias=via_defaults))
            if source == 'dipxml':
                if (destination, version) in (('asc', 53), ('dip', 62)):
                    rules.update(pcb_positional_placement_origins(before, after, left, right, rules,
                        frame_owners=(notice_owners or {}).get(frame, ()), load_asc=load_asc))
                    rules.update(pcb_positional_placed_holes(before, after, left, right, rules,
                        frame_owners=(notice_owners or {}).get(frame, ()), load_asc=load_asc))
            if positional_defaults:
                rules.update(pcb_positional_placed_drawing_precision(
                    before, after, left, right, rules, destination=destination, load_asc=load_asc,
                    frame_owners=(notice_owners or {}).get(frame, ()), include_generated=source == 'dip'))
                if destination == 'asc' and version == 53:
                    rules.update(pcb_asc_cached_symbol_drawing_grid(before, after, left, right, rules, load_asc=load_asc))
    if (family, destination, version) == ('pcb', 'asc', 53) and data:
        rules.update(pcb_asc_cached_drawing_grid(before, after, left, right, rules, load_asc=load_asc,
                                                angle_owners=notice_owners or {}, measure_geometry=source in ('dip', 'dipxml')))
    if family == 'pcb' and source == 'dipxml' and data:
        if destination == 'dip' or (destination, version) == ('asc', 53):
            rules.update(pcb_positional_footprint_lengths_grid(
                before, after, left, right, load_asc=load_asc, multipart=destination == 'dip'))
        if (destination, version) in (('asc', 53), ('dip', 62)):
            rules.update(pcb_positional_pad_details(before, after, left, right, rules, load_asc=load_asc))
    if (family, destination, version) == ('pcb', 'asc', 53) and data:
        frame_owners = (notice_owners or {}).get(ASC_FRAME_NOTICE, ())
        placed = pcb_asc_placed_anchors(before, after, left, right, frame_owners, load_asc, rules)
        for path, rule in placed.items():
            rules.setdefault(path, rule)
        if source == 'dip':
            rules.update(pcb_positional_placement_origins(before, after, left, right, rules,
                frame_owners=frame_owners, load_asc=load_asc))
            rules.update(pcb_positional_placed_holes(before, after, left, right, rules,
                frame_owners=frame_owners, load_asc=load_asc))
            rules.update(pcb_positional_fixed_marking_grid(before, after, left, right, rules,
                frame_owners=frame_owners, load_asc=load_asc))
            rules.update(pcb_measured_placement_extents(before, after, left, right, rules, load_asc=load_asc))
        if source == 'asc' and frame_owners:
            prefixes = tuple(owner+'/' for owner in frame_owners)
            for fields in (
                    pcb_positional_placement_origins(before, after, left, right, rules,
                        frame_owners=frame_owners, load_asc=load_asc),
                    pcb_positional_placed_holes(before, after, left, right, rules,
                        frame_owners=frame_owners, load_asc=load_asc),
                    pcb_positional_placed_drawing_precision(before, after, left, right, rules,
                        destination=destination, load_asc=load_asc, frame_owners=frame_owners),
                    pcb_positional_fixed_marking_grid(before, after, left, right, rules,
                        frame_owners=frame_owners, load_asc=load_asc)):
                rules.update((path, rule) for path, rule in fields.items() if path.startswith(prefixes))
            extents = pcb_measured_placement_extents(before, after, left, right, rules, load_asc=load_asc)
            rules.update((path, rule) for path, rule in extents.items() if path.startswith(prefixes))
    if (family, source) == ('pcb', 'dipxml') and data and (
        (destination, version) == ('asc', 53) or (destination == 'dip' and version >= 47)
    ):
        rules.update(pcb_explicit_marking_defaults(before, after, left, right, rules, load_asc=load_asc))
    if family == 'pcb' and destination == 'dip':
        rebased = (notice_owners or {}).get(DIP_FRAME_NOTICE, ())
        if data and version >= 47:
            rules.update(pcb_dip_ipc_anchor_grid(before, after, left, right, rebased=rebased))
        frames = pcb_dip_placement_frames(before, after, left, right, rebased, rules, version=version)
        rules.update(frames)
        if dip_frame_paths is not None:
            dip_frame_paths.update(path for path in frames if not path.endswith('/TextAngle'))
        rules.update(pcb_measured_placement_extents(before, after, left, right, rules, match_cached_selection=source == 'dip'))
        if data:
            rules.update(pcb_dip_routing_defaults(left, right))
            rules.update(pcb_dip_table_coordinate_grid(before, after, left, right))
    if family == 'pcb' and data and (destination == 'dip' or (destination, version) == ('asc', 53)):
        rules.update(pcb_positional_panel_grid(before, after, left, right, version=version, load_asc=load_asc))
    if (family, source, destination, version) == ('pcb', 'dipxml', 'asc', 53) and data:
        rules.update(pcb_measured_placement_extents(before, after, left, right, rules, load_asc=load_asc))
    if family == 'pcb' and data and (destination == 'dip' or (destination, version) == ('asc', 53)):
        if destination == 'dip':
            rules.update(pcb_dip_board_defaults(before, after, left, right, notice_owners or {}, version=version))
        else:
            rules.update(pcb_asc_board_setting_omissions(before, after, left, right, notice_owners or {}, load_asc=load_asc))
        rules.update(pcb_positional_empty_board_tables(before, after, left, right, load_asc=load_asc))
        if destination == 'asc' or version == 62:
            rules.update(pcb_positional_board_lengths(left, right, load_asc=load_asc))
            rules.update(pcb_positional_board_dimensions(before, after, left, right, notice_owners or {}, load_asc=load_asc))
    if family == 'pcb' and source == 'dipxml' and (destination, version) in (('asc', 53), ('dip', 62)) and data:
        frame = DIP_FRAME_NOTICE if destination == 'dip' else ASC_FRAME_NOTICE
        frame_owners = (notice_owners or {}).get(frame, ())
        rules.update(pcb_positional_model_offset_grid(before, after, left, right, load_asc=load_asc))
        rules.update(pcb_positional_design_check_grid(before, after, left, right, load_asc=load_asc))
        rules.update(pcb_positional_layer_ring_grid(before, after, left, right, load_asc=load_asc))
        rules.update(pcb_positional_fixed_marking_grid(
            before, after, left, right, rules, frame_owners=frame_owners, load_asc=load_asc))
    if family == 'pcb' and data:
        if destination == 'dip' and version >= 47:
            rules.update(pcb_cached_symbol_drawing_geometry(before, after, left, right, rules))
        elif destination == 'dipxml':
            rules.update(pcb_xml_cached_symbol_lengths(before, after, left, right, load_wire, verified=rules))
            rules.update(pcb_cached_symbol_drawing_geometry(before, after, left, right, rules, load_wire=load_wire))
    if return_geometry is not None:
        vertices = verified_dip_drawing_vertices(rules) | verified_dip_board_drawing_fields(rules)
        return_geometry.update((path, rule) for path, rule in rules.items()
                               if path in vertices or rule in PCB_DIP_PLACEMENT_PROOFS)
    if asc_binary_return is not None:
        original, pad_default_owners = asc_binary_return
        rules.update(standalone_asc_restored_footprint_grid(original, before, after, left, right, rules,
                                                          pad_default_owners=pad_default_owners))
    if pin_key_proofs is not None:
        original_paths = source_paths[0] if source_paths else {}
        pin_key_proofs.update((path, (left[path], right[path])) for path, rule in rules.items()
                              if rule == UNAVAILABLE_PAD_KEY and path in left and path in right
                              and path not in original_paths)
    if projection_rules_only:
        return rules
    return compare(left, right, **options, projection=projection, projection_rules=rules, source_paths=source_paths)


def check_sequence(original, baseline, profiles, *, input_identity, input_data, family,
                   cycles, initial_options, stability_options, reference_options,
                   unused_input_styles, read_context, output_context, report, api, repaired_input_refdes=()):
    """Compare equivalent positions across cycles, as well as the first conversion steps."""
    current, previous = original, baseline
    current_format = input_identity.format
    anchors = []
    passes = []
    initial = []
    stability = CycleStability(cycles, stability_options['tolerance'], reference_options['tolerance'],
                               stability_options['include_differences'])
    route = tuple(step['format'] for step in profiles)
    grid_route = {'component': ('elixml', 'eli'), 'pattern': ('libxml', 'lib')}.get(family)
    track_grid = cycles >= 3 and route == grid_route
    track_component_pad_keys = cycles >= 3 and (family, *route) == ('component', 'eli', 'elixml')
    track_asc_omissions = cycles >= 3 and (family, *route) in (('component', 'asc', 'eli'), ('pattern', 'asc', 'lib'))
    standalone_asc_return = (input_identity.format == 'asc' and grid_route is not None
                             and route[:2] == (grid_route[1], 'asc'))
    omitted_asc_members = set()
    binary_pad_defaults = ()
    lost_geometric_fonts = {}
    track_pcb_grid = cycles >= 3 and family == 'pcb' and route in (('asc', 'dip'), ('dipxml', 'dip'))
    track_pcb_return = track_pcb_grid and route[0] == 'dipxml'
    pcb_binary_stable = True
    pcb_binary_transition = {}
    pcb_xml_transition = None
    pcb_xml_cache_owners = ()
    pcb_asc_return = family == 'pcb' and input_identity.format == 'asc' and route[:2] == ('dip', 'asc')
    dip_frame_paths = set()
    dip_preference_omissions = {}
    track_schematic_extent = cycles >= 3 and family == 'schematic' and route in (('dchxml', 'dch'), ('dch', 'dchxml'))
    track_pin_labels = cycles >= 3 and family == 'schematic' and route == ('asc', 'dch')
    asc_pin_return = family == 'schematic' and input_identity.format == 'asc' and route[:2] == ('dch', 'asc')
    pin_label_receipts = {}
    pcb_pin_reopens = {}
    projections = {}
    text_box_projections = {}
    repeated_serializations = {}
    contexts = []
    for profile in profiles:
        context = output_context
        if application := profile.get('target_application'):
            context = context or api.ExportContext()
            context = replace(context, adapter_options={**(context.adapter_options or {}), 'target_application': application})
        contexts.append(context)
    for cycle in range(1, cycles+1):
        steps = []
        for index, profile in enumerate(profiles):
            format = profile['format']
            label = f"mixed cycle {cycle}, step {index+1} ({format})"
            first = cycle == 1
            measure_pcb_extent = cycles >= 3 and (family, format) == ('pcb', 'asc')
            expected = (source_serialization(input_identity, input_data, format, profile['version'])
                        if first else anchors[index][1])
            prove_pcb_return = track_pcb_return and not first and index == 0 and pcb_binary_stable
            # The return also needs its own conversion diagnostics for the DIP-to-XML proof.
            data, rebuilt, actual, notice_owners = save_and_reopen(current, previous, api=api, format=format,
                version=profile['version'], context=contexts[index], read_context=read_context, report=report, label=label,
                first_conversion=first or prove_pcb_return, wire_anchor=expected)
            saved_frames = {}
            returned_preferences = {}
            source_asc = (input_data if first and expected is input_data and format == 'asc'
                          and (family == 'schematic' or (family == 'pcb' and profile['version'] == 53)) else None)
            if first:
                changed_facts = None
                if pcb_asc_return and index == 0 and PCB_APPLICATION_PREFERENCES in notice_owners:
                    changed_facts = model_changes(previous, actual)
                    dip_preference_omissions = pcb_dip_application_preference_omissions(*changed_facts, notice_owners)
                if (family, format) == ('component', 'elixml') and 'asc' in route and (
                        fonts := notice_owners.get(COMPONENT_ELIXML_GEOMETRIC_FONT)):
                    changed_facts = model_changes(previous, actual)
                    omissions = standalone_xml_drawing_omissions(previous, actual, *changed_facts,
                        notice_owners.get(NON_TEXT_DRAWING_CONTENT, ()), {}, symbol=True, font_owners=fonts)
                    lost_geometric_fonts = {path: changed_facts[0][path] for path, rule in omissions.items()
                                            if rule == COMPONENT_ELIXML_GEOMETRIC_FONT}
                if owners := notice_owners.get(PCB_XML_UNAVAILABLE_PIN_PAD):
                    pcb_pin_reopens[index] = owners
                if index == 1 and (family, *route) == ('pcb', 'dip', 'dipxml'):
                    pcb_xml_cache_owners = notice_owners.get(PCB_XML_ACTIVE_CACHE_ORDER, ())
                if format == 'dch' and (track_pin_labels or (asc_pin_return and index == 0)):
                    owners = notice_owners.get(SCHEMATIC_PIN_LABEL_CONFLICT, ())
                    pin_label_receipts = schematic_dch_pin_label_receipts(previous, actual, owners)
                    if track_pin_labels and pin_label_receipts:
                        projections[0] = schematic_asc_pin_label_stability(pin_label_receipts)
                if index == 0 and standalone_asc_return:
                    for rule in (COMPONENT_DISABLED_SYMBOL_NOTICE, FOOTPRINT_DISABLED_DIMENSION_NOTICE):
                        omitted_asc_members.update(notice_owners.get(rule, ()))
                    binary_pad_defaults = notice_owners.get(PATTERN_LIB_PAD_DEFAULT_NOTICE, ())
                if (family, format) == ('schematic', 'asc') and (owners := notice_owners.get('asc-text-sanitization')):
                    text_box_projections[index] = schematic_asc_text_box_projection(
                        current, actual, owners, getattr(output_context, 'font_layout', None))
                if index == 1 and (track_grid or track_pcb_grid):
                    changed_facts = model_changes(previous, actual)
                    if track_grid:
                        projections[0] = standalone_grid_stability(previous, actual, changed_facts,
                                                                  anchors[0][2], attached=family == 'component')
                if index == 1 and track_asc_omissions and (
                        notice_owners.keys() & {COMPONENT_DISABLED_SYMBOL_NOTICE, FOOTPRINT_DISABLED_DIMENSION_NOTICE}):
                    changed_facts = model_changes(previous, actual)

                    def render(document):
                        target = profiles[0]
                        return api.serialize(document, format=target['format'], version=target['version'],
                                             context=contexts[0], report=api.ConversionReport())

                    projections[0] = standalone_asc_omission_stability(
                        previous, changed_facts, notice_owners, anchors[0][1], render)
                if track_schematic_extent and (current_format, format) == ('dchxml', 'dch') and profile['version'] >= 40:
                    changed_facts = model_changes(previous, actual)
                    projections[index] = schematic_extent_stability(previous, actual, changed_facts)
                    if route == ('dchxml', 'dch'):
                        projections[0] = schematic_xml_grid_stability(previous, actual, changed_facts, anchors[0][1])
                return_geometry = {} if index == 1 and track_pcb_return else None
                pin_key_proofs = ({} if track_component_pad_keys and format == 'elixml'
                                  and UNAVAILABLE_PAD_KEY in notice_owners else None)
                asc_binary_return = ((original, binary_pad_defaults)
                    if standalone_asc_return and index == 1 and expected is input_data else None)
                model = compare_conversion(previous, actual, data, **initial_options,
                    projection=(family, current_format, format), version=profile['version'], notice_owners=notice_owners,
                    changed_facts=changed_facts, font_layout=getattr(output_context, 'font_layout', None),
                    return_geometry=return_geometry, source_asc=source_asc, saved_asc_frames=saved_frames,
                    repaired_input_refdes=repaired_input_refdes if index == 0 else (),
                    asc_binary_return=asc_binary_return, pin_key_proofs=pin_key_proofs,
                    dip_frame_paths=dip_frame_paths if pcb_asc_return and index == 0 else None)
                if pin_key_proofs:
                    def render_eli(document):
                        return api.serialize(document, format='eli', version=profiles[0]['version'],
                                             context=contexts[0], report=api.ConversionReport())

                    first_binary, first_bytes, _ = anchors[0]
                    projections[0] = component_binary_pin_key_stability(pin_key_proofs, first_binary, first_bytes, render_eli)
                if source_asc is not None and current_format != format:
                    old_facts, new_facts = model_changes(baseline, actual)
                    if family == 'schematic':
                        _, saved_frames = schematic_asc_saved_extents(source_asc, data, baseline, actual,
                            old_facts, new_facts, version=profile['version'])
                    else:
                        via_dip = ((previous, dip_frame_paths or {}, notice_owners.get(ASC_FRAME_NOTICE, ()))
                                   if pcb_asc_return and index == 1 else None)
                        _, saved_frames = pcb_asc_saved_frames(source_asc, data, baseline, actual,
                            old_facts, new_facts, via_dip=via_dip, repaired_refdes=repaired_input_refdes)
                        if via_dip is not None:
                            returned_preferences = {path: fact for path, fact in dip_preference_omissions.items()
                                                    if old_facts.get(path) == fact and path not in new_facts}
                if index == 1 and track_pcb_grid:
                    projections[0] = pcb_wire_stability(previous, actual, changed_facts, notice_owners, route[0],
                        profile['version'], first_data=anchors[0][1], first_writer=original,
                        return_geometry=return_geometry or {})
                    if track_pcb_return:
                        pcb_binary_transition = pcb_placement_transition(changed_facts, return_geometry)
                extent_source = current if measure_pcb_extent or format in _MEASURED_EXTENT_FORMATS else None
                anchors.append((actual, data, extent_source))
            else:
                expected_model, _, original_input = anchors[index]
                # Check that the binary return still uses the identities and order written in XML.
                if index == 0 and pcb_xml_cache_owners and (alignment := verified_pcb_cache_order(
                        expected_model, actual, anchors[1][1], pcb_xml_cache_owners)):
                    changed_facts = model_changes(alignment[0], actual)
                    source_paths, _ = _record_cache_order(alignment, *changed_facts)
                    model = compare(*changed_facts, **stability_options,
                        projection_rules={alignment[1]: PCB_XML_ACTIVE_CACHE_ORDER},
                        source_paths=source_paths)
                elif (projections.get(index) is not None or format in _MEASURED_EXTENT_FORMATS
                        or (format == 'asc' and lost_geometric_fonts)):
                    changed_facts = model_changes(expected_model, actual)
                    model = compare(*changed_facts, **stability_options)
                else:
                    model = compare_models(expected_model, actual, **stability_options)
            returned_placement_rules = None
            if prove_pcb_return and pcb_placement_transition(changed_facts, {}):
                if pcb_xml_transition is None or pcb_xml_transition[0] != data:
                    text_changes = model_changes(previous, actual)
                    proofs = compare_conversion(previous, actual, data,
                        projection=(family, current_format, format), version=profile['version'],
                        notice_owners=notice_owners, changed_facts=text_changes,
                        font_layout=getattr(output_context, 'font_layout', None), projection_rules_only=True)
                    pcb_xml_transition = data, pcb_placement_transition(text_changes, proofs)
                returned_placement_rules = repeated_pcb_placement_projection(
                    changed_facts, pcb_binary_transition, pcb_xml_transition[1])
            if track_pcb_return and not first and index == 1:
                pcb_binary_stable = pcb_binary_stable and data == anchors[index][1]
            remeasure_component_sizes = (first and index == 1 and expected is input_data
                and (family, current_format, format) == ('component', 'eli', 'asc')
                and profile.get('target_application') in (None, '4.3.0.5') and profile['version'] == 31)
            model_equal = not model['counts']
            if (first and index and expected is not None and expected != data and not remeasure_component_sizes
                    and (format in ('dch', 'dipxml') or (format == 'eli' and len(data) < len(expected))
                         or (format == 'asc' and family in ('component', 'pattern') and not omitted_asc_members))):
                # The serialized comparison returns to the original input.
                # The step's model comparison starts at its preceding format.
                original_facts, actual_facts = model_changes(baseline, actual)
                model_equal = original_facts == actual_facts
            pin_labels = (schematic_asc_pin_label_return(actual, pin_label_receipts)
                          if source_asc is not None and asc_pin_return and index == 1 else None)
            projection = None if first else projections.get(index)
            pin_warnings = () if first else pcb_pin_reopens.get(index)
            reopen_rules = {} if pin_warnings or (projection is not None and (
                format in _MEASURED_EXTENT_FORMATS or (family, format) == ('schematic', 'dchxml'))) else None
            wire_options = (dict(projection=first_text_projection(family, format, notice_owners, saved_frames, pin_labels))
                            if first else {})
            if returned_preferences:
                wire_options['projection'] = partial(pcb_asc_preferences_after_dip, lost=returned_preferences,
                                                     projection=wire_options['projection'])
            measured_extents = None
            if (first and expected is input_data and grid_route is not None and (format, current_format) == grid_route):
                wire_options = standalone_xml_after_binary_options(original, current, attached=family == 'component',
                                                                    reopened_xml=actual)
                if format == 'elixml':
                    wire_options['first_save_models'] = original, actual
            elif first and index == 1 and (omitted_asc_members or remeasure_component_sizes):
                # The first-return proof compares against the original ASC.
                model_equal = False
                wire_options = standalone_asc_after_binary_options(
                    original, actual, omitted_asc_members, attached=family == 'component',
                    remeasure_sizes=remeasure_component_sizes)
                if family == 'component':
                    wire_options['first_save_models'] = original, actual
            elif source_asc is not None and family == 'schematic':
                wire_options['first_save_models'] = baseline, actual
            elif first and expected is input_data and (
                    format in _MEASURED_EXTENT_FORMATS or format in ('dchxml', 'dipxml')
                    or (format == 'asc' and family in ('component', 'pattern'))):
                wire_options['first_save_models'] = original, actual
                if (family, current_format, format) == ('pcb', 'dip', 'dipxml'):
                    wire_options['projection'] = partial(pcb_xml_return_after_dip,
                                                         original=original, binary=current, reopened=actual)
            elif not first and measure_pcb_extent and expected is not data:
                measured_extents = {}

                def measure_extents(before, after):
                    rules = pcb_asc_measured_save_extents(before, after, original=original_input, current=current,
                                                         first_reopened=expected_model, reopened=actual)
                    measured_extents.update(rules)
                    return rules

                wire_options['projection'] = measure_extents
            elif not first and cycles >= 3 and model_equal and original_input is not None and expected != data:
                if reopen_rules is None:
                    reopen_rules = {}
                wire_options['projection'] = measured_library_xml_projection(original_input, current, reopen_rules)
            elif not first and cycles >= 3 and model_equal and (family, format) == ('schematic', 'dchxml') and expected != data:
                wire_options['projection'] = partial(schematic_xml_measured_save_extents, first=expected_model, reopened=actual)
            elif not first and not model_equal and (family, format) == ('schematic', 'dchxml') and expected != data:
                wire_options['projection'] = partial(schematic_unchanged_xml_route_fields, original=expected_model,
                                                     reopened=actual, repeated=True, reopen_rules=reopen_rules)
            elif not first and model_equal and (text_boxes := text_box_projections.get(index)) is not None:
                wire_options['projection'] = text_boxes
            if expected is not None and format == 'asc' and lost_geometric_fonts:
                old, saved = model_changes(baseline, actual) if first else changed_facts
                verified = {path: fact for path, fact in lost_geometric_fonts.items()
                            if old.get(path) == fact and path not in saved}
                if verified:
                    wire_options['projection'] = partial(component_asc_elixml_font_fields, lost=verified,
                                                         projection=wire_options.get('projection'))
                    if not first:
                        model = compare(old, saved, **stability_options,
                                        projection_rules=dict.fromkeys(verified, COMPONENT_ELIXML_GEOMETRIC_FONT))
            if pin_warnings:
                wire_options['projection'] = pcb_pin_reopen_projection((expected_model, actual), pin_warnings,
                    wire_options.get('projection'), reopen_rules=reopen_rules)
            serialized = compare_step_serializations(expected, data, format=format, family=family, model_equal=model_equal,
                accept_unused_reference_styles=first and expected is input_data and unused_input_styles,
                repeated=None if first or measure_pcb_extent else repeated_serializations, phase=index, options=reference_options,
                output_context=contexts[index], requested_version=profile['version'],
                catalogue_equal=(not first and not model_equal and format in _MEASURED_EXTENT_FORMATS
                                 and catalogue_models_agree(changed_facts, format)),
                reopened_asc=actual if first and expected is input_data and format == 'asc'
                and family in ('component', 'pattern') else None,
                reopened_repeat=None if first else actual, reopen_rules=reopen_rules, **wire_options)
            adjacent_comparison = None
            if first:
                initial.extend((model, serialized))
            else:
                adjacent_comparison = stability.observe(
                    cycle, index, actual, data, model, serialized, format=format, family=family)
            step = dict(**profile, bytes=len(data), model=model, serialized=serialized)
            if adjacent_comparison is not None:
                step['second_save_comparison' if cycle == 3 else 'previous_save_comparison'] = adjacent_comparison
            if projection is not None:
                # The grid comparison reruns against the same saved bytes.
                # Keep wire fields already verified against the reopened records.
                wire_rules = (reopen_rules or {}) | (measured_extents or {})
                projection.observe(step, expected_model, actual, data, changed_facts, current,
                                   wire_rules=wire_rules or None, model_rules=returned_placement_rules)
            steps.append(step)
            current, previous = rebuilt, actual
            current_format = format
            del data, expected
        passes.append(dict(cycle=cycle, steps=steps))
    projected = False
    for index, projection in projections.items():
        exclude = (PCB_XML_MIXED_PLACEMENT,) if index == 0 and not pcb_binary_stable else ()
        if projection is not None and projection.apply(anchors[index][1], family=family,
                model_options=stability_options, reference_options=reference_options, exclude_rules=exclude):
            projected = True
    repeated = ({(cycle['cycle'], index): (step['model'], step['serialized'])
                 for cycle in passes[1:] for index, step in enumerate(cycle['steps'])}
                if projected else None)
    return dict(sequence=profiles, cycles=passes, **stability.summary(initial, repeated=repeated))


def check_file(source, *, formats=None, version=None, cycles=3, sequences=None, references=None,
               tolerance=DEFAULT_TOLERANCE, drift_tolerance=DEFAULT_TOLERANCE,
               reference_tolerance=DEFAULT_TOLERANCE, include_differences=False, text_layout=None,
               input_options=None, reference_project_dirs=None, reference_applications=None, report=None, api=lib):
    """Return measurements and notices; never rewrite the supplied design.

    A lane is model -> selected serialization -> model. Further saves test that
    its first output has stabilized; their changes use the stricter drift limit.
    Family availability and version support come exclusively from the library.
    """
    if cycles < 2:
        raise ValueError('at least two cycles are required')
    if tolerance < 0 or drift_tolerance < 0 or reference_tolerance < 0:
        raise ValueError('comparison tolerances must be nonnegative')
    source = Path(source)
    report = report if report is not None else api.ConversionReport()
    read_context = api.ImportContext(font_layout=text_layout) if text_layout is not None else None
    initial_context = (api.ImportContext(font_layout=text_layout, adapter_options=input_options)
                       if input_options is not None else read_context)
    output_context = api.ExportContext(font_layout=text_layout) if text_layout is not None else None
    notice_start = len(report.notices)
    original = api.read(source, context=initial_context, report=report)
    repaired_input_refdes = frozenset(path for notice in report.notices[notice_start:]
        if notice.rule == 'pcb-generated-refdes-auto-position' and notice.operation == 'import' and notice.format == 'asc'
        for path in notice.paths)
    unused_input_styles = any(notice.rule == 'unused-pad-styles' and notice.operation == 'import'
                              for notice in report.notices[notice_start:])
    original.validate()
    family = api.document_family(original)
    if sequences and version is not None:
        raise CheckOptionsError('select versions inside --cycle using FORMAT@VERSION')
    profiles = [sequence_profiles(sequence, family, api) for sequence in sequences or ()]
    reference_paths = dict.fromkeys(Path(path) for path in references or ())
    project_dirs = {Path(path): value for path, value in (reference_project_dirs or {}).items()}
    if project_dirs.keys() - reference_paths:
        raise CheckOptionsError('supply a reference for each reference project directory')
    if any(not isinstance(directory, str) for directory in project_dirs.values()):
        raise CheckOptionsError('reference project directories must be text')
    applications = {Path(path): value for path, value in (reference_applications or {}).items()}
    if applications.keys() - reference_paths:
        raise CheckOptionsError('supply a reference for each reference application')
    if any(not isinstance(application, str) or not application for application in applications.values()):
        raise CheckOptionsError('reference applications must be version strings')
    supplied, unavailable = [], []
    for path in reference_paths:
        try:
            supplied.append(Reference.load(path, family=family, version=version, api=api))
        except (OSError, ValueError, LookupError) as error:
            identity = getattr(error, 'reference_identity', None)
            if identity is None and not isinstance(error, OSError):
                raise
            unavailable.append(dict(path=str(path), error=dict(type=type(error).__name__, message=str(error)),
                **{name: value for name in ('family', 'format', 'version')
                   if (value := getattr(identity, name, None)) is not None}))
    project_contexts = {}
    for item in supplied:
        if family == 'pcb' and item.format == 'asc':
            item.application = applications.pop(item.path, None)
        if item.path in project_dirs:
            try:
                project_contexts[item.path] = item.context(family, text_layout=text_layout,
                    project_dir=project_dirs[item.path], target_application=applications.get(item.path), api=api)
            except PROCESSING_ERRORS as error:
                raise CheckOptionsError(str(error)) from error
    input_data = source.read_bytes()
    input_identity = api.input_identity(input_data)
    input_format = input_identity.format
    requested = [*(formats or (() if profiles else (input_format,))), *(item.format for item in supplied)]
    if None in requested:
        raise ValueError('could not identify an output format; supply --format')
    formats = {}
    for format in requested:
        capabilities = output_capabilities(api, format, family)
        formats[capabilities.format] = capabilities
    if version is not None and len(formats) != 1:
        raise CheckOptionsError('--version requires exactly one format, including references')
    baseline = model_state(original)
    initial_options = dict(tolerance=tolerance, include_differences=include_differences)
    stability_options = dict(tolerance=drift_tolerance, include_differences=include_differences)
    reference_options = dict(tolerance=reference_tolerance, include_differences=include_differences)

    legacy_xml_format = {'eli': 'elixml', 'lib': 'libxml'}.get(input_format)
    legacy_xml = legacy_xml_format is not None and any(
        item.format == legacy_xml_format and item.declaration == '4.3.0.5' and item.units == 'inch'
        for item in supplied
    )
    legacy_pattern_geometry = input_format == 'lib' and has_legacy_drawing_coordinates(input_identity)
    has_binary_footprint_frame = legacy_xml and (input_format == 'eli' or legacy_pattern_geometry)
    legacy_schematic = has_legacy_schematic_drawing_coordinates(input_identity)

    @cache
    def legacy_footprint_evidence():
        return _diptrace_native._legacy_library_footprint_evidence(input_data, include_physical_extents=True)

    @cache
    def legacy_footprint_grid():
        if legacy_xml or input_format == 'eli' or legacy_pattern_geometry:
            return legacy_footprint_evidence()[:2]
        return _diptrace_native._legacy_library_footprint_grid(input_data)

    def check_references(groups, data, actual, changes, format, version, application, stable_legacy_asc=False,
                         notice_owners=None, first_save_labels=None):
        align_members = format in ('elixml', 'libxml')
        align_pcb_cache = family == 'pcb' and format == 'dipxml'
        for project_dir, group in groups.items():
            wire, model, input_delta = data, actual, changes
            reference_source = original
            source_paths = {}
            owners = notice_owners or {}
            if project_dir is not None:
                wire, _, model, owners = save_and_reopen(original, baseline, api=api, format=format,
                    version=version, context=project_contexts[group[0].path], read_context=read_context,
                    report=report, label=f'{format} reference context ({group[0].path})',
                    first_conversion=(align_members or align_pcb_cache or first_save_labels is not None
                                      or (family, format) in (('schematic', 'dchxml'), ('pcb', 'asc'))))
                input_delta = model_changes(baseline, model)
            if align_members:
                # First-conversion reporting already compares against the unprojected source.
                # For reference evidence, match surviving members at their output positions.
                omitted = (owners.get(COMPONENT_DISABLED_SYMBOL_NOTICE, set())
                           | owners.get(FOOTPRINT_DISABLED_DIMENSION_NOTICE, set())
                           | owners.get(FOOTPRINT_DISABLED_HOLE_NOTICE, set()))
                projected = disabled_library_projection(baseline, omitted, source_paths=source_paths)
                if projected is not None:
                    input_delta = model_changes(projected, model)
                    reference_source = projected
            if align_pcb_cache and (slots := owners.get(PCB_XML_ACTIVE_CACHE_ORDER)):
                alignment = verified_pcb_cache_order(original, model, wire, slots)
                if alignment is not None:
                    reference_source, _, _, _, slot_paths = alignment
                    input_delta = model_changes(reference_source, model)
                    source_paths.update((saved, earlier) for earlier, saved in slot_paths.items())

            def input_path(path):
                member = path
                while member:
                    if member in source_paths:
                        return source_paths[member]+path[len(member):]
                    member = member.rsplit('/', 1)[0]
                return path

            stable_legacy_library_asc = stable_legacy_asc and not legacy_schematic and wire == data
            needs_legacy_frames = ((has_binary_footprint_frame and format == legacy_xml_format)
                                   or (stable_legacy_library_asc and legacy_pattern_geometry))
            frames = (lambda: legacy_footprint_evidence()[2]) if needs_legacy_frames else None
            needs_saved_extent = input_format == 'eli' and format == 'elixml' and any(
                item.declaration in ELIXML_SAVED_EXTENT_PROFILES and item.units == 'inch' for item in group)
            grid = legacy_footprint_grid if (frames is not None or needs_saved_extent or stable_legacy_library_asc) else None
            stable_legacy_schematic = legacy_schematic and stable_legacy_asc
            label_proofs = first_save_labels
            if wire != data and (stable_legacy_schematic or label_proofs is not None):
                prior, current = model_changes(actual, model)
                same_model = (prior.keys() | current.keys()) <= {'/Schematic[1]/ProjectDir'}
                stable_legacy_schematic = stable_legacy_schematic and same_model
                if not same_model:
                    label_proofs = None
            measure_source = (lambda owner: api.pattern_bounds(original.one(owner))) if grid is not None else None
            label_source_text = asc_projected_text(*input_delta, owners) if format == 'asc' and label_proofs is not None else ()
            for item in group:
                if first_save_labels is not None and label_proofs is None:
                    first_save_labels.append({})
                yield item.check(wire, actual=model, family=family, tolerance=tolerance,
                    source_tolerance=reference_tolerance, include_differences=include_differences,
                    read_context=read_context, report=report, input_delta=input_delta, project_dir=project_dir,
                    target_application=application, legacy_footprint_grid=grid,
                    legacy_footprint_frames=frames,
                    input_identity=input_identity, input_data=input_data, measure_source=measure_source,
                    source_model=reference_source, input_path=input_path if source_paths else None,
                    stable_legacy_schematic=stable_legacy_schematic, first_save_labels=label_proofs,
                    label_source_text=label_source_text, pin_label_notices=owners.get(SCHEMATIC_PIN_LABEL_CONFLICT, ()),
                    via_pad_notices=owners.get(PCB_ASC_VIA_PAD_INHERITANCE, ()),
                    api=api)

    def asc_label_proof(reference, actual, changes):
        try:
            canonical = api.parse(reference.data, format='asc', context=read_context,
                                  report=api.ConversionReport(), source=reference.path)
            canonical.validate()
        except PROCESSING_ERRORS:
            # The ASC lane reports this reference's import error.
            return {}
        reference_delta = model_changes(model_state(canonical), actual)
        verified, _ = corroborated_schematic_labels(
            original, actual, changes, reference_delta, asc_reference=True,
            vector_font_default=canonical.one('/Schematic')['PartFontVector'], reference_model=canonical,
            reuse_empty_slots=True)
        rules = dict.fromkeys(verified, SCHEMATIC_DCH_MATERIALIZED_LABEL)
        if input_format == 'dch':
            rules.update(corroborated_schematic_caption_edges(
                original, actual, changes, reference_delta, reference_model=canonical, asc_reference=True))
        return rules

    def check_lane(format, target_version, application, paired):
        try:
            if paired:
                context = paired[0].context(family, text_layout=text_layout, target_application=application, api=api)
            elif application is not None:
                context = api.export_context(format, family=family, text_layout=text_layout, target_application=application)
            else:
                context = output_context
        except PROCESSING_ERRORS as error:
            raise CheckOptionsError(str(error)) from error
        reference_groups = {}
        for item in paired:
            reference_groups.setdefault(project_dirs.get(item.path), []).append(item)
        verify_dch_labels = (family == 'schematic' and format == 'dch' and input_format in ('dch', 'dchxml')
                             and target_version >= 40)
        asc_label_references = ([item for item in supplied if item.format == 'asc' and item.version == target_version]
                                if verify_dch_labels and not paired else [])
        verify_legacy_asc = (bool(paired) and format == 'asc' and cycles >= 3
            and (legacy_schematic or input_format == 'eli' or legacy_pattern_geometry))
        verify_asc_labels = family == 'schematic' and format == 'asc' and input_format in ('dch', 'dchxml')
        stable_legacy_asc = verify_legacy_asc
        measure_pcb_extent = cycles >= 3 and (family, format) == ('pcb', 'asc')
        current, previous, first = original, baseline, None
        steps, comparisons = [], []
        first_data = None
        first_save_labels = [] if paired and (verify_asc_labels or verify_dch_labels
                                              and reference_groups.keys() == {None}) else None
        label_references = paired
        text_box_projection = None
        repeated_serializations = {}
        progress = CycleStability(cycles, drift_tolerance, reference_tolerance, include_differences)
        saved_frames = {}
        source_asc = (input_data if input_format == format == 'asc' and target_version == input_identity.version
                      and (family == 'schematic' or (family == 'pcb' and target_version == 53)) else None)

        def compare_first(data, actual, changes, owners):
            verified = ({path: rule for path, rule in first_save_labels[0].items()
                         if all(proof.get(path) == rule for proof in first_save_labels[1:])} if first_save_labels else {})
            initial = compare_conversion(baseline, actual, data, **initial_options,
                projection=(family, input_format, format), version=target_version, notice_owners=owners,
                changed_facts=changes, verified_labels=verified, font_layout=text_layout,
                source_asc=source_asc, saved_asc_frames=saved_frames, repaired_input_refdes=repaired_input_refdes)
            if verified:
                initial['rule_references'] = dict.fromkeys(sorted(set(verified.values())),
                                                          [str(item.path) for item in label_references])
            if verify_dch_labels and changes is not None:
                if label_coverage := dch_label_reference_coverage(original, actual, changes, verified):
                    initial['generated_label_reference_coverage'] = label_coverage
                    initial['generated_label_references'] = (
                        [str(item.path) for item in label_references] if first_save_labels else [])
            return initial

        for cycle in range(1, cycles+1):
            expected = (source_serialization(input_identity, input_data, format, target_version)
                        if cycle == 1 else first_data)
            data, rebuilt, actual, notice_owners = save_and_reopen(current, previous, api=api, format=format,
                version=target_version, context=context, read_context=read_context,
                report=report, label=f'{format} cycle {cycle}', first_conversion=cycle == 1,
                wire_anchor=expected)
            initial = None
            if first is None:
                first = actual
                first_owners = notice_owners
                if (family, format) == ('schematic', 'asc') and (owners := notice_owners.get('asc-text-sanitization')):
                    text_box_projection = schematic_asc_text_box_projection(original, first, owners, text_layout)
                compare_input = verify_dch_labels or (reference_groups and not verify_legacy_asc)
                input_delta = model_changes(baseline, actual) if compare_input else None
                if not verify_legacy_asc:
                    comparisons.extend(check_references(reference_groups, data, actual, input_delta,
                                                        format, target_version, application, notice_owners=notice_owners,
                                                        first_save_labels=first_save_labels))
                if asc_label_references and has_dch_label_changes(input_delta):
                    first_save_labels = [asc_label_proof(item, actual, input_delta) for item in asc_label_references]
                    label_references = asc_label_references
                if not (verify_legacy_asc and first_save_labels is not None):
                    initial = compare_first(data, actual, input_delta, notice_owners)
                del input_delta
            if cycle == 1:
                first_data = data
            # Compare later cycles to the FIRST output, so individually
            # small movements cannot hide an accumulating change.
            measured_pcb_repeat = cycle > 1 and (family, format) == ('pcb', 'dipxml') and expected != data
            measured_elixml_repeat = cycle > 1 and cycles >= 3 and format == 'elixml' and expected != data
            repeated_changes = None
            if cycle > 1 and (format in _MEASURED_EXTENT_FORMATS or measured_pcb_repeat):
                repeated_changes = model_changes(first, actual)
            symbol_rules, blocked_symbols = (elixml_repeated_symbol_models(first, actual, repeated_changes, data)
                                             if measured_elixml_repeat else (None, None))
            stability = (compare(*repeated_changes, **stability_options, projection_rules=symbol_rules)
                         if repeated_changes is not None
                         else compare_models(first, actual, **stability_options))
            comparable = initial if initial is not None else stability
            projection = first_text_projection(family, format, notice_owners, saved_frames) if cycle == 1 else None
            placement_units = {}
            reopen_rules = None
            if measured_pcb_repeat:
                def projection(before, after):
                    modeled, wire = pcb_xml_repeated_placement_units(before, after, first, actual, repeated_changes)
                    placement_units.update(modeled)
                    return wire
            elif cycle > 1 and measure_pcb_extent and expected is not data:
                projection = partial(pcb_asc_measured_save_extents, original=original, current=current,
                                     first_reopened=first, reopened=actual)
            elif measured_elixml_repeat:
                reopen_rules = {}
                projection = measured_library_xml_projection(original, current, reopen_rules,
                    blocked_symbol_paths=blocked_symbols, measure_footprints=sum(stability['counts'].values()) == len(symbol_rules))
            elif (cycle > 1 and cycles >= 3 and not stability['counts'] and format in _MEASURED_EXTENT_FORMATS
                    and expected != data):
                projection = partial(library_xml_measured_save_fields, original=original, current=current)
            elif (cycle > 1 and cycles >= 3 and not stability['counts'] and (family, format) == ('schematic', 'dchxml')
                    and expected != data):
                projection = partial(schematic_xml_measured_save_extents, first=first, reopened=actual)
            elif cycle > 1 and stability['counts'] and (family, format) == ('schematic', 'dchxml') and expected != data:
                projection = partial(schematic_unchanged_xml_route_fields, original=first, reopened=actual, repeated=True)
            elif cycle > 1 and not stability['counts'] and text_box_projection is not None:
                projection = text_box_projection
            if cycle > 1 and format == 'dipxml' and (pin_warnings := first_owners.get(PCB_XML_UNAVAILABLE_PIN_PAD)):
                projection = pcb_pin_reopen_projection((first, actual), pin_warnings, projection)
            first_save_models = ((current, actual) if cycle == 1 and expected is input_data
                                 and (format in _MEASURED_EXTENT_FORMATS or format in ('dchxml', 'dipxml')
                                      or (format == 'asc' and family in ('component', 'pattern'))
                                      or (source_asc is not None and family == 'schematic')) else None)
            serialized = compare_step_serializations(expected, data, format=format, family=family,
                model_equal=not comparable['counts'], repeated=None if cycle == 1 or measure_pcb_extent else repeated_serializations,
                projection=projection, accept_unused_reference_styles=cycle == 1 and expected is input_data and unused_input_styles,
                options=reference_options, output_context=context, requested_version=target_version,
                catalogue_equal=bool(stability['counts']) and catalogue_models_agree(repeated_changes, format),
                reopened_asc=actual if cycle == 1 and expected is input_data and format == 'asc'
                and family in ('component', 'pattern') else None,
                first_save_models=first_save_models, reopened_repeat=actual if cycle > 1 else None, reopen_rules=reopen_rules,
                projection_model_rules=placement_units if measured_pcb_repeat else None)
            if placement_units:
                stability = compare(*repeated_changes, **stability_options, projection_rules=placement_units)
            adjacent_comparison = None
            if cycle > 1:
                stable_legacy_asc = stable_legacy_asc and data == first_data and not stability['counts']
                adjacent_comparison = progress.observe(
                    cycle, 0, actual, data, stability, serialized, format=format, family=family)
            step = dict(cycle=cycle, bytes=len(data), initial=initial, stability=stability, serialized=serialized)
            if adjacent_comparison is not None:
                step['second_save_comparison' if cycle == 3 else 'previous_save_comparison'] = adjacent_comparison
            steps.append(step)
            current, previous = rebuilt, actual
            del data, expected
        if verify_legacy_asc:
            input_delta = model_changes(baseline, first)
            comparisons.extend(check_references(reference_groups, first_data, first, input_delta,
                format, target_version, application, stable_legacy_asc, notice_owners=first_owners,
                first_save_labels=first_save_labels))
            if first_save_labels is not None:
                steps[0]['initial'] = compare_first(first_data, first, input_delta, first_owners)
        lane = dict(format=format, version=target_version, cycles=steps, references=comparisons,
                    **progress.summary((steps[0]['initial'], steps[0]['serialized'])))
        if application is not None:
            lane['target_application'] = application
        return lane

    lanes = []
    for format, capabilities in formats.items():
        profile = output_profile(capabilities, version)
        selected_application = profile.get('target_application')
        groups = {}
        for item in supplied:
            if item.format == format:
                reference_application = applications.get(item.path)
                if (selected_application is not None and reference_application is not None
                        and selected_application != reference_application):
                    raise CheckOptionsError('--version and --reference-application select different ASC releases')
                groups.setdefault((item.version, item.units, reference_application or selected_application), []).append(item)
        if not groups:
            groups[profile['version'], None, selected_application] = []
        lanes.extend(check_lane(format, target_version, application, paired)
                     for (target_version, _, application), paired in groups.items())
        groups.clear()
    # Mixed routes do not compare against the supplied reference bytes.
    if supplied:
        del item
    del supplied
    mixed = [check_sequence(original, baseline, sequence, input_identity=input_identity, input_data=input_data,
                            family=family, cycles=cycles, initial_options=initial_options,
                            stability_options=stability_options, reference_options=reference_options,
                            unused_input_styles=unused_input_styles, read_context=read_context,
                            output_context=output_context, report=report, api=api,
                            repaired_input_refdes=repaired_input_refdes)
             for sequence in profiles]
    result = dict(input=str(source), input_format=input_format, input_version=input_identity.version,
                  family=family, tolerance=tolerance,
                  drift_tolerance=drift_tolerance, reference_tolerance=reference_tolerance, results=lanes,
                  mixed_cycles=mixed,
                  reference_coverage=reference_coverage(lanes, mixed),
                  needs_review=bool(unavailable) or any(lane['status'] in ('review', 'drift') or
                      any(item['status'] == 'review' for item in lane['references']) for lane in lanes)
                      or any(lane['status'] in ('review', 'drift') for lane in mixed))
    if input_options is not None:
        result['input_options'] = dict(input_options)
    if unavailable:
        result['unavailable_references'] = unavailable
    return result, report


def write_report(output, result, report, *, spooled=False):
    result['notices'] = [dict(operation=n.operation, severity=n.severity, rule=n.rule,
                              format=n.format, message=n.message, paths=n.paths, recoverability=n.recoverability,
                              file=n.file, label=n.label) for n in report.notices]
    output = output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=output.parent, prefix='.diptrace-check-') as scratch:
        temporary = Path(scratch) / 'report.json'
        with temporary.open('w', encoding='utf-8') as stream:
            if spooled:
                write_spooled_json(stream, result)
            else:
                json.dump(result, stream, indent=2, default=str)
            stream.write('\n')
        temporary.replace(output)


def main(argv=None):
    parser = argparse.ArgumentParser(prog='diptrace_check', description=__doc__)
    parser.add_argument('input', type=Path, help='design to read; content identifies its family and format')
    parser.add_argument('--format', action='append', dest='formats', help='format to exercise; repeat for multiple formats (default: input and reference formats)')
    parser.add_argument('--reference', action='append', type=Path, default=[],
                        help='matching export or saved design from DipTrace; repeat for multiple references')
    parser.add_argument('--reference-project-dir', metavar='DIR',
                        help='project directory used for the supplied DipTrace exports')
    parser.add_argument('--reference-application', nargs=2, action='append', metavar=('FILE', 'VERSION'), default=[],
                        help='editor version used for a PCB, component or pattern ASC reference (repeatable)')
    parser.add_argument('--version', type=version_argument,
                        help='output schema or application version for one format; default: reference version or library output version')
    parser.add_argument('--cycles', type=int, default=3, help='save/reopen cycles, at least 2 (default: 3)')
    parser.add_argument('--cycle', action='append', dest='sequences', metavar='FORMAT[@VERSION],FORMAT[@VERSION]',
                        help='repeat a sequence of conversions, in order (repeatable)')
    parser.add_argument('--tolerance', type=nonnegative, default=DEFAULT_TOLERANCE,
                        help='initial numerical review threshold in model units (default: exact)')
    parser.add_argument('--drift-tolerance', type=nonnegative, default=DEFAULT_TOLERANCE,
                        help='repeated-save numerical review threshold in model units (default: exact)')
    parser.add_argument('--reference-tolerance', type=nonnegative, default=DEFAULT_TOLERANCE,
                        help='direct numerical comparison threshold in serialized units (default: exact)')
    parser.add_argument('--json', type=Path, dest='output', help='write the detailed results and conversion notices as JSON')
    parser.add_argument('--all-differences', action='store_true',
                        help='include every detected difference in the JSON report')
    parser.add_argument('--font-config', type=Path, help='JSON system-font layout settings for all conversions')
    parser.add_argument('--input-options', type=Path, help='JSON import adapter settings for the original file')
    add_report_argument(parser)
    arguments = list(sys.argv[1:] if argv is None else argv)
    args = parser.parse_args(arguments)
    if args.cycles < 2:
        parser.error('--cycles must be at least 2')
    if args.all_differences and args.output is None:
        parser.error('--all-differences requires --json')
    if args.reference_project_dir is not None and not args.reference:
        parser.error('--reference-project-dir requires --reference')
    applications = {Path(path): application for path, application in args.reference_application}
    if len(applications) != len(args.reference_application):
        parser.error('specify one application for each reference file')
    if args.sequences and args.version is not None:
        parser.error('select versions inside --cycle using FORMAT@VERSION')
    if args.version is not None and args.formats is not None and len({f.lower().lstrip('.') for f in args.formats}) != 1:
        parser.error('--version requires exactly one format')
    if args.output is not None:
        try:
            require_distinct_paths(args.input, args.output)
            for reference in args.reference:
                require_distinct_paths(reference, args.output)
            if args.font_config is not None:
                require_distinct_paths(args.font_config, args.output)
            if args.input_options is not None:
                require_distinct_paths(args.input_options, args.output)
        except PROCESSING_ERRORS as error:
            parser.error(str(error))
    console = Console(args.report_level, summarize_notices=True)
    report = lib.ConversionReport()
    try:
        input_options = None
        if args.input_options is not None:
            input_options = json.loads(args.input_options.read_bytes())
            if not isinstance(input_options, dict):
                raise ValueError('input options must be a JSON object')
        settings = json.loads(args.font_config.read_bytes()) if args.font_config is not None else None
        layout = lib.font_layout(settings)
        if args.output is not None and settings is not None:
            for entry in (settings.get('files') or {}).values():
                font = entry[0] if isinstance(entry, list) else entry
                require_distinct_paths(Path(font), args.output)
    except PROCESSING_ERRORS as error:
        parser.error(str(error))
    try:
        invocation = (dict(module='apps.diptrace_check', arguments=arguments, working_directory=str(Path.cwd()))
                      if args.output is not None else None)
        if args.all_differences:
            args.output.parent.mkdir(parents=True, exist_ok=True)
        with (TemporaryFile(dir=args.output.parent) if args.all_differences else nullcontext()) as stream:
            details = DifferenceSpool(stream) if stream is not None else False
            return _run_check(args, parser, console, report, layout, applications, details, invocation,
                              input_options=input_options)
    except OSError as error:
        return console.failure('check failed', error, report=report)


def _run_check(args, parser, console, report, layout, applications, details, invocation, *, input_options):
    try:
        project_dirs = {path: args.reference_project_dir for path in args.reference} if args.reference_project_dir is not None else None
        result, report = check_file(args.input, formats=args.formats, version=args.version,
            cycles=args.cycles, sequences=args.sequences, references=args.reference, tolerance=args.tolerance,
            drift_tolerance=args.drift_tolerance, reference_tolerance=args.reference_tolerance,
            include_differences=details, text_layout=layout, input_options=input_options, reference_project_dirs=project_dirs,
            reference_applications=applications, report=report)
    except CheckOptionsError as error:
        parser.error(str(error))
    except PROCESSING_ERRORS as error:
        failure = dict(type=type(error).__name__, message=str(error))
        if isinstance(error, lib.UnsupportedFileError):
            failure.update({name: value for name in ('family', 'format', 'version', 'reason')
                            if (value := getattr(error, name, None)) is not None})
        if args.output is not None:
            try:
                write_report(args.output, dict(input=str(args.input), status='error', needs_review=True, invocation=invocation,
                    formats=args.formats, version=args.version, sequences=args.sequences, cycles=args.cycles,
                    references=[str(path) for path in args.reference],
                    reference_project_dir=args.reference_project_dir,
                    reference_applications=args.reference_application,
                    font_config=str(args.font_config) if args.font_config is not None else None,
                    input_options=input_options,
                    error=failure), report)
                console.info(f'Wrote {args.output}')
            except OSError as report_error:
                console.diagnostic('error', f'Could not write {args.output}: {report_error}')
        message = failure['message']
        if failure.get('reason') == 'version' and 'version' in failure and 'format' in failure:
            message += f" ({failure['format'].upper()} version {failure['version']})"
        return console.failure('check failed', message, report=report)
    try:
        console.report(report)
        coverage = result['reference_coverage']
        referenced = sum(row['supplied'] > 0 for row in coverage)
        model_count = sum(row['model_checked'] for row in coverage)
        serialized_count = sum(row['serialized_checked'] for row in coverage)
        console.info(f'DipTrace references were supplied for {referenced} of {len(coverage)} output targets. '
                     f'Completed {model_count} model and {serialized_count} serialized comparisons.')
        for unavailable in result.get('unavailable_references', ()):
            console.diagnostic('error', f"Reference {unavailable['path']}: {unavailable['error']['message']}")
        if args.output is not None:
            result['invocation'] = invocation
            if args.font_config is not None:
                result['font_config'] = str(args.font_config)
            write_report(args.output, result, report, spooled=bool(details))
            console.info(f'Wrote {args.output}')
        for lane in result['results']:
            label = f"{lane['format'].upper()} schema {lane['version']}"
            if application := lane.get('target_application'):
                label += f" (DipTrace {application})"
            show_cycle_status(console, label, lane, args.cycles)
            first = lane['cycles'][0]['initial'] or {}
            if remaining := first.get('generated_label_reference_coverage', {}).get('unverified', 0):
                label_count = 'label' if remaining == 1 else 'labels'
                if label_references := first['generated_label_references']:
                    references = 'reference' if len(label_references) == 1 else 'references'
                    verb = 'remains' if remaining == 1 else 'remain'
                    console.info(f'  {remaining} generated schematic {label_count} {verb} unverified '
                                 f'using the supplied DipTrace {references}.')
                else:
                    verb = 'needs' if remaining == 1 else 'need'
                    console.info(f'  {remaining} generated schematic {label_count} still {verb} '
                                 'a matching DipTrace DCH or ASC reference.')
            for reference in lane['references']:
                console.info(f"  reference {reference['path']}: {reference['status']}")
                for name, view in (('model', 'model'), ('serialized', 'serialized'), ('byte_fallback', 'byte fallback')):
                    if error := reference.get(name+'_error'):
                        console.diagnostic('error', f'{view}: {error}')
                    if comparison := reference.get(name):
                        show_comparison(comparison, console, label=view)
            for step in lane['cycles']:
                comparison = step['initial'] if step['cycle'] == 1 else step['stability']
                label = f"cycle {step['cycle']}"
                show_comparison(comparison, console, label=label)
                if step['serialized'] is not None:
                    show_comparison(step['serialized'], console, label=f'{label} structure')
        for lane in result['mixed_cycles']:
            sequence = ' -> '.join(f"{step['format'].upper()} {step['version']}"
                + (f" (DipTrace {step['target_application']})" if 'target_application' in step else '')
                for step in lane['sequence'])
            show_cycle_status(console, sequence, lane, args.cycles)
            for cycle in lane['cycles']:
                for step in cycle['steps']:
                    label = f"cycle {cycle['cycle']}, {step['format'].upper()}"
                    show_comparison(step['model'], console, label=label)
                    if step['serialized'] is not None:
                        show_comparison(step['serialized'], console, label=f'{label} structure')
        return int(result['needs_review'])
    except PROCESSING_ERRORS as error:
        return console.failure('check failed', error, report=report)


def show_cycle_status(console, label, lane, cycles):
    note = ''
    if change := lane.get('later_change'):
        note = f", continuing change at cycle {change['cycle']}, step {change['step']}"
    elif settled := lane.get('settled_after_cycle'):
        note = f", settled after cycle {settled}"
        if change := lane.get('settling_change'):
            note += f", change at cycle {change['cycle']}, step {change['step']}"
    elif change := lane.get('first_repeat_change'):
        note = f", first repeat difference at cycle {change['cycle']}, step {change['step']}, stability unconfirmed"
    console.info(f"{label}: {lane['status']} ({cycles} cycles{note})")


def show_comparison(comparison, console, *, label):
    if not comparison['counts']:
        if comparison.get('byte_difference_accepted_by'):
            console.info(f'  {label}: equivalent text presentation')
        return
    maxima = comparison['maximum_numeric_delta_by_unit']
    detail = '; numeric maxima: '+', '.join(f'{value} {unit}' for unit, value in maxima.items()) if maxima else ''
    counts = ', '.join(f'{count} {name}' for name, count in comparison['counts'].items())
    accepted = sum(comparison['accepted'].values())
    console.info(f"  {label}: {counts} ({accepted} accepted, {comparison['unexplained']} unexplained){detail}")
    if matches := comparison.get('unexplained_input_matches'):
        labels = (('generated', 'library output'), ('reference', 'DipTrace reference'), ('neither', 'neither output'))
        alignment = ', '.join(f'{name} {matches[key]:,}' for key, name in labels if key in matches)
        console.info(f'    Input matches among unexplained changes ({alignment}).')
    for example in comparison['examples'][:3]:
        rule = f" [{example['accepted_by']}]" if example['accepted_by'] else ''
        console.diagnostic('warning' if example['accepted_by'] is None else 'info',
            f"{example['kind']}: {example['path']}"+
            (f" (delta {example['delta']} {example['unit'] or 'model units'})" if example['delta'] is not None else '')+rule)


if __name__ == '__main__':
    raise SystemExit(main())
