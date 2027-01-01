"""Compare standalone XML mounting holes after documented omissions."""
from diptracelib import _diptrace_native
from diptracelib.source_syntax import load_text_source

from .acceptance import (
    _FOOTPRINT_HOLE_PROJECTION, _STANDALONE_HOLE,
    _exact_xml_length, _standalone_xml_header_units, _standalone_xml_patterns, _xml_attribute, _xml_key, _xml_records,
    disabled_library_projection,
)
from .comparison import compare_omitted_members, model_changes


def footprint_disabled_hole_omissions(before, after, left, right, data, owners, *, family, format):
    projected = disabled_library_projection(before, owners, _STANDALONE_HOLE)
    if projected is None:
        return {}, {}, {}

    omitted = model_changes(before, projected)
    earlier, saved = model_changes(projected, after)
    source_paths, holes = {}, {}
    collections = {path.rsplit('/', 1)[0] for path in owners if _STANDALONE_HOLE.fullmatch(path)}
    for collection in collections:
        original = before.one(collection)
        reopened = after.select(collection)
        if len(reopened) != 1 or any(original.parent.get(key) != reopened[0].parent.get(key)
                                     for key in ('Name', 'Name_Unique', 'Type', 'PatternOrientation')):
            continue
        survivors = [row for row in original.children('Hole') if row.path not in owners]
        current = reopened[0].children('Hole')
        if len(survivors) != len(current):
            continue
        for old, new in zip(survivors, current, strict=True):
            if old.path != new.path:
                source_paths[new.path] = old.path
                holes[new.path] = old, new

    # Only use the projected comparison for affected holes and references to them.
    # Positional comparisons still describe the other format changes.
    changed = {path for path in earlier.keys() | saved.keys() if path.rsplit('/', 1)[0] in holes}
    changed.update(path for path in omitted[0].keys() | omitted[1].keys() if any(
        fact is not None and fact[0] == 'reference' and fact[2] in holes
        for fact in (earlier.get(path), saved.get(path))
    ))
    aligned = ({path: earlier[path] for path in changed & earlier.keys()},
               {path: saved[path] for path in changed & saved.keys()})
    geometry = _compacted_hole_units(data, holes, earlier, saved, changed, family=family, format=format)
    rules, exposed = compare_omitted_members(left, right, omitted, aligned, geometry,
                                             omission_rule=_FOOTPRINT_HOLE_PROJECTION,
                                             compound_rule='standalone-xml-compacted-hole-units')

    locations = {}
    for path, (fact, _) in exposed.items():
        hole, field = path.rsplit('/', 1)
        if hole in source_paths:
            locations[path] = source_paths[hole]+'/'+field
        if fact and fact[0] == 'reference' and fact[2] in source_paths:
            locations[path, fact[2]] = source_paths[fact[2]]
    return rules, exposed, locations


def _compacted_hole_units(data, holes, before, after, changed, *, family, format):
    if not changed or (units := _standalone_xml_header_units(data)) is None:
        return {}
    candidates = []
    for path in changed & before.keys() & after.keys():
        hole, field = path.rsplit('/', 1)
        if (hole not in holes or field not in ('X', 'Y', 'Diam', 'HoleDiam')
                or before[path][:2] != after[path][:2] or before[path][:2] != ('number', 'shared length')):
            continue
        if field in ('X', 'Y') or units.to_shared(units.from_shared(before[path][2])) == after[path][2]:
            candidates.append(path)
    if not candidates:
        return {}
    try:
        patterns = _standalone_xml_patterns(load_text_source(data, format=format, family=family, retain_source=False))
    except (KeyError, ValueError):
        return {}

    rules, frames = {}, {}
    for path in candidates:
        hole, field = path.rsplit('/', 1)
        original, reopened = holes[hole]
        owner = original.parent.parent.path
        if (owner not in patterns or any(before.get(hole+'/'+key) != after.get(hole+'/'+key)
                                         for key in ('@record', 'Enabled', 'Locked', 'Group'))):
            continue
        if owner not in frames:
            frames[owner] = _hole_frame(patterns[owner], original, reopened, units, attached=family == 'component')
        if frames[owner] is None:
            continue
        emitted, center = frames[owner]
        wire = emitted[reopened.ordinal]
        if (all(_exact_xml_length(_xml_attribute(wire, axis), original[axis]-offset, reopened[axis], units, sign)
                for axis, offset, sign in zip(('X', 'Y'), center, (1, -1), strict=True))
                and (field in ('X', 'Y')
                     or _exact_xml_length(_xml_attribute(wire, field), before[path][2], after[path][2], units))):
            rules[path] = 'standalone-xml-mounting-hole-units'
    return rules


def _hole_frame(pattern, original, reopened, units, *, attached):
    source_pattern, saved_pattern = original.parent.parent, reopened.parent.parent
    name = pattern.scalar('Name', '')
    emitted = _xml_records(pattern, 'Holes', 'Hole')
    keys = [_xml_key(row, 'Id') for row in emitted]
    if (('' if name == () else name) != source_pattern['Name']
            or len(emitted) != reopened.parent.child_count('Hole') or len(set(keys)) != len(keys)
            or any(type(key) is not int or key < 0 for key in keys)):
        return None
    measured = _diptrace_native._standalone_xml_footprint_bounds(source_pattern, attached=attached)
    center = measured.center if measured is not None else (0., 0.)
    origin = pattern.child('Origin')
    if origin is not None and all(
        _exact_xml_length(_xml_attribute(origin, axis), source_pattern['Origin'+axis]-offset,
                          saved_pattern['Origin'+axis], units, sign)
        for axis, offset, sign in zip(('X', 'Y'), center, (1, -1), strict=True)
    ):
        return emitted, center
    return None
