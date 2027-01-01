"""Verify sharing of duplicate footprint declarations in DCHXML."""

from collections import ChainMap, Counter, defaultdict

from diptracelib.common.measurements import LengthUnits

from .acceptance import (
    DCHXML_DRILL_DISPLAY_PRECISION, DCHXML_ORIGIN_MM_PRECISION, DCHXML_ORIGIN_UNIT_PRECISION, DCHXML_PAD_MM_PRECISION,
    DCHXML_PASTE_PRECISION, DCHXML_TERMINAL_SCALE,
    _DCHXML_INACTIVE_CONTOUR, _footprint_xml_positions, _retained_contour_syntax, _xml_attribute, _xml_contents,
    _xml_key, _xml_pad_styles, _xml_wire_pair,
)
from .schematic_classification import FOOTPRINT_CLASSIFICATION_KEY
from .schematic_xml_footprint_frames import LEGACY_FOOTPRINT_FRAME, same_dchxml_model_lengths
from .schematic_xml_geometry import (
    FOOTPRINT_HOLE_PRECISION, FOOTPRINT_RECOVERY_SWITCHES, FOOTPRINT_SETTING_DISPLAY_PRECISION,
    FOOTPRINT_SETTING_PRECISION, FOOTPRINT_STROKE_PRECISION, FOOTPRINT_TEXT_ANGLE_PRECISION,
)
from .schematic_xml_styles import (
    _footprint_binding, _style_uses, schematic_xml_active_parts, schematic_xml_footprint_selections,
    schematic_xml_pin_bindings, schematic_xml_supplemental_footprint_selectors,
)
from .xml_pad_style_fields import standalone_pad_style_field_projections


MERGED_FOOTPRINT_RULE = 'schematic-xml-shared-footprint-declaration'
_CATALOGUE = '/Source/Library/Library'
_LEGACY_STYLE_FIELDS = {
    'dchxml-preserved-inactive-drill', 'dchxml-pad-copper-size-scale', DCHXML_DRILL_DISPLAY_PRECISION,
    DCHXML_PASTE_PRECISION, DCHXML_TERMINAL_SCALE,
}
_LEGACY_FOOTPRINT_FIELDS = {
    FOOTPRINT_CLASSIFICATION_KEY, FOOTPRINT_HOLE_PRECISION, DCHXML_ORIGIN_MM_PRECISION, DCHXML_ORIGIN_UNIT_PRECISION,
    DCHXML_PAD_MM_PRECISION,
    FOOTPRINT_SETTING_PRECISION,
    FOOTPRINT_SETTING_DISPLAY_PRECISION, FOOTPRINT_STROKE_PRECISION, FOOTPRINT_TEXT_ANGLE_PRECISION,
    LEGACY_FOOTPRINT_FRAME,
    'dchxml-cached-pad-angle-precision', 'dchxml-cached-pad-position-precision', 'dchxml-cached-pad-position-scale',
    'dchxml-footprint-drawing-scale', 'dchxml-footprint-vertex-precision',
    'dchxml-placed-pad-angle-precision', 'dchxml-placed-pad-position-precision', 'dchxml-placed-pad-position-scale',
}
_PAD_STYLE_LENGTHS = (
    (None, ('Hole', 'HoleH')),
    ('MainStack', ('Width', 'Height', 'XOff', 'YOff')),
    ('Terminals/Terminal', ('Width', 'Height', 'X', 'Y')),
)
_FOOTPRINT_MEMBER_LENGTHS = (
    ('Holes/Hole', ('Diam', 'HoleDiam')),
    ('Shapes/Shape', ('LineWidth',)),
)


def _active_users(document, *, legacy_headers):
    styles = defaultdict(dict)
    for owner, parts, index in schematic_xml_active_parts(document, legacy_footprint_headers=legacy_headers):
        footprint = _footprint_binding(parts, index).child('Pattern')
        selector = _xml_attribute(footprint, 'Style') if footprint is not None else None
        if owner is not None and selector is not None:
            styles[selector.values[0]][owner] = selector, schematic_xml_pin_bindings(parts[index])
    return styles


def _placed_users(document):
    selections = schematic_xml_footprint_selections(document, check_pins=True)
    if selections is None:
        return None
    groups = defaultdict(set)
    for style, owner in selections:
        groups[style].add(owner)
    return groups


def _id_matches_position(row, index):
    key = _xml_key(row, 'Id')
    return row.child('Id') is None or (type(key) is int and key == index)


def _same_decoded_lengths(first, last, units):
    equivalent = set()
    for a, b in zip(first, last, strict=True):
        if (all(token is not None and token.arguments[0].kind == 'number' and not token.arguments[0].unit
                for token in (a, b)) and units.to_shared(a.values[0]) == units.to_shared(b.values[0])):
            equivalent.update((a.path, b.path))
    return equivalent


def _same_decoded_member_lengths(old, saved, units, fields_by_scope):
    equivalent = set()
    for scope, fields in fields_by_scope:
        earlier, later = ((row,) if scope is None else row.select(scope) for row in (old, saved))
        if len(earlier) != len(later):
            continue
        for first, last in zip(earlier, later, strict=True):
            a, b = (tuple(_xml_attribute(row, field) for field in fields) for row in (first, last))
            equivalent.update(_same_decoded_lengths(a, b, units))
    return equivalent


def _proven_legacy_attributes(old, saved, proofs, accepted):
    if not proofs:
        return set()
    paths = set()
    for row in saved.walk():
        previous = old.path + row.path[len(saved.path):]
        if proofs.get(_xml_wire_pair(previous+'/@0', row.path+'/@0')) in accepted:
            paths.update((previous, row.path))
    return paths


def _shared_legacy_attributes(copies, representative, saved, proofs):
    """Apply existing field proofs from identical source bodies to the surviving row."""
    if not proofs:
        return {}
    originals = [row.path for row in copies if row is not representative]
    accepted = {}
    for row in saved.walk():
        suffix = row.path[len(saved.path):]+'/@0'
        target = row.path+'/@0'
        destination = _xml_wire_pair(representative.path+suffix, target)
        if destination in proofs:
            continue
        for path in originals:
            rule = proofs.get(_xml_wire_pair(path+suffix, target))
            if rule in _LEGACY_FOOTPRINT_FIELDS:
                accepted[destination] = rule
                break
    return accepted


def _verified_style_contour(old, saved, proofs):
    first, last = (style.child('MainStack') for style in (old, saved))
    if not proofs or first is None or last is None or first.child('Points') is not None:
        return None
    points = last.child('Points')
    if points is None:
        return None
    fields = _retained_contour_syntax(old, saved, points, _DCHXML_INACTIVE_CONTOUR, paired=True)
    if fields and all(proofs.get(path) == rule for path, rule in fields.items()):
        return points.path
    return None


def _pad_style_paths(old, saved, catalogues, units, proofs):
    pads = [row.select('Pads/Pad') for row in (old, saved)]
    default_rows = [row.children('DefPad') for row in (old, saved)]
    if len(pads[0]) != len(pads[1]) or any(len(side) > 1 for side in default_rows):
        return None
    owners = [[default[0] if default else None, *members] for default, members in zip(default_rows, pads, strict=True)]
    tokens = [[_xml_attribute(row, 'Style') if row is not None else None for row in side] for side in owners]
    defaults = [side[0].values[0] if side[0] is not None else None for side in tokens]
    checked = set()
    paths = set()
    for pair in zip(*tokens, strict=True):
        keys = tuple(token.values[0] if token is not None else default
                     for token, default in zip(pair, defaults, strict=True))
        if keys == (None, None):
            continue
        a, b = (table.get(key) for table, key in zip(catalogues, keys, strict=True))
        if a is None or b is None:
            return None
        if keys not in checked:
            defaults_proven, _ = standalone_pad_style_field_projections(a, b, ('Point', 'Point'), (units, units))
            names = {path[len(a.path):] for path in defaults_proven if '/@' not in path}
            omitted = {row.path+suffix for row in (a, b) for suffix in names}
            omitted.update(_same_decoded_member_lengths(a, b, units, _PAD_STYLE_LENGTHS))
            omitted.update(_proven_legacy_attributes(a, b, proofs, _LEGACY_STYLE_FIELDS))
            if retained := _verified_style_contour(a, b, proofs):
                omitted.add(retained)
            if _xml_contents(a, ('Name',), omit_paths=omitted) != _xml_contents(b, ('Name',), omit_paths=omitted):
                return None
            checked.add(keys)
        paths.update(token.path for token in pair if token is not None)
    return paths


def _unselected_drawing_ids(first, last):
    for footprint in (first, last):
        for dimension in footprint.select('Dimensions/Dimension'):
            for name in ('Connected1', 'Connected2'):
                if dimension.child(name) is not None and _xml_key(dimension, name) not in (
                        'Pad', 'Hole', 'Terminal', 'None', 0, 2, 3, 4):
                    return set()
    tables = [row.select('Shapes/Shape') for row in (first, last)]
    if len(tables[0]) != len(tables[1]):
        return set()
    fields = [[_xml_attribute(row, 'Id') for row in rows] for rows in tables]
    for side in fields:
        if any(field is None or type(field.values[0]) is not int or field.values[0] < 0 for field in side):
            return set()
        if len({field.values[0] for field in side}) != len(side):
            return set()
    return {field.path for a, b in zip(*fields, strict=True) if a.values != b.values for field in (a, b)}


def _same_reference_footprint(first, last, *, legacy=False):
    omit = _unselected_drawing_ids(first, last) if legacy else ()
    return (_xml_contents(first, ('Id', 'PatternStyle'), omit_paths=omit)
            == _xml_contents(last, ('Id', 'PatternStyle'), omit_paths=omit))


def _same_saved_footprint(old, saved, catalogues, units, *, proofs=None, legacy=False):
    omit = _pad_style_paths(old, saved, catalogues, units, proofs)
    if omit is None:
        return False
    first, last = (_footprint_xml_positions(row, '') for row in (old, saved))
    if first is None or last is None:
        return False
    for a, b in zip(first[0].values(), last[0].values(), strict=True):
        if a.keys() != b.keys():
            return False
        omit.update(_same_decoded_lengths(a.values(), (b[key] for key in a), units))
    spacing = [[_xml_attribute(row, name) for name in ('Float1', 'Float2', 'Float3')] for row in (old, saved)]
    omit.update(_same_decoded_lengths(spacing[0], spacing[1], units))
    omit.update(_same_decoded_member_lengths(old, saved, units, _FOOTPRINT_MEMBER_LENGTHS))
    omit.update(same_dchxml_model_lengths(old, saved, units))
    omit.update(_proven_legacy_attributes(old, saved, proofs, _LEGACY_FOOTPRINT_FIELDS))
    if legacy:
        omit.update(_unselected_drawing_ids(old, saved))
        recovery = saved.child('RecoveryCode')
        if (proofs and recovery is not None and not old.children('RecoveryCode')
                and all(proofs.get(row.path) == FOOTPRINT_RECOVERY_SWITCHES for row in recovery.walk(include_self=True))):
            omit.add(recovery.path)
    # Keep the surviving declaration's own extent differences in the report.
    # The source copies must have agreed on these values before sharing.
    fields = ('Id', 'PatternStyle', 'Width', 'Height')
    return _xml_contents(old, fields, omit_paths=omit) == _xml_contents(saved, fields, omit_paths=omit)


def schematic_xml_footprint_merges(before, after, first, last, pairs, component_pairs=(), *, proofs=None,
                                   footprint_redirects=()):
    """Keep the original rows while recording fully verified declaration sharing."""
    profiles = tuple((doc.metadata.get('source_version'), doc.metadata.get('units')) for doc in (before, after))
    if profiles[0] != profiles[1] or profiles[0][0] not in ('4.3.0.5', '5.3.5.1') or profiles[0][1] is None:
        return (), (), {}
    legacy = profiles[0][0] == '4.3.0.5'
    if not legacy:
        proofs = None
    old, saved = ({_xml_key(row, 'PatternStyle'): row for row in table.children('Pattern')}
                  for table in (first, last))
    if len(old) != len(first.children('Pattern')) or len(saved) != len(last.children('Pattern')):
        return (), (), {}
    names = Counter(row.scalar('Name') for row in old.values())
    repeated = {key for key, row in old.items() if names[row.scalar('Name')] > 1}
    if not repeated:
        return (), (), {}
    before_users, after_users = (_active_users(tree, legacy_headers=legacy) for tree in (before, after))
    chosen = {owner: (style, token, pins) for style, users in after_users.items()
              for owner, (token, pins) in users.items()}
    edges = defaultdict(lambda: defaultdict(list))
    for style, users in before_users.items():
        if style not in repeated:
            continue
        for owner, (old_token, pins) in users.items():
            if owner in chosen and pins == chosen[owner][2]:
                target, written, _ = chosen[owner]
                edges[style][target].append((old_token, written))
    try:
        supplemental = schematic_xml_supplemental_footprint_selectors(before, after, component_pairs, repeated,
                                                                      legacy_headers=legacy)
    except (LookupError, ValueError):
        supplemental = ()
    for old_token, saved_token in (*supplemental, *footprint_redirects):
        key, target = old_token.values[0], saved_token.values[0]
        if key in repeated:
            edges[key][target].append((old_token, saved_token))
    groups = defaultdict(dict)
    for key, destinations in edges.items():
        if len(destinations) == 1:
            target, mapped = next(iter(destinations.items()))
            groups[target][key] = mapped
    groups = {target: aliases for target, aliases in groups.items() if len(aliases) > 1}
    if not groups:
        return (), (), {}

    keys = {key for aliases in groups.values() for key in aliases}
    used = _style_uses(before, 'Style', keys)
    written_uses = _style_uses(after, 'Style', groups)
    old_placements, saved_placements = map(_placed_users, (before, after))
    if old_placements is None or saved_placements is None:
        return (), (), {}
    existing = {a.path: b.path for a, b in pairs}
    assigned = {b.path for _, b in pairs}
    old_positions = dict(zip(old, range(len(old))))
    saved_positions = dict(zip(saved, range(len(saved))))
    catalogues = (_xml_pad_styles(before, _CATALOGUE), _xml_pad_styles(after, _CATALOGUE))
    units = LengthUnits(profiles[0][1])
    matches, removed, rules = [], [], {}
    for target, aliases in groups.items():
        if target not in saved or not aliases.keys() <= old.keys():
            continue
        if set().union(*(before_users[key].keys() for key in aliases)) != after_users[target].keys():
            continue
        if any(chosen[owner][2] != pins for key in aliases for owner, (_, pins) in before_users[key].items()):
            continue
        if any(used[key] != {a.path for a, _ in mapped} for key, mapped in aliases.items()):
            continue
        if written_uses[target] != {b.path for mapped in aliases.values() for _, b in mapped}:
            continue
        placements = set().union(*(old_placements[key] for key in aliases))
        if None in placements or placements != saved_placements[target]:
            continue

        candidates = [row for key, row in old.items() if key in aliases]
        successor = saved[target]
        if (not all(_id_matches_position(old[key], old_positions[key]) for key in aliases)
                or not _id_matches_position(successor, saved_positions[target])
                or not all(_same_reference_footprint(candidates[0], row, legacy=legacy) for row in candidates[1:])
                or any(_xml_key(row.parent.parent, 'Units') != units.units for row in (*candidates, successor))):
            continue
        aligned = [row for row in candidates if row.path in existing]
        if aligned:
            if len(aligned) != 1 or existing[aligned[0].path] != successor.path:
                continue
            representative = aligned[0]
        else:
            if successor.path in assigned:
                continue
            representative = candidates[0]
        fields = _shared_legacy_attributes(candidates, representative, successor, proofs)
        evidence = ChainMap(fields, proofs) if fields else proofs
        if not _same_saved_footprint(representative, successor, catalogues, units, proofs=evidence, legacy=legacy):
            continue
        if not aligned:
            matches.append((representative, successor))
        removed.extend(row for row in candidates if row.path != representative.path)
        rules.update(fields)
        for mapped in aliases.values():
            rules.update((_xml_wire_pair(a.path+'/@0', b.path+'/@0'), MERGED_FOOTPRINT_RULE)
                         for a, b in mapped if a.values != b.values)
    return matches, removed, rules
