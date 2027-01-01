"""Verify schematic XML footprint frames and measured extents."""

from collections import defaultdict
from decimal import Decimal
from fractions import Fraction
import math
import re

from diptracelib import Record, _diptrace_native
from diptracelib.common.measurements import LengthUnits

from .acceptance import (
    LEGACY_DCHXML_LENGTH_PLACES, _DCHXML_CACHED_OWNER, _DCHXML_PLACEMENT_OWNER, _dchxml_cached_patterns,
    _dchxml_placed_patterns, _footprint_xml_positions, _xml_attribute, _xml_centered_print_matches, _xml_contents,
    _xml_key, _xml_measured_rounding, _xml_pad_styles, _xml_print_axis_deltas, _xml_unique_keys, _xml_wire_pair,
    dchxml_extent_display_roundoff,
)


_RULE = 'schematic-xml-footprint-frame'
_EXTENT_RULE = 'schematic-xml-recentered-footprint-extent'
_MEASURED_SAVE_EXTENT = 'schematic-xml-measured-save-extent'
_MODEL_FILE_DEFAULT = 'schematic-xml-model-path-default'
_MODEL_VARIABLE = '/Model3D[1]/Model3DFile_Variable'
_OWNER = re.compile(r'(?P<owner>/Schematic\[1\]/(?:Components\[1\]/Part\[\d+\]|CacheLib\[1\]/'
                    r'(?:Slots|ComponentStyles)\[1\]/Slot\[\d+\]/Definition\[\d+\]))/Pattern\[1\]')
_IDENTITY = ('Name', 'RefDes', 'PartName', 'Type', 'PartType', 'Angle', 'X', 'Y')
_MEMBERS = (
    ('Pads/Pad', ('X', 'Y')),
    ('Shapes/Shape/Points_New/pt', ('X', 'Y')),
    ('Holes/Hole', ('X', 'Y')),
    ('Dimensions/Dimension', ('X1', 'Y1', 'X2', 'Y2', 'XD', 'YD')),
    ('Pattern_Groups/pt', ('X', 'Y')),
)
_BOUNDARIES = {
    'Pads/Pad': ('Number_New', 'StringNumber', 'Name'),
    'Holes/Hole': ('Enabled', 'Diam', 'HoleDiam'),
}
LEGACY_FOOTPRINT_FRAME = 'schematic-xml-legacy-footprint-display-frame'
_LEGACY_COORDINATE = re.compile(
    rf'(?P<owner>{_DCHXML_PLACEMENT_OWNER}|{_DCHXML_CACHED_OWNER})/Pattern\[1\]/'
    r'(?:Origin[XY]|(?:Pads|Holes|Shapes|Dimensions|Pattern_Groups)\[1\]/.+/[XY](?:1|2|D)?)'
)
_LEGACY_MEMBERS = (
    ('Pads', 'Pad', ('X', 'Y'), ('StringNumber', 'Name', 'SurfacePad', 'Sided', 'Locked', 'GroupRef')),
    ('Shapes', 'Shape', (), ('Type', 'Layer', 'GroupRef', 'Pad', 'Locked', 'AllLayers', 'TextLine', 'TextAngle')),
    ('Holes', 'Hole', ('X', 'Y'), ('Enabled', 'Locked', 'GroupRef')),
    ('Dimensions', 'Dimension', ('X1', 'Y1', 'X2', 'Y2', 'XD', 'YD'),
     ('Type', 'GroupRef', 'Layer', 'Locked', 'Attachment1', 'Attachment2', 'Anchor1', 'Anchor2')),
    ('Pattern_Groups', 'pt', ('X', 'Y'), ('Name', 'Locked')),
)
_LEGACY_FOOTPRINT_IDENTITY = ('Name', 'Type', 'PatternOrientation')


def _relative_position(a, b, origin, saved_origin):
    values = (a, b, origin, saved_origin)
    if not all(type(value) in (float, int) and math.isfinite(value) for value in values):
        return False
    return abs(math.fsum((b, -a, origin, -saved_origin))) <= math.fsum(map(math.ulp, values))


def footprint_wire_coordinate_matches(a, b, origin, saved_origin, wire, raw_origin, scale, field):
    axis = field[0]
    point = _xml_attribute(wire, field)
    anchor = _xml_attribute(raw_origin, axis) if raw_origin is not None else None
    if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
           for token in (point, anchor)):
        return False
    sign = -1 if axis == 'Y' else 1
    return (_relative_position(a, b, origin, saved_origin)
            and _relative_position(sign*scale.to_shared(float(point.values[0])), b,
                                   sign*scale.to_shared(float(anchor.values[0])), saved_origin))


def _boundary_pad_or_hole(row, collection):
    fields = _BOUNDARIES[collection]
    return (not any(row.get(name) for name in fields[1:])
            and row.get(fields[0]) in ((-1, 0) if collection == 'Pads/Pad' else (False,))
            and row['X'] == row['Y'] == 0)


def _positions(before, after):
    coordinates = {}
    for collection, fields in _MEMBERS:
        old, new = (row.select(collection) for row in (before, after))
        if len(old) != len(new):
            return None
        for index, (first, last) in enumerate(zip(old, new)):
            if (collection in _BOUNDARIES and index in (0, len(old)-1)
                    and all(_boundary_pad_or_hole(row, collection) for row in (first, last))):
                continue
            for field in fields:
                coordinates[first.path+'/'+field] = first.get(field), last.get(field), field[0]
    return coordinates


def _footprint_model_rules(before, after, fields):
    parts = tuple(row.parent if row.parent.type == 'Part' else row.parent.one('Part') for row in (before, after))
    if (any(before.get(key) != after.get(key) for key in ('Name', 'Name_Unique', 'Type', 'PatternOrientation'))
            or any(parts[0].get(key) != parts[1].get(key) for key in _IDENTITY)):
        return {}
    if parts[0].type == 'Part':
        earlier, written = (part.target('Sheet') for part in parts)
        if (earlier is None) != (written is None) or (earlier is not None and earlier.path != written.path):
            return {}
    origins = {axis: (before['Origin'+axis], after['Origin'+axis]) for axis in 'XY'}
    if all(a == b for a, b in origins.values()):
        return {}
    coords = _positions(before, after)
    if not coords or not all(_relative_position(a, b, *origins[axis]) for a, b, axis in coords.values()):
        return {}

    # File models use their separate Offset vector. Generated models also
    # use a local IPC position, which must follow the footprint origin.
    first, last = (row.one('Model3D') for row in (before, after))
    if first['Type'] != 0:
        for axis in 'XY':
            field = 'IPC_'+axis+'Off'
            a, b = first[field], last[field]
            if not _relative_position(a, b, *origins[axis]):
                return {}
            coords[first.path+'/'+field] = a, b, axis
    positions = {*coords, *(before.path+'/Origin'+axis for axis in 'XY')}
    sizes = {before.path+'/Width': 0, before.path+'/Height': 1}
    if fields - positions - sizes.keys():
        return {}
    rules = dict.fromkeys(fields & positions, _RULE)
    if measured := fields & sizes.keys():
        old, new = (_diptrace_native._schematic_footprint_wire_extent(row) for row in (before, after))
        if old is not None and new is not None:
            for path in measured:
                field, axis = path.rsplit('/', 1)[1], sizes[path]
                a, b = before[field], after[field]
                if math.nextafter(a, b) == b and old[axis] == new[axis]:
                    rules[path] = _EXTENT_RULE
    return rules


def schematic_xml_footprint_model_frames(before, after, left, right):
    """Keep member ordering, selection targets and the file-model transform exact."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(set)
    reference_changes = set()
    for path in left.keys() | right.keys():
        a, b = left.get(path), right.get(path)
        if a == b:
            continue
        if match := _OWNER.match(path):
            candidates[match[0]].add(path)
        for fact in (a, b):
            if fact is not None and fact[0] == 'reference' and (target := _OWNER.match(fact[2])):
                reference_changes.add(target[0])

    rules = {}
    for path in candidates.keys() - reference_changes:
        fields = candidates[path]
        if not fields.intersection((path+'/OriginX', path+'/OriginY')):
            continue
        first, last = (row.select(path) for row in (before, after))
        if len(first) == len(last) == 1:
            rules.update(_footprint_model_rules(first[0], last[0], fields))
    return rules


def schematic_xml_model_path_defaults(before, after, left, right, *, load_wire):
    """Verify a saved model filename copied into an unset variable path."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = {match['owner']: path for path in left.keys() & right.keys()
                  if path.endswith(_MODEL_VARIABLE) and left[path][2] == '' and right[path][2]
                  and (match := _OWNER.fullmatch(path.removesuffix(_MODEL_VARIABLE))) is not None}
    if not candidates:
        return {}
    tree = load_wire()
    patterns = _dchxml_cached_patterns(tree, candidates) | _dchxml_placed_patterns(tree, candidates)
    rules = {}
    for owner, (identity, wire) in patterns.items():
        earlier, saved = (doc.select(owner+'/Pattern') for doc in (before, after))
        if len(earlier) != 1 or len(saved) != 1 or not earlier[0]['Name'] == saved[0]['Name'] == identity[-1]:
            continue
        a, b = (pattern[0].one('Model3D') for pattern in (earlier, saved))
        model = wire.child('Model3D')
        filename = model.child('Filename') if model is not None else None
        actual = a['Model3DFile']
        if (filename is not None and actual and a['Type'] == b['Type'] and a['Model3DFile_Variable'] == ''
                and b['Model3DFile'] == b['Model3DFile_Variable'] == actual
                and filename.scalar('Path') == filename.scalar('Var') == actual):
            rules[candidates[owner]] = _MODEL_FILE_DEFAULT
    return rules


def _xml_coordinates(pattern):
    positions = _footprint_xml_positions(pattern, '')
    if positions is None:
        return None
    axes, _ = positions
    model = pattern.child('Model3D')
    for axis, fields in axes.items():
        if model is not None and _xml_key(model, 'Type') == 'File':
            fields.pop('/Model3D[1]/IPC_'+axis+'Off', None)
        for group in pattern.select('Groups/Item'):
            fields[group.path.removeprefix(pattern.path)+'/'+axis] = _xml_attribute(group, axis)
    return axes


def _legacy_model_coordinates(pattern):
    axes = {axis: {'/Origin'+axis: (pattern.path+'/Origin'+axis, pattern['Origin'+axis])} for axis in 'XY'}
    identity = {}

    def collect(row, path, coordinates, fields=()):
        identity[path] = tuple(value.path.removeprefix(pattern.path) if isinstance(value, Record) else value
                               for value in (row.get(field) for field in fields))
        for field in coordinates:
            axes[field[0]][path+'/'+field] = row.path+'/'+field, row[field]

    for collection, kind, coordinates, fields in _LEGACY_MEMBERS:
        rows = pattern.select(collection+'/'+kind)
        if collection in ('Pads', 'Shapes', 'Holes'):
            rows = rows[1:-1]
        if collection == 'Pads':
            rows = [row for row in rows if row['Number_New'] >= 0]
        if collection in ('Holes', 'Dimensions'):
            rows = [row for row in rows if row['Enabled']]
        for i, row in enumerate(rows, 1):
            path = f'/{collection}[1]/{kind}[{i}]' if collection != 'Pattern_Groups' else f'/Groups[1]/Item[{i}]'
            collect(row, path, coordinates, fields)
            if collection == 'Shapes':
                for j, vertex in enumerate(row.select('Points_New/pt'), 1):
                    collect(vertex, path+f'/Points_New[1]/pt[{j}]', 'XY')
    return axes, identity


def _legacy_footprint_axis(axis, grid, places, units, wire, modeled, left, right):
    """Prove a common display frame with an independent witness for each shifted position."""
    origin = '/Origin'+axis
    earlier, written = ({path: token for path, token in item[axis].items()
                        if not path.startswith('/Model3D[')} for item in wire)
    if (earlier.keys() != written.keys() or origin not in earlier or len(earlier) < 2
            or any(item[axis].keys() != written.keys() for item in modeled)
            or any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
                   for fields in (earlier, written) for token in fields.values())):
        return {}, {}
    distances = _xml_print_axis_deltas(earlier, written, grid)
    if distances is None or max(distances.values()) - min(distances.values()) >= grid:
        return {}, {}
    sign = 1 if axis == 'X' else -1
    source, old, saved = (body[axis] for body in modeled)
    for path in earlier:
        if (not _relative_position(source[path][1], saved[path][1], source[origin][1], saved[origin][1])
                or old[path][1] != sign*units.to_shared(earlier[path].values[0])
                or saved[path][1] != sign*units.to_shared(written[path].values[0])):
            return {}, {}

    changed = {path for path, distance in distances.items() if distance}
    checked = {path for path in changed if _xml_measured_rounding(earlier[path], written[path], places, include_zero=True)}
    if pending := changed - checked:
        checked.update(_xml_centered_print_matches(earlier, written, origin, None, pending, grid))
    model, syntax = {}, {}
    length = ('number', 'shared length')
    for path in checked:
        out_path, value = saved[path]
        canonical = old[path][1]
        if canonical != value:
            if (left.get(out_path), right.get(out_path)) != ((*length, canonical), (*length, value)):
                continue
            model[out_path] = LEGACY_FOOTPRINT_FRAME
        syntax[_xml_wire_pair(earlier[path].path+'/@0', written[path].path+'/@0')] = LEGACY_FOOTPRINT_FRAME
    return model, syntax


def legacy_footprint_frame_models(reference, actual, left, right):
    """Keep the needed readback facts before releasing the reference document."""
    candidates = {match['owner'] for path in left.keys() & right.keys()
                  if (match := _LEGACY_COORDINATE.fullmatch(path)) is not None}
    if not candidates:
        return {}
    if reference.one('/Schematic')['DesignCache_Count'] != actual.one('/Schematic')['DesignCache_Count']:
        candidates = {owner for owner in candidates if owner.startswith('/Schematic[1]/Components[1]/')}
    owners = {}
    for owner in candidates:
        rows = [doc.select(owner+'/Pattern[1]') for doc in (reference, actual)]
        if any(len(side) != 1 for side in rows):
            continue
        canonical, saved = (side[0] for side in rows)
        keys = tuple(canonical[key] for key in _LEGACY_FOOTPRINT_IDENTITY)
        if keys != tuple(saved[key] for key in _LEGACY_FOOTPRINT_IDENTITY):
            continue
        (old, a), (new, b) = map(_legacy_model_coordinates, (canonical, saved))
        if a == b:
            owners[owner] = keys, a, old, new
    return owners


def reference_legacy_footprint_frames(before, after, left, right, *, authored, readbacks, cached_aligned):
    """Compare the same ordered footprint body against the editor's saved display grid."""
    display = before.metadata.get('units')
    places = LEGACY_DCHXML_LENGTH_PLACES.get(display)
    if not readbacks or places is None or any(
            (tree.metadata.get('source_version'), tree.metadata.get('units')) != ('4.3.0.5', display)
            for tree in (before, after)):
        return {}, {}
    candidates = readbacks.keys()
    pairs = []
    for tree in (before, after):
        found = _dchxml_placed_patterns(tree, candidates)
        if cached_aligned:
            found.update(_dchxml_cached_patterns(tree, candidates - found.keys()))
        pairs.append(found)
    units = LengthUnits(display)
    grid = Fraction(1, 10**places)
    model, syntax = {}, {}
    for owner in pairs[0].keys() & pairs[1].keys():
        (a, old), (b, new) = (index[owner] for index in pairs)
        if a != b or any(_xml_key(row.parent.parent, 'Units') != display for row in (old, new)):
            continue
        keys, identity, canonical, saved = readbacks[owner]
        source = authored.select(owner+'/Pattern[1]')
        if len(source) != 1 or tuple(source[0][key] for key in _LEGACY_FOOTPRINT_IDENTITY) != keys:
            continue
        wire = tuple(map(_xml_coordinates, (old, new)))
        if None in wire:
            continue
        initial, fields = _legacy_model_coordinates(source[0])
        if fields != identity:
            continue
        for axis in 'XY':
            verified, tokens = _legacy_footprint_axis(axis, grid, places, units, wire, (initial, canonical, saved), left, right)
            model.update(verified)
            syntax.update(tokens)
    return model, syntax


def _wire_axis(before, after, origin):
    if before.keys() != after.keys():
        return None
    positions = {}
    for key in before:
        a, b = before[key], after[key]
        if a is None and b is None and key.startswith('/Model3D['):
            continue
        if not all(node is not None and node.arguments[0].kind == 'number' and not node.arguments[0].unit
                   for node in (a, b)):
            return None
        positions[key] = (a, b)
    if origin not in positions:
        return None
    first, last = (float(row.values[0]) for row in positions[origin])
    if not all(_relative_position(float(a.values[0]), float(b.values[0]), first, last)
               for a, b in positions.values()):
        return None
    return positions.values()


def same_dchxml_model_lengths(before, after, units):
    """Find transforms with exactly the same decoded length on both sides."""
    models = [row.child('Model3D') for row in (before, after)]
    if None in models:
        return set()
    original, saved = (_xml_key(row, 'Type') for row in models)
    if original != saved or original not in ('File', 'IPC-7351', 'Outline'):
        return set()
    paths = set()
    for (first, last), fields in ((models, ('IPC_XOff', 'IPC_YOff', 'AutoHeight')),
                                  ([row.child('Offset') for row in models], ('X', 'Y', 'Z'))):
        if first is None or last is None:
            continue
        for field in fields:
            a, b = (_xml_attribute(row, field) for row in (first, last))
            if (all(token is not None and token.arguments[0].kind == 'number' and not token.arguments[0].unit
                    for token in (a, b)) and units.to_shared(a.values[0]) == units.to_shared(b.values[0])):
                paths.update((a.path, b.path))
    return paths


def _wire_text_extent_paths(old, new):
    first, last = (row.select('Shapes/Shape') for row in (old, new))
    paths = set()
    for earlier, written in zip(first, last):
        if _xml_key(earlier, 'Type') != 'Text' or _xml_key(written, 'Type') != 'Text':
            continue
        for name in ('TextHeight', 'TextWidth'):
            a, b = (row.child(name) for row in (earlier, written))
            if (a is None) == (b is None):
                continue
            token = _xml_attribute(earlier if a is not None else written, name)
            if token is not None and type(token.values[0]) in (int, Decimal) and token.values[0] >= 0:
                paths.add(token.path)
    return paths


def schematic_xml_footprint_serialized_frames(before, after, pairs):
    """Verify relative coordinate changes on paired schematic library declarations."""
    display = before.metadata.get('units')
    if (before.metadata.get('source_version') != '5.3.5.1' or after.metadata.get('source_version') != '5.3.5.1'
            or not display or display != after.metadata.get('units')):
        return {}
    units = LengthUnits(display)
    positions = [{row.path: index for index, row in enumerate(doc.select('/Source/Library/Library/Patterns/Pattern'))}
                 for doc in (before, after)]
    rules = {}
    for old, new in pairs:
        if any(_xml_key(row.parent.parent, 'Units') != display for row in (old, new)):
            continue
        first, last = (row.child('Origin') for row in (old, new))
        if first is None or last is None or all(_xml_key(first, axis) == _xml_key(last, axis) for axis in 'XY'):
            continue
        old_axes, new_axes = map(_xml_coordinates, (old, new))
        if old_axes is None or new_axes is None:
            continue
        axes = tuple(_wire_axis(old_axes[axis], new_axes[axis], '/Origin'+axis) for axis in 'XY')
        if None in axes or sum(map(len, axes)) <= 2:
            continue
        coordinates = [item for axis in axes for item in axis]
        omitted = {node.path for pair in coordinates for node in pair}
        omitted.update(same_dchxml_model_lengths(old, new, units))
        omitted.update(_wire_text_extent_paths(old, new))
        # These fields still have their own comparison. A positional ID and
        # independently represented extents do not decide the coordinate frame.
        ignore = ('PatternStyle', 'Width', 'Height')
        if all(row.child('Id') is None or (type(key := _xml_key(row, 'Id')) is int and key == index[row.path])
               for row, index in zip((old, new), positions, strict=True)):
            ignore += ('Id',)
        if _xml_contents(old, ignore, omit_paths=omitted) != _xml_contents(new, ignore, omit_paths=omitted):
            continue
        rules.update((_xml_wire_pair(a.path+'/@0', b.path+'/@0'), _RULE)
                     for a, b in coordinates if a.values != b.values)
    return rules


def _reopened_pattern_sizes(tree, document, declarations):
    results = defaultdict(dict)
    placements = {row.path for row in document.select('/Schematic/Components/Part')}
    cached = {row.path for row in document.select('/Schematic/CacheLib/Slots/Slot/Definition')}
    uses = _dchxml_placed_patterns(tree, placements) | _dchxml_cached_patterns(tree, cached)
    for owner, (identity, declaration) in uses.items():
        if declaration.path not in declarations:
            continue
        patterns = document.select(owner+'/Pattern[1]')
        if len(patterns) == 1:
            pattern, = patterns
            results[declaration.path][owner] = identity, pattern['Width'], pattern['Height']
    return results


def schematic_xml_measured_save_extents(before, after, *, first, reopened):
    """Verify adjacent extent spellings against the identical reopened footprint."""
    keys = ('source_format', 'source_version', 'units')
    profile = tuple(before.metadata.get(key) for key in keys)
    if profile[0] != 'dchxml' or profile != tuple(after.metadata.get(key) for key in keys):
        return {}
    units = LengthUnits(profile[2])
    library = '/Source/Library/Library'
    scope = library+'/Patterns/Pattern'
    original, saved = (_xml_unique_keys(tree, scope, 'PatternStyle') for tree in (before, after))
    dimensions = ('Width', 'Height')
    candidates = {}
    for key in original.keys() & saved.keys():
        old, new = original[key], saved[key]
        if old.path != new.path or any(_xml_key(row.parent.parent, 'Units') != profile[2] for row in (old, new)):
            continue
        changes = []
        for axis, field in enumerate(dimensions, 1):
            a, b = (_xml_attribute(row, field) for row in (old, new))
            if any(token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit for token in (a, b)):
                continue
            if dchxml_extent_display_roundoff(a.values[0], b.values[0], units):
                changes.append((axis, float(b.values[0]), b.path+'/@0'))
        if changes and _xml_contents(old, dimensions) == _xml_contents(new, dimensions):
            styles = {_xml_key(pad, 'Style') for pad in old.select('Pads/Pad')} - {None}
            default = old.child('DefPad')
            if default is not None and (style := _xml_key(default, 'Style')) is not None:
                candidates[old.path] = changes, styles | {style}
    if not candidates:
        return {}
    old_styles, new_styles = (_xml_pad_styles(tree, library) for tree in (before, after))
    unchanged_styles = {key for key in set().union(*(styles for _, styles in candidates.values()))
                        if key in old_styles and key in new_styles
                        and _xml_contents(old_styles[key]) == _xml_contents(new_styles[key])}
    candidates = {owner: changes for owner, (changes, styles) in candidates.items() if styles <= unchanged_styles}
    if not candidates:
        return {}
    first_sizes = _reopened_pattern_sizes(before, first, candidates)
    saved_sizes = _reopened_pattern_sizes(after, reopened, candidates)
    return {path: _MEASURED_SAVE_EXTENT for owner, changes in candidates.items()
            if first_sizes.get(owner) and first_sizes[owner] == saved_sizes.get(owner)
            for axis, printed, path in changes
            if all(units.from_shared(selected[axis]) == printed for selected in first_sizes[owner].values())}
