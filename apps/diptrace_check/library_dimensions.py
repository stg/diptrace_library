"""Compare standalone XML dimensions after reported inactive slots are omitted."""

from .acceptance import (
    _FOOTPRINT_DIMENSION_PROJECTION, _STANDALONE_DIMENSION, disabled_library_projection,
    standalone_xml_initial_footprint_geometry,
)
from .comparison import compare_omitted_members, model_changes


def footprint_disabled_dimension_projection(before, after, left, right, data, owners, *, family, format, holes):
    source_paths = {}
    projected = disabled_library_projection(before, owners, _STANDALONE_DIMENSION, source_paths=source_paths)
    if projected is None:
        return {}, {}, {}

    omitted = model_changes(before, projected)
    aligned = {}, {}
    geometry = {}
    if source_paths:
        earlier, saved = model_changes(projected, after)
        paths = {path for path in earlier.keys() | saved.keys() if path.rsplit('/', 1)[0] in source_paths}
        aligned = ({path: earlier[path] for path in paths & earlier.keys()},
                   {path: saved[path] for path in paths & saved.keys()})
        geometry = standalone_xml_initial_footprint_geometry(
            projected, after, *aligned, data, family=family, format=format, accounted={}, omitted=holes)

    rules, exposed = compare_omitted_members(
        left, right, omitted, aligned, geometry, omission_rule=_FOOTPRINT_DIMENSION_PROJECTION,
        compound_rule='standalone-xml-compacted-dimension-units')
    earlier, saved = aligned
    for path in (earlier.keys() | saved.keys()) - rules.keys():
        change = earlier.get(path), saved.get(path)
        if change[0] != change[1]:
            exposed[path] = change
    locations = {}
    for path in exposed:
        member, field = path.rsplit('/', 1)
        locations[path] = source_paths[member]+'/'+field
    return rules, exposed, locations
