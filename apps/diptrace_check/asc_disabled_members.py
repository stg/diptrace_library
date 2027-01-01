"""Check records the latest library editors omit outside the first entry."""

from .acceptance import disabled_library_projection
from .asc_frames import asc_owner_model_agreement
from .asc_slots import DisabledAscSlots, RETAINED_DISABLED_MEMBER_RULE


def _later_omissions(reference, written, scopes, source_agrees):
    omissions = {}
    for index, owner in enumerate(written):
        for scope in scopes:
            for table in owner.select(scope):
                full = table.children()
                reference_tables = reference.select(table.path)
                rows = reference_tables[0].children() if reference_tables else ()
                kept, complete = ([row.get('Enabled') for row in members] for members in (rows, full))
                if index == 0:
                    if kept != complete:
                        return {}
                    continue
                if kept != [True for enabled in complete if enabled is True]:
                    return {}
                disabled = [row for row in full if row.get('Enabled') is False]
                if disabled and all(source_agrees(row.path) for row in disabled):
                    omissions[table.path] = disabled
    return omissions


def retained_asc_disabled_members(source, reference, generated, input_delta, *, family):
    if source is None or input_delta is None:
        return {}, {}
    component = family == 'component'
    scope = '/Library/Components/Component' if component else '/Library/Patterns/Pattern'
    original, canonical, written = (doc.select(scope) for doc in (source, reference, generated))
    identity_fields = ('Name', 'RefDes') if component else ('Name', 'Name_Unique')
    identities = [tuple(row.get(field) for field in identity_fields) for row in written]
    if (len(identities) < 2 or not all(name for name, _ in identities)
            or len(set(identities)) != len(identities)
            or any([tuple(row.get(field) for field in identity_fields) for row in rows] != identities
                   for rows in (original, canonical))):
        return {}, {}

    source_agrees = asc_owner_model_agreement(input_delta[0].keys() | input_delta[1].keys())
    scopes = ('Pattern/Dimensions', 'Parts/Part/Pins') if component else ('Dimensions',)
    omissions = _later_omissions(reference, written, scopes, source_agrees)
    # A direct ASC export may retain holes in every entry even when pin and
    # dimension omissions follow the first entry. Check holes independently.
    holes = _later_omissions(reference, written, ('Pattern/Holes' if component else 'Holes',), source_agrees)
    omissions.update(holes)
    projected = disabled_library_projection(generated, {row.path for rows in omissions.values() for row in rows})
    if projected is None:
        return {}, {}

    # Compare in the compacted order first. A changed survivor cannot be
    # accepted merely because its new ordinal used to hold a disabled row.
    earlier, saved = reference._comparison_delta(projected)
    model_agrees = asc_owner_model_agreement(earlier.keys() | saved.keys())
    # A hole ordinal can also appear in a layer or a dimension. Require the
    # complete footprint after compaction before accepting these changes.
    owners = {path: path.rsplit('/', 1)[0] if path in holes else path for path in omissions}
    slots = {path: DisabledAscSlots(generated.one(path).child_count(),
                                    frozenset(row.ordinal + 1 for row in rows), compacted_first=True)
             for path, rows in omissions.items() if model_agrees(owners[path])}
    prefixes = tuple({owners[path]+'/' for path in slots})
    if not prefixes:
        return {}, {}
    removed, retained = projected._comparison_delta(generated)
    rules = {path: RETAINED_DISABLED_MEMBER_RULE for path in removed.keys() | retained.keys()
             if path.startswith(prefixes)}
    return rules, slots
