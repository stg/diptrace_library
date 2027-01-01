"""Distinguish a changed first output from continuing changes across saves."""

from collections import ChainMap, defaultdict
from functools import cache, partial
from itertools import chain
import re

from diptracelib import pattern_bounds, unresolved
from diptracelib.common.measurements import LengthUnits
from diptracelib.source_syntax import load_text_source

from ..common.cli import PROCESSING_ERRORS
from .acceptance import (
    COMPONENT_DISABLED_SYMBOL_NOTICE, FOOTPRINT_DISABLED_DIMENSION_NOTICE,
    PCB_DIP_FILL_UNAVAILABLE, SCHEMATIC_PIN_LABEL_CONFLICT, UNAVAILABLE_PAD_KEY,
    _PCB_PLACED_OWNER, _STANDALONE_BINARY_GRID, _STANDALONE_BODY, _STANDALONE_PATTERN,
    component_disabled_symbol_omissions,
    dchxml_serialized_footprint_grid, disabled_library_projection,
    footprint_disabled_dimension_omissions,
    pcb_binary_projections, pcb_dip_unavailable_fill, pcb_saved_projection_in_text, pcb_serialized_projection,
    pcb_xml_equivalent_frames,
    schematic_placement_angle_grid,
    standalone_binary_footprint_extents, standalone_binary_footprint_grid, standalone_xml_frame_values,
    standalone_pad_default_membership,
    standalone_xml_grid_projection, standalone_xml_initial_footprint_geometry, standalone_xml_length_units,
    standalone_xml_measured_save_extents, unavailable_pin_key, _wire_grid,
)
from .asc_frames import (
    asc_footprint_frames, asc_owner_model_agreement, asc_remeasured_sizes,
    footprint_extent_bounds, footprint_frame_origins,
)
from .asc_slots import DisabledAscSlots
from .comparison import binary_return_rules, compare, model_changes, status
from .component_symbol_geometry import (
    component_symbol_geometry, component_symbol_xml_grid_projection, repeated_elixml_symbol_grid,
)
from .elixml_binary_symbols import elixml_after_binary_symbol_geometry
from .library_catalogue import catalogue_models_agree
from .pcb_classification import pcb_dip_empty_cache
from .pcb_drawing_precision import (
    PCB_XML_BOARD_DRAWING_RETURN_GRID, PCB_XML_PLACED_DRAWING_VERTEX_UNITS,
    pcb_xml_board_drawing_return, pcb_xml_saved_drawing_vertices,
    verified_dip_board_drawing_fields, verified_dip_drawing_vertices,
)
from .pcb_fill import pcb_xml_unavailable_fill_return
from .pcb_placement_precision import (
    DIP_PLACEMENT_EXTENT, pcb_xml_saved_placement_extents, pcb_xml_verified_placement_coordinates,
)
from .reference import (
    _xml_reference_units, compare_binary, compare_serializations, reuse_standalone_token_comparison,
    unattached_component_footprints,
)
from .schematic_drawing_defaults import initial_dch_sheet_drawing_grid, initial_dch_symbol_drawing_grid
from .schematic_extents import (
    XML_REMEASURED_EXTENT_RULE, dchxml_serialized_symbol_sizes, footprint_wire_fields, initial_dch_placed_symbol_grid,
    initial_wire_extents, initial_xml_footprint_grid, initial_xml_footprint_origins, initial_xml_pad_grid,
    initial_xml_symbol_sizes, repeated_wire_extents, repeated_xml_footprint_grid, repeated_xml_footprint_origins,
    repeated_xml_pad_grid, repeated_xml_symbol_sizes,
)
from .schematic_marking_precision import (
    dchxml_serialized_marking_grid, initial_xml_marking_offsets, repeated_xml_marking_grid,
)
from .schematic_pin_precision import initial_dch_pin_grid, schematic_asc_pin_label_fields, schematic_asc_pin_label_return
from .schematic_xml_geometry import (
    DCHXML_SHEET_DRAWING_GRID, DCHXML_SYMBOL_GEOMETRY_GRID, dchxml_serialized_sheet_drawing_grid,
    dchxml_serialized_symbol_geometry_grid,
)
from .xml_binary_footprint_positions import standalone_binary_footprint_positions
from .xml_binary_footprint_sizes import standalone_binary_footprint_sizes
from .xml_binary_pad_styles import binary_style_grid_owners, standalone_binary_style_fields


_FOOTPRINT = re.compile(_STANDALONE_PATTERN)
ASC_RESTORED_FOOTPRINT_GRID = 'standalone-asc-restored-footprint-grid'
PCB_XML_MIXED_PLACEMENT = 'pcb-xml-repeated-dip-placement-projection'
PCB_DIP_PLACEMENT_PROOFS = frozenset({
    'pcb-dip-compensated-anchor-grid', 'pcb-dip-compensated-pivot-grid',
    'pcb-dip-compensated-placement-frame', 'pcb-dip-placement-coordinate-grid',
    'pcb-dip-pad-local-grid', 'pcb-placed-drawing-grid', DIP_PLACEMENT_EXTENT,
    'pcb-positional-placed-drawing-grid', 'pcb-positional-placed-pad-grid',
    'pcb-positional-placement-origin-grid', 'pcb-positional-placed-hole-grid',
    'pcb-positional-fixed-marking-grid',
})
_PCB_XML_PLACEMENT_PROOFS = frozenset({
    'pcb-xml-compensated-placement-frame', 'pcb-xml-recentered-placed-pad-position',
    'pcb-xml-placed-pad-position-units', 'pcb-xml-remeasured-placement-extent',
    'pcb-xml-recalculated-placement-extent', 'pcb-xml-declared-footprint-length-units',
    'pcb-xml-placed-coordinate-units', 'pcb-xml-fixed-marking-position-units',
    PCB_XML_PLACED_DRAWING_VERTEX_UNITS,
})
_PCB_LENGTH = ('number', 'shared length')


def _standalone_binary_grid_rules(before, after, left, right, *, pad_default_owners=()):
    grid = standalone_binary_footprint_grid(before, after, left, right)
    if pad_default_owners:
        grid.update(standalone_pad_default_membership(before, after, left, right, pad_default_owners, 'lib'))
    grid.update(standalone_binary_footprint_extents(before, after, left, right, grid))
    return grid


def standalone_asc_restored_footprint_grid(original, binary, returned, left, right, checked, *, pad_default_owners):
    """Account for an accepted native grid change reversed exactly by ASC."""
    candidates = {path: ASC_RESTORED_FOOTPRINT_GRID for path in (left.keys() & right.keys()) - checked.keys()
                  if left[path] != right[path] and left[path][0] == right[path][0] == 'number' and _FOOTPRINT.match(path)}
    if not candidates:
        return {}
    reopened = model_changes(original, returned)
    restored = binary_return_rules(left, right, candidates, reopened, {}, _FOOTPRINT.match)
    if not restored:
        return {}
    earlier, saved = model_changes(original, binary)
    reversed_fields = {path for path in restored if earlier.get(path) == right[path] and saved.get(path) == left[path]}
    if not reversed_fields:
        return {}
    grid = _standalone_binary_grid_rules(original, binary, earlier, saved, pad_default_owners=pad_default_owners)
    return dict.fromkeys(reversed_fields & grid.keys(), ASC_RESTORED_FOOTPRINT_GRID)


def _standalone_binary_footprint_xml(before, after, *, models, grid, frames, attached, declarations, checked,
                                     measure_repeated_extents=False):
    rules = standalone_xml_grid_projection(before, after, grid, frames=frames,
                                           footprint_matches=declarations.matches if declarations is not None else ())
    rules.update(standalone_binary_footprint_positions(before, after, models=models, grid=grid,
                                                       checked=ChainMap(rules, checked), attached=attached,
                                                       declarations=declarations))
    rules.update(standalone_binary_footprint_sizes(before, after, models=models, frames=frames,
                                                  grid=grid, checked=rules, attached=attached,
                                                  declarations=declarations))
    if measure_repeated_extents:
        coordinates = {path.removesuffix('/@0') for path, rule in rules.items()
                       if isinstance(path, str) and path.endswith('/@0')
                       and rule in (_STANDALONE_BINARY_GRID, 'standalone-xml-drawing-vertex-projection',
                                    'standalone-xml-pad-position-units')}
        sizes = standalone_xml_measured_save_extents(before, after, frames=frames, coordinates=coordinates)
        rules = sizes | rules
    return rules


def standalone_xml_after_binary_options(original, binary, *, attached, reopened_xml):
    """Connect a first XML comparison to the already reopened binary step."""
    left, right = model_changes(original, binary)
    grid = _standalone_binary_grid_rules(original, binary, left, right)
    symbol = component_symbol_geometry(original, binary, left, right, None, 'eli') if attached else {}
    frames = tuple(standalone_xml_frame_values(doc, grid, attached=attached) for doc in (original, binary))

    def projection(before, after):
        measured = (elixml_after_binary_symbol_geometry(before, after, models=(original, binary), model_rules=symbol,
                                                        reopened_xml=reopened_xml) if attached else {})
        return measured | component_symbol_xml_grid_projection(before, after, symbol)

    options = dict(projection=projection, binary_footprint_projection=partial(
        _standalone_binary_footprint_xml, models=(original, binary), grid=grid, frames=frames, attached=attached))
    if affected := binary_style_grid_owners(grid):
        options['pad_style_projection'] = partial(standalone_binary_style_fields, models=(original, binary), grid=grid,
                                                  affected=affected)
    return options


def schematic_asc_pin_label_stability(receipts):
    """Follow the same first DCH warning into each later ASC readback."""
    def verify(expected, actual, left, right, data, _writer_input):
        return {path: SCHEMATIC_PIN_LABEL_CONFLICT
                for path, (old, saved) in schematic_asc_pin_label_return(actual, receipts).items()
                if left.get(path) == ('text', '', old['StringNumber'])
                and right.get(path) == ('text', '', saved['StringNumber'])}

    def wire_options(rules):
        verified = {path: receipts[path][:2] for path in rules}
        return dict(projection=partial(schematic_asc_pin_label_fields, verified=verified))

    return ProjectionStability(verify, wire_options)


def component_binary_pin_key_stability(receipts, baseline, first_bytes, render):
    """Follow a verified unavailable ELIXML key back to subsequent ELI saves."""
    keys, users = {}, defaultdict(set)
    for path, (original, saved) in receipts.items():
        if path.endswith('/Pad') and original[0] == saved[0] == 'unresolved':
            owner = path.removesuffix('/Pad')
            keys[owner] = saved[2]['Index'][2]
            component = owner.split('/Parts[1]/', 1)[0]
            users[component, original[2]['Index'][2]].add(owner)

    def identity(pin):
        part = pin.parent.parent
        component = part.parent.parent
        return (component['Name'], part['PartName'], part['PartType'],
                *(pin[field] for field in ('Name', 'StringNumber', 'Type', 'Enabled')))

    def verify(expected, actual, left, right, _data, writer_input):
        proved = set()
        for owner, key in keys.items():
            path = owner+'/Pad'
            if receipts[path] != (left.get(path), right.get(path)):
                continue
            old, written, new = (doc.select(owner) for doc in (expected, writer_input, actual))
            if not len(old) == len(written) == len(new) == 1:
                continue
            if (identity(old[0]) == identity(written[0]) == identity(new[0])
                    and unavailable_pin_key(written[0]) == key == unavailable_pin_key(new[0])
                    and (old[0]['X'], old[0]['Y']) == (new[0]['X'], new[0]['Y'])):
                proved.add(owner)
        retained = set().union(*(group for group in users.values() if group <= proved))
        return {path: UNAVAILABLE_PAD_KEY for path, pair in receipts.items()
                if path.rsplit('/', 1)[0] in retained and pair == (left.get(path), right.get(path))}

    def wire_options(rules):
        # Prove the original writer state and then change only the checked
        # selectors. Binary ranges remain visible in the report.
        if compare_binary(first_bytes, render(baseline))['unexplained']:
            return {}
        projected = baseline.clone()
        for owner, key in keys.items():
            if owner+'/Pad' in rules:
                projected.one(owner)['Pad'] = unresolved({'Index': key})
        return dict(eli_pin_key_projection=render(projected))

    return ProjectionStability(verify, wire_options)


def standalone_grid_stability(before, after, changes, initial_input, *, attached):
    grid = _standalone_binary_grid_rules(before, after, *changes)
    paths = grid.keys()
    symbol = component_symbol_geometry(before, after, *changes, None, 'eli') if attached else {}
    binary_values = {path: changes[1][path][2] for path in symbol}
    if not paths and not binary_values:
        return None

    def extent_paths(verified):
        owners = {match['owner'] for path in verified if (match := _STANDALONE_BODY.match(path)) is not None}
        return {f'{owner}/{field}' for owner in owners for field in ('Width', 'Height')}

    sizes = extent_paths(paths)
    initial_frames = standalone_xml_frame_values(initial_input, paths | sizes, attached=attached)
    family, xml = ('component', 'elixml') if attached else ('pattern', 'libxml')

    def verify(expected, actual, left, right, data, _writer_input):
        rules = _standalone_binary_grid_rules(expected, actual, left, right)
        verified = {path: rules[path] for path in paths & rules.keys()}
        missing = (paths & left.keys() & right.keys()) - verified.keys()
        reopened = model_changes(after, actual) if missing or binary_values else None
        if missing:
            units = standalone_xml_length_units(actual, *reopened, data)
            units.update(standalone_xml_initial_footprint_geometry(after, actual, *reopened, data,
                                                                  family=family, format=xml, accounted=units))
            candidates = {path: grid[path] for path in missing}
            verified.update(binary_return_rules(left, right, candidates, reopened, units, _FOOTPRINT.match))
        if binary_values:
            returned = component_symbol_geometry(expected, actual, left, right, data, 'elixml', binary_values=binary_values)
            verified.update(returned)
            verified.update(repeated_elixml_symbol_grid(after, actual, data, left, right, symbol, reopened, verified=returned))
        # A computed size can stay exact in the binary step and change only
        # when the independently verified body is read back from XML.
        if (sizes & left.keys() & right.keys()) - verified.keys():
            measured = standalone_binary_footprint_extents(expected, actual, left, right, verified)
            verified.update((path, measured[path]) for path in sizes & measured.keys())
        return verified

    def wire_options(rules, measured):
        verified_footprints = {path: rules[path] for path in rules.keys() & paths}
        symbol_rules = {path: rules[path] for path in rules.keys() & symbol.keys()}

        def projection(earlier, saved):
            frame = (elixml_after_binary_symbol_geometry(earlier, saved, models=(before, after),
                                                        model_rules=symbol_rules, repeated_only=True)
                     if symbol_rules else {})
            return component_symbol_xml_grid_projection(earlier, saved, symbol_rules) | frame

        options = dict(projection=projection, binary_footprint_projection=partial(
            _standalone_binary_footprint_xml, models=(before, after), grid=verified_footprints,
            frames=(initial_frames, measured), attached=attached, measure_repeated_extents=bool(verified_footprints)))
        if affected := binary_style_grid_owners(verified_footprints):
            options['pad_style_projection'] = partial(standalone_binary_style_fields, models=(before, after),
                                                      grid=verified_footprints, affected=affected)
        return options

    def measure(writer_input, verified):
        paths = (verified.keys() | extent_paths(verified)) & initial_frames.keys()
        return standalone_xml_frame_values(writer_input, paths, attached=attached)

    return ProjectionStability(verify, wire_options, measure=measure)


def standalone_asc_omission_stability(before, changes, owners, initial_asc, render):
    """Follow verified disabled members omitted by the first native save."""
    symbols = owners.get(COMPONENT_DISABLED_SYMBOL_NOTICE, set())
    dimensions = owners.get(FOOTPRINT_DISABLED_DIMENSION_NOTICE, set())
    projected = disabled_library_projection(before, symbols | dimensions)
    if projected is None:
        return None
    expected_left, expected_right = model_changes(before, projected)
    paths = expected_left.keys() | expected_right.keys()
    left, right = changes
    if not paths or any((left.get(path), right.get(path)) != (expected_left.get(path), expected_right.get(path))
                        for path in paths):
        return None
    rules = component_disabled_symbol_omissions(before, left, right, symbols)
    rules.update(footprint_disabled_dimension_omissions(before, left, right, dimensions))
    if paths != rules.keys():
        return None

    predicted_asc = None
    try:
        # A plain save must reproduce the first ASC before attributing the
        # projected save's byte differences to the removed records.
        if render(before.clone()) == initial_asc:
            predicted_asc = render(projected)
    except PROCESSING_ERRORS:
        pass

    def verify(expected, actual, left, right, data, _writer_input):
        return {path: rules[path] for path in paths
                if (left.get(path), right.get(path)) == (expected_left.get(path), expected_right.get(path))}

    def wire_options(repeated):
        return dict(asc_after_binary_omission=predicted_asc) if repeated.keys() == paths else {}

    return ProjectionStability(verify, wire_options)


def standalone_asc_after_binary_options(original, returned, omitted, *, attached, remeasure_sizes=False):
    """Verify the model reached when returning to the input's ASC syntax."""
    unattached = unattached_component_footprints(original, returned) if attached else ()
    projected = disabled_library_projection(original, omitted) if omitted else original
    if projected is None:
        return dict(unattached_asc=unattached) if unattached else {}
    earlier, saved = model_changes(projected, returned)
    pending = earlier.keys() | saved.keys()
    origins = footprint_frame_origins(projected, returned, earlier, saved)
    bounds = footprint_extent_bounds(projected, returned, earlier, saved, pattern_bounds)
    missing = defaultdict(set)
    for path in omitted:
        collection, _, member = path.rpartition('/')
        _, _, index = member.partition('[')
        missing[collection].add(int(index[:-1]))
    omitted_asc_slots = {path: DisabledAscSlots(original.one(path).child_count(), frozenset(ordinals))
                         for path, ordinals in missing.items()}

    verified_models = asc_owner_model_agreement(pending)

    def model_agrees(owner=None, *, independent_fields=()):
        return verified_models(owner, independent_fields=independent_fields)

    def projection(before, after):
        nonlocal verified_models
        modeled, serialized = asc_footprint_frames(before, after, earlier, saved, origins,
                                                   attached=attached, extent_bounds=bounds,
                                                   omitted_asc_slots=omitted_asc_slots)
        if modeled:
            verified_models = asc_owner_model_agreement(pending - modeled.keys())
        if remeasure_sizes:
            def measure(owner):
                return tuple(pattern_bounds(document.one(owner)) for document in (original, returned))

            serialized.update(asc_remeasured_sizes(before, after, attached=True,
                                                   model_agrees=verified_models, measure=measure))
        return serialized

    return dict(model_agrees=model_agrees, omitted_asc_slots=omitted_asc_slots, projection=projection,
                unattached_asc=unattached)


def pcb_wire_stability(before, after, changes, owners, format, version, *, first_data, first_writer, return_geometry):
    rules = pcb_binary_projections(before, after, *changes, owners, version)
    _, saved = changes
    # An omitted option has no retained binary value to match to a later text field.
    values = {path: (rule, saved[path]) for path, rule in rules.items() if path in saved}
    directory = pcb_dip_empty_cache(after, *changes) if format == 'asc' and version >= 39 else {}
    unfilled = ({path for path in pcb_dip_unavailable_fill(before, *changes, owners.get(PCB_DIP_FILL_UNAVAILABLE, ()))
                 if path.endswith('/Poured')} if format == 'dipxml' else set())
    if format != 'dipxml' and not values and not directory and not return_geometry:
        return None
    drawing_grid = verified_dip_drawing_vertices(return_geometry)
    board_grid = verified_dip_board_drawing_fields(return_geometry)
    extent_grid = {path for path, rule in return_geometry.items() if rule == DIP_PLACEMENT_EXTENT}
    previous_check = None
    verified_wire_fields = None
    verified_projected_vertices = None
    last_changes = None

    @cache
    def first_xml():
        return load_text_source(first_data, format='dipxml', family='pcb', retain_source=False)

    def verify(expected, actual, left, right, data, writer_input):
        nonlocal previous_check, verified_wire_fields, verified_projected_vertices, last_changes
        last_changes = left, right
        proved = pcb_saved_projection_in_text(values, left, right, data, format, actual)
        if directory and pcb_dip_empty_cache(actual, left, right) == directory:
            proved.update(directory)
        vertices = drawing_grid & left.keys() & right.keys()
        board_fields = board_grid & left.keys() & right.keys()
        extents = extent_grid & left.keys() & right.keys()
        wire = {}
        projected = {}
        if vertices or board_fields or extents or unfilled:
            if previous_check is not None and (data, left, right) == previous_check[:3]:
                _, _, _, written, modeled, wire, projected = previous_check
            else:
                written = load_text_source(data, format='dipxml', family='pcb', retain_source=False)
                modeled, wire = ({}, {})
                if vertices:
                    modeled, wire = pcb_xml_saved_drawing_vertices(
                        first_xml(), written, before, after, vertices, reopened=actual)
                    _, projected = pcb_xml_saved_drawing_vertices(
                        first_xml(), written, expected, actual, vertices, projected_frame=True)
                if extents:
                    sizes, declarations = pcb_xml_saved_placement_extents(first_xml(), written,
                        writers=(first_writer, after), readers=(before, actual), changes=(left, right),
                        candidates=extents, verified=proved | modeled)
                    modeled.update(sizes)
                    wire.update(declarations)
                if unfilled:
                    fills, flags = pcb_xml_unavailable_fill_return(
                        first_xml(), written, left, right, expected, actual, unfilled)
                    modeled.update(fills)
                    wire.update(flags)
                previous_check = data, left, right, written, modeled, wire, projected
            proved.update(modeled)
            if board_fields:
                drawing_fields = pcb_xml_board_drawing_return(first_xml(), written,
                    original=before, binary=writer_input, reopened=actual, candidates=board_fields)
                proved.update(dict.fromkeys(board_fields.intersection(drawing_fields.values()),
                                            PCB_XML_BOARD_DRAWING_RETURN_GRID))
                wire = wire | {path: {field} for path, field in drawing_fields.items() if field in board_fields}
        verified_wire_fields = wire if verified_wire_fields is None else {
            path: uses for path, uses in verified_wire_fields.items() if wire.get(path) == uses
        }
        verified_projected_vertices = projected if verified_projected_vertices is None else {
            path: uses for path, uses in verified_projected_vertices.items() if projected.get(path) == uses
        }
        return proved

    def wire_options(rules):
        wire = {path: rules[next(iter(uses))] for path, uses in (verified_wire_fields or {}).items() if uses <= rules.keys()}
        left, right = last_changes
        placement = {path: (left[path], right[path]) for path, rule in rules.items() if rule == PCB_XML_MIXED_PLACEMENT}
        wire.update((path, PCB_XML_MIXED_PLACEMENT) for path, uses in (verified_projected_vertices or {}).items()
                    if path not in wire and uses <= placement.keys())

        def verify_wire(original, written):
            coordinates = pcb_xml_verified_placement_coordinates(original, written, placement,
                                                                  PCB_XML_MIXED_PLACEMENT) if placement else {}
            return pcb_serialized_projection(original, written, rules, values) | wire | coordinates

        return dict(projection=verify_wire)

    return ProjectionStability(verify, wire_options)


def pcb_placement_transition(changes, rules):
    """Keep the exact endpoints of each changed placed length, with its proof if available."""
    before, after = changes
    result = {}
    for path in before.keys() | after.keys():
        a, b = before.get(path, ()), after.get(path, ())
        if a != b and (a[:2] == _PCB_LENGTH or b[:2] == _PCB_LENGTH) and _PCB_PLACED_OWNER.match(path):
            result[path] = a, b, rules.get(path)
    return result


def repeated_pcb_placement_projection(changes, binary, text):
    """Join two verified changes at the same intermediate numeric fact."""
    before, after = changes
    rules = {}
    for path in (binary.keys() | text.keys()) & before.keys() & after.keys():
        first, last = before[path], after[path]
        if first == last or first[:2] != _PCB_LENGTH or last[:2] != _PCB_LENGTH:
            continue
        a, b, first_rule = binary.get(path, (first, first, None))
        c, d, last_rule = text.get(path, (last, last, None))
        if (a == first and b[:2] == _PCB_LENGTH and b == c and d == last
                and (a == b or first_rule in PCB_DIP_PLACEMENT_PROOFS)
                and (c == d or last_rule in _PCB_XML_PLACEMENT_PROOFS)):
            rules[path] = PCB_XML_MIXED_PLACEMENT
    return rules


def schematic_extent_stability(before, after, changes):
    evidence = initial_wire_extents(before, after, *changes)
    if not evidence:
        return None

    def verify(expected, actual, left, right, data, _writer_input):
        return repeated_wire_extents(evidence, left, right)

    def wire_options(rules):
        return dict(dch_extents=footprint_wire_fields(evidence, rules))

    return ProjectionStability(verify, wire_options)


def schematic_xml_grid_stability(before, after, changes, initial_xml):
    units = LengthUnits(_xml_reference_units(initial_xml, 'dchxml'))
    # XML prints the verified DCH coordinate in display units. Reopening
    # that value can give an adjacent double even with identical geometry.
    def reopen(value):
        return units.to_shared(units.from_shared(value))

    pads = initial_xml_pad_grid(before, after, *changes, reopen)
    origins = initial_xml_footprint_origins(*changes, reopen)
    vertices, extents, measured_sizes = initial_xml_footprint_grid(before, after, *changes, reopen, pads=pads, origins=origins)
    angles = schematic_placement_angle_grid(*changes)
    placement = initial_dch_placed_symbol_grid(*changes, angles)
    offsets = initial_xml_marking_offsets(*changes, placement, angles, reopen)
    symbols = initial_xml_symbol_sizes(before, after, *changes, placement, reopen)
    positions = {path for path in placement if path.endswith(('/X', '/Y'))}
    paths = (positions | initial_dch_symbol_drawing_grid(before, after, *changes).keys()
             | initial_dch_pin_grid(before, after, *changes, angles, reopen=reopen).keys())
    length = ('number', 'shared length')

    def coordinate_proofs(paths):
        first, binary = changes
        return {path: (first[path], binary[path], (*length, reopen(binary[path][2])))
                for path in paths if first[path][:2] == binary[path][:2] == length}

    geometry = coordinate_proofs(paths)
    sheet_drawings = coordinate_proofs(initial_dch_sheet_drawing_grid(before, after, *changes))
    if not any((vertices, pads, origins, offsets, symbols, geometry, sheet_drawings)):
        return None

    def printed_grid(first, last):
        return first and last and first[:2] == last[:2] == length and reopen(_wire_grid(first[2])) == last[2]

    def verify(expected, actual, left, right, data, _writer_input):
        if _xml_reference_units(data, 'dchxml') != units.units:
            return {}
        geometry_rules = {}
        if geometry:
            turn = schematic_placement_angle_grid(left, right)
            projected = (initial_dch_placed_symbol_grid(left, right, turn, length_projection=printed_grid).keys()
                         | initial_dch_symbol_drawing_grid(expected, actual, left, right, length_projection=printed_grid).keys()
                         | initial_dch_pin_grid(expected, actual, left, right, turn, length_projection=printed_grid).keys())
            geometry_rules = {path: DCHXML_SYMBOL_GEOMETRY_GRID for path in projected & geometry.keys()
                              if (left.get(path), right.get(path)) == geometry[path][::2]}
        sheet_rules = {}
        if sheet_drawings:
            projected = initial_dch_sheet_drawing_grid(expected, actual, left, right, length_projection=printed_grid)
            sheet_rules = {path: DCHXML_SHEET_DRAWING_GRID for path in projected.keys() & sheet_drawings.keys()
                           if (left.get(path), right.get(path)) == sheet_drawings[path][::2]}
        origin_rules = repeated_xml_footprint_origins(left, right, origins)
        pad_rules = repeated_xml_pad_grid(expected, actual, left, right, pads, origins=origin_rules)
        return (repeated_xml_footprint_grid((vertices, extents, measured_sizes), left, right,
                                             pads=pad_rules, origins=origin_rules, reopen=reopen)
                | origin_rules | pad_rules
                | repeated_xml_marking_grid(left, right, offsets)
                | repeated_xml_symbol_sizes(actual, left, right, symbols, verified_geometry=geometry_rules)
                | geometry_rules | sheet_rules)

    def wire_options(rules):
        printed_sizes = {path for path, rule in rules.items()
                         if rule == XML_REMEASURED_EXTENT_RULE or (path in extents and path in measured_sizes
                                                                 and extents[path][1:] == measured_sizes[path][1:])}
        coordinates = vertices | pads | origins
        proofs = {path: extents[path] if path in extents else (rules[path], *coordinates[path])
                  for path in rules.keys() & (extents.keys() | coordinates.keys()) if path not in printed_sizes}
        proofs.update((path, (rules[path], *measured_sizes[path][1:])) for path in printed_sizes)
        saved_offsets = {path: offsets[path] for path in rules.keys() & offsets.keys()}
        saved_symbols = {path: symbols[path] for path in rules.keys() & symbols.keys()}
        saved_geometry = {path: geometry[path] for path in rules.keys() & geometry.keys()}
        saved_sheet_drawings = {path: sheet_drawings[path] for path in rules.keys() & sheet_drawings.keys()}
        return dict(projection=lambda a, b: (dchxml_serialized_footprint_grid(a, b, proofs, measured_sizes=printed_sizes)
                                             | dchxml_serialized_marking_grid(a, b, saved_offsets)
                                             | dchxml_serialized_symbol_sizes(a, b, saved_symbols)
                                             | dchxml_serialized_symbol_geometry_grid(a, b, saved_geometry)
                                             | dchxml_serialized_sheet_drawing_grid(a, b, saved_sheet_drawings)))

    return ProjectionStability(verify, wire_options)


class ProjectionStability:
    """Keep only format projections repeated at the same fields on every pass."""

    def __init__(self, verify, wire_options, *, measure=None):
        self._verify = verify
        self._wire_options = wire_options
        self._measure = measure
        self._proofs = {}
        self._observed = []

    def observe(self, step, expected, actual, data, changes, writer_input, *, wire_rules=None, model_rules=None):
        if self._verify is None:
            return
        left, right = changes
        verified = (model_rules or {}) | self._verify(expected, actual, left, right, data, writer_input)
        proofs = {path: (rule, left.get(path), right.get(path)) for path, rule in verified.items()}
        if self._observed:
            proofs = {path: proof for path, proof in proofs.items() if self._proofs.get(path) == proof}
        if not proofs:
            self._verify = None
            self._observed.clear()
            return
        self._proofs = proofs
        measured = self._measure(writer_input, proofs) if self._measure is not None else None
        if self._observed:
            _, previous_data, previous_changes, _, _ = self._observed[-1]
            if data == previous_data:
                data = previous_data
            if changes == previous_changes:
                changes = previous_changes
        self._observed.append((step, data, changes, measured, wire_rules))

    def apply(self, expected, *, family, model_options, reference_options, exclude_rules=()):
        if len(self._observed) < 2:
            return False
        rules = {path: proof[0] for path, proof in self._proofs.items() if proof[0] not in exclude_rules}
        if not rules:
            return False
        options = self._wire_options(rules) if self._measure is None else None
        previous_data, previous_measurement, previous_rules, wire = None, None, None, None
        for step, data, changes, measured, wire_rules in self._observed:
            same_proof = measured == previous_measurement and wire_rules == previous_rules
            if data is not previous_data or not same_proof:
                format = step['format']
                wire = (reuse_standalone_token_comparison(expected, previous_data, data, format, wire)
                        if previous_data is not None and same_proof else None)
                if wire is None:
                    wire_options = options if options is not None else self._wire_options(rules, measured)
                    if wire_rules:
                        projection = wire_options.get('projection')

                        def combined(before, after):
                            return wire_rules | (projection(before, after) if projection is not None else {})

                        wire_options = dict(wire_options, projection=combined)
                    wire = compare_serializations(expected, data, format=format, family=family,
                                                  **wire_options, **reference_options)
            step.update(model=compare(*changes, **model_options, projection_rules=rules), serialized=wire)
            previous_data, previous_measurement, previous_rules = data, measured, wire_rules
        return True


class CycleStability:
    def __init__(self, cycles, model_tolerance, serialized_tolerance, include_differences):
        self.cycles = cycles
        self.model_tolerance = model_tolerance
        self.serialized_tolerance = serialized_tolerance
        self.include_differences = include_differences
        self._previous = {}
        self._anchored = {}
        self._adjacent = []
        self._later_change = None
        self._last_changed_cycle = None

    def observe(self, cycle, phase, actual, data, model, serialized, *, format, family):
        self._anchored[cycle, phase] = model, serialized
        model_changed = bool(model['counts'])
        wire_changed = serialized is not None and not serialized['bytes_equal']
        prove_xml_frames = (family, format) == ('pcb', 'dipxml')
        previous, previous_data = self._previous.pop(phase, (None, None))
        if cycle < self.cycles and (model_changed or wire_changed):
            # A change from save one can matter at the next save even when
            # the anchored comparison accepted it. For wire-only changes,
            # the anchored model comparison also applies to the next pair.
            self._previous[phase] = (actual if model_changed or prove_xml_frames else None,
                                     data if serialized is not None else None)
        if cycle == 2:
            return

        changes = model_changes(previous, actual) if previous is not None else None
        model_rules = {}
        if previous_data is not None:
            projection = None
            if prove_xml_frames:
                def projection(before, after):
                    modeled, wire = pcb_xml_equivalent_frames(before, after, previous, actual, changes)
                    model_rules.update(modeled)
                    return wire
            serialized = compare_serializations(previous_data, data, format=format, family=family,
                tolerance=self.serialized_tolerance,
                model_equal=not model['counts'] if changes is None else changes[0] == changes[1], projection=projection,
                include_differences=self.include_differences, reopened_repeat=actual,
                catalogue_equal=catalogue_models_agree(changes, format))
        if changes is not None:
            model = compare(*changes, tolerance=self.model_tolerance, projection_rules=model_rules,
                            include_differences=self.include_differences)

        changed, evidence = {}, {}
        for view, comparison, adjacent in (('model', model, previous is not None),
                                           ('serialized', serialized, previous_data is not None)):
            if comparison is None:
                continue
            if adjacent and (comparison['counts'] or comparison.get('byte_difference_accepted_by')):
                evidence[view] = dict(compared_to_cycle=cycle-1, **comparison)
            if comparison['needs_review']:
                # The per-save report already holds the complete change list.
                changed[view] = self._change_details(comparison, cycle-1 if adjacent else 1)
        if changed:
            if self._later_change is None:
                self._later_change = dict(cycle=cycle, step=phase+1, **changed)
            self._last_changed_cycle = cycle

        self._adjacent.extend(evidence.values())
        return evidence or None

    @staticmethod
    def _change_details(comparison, compared_to_cycle):
        return dict(compared_to_cycle=compared_to_cycle,
                    **{key: value for key, value in comparison.items() if key != 'differences'})

    def summary(self, initial, *, repeated=None):
        if self._later_change:
            if self._last_changed_cycle == self.cycles:
                return dict(stability='changing', status='drift', later_change=self._later_change)
            return dict(stability='settled', status='review', settled_after_cycle=self._last_changed_cycle,
                        settling_change=self._later_change)
        anchored = self._anchored if repeated is None else repeated
        for (cycle, phase), comparisons in anchored.items():
            changed = {view: self._change_details(comparison, 1)
                       for view, comparison in zip(('model', 'serialized'), comparisons, strict=True)
                       if comparison is not None and comparison['needs_review']}
            if changed:
                change = dict(cycle=cycle, step=phase+1, **changed)
                if cycle == 2 and self.cycles > 2:
                    return dict(stability='settled', status='review', settled_after_cycle=2, settling_change=change)
                return dict(stability='unconfirmed', status='review', first_repeat_change=change)
        return dict(stability='stable', status=status(chain(initial, *anchored.values(), self._adjacent)))
