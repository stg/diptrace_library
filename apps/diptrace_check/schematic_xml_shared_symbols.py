"""Verify supplemental DCHXML symbol sharing when the value belongs to the placement."""

from collections import ChainMap, Counter, defaultdict

from diptracelib.common import xml
from diptracelib.common.measurements import LengthUnits

from .acceptance import _xml_attribute, _xml_contents, _xml_key, _xml_pad_styles, _xml_wire_pair
from .schematic_xml_footprint_merges import (
    MERGED_FOOTPRINT_RULE, _id_matches_position, _proven_legacy_attributes, _same_decoded_member_lengths,
    _same_reference_footprint, _same_saved_footprint, _shared_legacy_attributes,
)
from .schematic_xml_geometry import _SCHEMATIC_CACHE_DRAWING_RULE, _SCHEMATIC_CACHE_PIN_RULE
from .schematic_xml_styles import (
    _PATTERNS, _PLACEMENTS, _footprint_binding, _footprint_style, _part_roster, _placement_identity, _style_uses,
    schematic_xml_pin_bindings,
)


SHARED_SYMBOL_RULE = 'schematic-xml-shared-supplemental-symbol'
ACTIVE_SYMBOL_REUSE_RULE = 'schematic-xml-supplemental-active-reuse'
COMPONENT_STYLE_KEY_RULE = 'schematic-xml-component-style-keys'
RETAINED_ORIGIN_RULE = 'schematic-xml-retained-hidden-origin'
PLACED_SELECTION_SIZE_RULE = 'schematic-xml-placed-selection-size'
_SYMBOL_LENGTHS = (
    ('Pins/Pin', ('X', 'Y', 'Length')),
    ('Shapes/Shape/Points/Item', ('X', 'Y')),
)


def _text(row, name):
    fields = row.children(name)
    if not fields:
        return None
    if (len(fields) != 1 or fields[0].children() or xml.syntax_role(fields[0]) != 'element'
            or len(fields[0].values) > 1):
        raise ValueError(f'ambiguous symbol {name}')
    text = fields[0].values[0] if fields[0].values else ''
    if not isinstance(text, str):
        raise ValueError(f'invalid symbol {name}')
    return text


def _definition(row, position, *, omit_origin=False, omit_prefix=False, omit_paths=()):
    parts = row.children('Part')
    identity = _xml_key(row, 'Id')
    if len(parts) != 1 or (row.child('Id') is not None and (type(identity) is not int or identity != position)):
        raise ValueError('expected a single part and positional declaration')
    part, = parts
    bindings = part.children('Pattern')
    if len(bindings) > 1 or (bindings and not _xml_key(bindings[0], 'Style')):
        raise ValueError('ambiguous footprint binding')
    binding = bindings[0] if bindings else None
    fields = ('Value', 'Pattern', 'Origin') if omit_origin else ('Value', 'Pattern')
    body = (_xml_contents(row, ('Id', 'ComponentStyle'), omit_elements=('Part',)),
            _xml_contents(part, ('RefDes',) if omit_prefix else (), omit_elements=fields, omit_paths=omit_paths),
            _xml_contents(binding, ('Style',)) if binding is not None else None)
    return body, _xml_key(binding, 'Style') if binding is not None else None, _text(part, 'Value')


def _users(document):
    rows = document.select(_PLACEMENTS)
    identities = Counter(_xml_key(row, 'Id') for row in rows)
    styles = defaultdict(list)
    for row in rows:
        key = _xml_key(row, 'Id')
        styles[_xml_key(row, 'ComponentStyle')].append(row if type(key) is int and key >= 0 and identities[key] == 1 else None)
    return styles


def _pad_roster(footprint):
    pads = [(_xml_key(row, 'Id'), row.scalar('Number'), row.scalar('Name'))
            for row in footprint.select('Pads/Pad')]
    keys = [key for key, _, _ in pads]
    if len(set(keys)) != len(keys) or any(type(key) is not int or key < 0 for key in keys):
        return None
    return tuple(pads)


def _same_use(first, last, before_value, after_value, *, multipart=False):
    if (first is None or last is None
            or _placement_identity(first, include_index=not multipart) != _placement_identity(last, include_index=not multipart)
            or (not multipart and _xml_key(first, 'ComponentPart') != 0)
            or _xml_key(first, 'PartNumber') != _xml_key(last, 'PartNumber')):
        return False
    original, written = _text(first, 'Value'), _text(last, 'Value')
    if original is None:
        original = before_value or ''
    if written is None:
        written = after_value or ''
    return (original == written and (not before_value or before_value in (original, after_value))
            and tuple(map(_xml_contents, first.children('Pins'))) == tuple(map(_xml_contents, last.children('Pins'))))


def _origin(style):
    row = style.one('Part/Origin')
    fields = [_xml_attribute(row, axis) for axis in 'XY']
    if (_xml_contents(row, ('X', 'Y'))[1:] != ((), ())
            or any(f is None or f.arguments[0].kind != 'number' or f.arguments[0].unit for f in fields)):
        raise ValueError('incomplete symbol origin')
    return tuple(f.values[0] for f in fields)


def _hidden_origin_fields(first, owner, old_value, new_value, left, right, input_delta):
    # Origin coordinates are local to the symbol. Placement X and Y keep
    # their own comparisons.
    if (not _same_use(first, owner, old_value, new_value) or _xml_key(owner, 'ComponentPart') != 0
            or any((shown := _xml_key(row, 'ShowOrigin')) is not None and shown is not False for row in (first, owner))
            or any(_xml_key(first, axis) != _xml_key(owner, axis) for axis in ('Angle', 'HorzFlip', 'VertFlip'))):
        return None
    path = owner.path.removeprefix('/Source[1]')
    fields = {path+'/Origin_'+axis for axis in 'XY'}
    changes = {field for field in fields if left.get(field) != right.get(field)}
    if (not (fields | {path+'/ShowOrigin'}).isdisjoint(input_delta[1])
            or any(fact is None or fact[:2] != ('number', 'shared length')
                   for field in changes for fact in (left.get(field), right.get(field)))):
        return None
    return changes


def _same_selected_pins(reference, actual):
    def pins(part):
        signatures = []
        for pin in part.select('Pins/Pin'):
            pad, net = (pin.target(role) for role in ('Pad', 'Net'))
            if (pad is None and pin.get('Pad') is not None) or (net is None and pin.get('Net') is not None):
                return None
            signatures.append((*(pin[key] for key in ('Name', 'StringNumber', 'ElectricType', 'Length', 'X', 'Y', 'Orientation')),
                               None if pad is None else (pad.ordinal, *(pad[key] for key in ('StringNumber', 'Name', 'X', 'Y'))),
                               None if net is None else (net.path, net['Name'])))
        return signatures
    expected = pins(reference)
    return expected is not None and expected == pins(actual)


def verified_hidden_origin_pin_bindings(source, reference, actual, left, right):
    if source is None:
        return set()
    owners = {path.rsplit('/', 1)[0] for path in left.keys() & right.keys()
              if path.startswith('/Schematic[1]/Components[1]/Part[')
              and path.endswith(('/Origin_X', '/Origin_Y')) and left[path] != right[path]}
    matches = set()
    for path in owners:
        authored, old, new = (doc.select(path) for doc in (source, reference, actual))
        if (len(authored) == len(old) == len(new) == 1
                and _same_selected_pins(authored[0], new[0]) and _same_selected_pins(old[0], new[0])):
            matches.add(path)
    return matches


def _supplemental_origin_split(original, written, old_users, new_users, left, right, input_delta,
                               *, old_uses, new_uses, pin_matches):
    selected = {row.path: key for key, owners in new_users.items() for row in owners if row is not None}
    model, syntax = {}, {}
    for key, (position, old_style) in original.items():
        owners = old_users[key]
        if (not owners or any(row is None or selected.get(row.path) not in written for row in owners)
                or old_uses[key] != {_xml_attribute(row, 'ComponentStyle').path for row in (old_style, *owners)}):
            continue
        earlier = {owner.path: owner for owner in owners}
        targets = {selected[owner.path] for owner in owners}
        if len(targets) < 2:
            continue
        try:
            old_origin = _origin(old_style)
            old_value = _definition(old_style, position)[2]
            old_prefix = _xml_key(old_style.one('Part'), 'RefDes')
            retained = [target for target in targets if _origin(written[target][1]) == old_origin]
            if len(retained) != 1 or _xml_key(written[retained[0]][1].one('Part'), 'RefDes') != old_prefix:
                continue
            body = _definition(written[retained[0]][1], written[retained[0]][0], omit_origin=True, omit_prefix=True)
            projected, wire = {}, {}
            for target in targets:
                ordinal, style = written[target]
                uses = new_users[target]
                if (any(row is None or row.path not in earlier for row in uses)
                        or new_uses[target] != {_xml_attribute(row, 'ComponentStyle').path for row in (style, *uses)}
                        or _definition(style, ordinal, omit_origin=True, omit_prefix=True) != body):
                    break
                prefix = _xml_key(style.one('Part'), 'RefDes') or ''
                references = [row.scalar('RefDes') for row in uses]
                if any(not isinstance(label, str) or not label or label.rstrip('0123456789 ') != prefix
                       for label in references):
                    break
                keeps_origin = target in retained
                for owner in uses:
                    first = earlier[owner.path]
                    fields = _hidden_origin_fields(first, owner, old_value, body[2], left, right, input_delta)
                    path = owner.path.removeprefix('/Source[1]')
                    if (fields is None or bool(fields) == keeps_origin
                            or (not keeps_origin and path not in pin_matches)):
                        break
                    if not keeps_origin:
                        projected.update(dict.fromkeys(fields, RETAINED_ORIGIN_RULE))
                        wire[_xml_attribute(owner, 'ComponentStyle').path+'/@0'] = RETAINED_ORIGIN_RULE
                else:
                    if not keeps_origin:
                        wire[style.path] = RETAINED_ORIGIN_RULE
                    continue
                break
            else:
                model.update(projected)
                syntax.update(wire)
        except (ValueError, LookupError):
            continue
    return model, syntax


def reference_schematic_hidden_origins(before, after, left, right, input_delta, *, pin_matches=()):
    """Prove a legacy XML style split that retains authored placement origins."""
    profiles = tuple((doc.metadata.get('source_version'), doc.metadata.get('units')) for doc in (before, after))
    if profiles[0] != profiles[1] or profiles[0][0] != '4.3.0.5' or profiles[0][1] is None:
        return {}, {}
    cache = tuple(doc.select('/Source/Schematic/DesignCache') for doc in (before, after))
    if any(len(side) != 1 for side in cache):
        return {}, {}
    counts = tuple(_xml_key(side[0], 'Count') for side in cache)
    if type(counts[0]) is not int or counts[0] != counts[1] or counts[0] < 0:
        return {}, {}
    count = counts[0]
    original, written = (doc.select('/Source/Library/Components/Component') for doc in (before, after))
    if count > len(original) or count >= len(written):
        return {}, {}
    old_active = {_xml_key(style, 'ComponentStyle'): i for i, style in enumerate(original[:count])}
    new_keys = [_xml_key(style, 'ComponentStyle') for style in written]
    old_keys = [_xml_key(style, 'ComponentStyle') for style in original]
    if any(None in keys or len(set(keys)) != len(keys) for keys in (old_keys, new_keys)):
        return {}, {}
    old_users, new_users = map(_users, (before, after))
    earlier = {row.path: row for key in old_active for row in old_users[key] if row is not None}
    keys = {key for key in new_keys[count:] if new_users[key]}
    uses = _style_uses(after, 'ComponentStyle', keys)
    model, syntax = {}, {}

    for index, key in enumerate(new_keys[count:], count):
        owners = new_users[key]
        if (not owners or any(row is None or row.path not in earlier for row in owners)
                or uses[key] != {_xml_attribute(row, 'ComponentStyle').path for row in (written[index], *owners)}):
            continue
        targets = {_xml_key(earlier[row.path], 'ComponentStyle') for row in owners}
        if len(targets) != 1:
            continue
        active = targets.pop()
        position = old_active[active]
        if new_keys[position] != active:
            continue
        try:
            cached = _definition(written[position], position, omit_origin=True)
            extra = _definition(written[index], index, omit_origin=True)
            old = _definition(original[position], position, omit_origin=True)
            cached_origin = _origin(written[position])
            if cached != extra or _origin(original[position]) != cached_origin or _origin(written[index]) == cached_origin:
                continue
        except (ValueError, LookupError):
            continue
        projected = {}
        for owner in owners:
            first = earlier[owner.path]
            try:
                fields = _hidden_origin_fields(first, owner, old[2], extra[2], left, right, input_delta)
            except ValueError:
                break
            if not fields:
                break
            projected.update(dict.fromkeys(fields, RETAINED_ORIGIN_RULE))
        else:
            model.update(projected)
            syntax[written[index].path] = RETAINED_ORIGIN_RULE
            for owner in owners:
                syntax[_xml_attribute(owner, 'ComponentStyle').path+'/@0'] = RETAINED_ORIGIN_RULE
    if pin_matches:
        old_supplemental = {key: (index, original[index]) for index, key in enumerate(old_keys) if index >= count}
        new_supplemental = {key: (index, written[index]) for index, key in enumerate(new_keys) if index >= count}
        projected, wire = _supplemental_origin_split(
            old_supplemental, new_supplemental, old_users, new_users, left, right, input_delta,
            old_uses=_style_uses(before, 'ComponentStyle', old_supplemental), new_uses=uses,
            pin_matches=pin_matches)
        model.update(projected)
        syntax.update(wire)
    return model, syntax


def schematic_xml_shared_symbols(before, after, first, last, pairs, footprint_pairs):
    """Match one complete representative and keep redundant declarations as reported removals."""
    count = _xml_key(before.one('/Source/Schematic/DesignCache'), 'Count')
    old, saved = ({_xml_key(row, 'ComponentStyle'): (index, row)
                   for index, row in enumerate(table.children('Component')) if index >= count}
                  for table in (first, last))
    if not old or not saved:
        return (), (), {}
    source_users, saved_users = map(_users, (before, after))
    chosen = {row.path: style for style, rows in saved_users.items() for row in rows if row is not None}
    groups = defaultdict(list)
    for key in old:
        owners = source_users[key]
        if owners and all(row is not None and row.path in chosen for row in owners):
            targets = {chosen[row.path] for row in owners}
            if len(targets) == 1 and (target := targets.pop()) in saved:
                groups[target].append(key)
    groups = {target: keys for target, keys in groups.items() if len(keys) > 1}
    if not groups:
        return (), (), {}

    old_uses = _style_uses(before, 'ComponentStyle', {key for keys in groups.values() for key in keys})
    new_uses = _style_uses(after, 'ComponentStyle', groups)
    old_keys, new_keys = (Counter(_xml_key(row, 'PatternStyle') for row in doc.select(_PATTERNS+'/Pattern'))
                          for doc in (before, after))
    targets = {}
    for first_pattern, last_pattern in footprint_pairs:
        a, b = (_xml_key(row, 'PatternStyle') for row in (first_pattern, last_pattern))
        if a is not None and b is not None and old_keys[a] == new_keys[b] == 1:
            pads = _pad_roster(first_pattern)
            if pads is not None and pads == _pad_roster(last_pattern):
                targets[a] = b, {key for key, _, _ in pads}
    alignment = {a.path: b.path for a, b in pairs}
    assigned = {b.path for _, b in pairs}
    matches, removed, selectors = [], [], {}
    for target, keys in groups.items():
        position, successor = saved[target]
        users = {row.path: row for row in saved_users[target] if row is not None}
        if (len(users) != len(saved_users[target])
                or set(users) != {row.path for key in keys for row in source_users[key]}
                or new_uses[target] != {_xml_attribute(row, 'ComponentStyle').path for row in (successor, *users.values())}
                or any(old_uses[key] != {_xml_attribute(row, 'ComponentStyle').path
                                        for row in (old[key][1], *source_users[key])} for key in keys)):
            continue
        rows = [old[key][1] for key in keys]
        try:
            body, binding, value = _definition(successor, position)
            definitions = [_definition(row, ordinal) for ordinal, row in (old[key] for key in keys)]
            footprints = {footprint for _, footprint, _ in definitions}
            if len(footprints) != 1:
                continue
            source = footprints.pop()
            if source is not None:
                if source not in targets:
                    continue
                selection, pads = targets[source]
                pins = {_xml_key(pin, 'PadId') for pin in successor.select('Part/Pins/Pin')}
                if selection != binding or pins - {None, -1} - pads:
                    continue
            elif binding is not None:
                continue
            if (any(signature != body for signature, _, _ in definitions)
                    or not all(_same_use(row, users[row.path], original, value)
                               for key, (_, _, original) in zip(keys, definitions, strict=True) for row in source_users[key])):
                continue
        except ValueError:
            continue
        aligned = [row for row in rows if row.path in alignment]
        if aligned:
            if len(aligned) != 1 or alignment[aligned[0].path] != successor.path:
                continue
            representative = aligned[0]
        else:
            if successor.path in assigned:
                continue
            representative = rows[0]
            matches.append((representative, successor))
        removed.extend(row for row in rows if row.path != representative.path)
        for key in keys:
            if key != target:
                for row in source_users[key]:
                    a, b = (_xml_attribute(part, 'ComponentStyle') for part in (row, users[row.path]))
                    selectors[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = SHARED_SYMBOL_RULE
    return matches, removed, selectors


def _footprint_table(document):
    rows = document.select(_PATTERNS+'/Pattern')
    keys = Counter(_xml_key(row, 'PatternStyle') for row in rows)
    return {key: (index, row) for index, row in enumerate(rows)
            if (key := _xml_key(row, 'PatternStyle')) is not None and keys[key] == 1}


def schematic_xml_component_style_keys(before, after, component_pairs, footprint_pairs, *, footprint_proofs, models=None):
    """Follow a renamed declaration and all of its legacy placement selectors."""
    pairs = [(_xml_key(a, 'ComponentStyle'), _xml_key(b, 'ComponentStyle'), a, b) for a, b in component_pairs
             if _xml_key(a, 'ComponentStyle') != _xml_key(b, 'ComponentStyle')]
    if not pairs:
        return {}
    old_users, saved_users = map(_users, (before, after))
    old_uses, saved_uses = (_style_uses(tree, 'ComponentStyle', {pair[index] for pair in pairs})
                            for index, tree in enumerate((before, after)))
    patterns = {(_xml_key(a, 'PatternStyle'), _xml_key(b, 'PatternStyle')) for a, b in footprint_pairs}
    styles = tuple(map(_footprint_table, (before, after)))
    rules = {}
    for key, target, original, saved in pairs:
        earlier, written = old_users[key], saved_users[target]
        identity = _part_roster(original)
        if not earlier or None in earlier or None in written or not identity or identity != _part_roster(saved):
            continue
        spans = [[_xml_attribute(row, 'ComponentStyle') for row in rows] for rows in
                 ((original, *earlier), (saved, *written))]
        if (old_uses[key] != {span.path for span in spans[0]} or saved_uses[target] != {span.path for span in spans[1]}
                or {r.path for r in earlier} != {r.path for r in written}):
            continue
        destination = {row.path: row for row in written}
        definitions = original.children('Part'), saved.children('Part')
        placements = [(row, destination[row.path]) for row in earlier]
        for a, b in placements:
            index = _xml_key(a, 'ComponentPart')
            if (type(index) is not int or not 0 <= index < len(identity)
                    or _placement_identity(a) != _placement_identity(b)
                    or schematic_xml_pin_bindings(definitions[0][index]) != schematic_xml_pin_bindings(definitions[1][index])
                    or tuple(map(_xml_contents, a.children('Pins'))) != tuple(map(_xml_contents, b.children('Pins')))):
                break
            if models is not None:
                placed = [doc.select(row.path.removeprefix('/Source[1]')) for doc, row in zip(models, (a, b), strict=True)]
                if any(len(side) != 1 for side in placed) or not _same_selected_pins(placed[0][0], placed[1][0]):
                    break
            try:
                owners = tuple(_footprint_binding(rows, index) for rows in definitions)
                attachments = tuple(map(_footprint_style, owners))
            except ValueError:
                break
            if attachments != (None, None):
                if any(style not in table for style, table in zip(attachments, styles, strict=True)):
                    break
                if attachments not in patterns:
                    a_style, b_style = (_xml_attribute(row.one('Pattern'), 'Style') for row in owners)
                    selector = _xml_wire_pair(a_style.path+'/@0', b_style.path+'/@0')
                    if footprint_proofs.get(selector) != MERGED_FOOTPRINT_RULE:
                        break
                old_pads, new_pads = (_pad_roster(table[style][1]) for style, table in zip(attachments, styles, strict=True))
                if old_pads is None or old_pads != new_pads:
                    break
        else:
            for a, b in [(original, saved), *placements]:
                old, new = (_xml_attribute(row, 'ComponentStyle') for row in (a, b))
                rules[_xml_wire_pair(old.path+'/@0', new.path+'/@0')] = COMPONENT_STYLE_KEY_RULE
    return rules


def _same_active_binding(alias, original, saved, old, output, alignments, catalogues, units, pin_keys, *, proofs=None):
    if alias is None or original is None or saved is None:
        return alias is original is saved is None
    if alias not in old or original not in old or saved not in output:
        return False
    legacy = proofs is not None
    matched = {alignments[key] for key in (alias, original) if key in alignments}
    # The legacy catalogue may have several identical source rows and no
    # unique pair. The active cache arm still identifies the saved footprint.
    if matched - {saved} or (not matched and not legacy):
        return False
    (alias_index, alias_row), (old_index, old_row), (new_index, new_row) = old[alias], old[original], output[saved]
    pads = _pad_roster(old_row)
    if not _same_reference_footprint(alias_row, old_row, legacy=legacy):
        return False
    shared = _shared_legacy_attributes((alias_row, old_row), old_row, new_row, proofs)
    evidence = ChainMap(shared, proofs) if shared else proofs
    return (_id_matches_position(alias_row, alias_index) and _id_matches_position(old_row, old_index)
            and _id_matches_position(new_row, new_index) and pads is not None and pads == _pad_roster(new_row)
            and all(_xml_key(row.parent.parent, 'Units') == units.units for row in (alias_row, old_row, new_row))
            and pin_keys <= {key for key, _, _ in pads}
            and _same_saved_footprint(old_row, new_row, catalogues, units, proofs=evidence, legacy=legacy))


def _wire_selection_size(part, units):
    fields = tuple(_xml_attribute(part, axis) for axis in ('Width', 'Height'))
    if any(field is None or field.arguments[0].kind != 'number' or field.arguments[0].unit for field in fields):
        raise ValueError('incomplete symbol selection size')
    return tuple(units.to_shared(field.values[0]) for field in fields), fields


def _keeps_symbol_selection_sizes(models, position, placement, cached, placed):
    link = f'/Schematic/DesignCache_Links/Link[{position+1}]'
    owner = placement.path.removeprefix('/Source[1]')
    rows = []
    for model in models:
        slot = model.one(link).target('Slot')
        if slot is None:
            return False
        definition = slot.one('Definition/Part')
        row = model.one(owner)
        if (row['RefDes'] != placement.scalar('RefDes') or row['HiddenId'] != _xml_key(placement, 'UpdateId')
                or row['Angle'] % 90 or (definition['Width'], definition['Height']) != cached):
            return False
        size = row['Width'], row['Height']
        if (size[::-1] if row['Angle'] % 180 else size) != placed:
            return False
        rows.append(row)
    return _same_selected_pins(*rows)


def schematic_xml_retained_selection_sizes(before, after, first, last, pairs, footprint_pairs, models, *, proofs):
    """Verify a supplemental row that keeps a placed size separate from its measured cache."""
    earlier, saved = (table.children('Component') for table in (first, last))
    count = _xml_key(before.one('/Source/Schematic/DesignCache'), 'Count')
    active = {_xml_key(row, 'ComponentStyle'): index for index, row in enumerate(earlier[:count])}
    old_users, new_users = map(_users, (before, after))
    old_places = {row.path: key for key in active for row in old_users[key] if row is not None}
    paired = {row.path for _, row in pairs}
    candidates = [(index, row) for index, row in enumerate(saved[count:], count) if row.path not in paired]
    if not candidates:
        return {}, ()
    old_uses = _style_uses(before, 'ComponentStyle', active)
    uses = _style_uses(after, 'ComponentStyle', active.keys() | {_xml_key(row, 'ComponentStyle') for _, row in candidates})
    symbol_units = tuple(_xml_key(table.parent, 'Units') or doc.metadata.get('units')
                         for table, doc in ((first, before), (last, after)))
    if symbol_units[0] is None or symbol_units[0] != symbol_units[1]:
        return {}, ()
    units = LengthUnits(symbol_units[0])
    footprint_units = LengthUnits(before.metadata['units'])
    old_patterns, saved_patterns = map(_footprint_table, (before, after))
    alignments = {_xml_key(a, 'PatternStyle'): _xml_key(b, 'PatternStyle') for a, b in footprint_pairs}
    catalogues = tuple(_xml_pad_styles(doc, '/Source/Library/Library') for doc in (before, after))
    prior = {row.path: row for rows in old_users.values() for row in rows if row is not None}
    rules, footprints = {}, []
    for ordinal, extra in candidates:
        key = _xml_key(extra, 'ComponentStyle')
        owners = new_users[key]
        if (not owners or any(row is None or row.path not in old_places for row in owners)
                or uses[key] != {_xml_attribute(row, 'ComponentStyle').path for row in (extra, *owners)}):
            continue
        selected = {old_places[row.path] for row in owners}
        if len(selected) != 1:
            continue
        anchor, = selected
        position = active[anchor]
        original, cached = earlier[position], saved[position]
        if (_xml_key(cached, 'ComponentStyle') != anchor or None in old_users[anchor] or new_users[anchor]
                or {row.path for row in old_users[anchor]} != {row.path for row in owners}
                or old_uses[anchor] != {_xml_attribute(row, 'ComponentStyle').path for row in (original, *old_users[anchor])}
                or uses[anchor] != {_xml_attribute(cached, 'ComponentStyle').path}):
            continue
        try:
            original_part, cached_part, extra_part = (row.one('Part') for row in (original, cached, extra))
            placed_size, old_fields = _wire_selection_size(original_part, units)
            cached_size, cached_fields = _wire_selection_size(cached_part, units)
            extra_size, extra_fields = _wire_selection_size(extra_part, units)
            if extra_size != placed_size or cached_size == placed_size:
                continue
            equivalent = _same_decoded_member_lengths(original_part, cached_part, units, _SYMBOL_LENGTHS)
            sizes = {field.path for field in (*old_fields, *cached_fields, *extra_fields)}
            body, binding, value = _definition(original, position, omit_paths=equivalent | sizes)
            active_body, active_binding, active_value = _definition(cached, position, omit_paths=equivalent | sizes)
            new_body, new_binding, new_value = _definition(extra, ordinal, omit_paths=sizes)
            if (body != active_body or new_body != _definition(cached, position, omit_paths=sizes)[0]
                    or new_binding != active_binding
                    or value != active_value or active_value != new_value
                    or any(not _same_use(prior[row.path], row, value, new_value)
                           or not _keeps_symbol_selection_sizes(models, position, row, cached_size, placed_size)
                           for row in owners)):
                continue
            pad_keys = {_xml_key(pin, 'PadId') for pin in extra_part.select('Pins/Pin')} - {None, -1}
            if not _same_active_binding(binding, binding, new_binding, old_patterns, saved_patterns, alignments,
                                        catalogues, footprint_units, pad_keys, proofs=proofs):
                continue
        except (ValueError, LookupError):
            continue
        rules[extra.path] = PLACED_SELECTION_SIZE_RULE
        for owner in owners:
            a, b = (_xml_attribute(row, 'ComponentStyle') for row in (prior[owner.path], owner))
            rules[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = PLACED_SELECTION_SIZE_RULE
        for a, b in zip(old_fields, cached_fields, strict=True):
            if a.values != b.values:
                rules[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = PLACED_SELECTION_SIZE_RULE
        if binding is not None:
            footprints.append(tuple(_xml_attribute(part.one('Pattern'), 'Style') for part in (original_part, extra_part)))
    return rules, footprints


def _multipart_definition(component, position, *, inherited_headers=False):
    parts = component.children('Part')
    names = [_text(part, 'PartName') for part in parts]
    if (len(parts) < 2 or not _id_matches_position(component, position)
            or None in names or '' in names or len(set(names)) != len(parts)
            or not all(_id_matches_position(part, index) for index, part in enumerate(parts))):
        raise ValueError('expected an ordered roster of distinct named units')
    primary = parts[0]
    patterns = primary.children('Pattern')
    prefix = _xml_attribute(primary, 'RefDes')
    if len(patterns) != 1 or (primary.child('RefDes') is not None and prefix is None):
        raise ValueError('expected one primary package and its reference prefix')
    binding, = patterns
    style = _xml_key(binding, 'Style')
    if not style:
        raise ValueError('unresolved primary footprint')
    package = (_xml_contents(component, ('Id', 'ComponentStyle'), omit_elements=('Part',)),
               _text(primary, 'Name'), prefix.values[0] if prefix is not None else '', _xml_contents(binding, ('Style',)))
    if not isinstance(package[2], str):
        raise ValueError('invalid package reference prefix')
    definitions = []
    for index, part in enumerate(parts):
        name = _text(part, 'Name')
        if index:
            refdes = _xml_attribute(part, 'RefDes')
            repeats_primary = (inherited_headers and bool(package[1]) and bool(package[2])
                               and name == package[1] and refdes is not None and refdes.values == (package[2],))
            if (part.children('Pattern') or part.select('InternalConnections/IntCon')
                    or (not repeats_primary and (part.child('RefDes') is not None or name))):
                raise ValueError('a secondary unit has its own package fields')
            if repeats_primary:
                name = None
        definitions.append((_xml_contents(part, ('Id', 'RefDes'), omit_elements=('Pattern', 'Value', 'Name')),
                            _text(part, 'Value'), name))
    return package, style, definitions


def _same_multipart_uses(uses, alias_units, saved_units, prefix):
    packages = defaultdict(list)
    substitutions = {}
    for row, saved in uses:
        a, b = (_xml_key(node, 'ComponentPart') for node in (row, saved))
        allow_parts = [_xml_key(node, 'AllowParts') for node in (row, saved)]
        if (type(a) is not int or type(b) is not int or not 0 <= a < len(alias_units) or not 0 <= b < len(saved_units)
                or substitutions.setdefault(a, b) != b
                or any(flag is not True and flag is not None for flag in allow_parts)):
            return False
        before_body, before_value, before_name = alias_units[a]
        after_body, after_value, after_name = saved_units[b]
        before_label, after_label = (_text(node, 'Name') for node in (row, saved))
        before_label = (before_name or '') if before_label is None else before_label
        after_label = (after_name or '') if after_label is None else after_label
        refdes = row.scalar('RefDes')
        if (before_body != after_body or before_label != after_label or (before_name and before_name != before_label)
                or not isinstance(refdes, str) or not refdes or (prefix and prefix != refdes.rstrip('0123456789 '))
                or not _same_use(row, saved, before_value, after_value, multipart=True)):
            return False
        packages[(refdes, _xml_key(row, 'UpdateId'))].append(a)
    ordered = list(range(len(alias_units)))
    return (len(set(substitutions.values())) == len(alias_units)
            and all(sorted(unit_indices) == ordered for unit_indices in packages.values()))


def _retained_placement_name(alias, cached, uses):
    """Find a supplemental name already stored on every affected placement."""
    first, last = (row.one('Part').children('Name') for row in (alias, cached))
    if len(first) != 1 or len(last) != 1:
        return ()
    original, = first
    expected = _xml_contents(original)
    if not original.values or not original.values[0]:
        return ()
    for pair in uses:
        for owner in pair:
            names = owner.children('Name')
            if len(names) != 1 or _xml_contents(names[0]) != expected:
                return ()
    return original.path, last[0].path


def schematic_xml_active_symbol_reuse(before, after, first, last, pairs, footprint_pairs, *, legacy_proofs=None,
                                      already_compared=()):
    """Verify a removed supplemental declaration against its unchanged active counterpart."""
    count = _xml_key(before.one('/Source/Schematic/DesignCache'), 'Count')
    earlier = first.children('Component')
    if not 0 < count < len(earlier):
        return (), {}, ()
    active = {_xml_key(row, 'ComponentStyle'): (index, row)
              for index, row in enumerate(last.children('Component')[:count])}
    source_users, saved_users = map(_users, (before, after))
    chosen = {row.path: (key, row) for key in active for row in saved_users[key] if row is not None}
    paired = {row.path for row, _ in pairs} | set(already_compared)
    candidates = {}
    for index, row in enumerate(earlier[count:], count):
        key = _xml_key(row, 'ComponentStyle')
        owners = source_users[key]
        if row.path in paired or not owners or any(user is None or user.path not in chosen for user in owners):
            continue
        targets = {chosen[user.path][0] for user in owners}
        if len(targets) == 1:
            candidates[key] = index, row, targets.pop()
    if not candidates:
        return (), {}, ()

    old_uses = _style_uses(before, 'ComponentStyle', candidates)
    target_uses = _style_uses(after, 'ComponentStyle', {target for _, _, target in candidates.values()})
    old_patterns, saved_patterns = map(_footprint_table, (before, after))
    alignments = {_xml_key(a, 'PatternStyle'): _xml_key(b, 'PatternStyle') for a, b in footprint_pairs}
    catalogues = tuple(_xml_pad_styles(doc, '/Source/Library/Library') for doc in (before, after))
    units = LengthUnits(before.metadata['units'])
    symbol_units = tuple(_xml_key(table.parent, 'Units') or doc.metadata.get('units')
                         for table, doc in ((first, before), (last, after)))
    removed, selectors, footprints = [], {}, []
    for key, (index, row, target) in candidates.items():
        position, successor = active[target]
        counterpart = earlier[position]
        if (key == target or _xml_key(counterpart, 'ComponentStyle') != target
                or old_uses[key] != {_xml_attribute(owner, 'ComponentStyle').path for owner in (row, *source_users[key])}
                or None in saved_users[target]
                or target_uses[target] != {_xml_attribute(owner, 'ComponentStyle').path
                                          for owner in (successor, *saved_users[target])}):
            continue
        try:
            pin_keys = {_xml_key(pin, 'PadId') for pin in successor.select('Part/Pins/Pin')} - {None, -1}
            multipart = len(row.children('Part')) > 1
            if multipart:
                package, binding, saved_units = _multipart_definition(
                    successor, position, inherited_headers=legacy_proofs is not None)
                old_package, cached_binding, old_units = _multipart_definition(counterpart, position)
                alias_package, alias_binding, alias_units = _multipart_definition(row, index)
                uses = ((owner, chosen[owner.path][1]) for owner in source_users[key])
                if (package != old_package or package != alias_package or old_units != saved_units
                        or not _same_multipart_uses(uses, alias_units, saved_units, package[2])):
                    continue
            else:
                body, binding, value = _definition(successor, position)
                cached_body, cached_binding, cached_value = _definition(counterpart, position)
                alias_body, alias_binding, alias_value = _definition(row, index)
                if value != cached_value:
                    continue
                uses = [(owner, chosen[owner.path][1]) for owner in source_users[key]]
                if alias_body != cached_body:
                    names = _retained_placement_name(row, counterpart, uses) if legacy_proofs is not None else ()
                    if (not names or _definition(row, index, omit_paths=names)[0]
                            != _definition(counterpart, position, omit_paths=names)[0]):
                        continue
                if legacy_proofs is not None and body != cached_body:
                    measured = _proven_legacy_attributes(counterpart, successor, legacy_proofs,
                        {_SCHEMATIC_CACHE_DRAWING_RULE, _SCHEMATIC_CACHE_PIN_RULE})
                    if symbol_units[0] == symbol_units[1] and symbol_units[0] is not None:
                        made_equal = _same_decoded_member_lengths(counterpart.one('Part'), successor.one('Part'),
                                                                 LengthUnits(symbol_units[0]), _SYMBOL_LENGTHS)
                        measured.update(made_equal)
                    if measured:
                        body = _definition(successor, position, omit_paths=measured)[0]
                        cached_body = _definition(counterpart, position, omit_paths=measured)[0]
                if (body != cached_body
                        or not all(_same_use(owner, written, alias_value, value) for owner, written in uses)):
                    continue
            if not _same_active_binding(alias_binding, cached_binding, binding, old_patterns, saved_patterns,
                                        alignments, catalogues, units, pin_keys, proofs=legacy_proofs):
                continue
        except ValueError:
            continue
        removed.append(row)
        if legacy_proofs is not None and alias_binding is not None:
            footprints.append(tuple(_xml_attribute(style.one('Part[1]/Pattern'), 'Style')
                                    for style in (row, successor)))
        for owner in source_users[key]:
            for name in ('ComponentStyle', 'ComponentPart'):
                a, b = (_xml_attribute(part, name) for part in (owner, chosen[owner.path][1]))
                if a.values != b.values:
                    selectors[_xml_wire_pair(a.path+'/@0', b.path+'/@0')] = ACTIVE_SYMBOL_REUSE_RULE
    return removed, selectors, footprints
