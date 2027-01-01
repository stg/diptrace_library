"""Verify component and pin serialization across standalone XML profiles."""

from collections import Counter
from itertools import product

from diptracelib import UnresolvedReference, _diptrace_native, symbol_bounds
from diptracelib.common.measurements import LengthUnits, UNIT_NAMES

from .acceptance import (
    ELIXML_UNASSIGNED_PAD_RULE, _elixml_attachments, _elixml_footprint_pad_projection, _number_equals, _order_with_insertions,
    _xml_attribute, _xml_contents, _xml_key, _xml_measurement_prints_as, _xml_records, _xml_same_length,
    _xml_same_position, _xml_subtree_rules,
    elixml_unassigned_pad_spelling,
)
from .asc_frames import shared_decode_shift
from .component_symbol_geometry import (
    ELIXML_PIN_DISPLAY_UNITS, _ELI_COORDINATE, _ELI_PIN_LENGTH, _ELIXML_COORDINATE,
    elixml_positional_member_id, elixml_symbol_frame_rows,
    matched_native_symbol_parts, paired_elixml_parts,
)
from .xml_binary_grid import binary_axis_shifts


_PROFILES = ('4.3.0.5', '4.9.5.0', '5.3.5.1')
_RELATIVE_LENGTHS = ('Length', 'NumXShift', 'NumYShift', 'NameXShift', 'NameYShift')
_LENGTHS = ('X', 'Y', *_RELATIVE_LENGTHS)
_PIN_FIELDS = ('Id', 'PadId', *_LENGTHS)
_FONT_FIELDS = ('FontMono', 'FontSizeFloat')
_FONT_PATHS = frozenset(name+'[1]' for name in _FONT_FIELDS)
_ID_RULE = 'component-elixml-pin-positional-id'
_COMPONENT_ID_RULE = 'component-elixml-entry-positional-id'
_FONT_RULE = 'component-elixml-pin-font-defaults'
_EXTENT_RULE = 'component-elixml-symbol-extent-units'
_MEASURED_EXTENT_RULE = 'component-elixml-legacy-measured-symbol-extent'
_GRID_EXTENT_RULE = 'component-elixml-legacy-source-grid-extent'
_FOLDER_RULE = 'component-elixml-unassigned-subfolder'
ELIXML_SYMBOL_SAVE_FRAME = 'component-elixml-symbol-save-frame'


def _profile(document):
    library = document.root.child('Library')
    footprint_library = library.child('Library') if library is not None else None
    if footprint_library is None:
        return None
    version, unit = library.scalar('Version'), library.scalar('Units')
    if (version in _PROFILES and unit in UNIT_NAMES and footprint_library.scalar('Version') == version
            and footprint_library.scalar('Units') == unit):
        return version, unit
    return None


def _same_pad(before, after, pad_keys):
    keys = tuple(_xml_key(pin, 'PadId') for pin in (before, after))
    if any(key is not None and type(key) is not int for key in keys):
        return False
    if all(key in (None, -1, 0) for key in keys):
        return True
    if pad_keys is None:
        return False
    first, last = (table.get(key) for table, key in zip(pad_keys, keys, strict=True))
    return first is not None and first == last


def _same_unattached_pad(before, after, native_pins):
    old, new = (_xml_key(pin, 'PadId') for pin in (before, after))
    if type(old) is not int or type(new) is not int or old <= 0 or old != new:
        return False
    return all(isinstance(target, UnresolvedReference) and target.selectors == {'Index': old}
               for target in (pin.get('Pad') for pin in native_pins))


def _symbol_axis_follows_save_frame(rows, units, axis, center, sign):
    wire, model = ({}, {}), ({}, {})
    for index, (old, new, source, reopened, prefix) in enumerate(rows):
        a, b = (_xml_attribute(row, axis) for row in (old, new))
        field = prefix+axis
        if (a is None or b is None
                or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (a, b))
                or float(b.values[0]) != sign*units[1].from_shared(source[field]-center)):
            return False
        for printed, stored, token, unit, value in zip(wire, model, (a, b), units,
                                                      (source[field], reopened[field]), strict=True):
            printed[index] = sign*unit.to_shared(token.values[0])
            stored[index] = value
    return all(printed == stored or shared_decode_shift(printed, stored)
               for printed, stored in zip(wire, model, strict=True))


def elixml_symbol_save_frames(before, after, models):
    """Prove common decoded frames and the exact centered XML output for each part."""
    if models is None:
        return frozenset()
    first, last = map(_profile, (before, after))
    if first is None or last is None:
        return frozenset()
    units = tuple(LengthUnits(profile[1]) for profile in (first, last))
    accepted = set()
    for old, new in paired_elixml_parts(before, after):
        parts = matched_native_symbol_parts(old, new, models)
        if not parts or (bounds := symbol_bounds(parts[0])) is None:
            continue
        rows = elixml_symbol_frame_rows(old, new, *parts)
        if rows and all(_symbol_axis_follows_save_frame(rows, units, axis, center, sign)
                        for axis, center, sign in zip('XY', bounds.center, (1, -1), strict=True)):
            accepted.add(old.path)
    return accepted


def _legacy_source_grid_bounds(old, new, parts, units):
    measure = getattr(_diptrace_native, '_standalone_xml_projected_symbol_bounds', None)
    if measure is None or not (rows := elixml_symbol_frame_rows(old, new, *parts)):
        return ()
    shifts = []
    for axis in 'XY':
        tokens, model = {}, {}
        for index, (raw, _, source, _, prefix) in enumerate(rows):
            key = 'Origin'+axis if prefix else index
            tokens[key] = _xml_attribute(raw, axis)
            model[key] = source[prefix+axis]
        shifts.append(binary_axis_shifts(tokens, model, axis, units))
    bounds = tuple(measure(parts[0], shift) for shift in product(*shifts))
    return bounds if all(box is not None for box in bounds) else ()


def _legacy_measured_extents(old, new, models, units, fields, *, saved_frame=False):
    parts = matched_native_symbol_parts(old, new, models)
    if not parts:
        return {}
    before, after = map(symbol_bounds, parts)
    if before is None or after is None:
        return {}
    if not saved_frame and any(getattr(before, edge) != getattr(after, edge) for edge in ('left', 'top', 'right', 'bottom')):
        return {}
    paths = {}
    source_grid = None
    for name in fields:
        a, b = (_xml_attribute(part, name) for part in (old, new))
        if (a is None or b is None or a.values == b.values
                or any(row.arguments[0].kind != 'number' or row.arguments[0].unit for row in (a, b))):
            continue
        axis = name.lower()
        size = getattr(before, axis)
        if not _number_equals(b.values[0], units[1].from_shared(size)):
            continue
        if _xml_measurement_prints_as(a.values[0], units[0].from_shared(size), 6):
            paths[a.path+'/@0'] = _MEASURED_EXTENT_RULE
        elif saved_frame:
            if source_grid is None:
                source_grid = _legacy_source_grid_bounds(old, new, parts, units[0])
            if source_grid and all(_xml_measurement_prints_as(a.values[0], units[0].from_shared(getattr(box, axis)), 6)
                                   for box in source_grid):
                paths[a.path+'/@0'] = _GRID_EXTENT_RULE
    return paths


def reference_elixml_retained_folders(before, after, left, _right, _input_delta, *, source, actual):
    """Account for folders preserved in our output and omitted by the 5.3 editor."""
    profile = _profile(before)
    if source is None or profile is None or profile[0] != '5.3.5.1' or _profile(after) != profile:
        return {}, {}
    original, written = (tree.root.child('Library') for tree in (before, after))
    tables = written.children('SubFolders')
    if original.children('SubFolders') or len(tables) != 1:
        return {}, {}
    table, = tables
    items = table.children()
    if table.arguments or not items or any(row.kind != 'Item' or row.children()
                                           or len(row.values) != 1 or not isinstance(row.values[0], str)
                                           for row in items):
        return {}, {}
    names = tuple(row.values[0] for row in items)
    old_folders, saved_folders = (doc.select('/Library/Subfolders/Folder') for doc in (source, actual))
    if any(tuple(row['Name'] for row in rows) != names for rows in (old_folders, saved_folders)):
        return {}, {}

    rule = 'receiver-library-folders'
    model = {row.path+'/'+field: rule for row in saved_folders for field in ('@record', 'Name')}
    wire = _xml_subtree_rules(table, rule)
    if _order_with_insertions(original, written, wire):
        wire[written.path+'/@content'] = rule
    for old, new in paired_elixml_parts(before, after):
        if new is not new.parent.child('Part') or old.children('SubFolderIndex'):
            continue
        index = _xml_key(new, 'SubFolderIndex')
        if type(index) is not int or not 0 <= index < len(names):
            continue
        parts = matched_native_symbol_parts(old, new, (source, actual))
        if not parts:
            continue
        entries = [part.parent.parent for part in parts]
        if any(part.get('SubfolderIndex') != index or entry.get('SubfolderIndex') != index
               or getattr(entry.get('Folder'), 'path', None) != folders[index].path
               for part, entry, folders in zip(parts, entries, (old_folders, saved_folders), strict=True)):
            continue
        entry = entries[1].path
        indices = (entry+'/SubfolderIndex', parts[1].path+'/SubfolderIndex')
        if (left.get(entry+'/Folder') != ('null', '', None)
                or any(left.get(path) != ('integer', '', -1) for path in indices)):
            continue
        model.update(dict.fromkeys((*indices, entry+'/Folder'), rule))
        wire.update(_xml_subtree_rules(new.child('SubFolderIndex'), rule))
    return model, wire


def _unattached_native_pins(old, new, models, count):
    if models is None or any(part.parent.select('Part/Pattern') for part in (old, new)):
        return ()
    parts = matched_native_symbol_parts(old, new, models)
    if not parts or any(part.parent.parent.select('Pattern') for part in parts):
        return ()
    first, last = (part.select('Pins/Pin') for part in parts)
    if len(first) == len(last) == count:
        return tuple(zip(first, last, strict=True))
    return ()


def elixml_pin_pad_tables(before, after, *, compact):
    """Resolve the two local key tables for each matching attachment pair."""
    uses = tuple({owner.path: footprint for footprint, owners in _elixml_attachments(tree).values() for owner in owners}
                 for tree in (before, after))
    matches = {}

    def tables(component):
        definitions = tuple(table.get(component) for table in uses)
        if None in definitions:
            return None
        pair = tuple(row.path for row in definitions)
        if pair not in matches:
            proof = _elixml_footprint_pad_projection(*definitions, compact=compact, match_unchanged=True)
            matches[pair] = proof[:2] if proof is not None else None
        return matches[pair]

    return tables


def _font_size_defaults_match(old, new, size_field):
    if old is None or new is None or any(old.child(field) is not None for field in _FONT_FIELDS):
        return False
    size = _xml_key(old, size_field)
    extended = _xml_attribute(new, 'FontSizeFloat')
    return (type(size) is int and extended is not None and extended.arguments[0].kind == 'number'
            and not extended.arguments[0].unit and extended.values[0] == size and _xml_key(new, 'FontMono') is False)


def elixml_drawing_font_defaults(a, b, versions, *, omit=()):
    if ((versions[0] == '5.3.5.1') == (versions[1] == '5.3.5.1')
            or _xml_key(a, 'Type') != 'Text' or _xml_key(b, 'Type') != 'Text'):
        return ()
    old, new = (b, a) if versions[0] == '5.3.5.1' else (a, b)
    fields = (*omit, *_FONT_FIELDS)
    if (_font_size_defaults_match(old, new, 'FontSize')
            and _xml_contents(old, omit=fields, omit_elements=('Points',))
            == _xml_contents(new, omit=fields, omit_elements=('Points',))):
        return tuple(a.path+f'/{field}[1]' for field in _FONT_FIELDS)
    return ()


def xml_pin_font_defaults(a, b, versions):
    if (versions[0] == '5.3.5.1') == (versions[1] == '5.3.5.1'):
        return None
    older, current = (b, a) if versions[0] == '5.3.5.1' else (a, b)
    if any(len(pin.children('NameFont')) != 1 for pin in (older, current)):
        return None
    old, new = (pin.child('NameFont') for pin in (older, current))
    if _font_size_defaults_match(old, new, 'Size') and _xml_contents(old) == _xml_contents(new, omit=_FONT_FIELDS):
        return new.path
    return None


def _component_ids(before, after, versions, parts):
    if '4.3.0.5' not in versions or versions[0] == versions[1]:
        return set()
    scope = '/Library/Components/Component'
    earlier, saved = (doc.select(scope) for doc in (before, after))
    if len(earlier) != len(saved):
        return set()
    matched = Counter(part.parent.path for part, _ in parts)
    ids = set()
    for index, (old, new) in enumerate(zip(earlier, saved, strict=True)):
        if (matched[old.path] > 0 and matched[old.path] == len(old.children('Part'))
                and all(elixml_positional_member_id(row, version, index)
                        for row, version in zip((old, new), versions, strict=True))):
            ids.add(old.path)
    return ids


def elixml_symbol_projection(before, after, *, models=None, save_frames=(), checked=None):
    first, last = map(_profile, (before, after))
    if first is None or last is None:
        return None
    versions, display = zip(first, last, strict=True)
    units = tuple(LengthUnits(unit) for unit in display)
    checked = checked or {}
    profile_changed = first != last
    units_changed = display[0] != display[1]
    pad_keys = (elixml_pin_pad_tables(before, after, compact=versions[1] != '5.3.5.1')
                if profile_changed or save_frames else None)
    lengths, ids, fonts, extents, folders, unassigned, origins = set(), set(), set(), set(), set(), set(), set()
    framed = set()
    measured_extents = {}
    parts = tuple(paired_elixml_parts(before, after))
    component_ids = _component_ids(before, after, versions, parts)

    for old, new in parts:
        saved_frame = old.path in save_frames
        if units_changed or saved_frame:
            remaining = []
            for name in ('Width', 'Height'):
                if units_changed and _xml_same_length(old, new, name, units, exact_display=True):
                    extents.add(_xml_attribute(old, name).path+'/@0')
                else:
                    remaining.append(name)
            if remaining and models is not None and first == ('4.3.0.5', 'inch'):
                measured_extents.update(_legacy_measured_extents(old, new, models, units, remaining, saved_frame=saved_frame))
        if (versions[0] == '5.3.5.1') != (versions[1] == '5.3.5.1'):
            earlier_part, current_part = (new, old) if versions[0] == '5.3.5.1' else (old, new)
            folder = _xml_attribute(earlier_part, 'SubFolderIndex')
            if (folder is not None and type(folder.values[0]) is int and folder.values[0] == -1
                    and current_part.child('SubFolderIndex') is None):
                folders.add(folder.path)
        first_origin, last_origin = (part.child('Origin') for part in (old, new))
        same_frame = (first_origin is not None and last_origin is not None
                      and _xml_same_position(first_origin, last_origin, units))
        if not (same_frame or saved_frame or profile_changed):
            continue
        if same_frame and units_changed and old.path == new.path:
            origins.update(_xml_attribute(first_origin, axis).path+'/@0' for axis in 'XY'
                           if _xml_key(first_origin, axis) != _xml_key(last_origin, axis))
        elif saved_frame:
            framed.update(_xml_attribute(first_origin, axis).path+'/@0' for axis in 'XY'
                          if _xml_key(first_origin, axis) != _xml_key(last_origin, axis))
        earlier, saved = (_xml_records(row, 'Pins', 'Pin') for row in (old, new))
        if len(earlier) != len(saved) or not earlier:
            continue
        keys = pad_keys(old.parent.path) if pad_keys is not None else None
        native_pins = ()
        if profile_changed and keys is None and models is not None:
            if any(type(key) is int and key > 0 for key in (_xml_key(pin, 'PadId') for pin in earlier)):
                native_pins = _unattached_native_pins(old, new, models, len(earlier))

        for index, (a, b) in enumerate(zip(earlier, saved, strict=True)):
            rewrites_unassigned = elixml_unassigned_pad_spelling(a, b)
            if not (profile_changed or rewrites_unassigned or saved_frame):
                continue
            same_pad = _same_pad(a, b, keys) or (native_pins and _same_unattached_pad(a, b, native_pins[index]))
            if (not same_pad or any(_xml_key(pin, 'Group') not in (None, -1) for pin in (a, b))
                    or _xml_contents(a, omit=_PIN_FIELDS, omit_elements=('NameFont',))
                    != _xml_contents(b, omit=_PIN_FIELDS, omit_elements=('NameFont',))):
                continue
            same_lengths = tuple(name for name in _LENGTHS if _xml_same_length(a, b, name, units))
            binary_geometry = (checked.get(a.path) == _ELI_COORDINATE
                               and all(field in same_lengths or checked.get(b.path+f'/{field}[1]/@0') == _ELI_PIN_LENGTH
                                       for field in _RELATIVE_LENGTHS))
            same_geometry = ((same_frame and len(same_lengths) == len(_LENGTHS))
                             or (saved_frame and all(field in same_lengths for field in _RELATIVE_LENGTHS))
                             or binary_geometry)
            if units_changed:
                lengths.update(a.path+f'/{name}[1]/@0' for name in same_lengths
                               if (same_geometry or name in _RELATIVE_LENGTHS)
                               and _xml_key(a, name) != _xml_key(b, name))
            if not same_geometry:
                continue
            if saved_frame:
                framed.update(a.path+f'/{axis}[1]/@0' for axis in 'XY'
                              if (not units_changed or axis not in same_lengths) and _xml_key(a, axis) != _xml_key(b, axis))
            if rewrites_unassigned:
                unassigned.add(a.path+'/PadId[1]/@0')
            if ((a.child('Id') is None) != (b.child('Id') is None)
                    and all(elixml_positional_member_id(row, version, index)
                            for row, version in zip((a, b), versions, strict=True))):
                ids.add(a.path)
            if (font := xml_pin_font_defaults(a, b, versions)) is not None:
                fonts.add(font)

    def rule_for_path(path):
        if path in framed:
            return ELIXML_SYMBOL_SAVE_FRAME
        if path in origins:
            return _ELIXML_COORDINATE
        if path in extents:
            return _EXTENT_RULE
        if path in measured_extents:
            return measured_extents[path]
        if path in unassigned:
            return ELIXML_UNASSIGNED_PAD_RULE
        if path in lengths:
            return ELIXML_PIN_DISPLAY_UNITS
        pin = '/Pins[1]/Pin[' in path
        if not pin and '/Id[1]' not in path and '/SubFolderIndex[1]' not in path:
            return None
        attribute, _, fact = path.rpartition('/')
        if fact not in ('@0', '@content'):
            attribute, fact = path, ''
        owner, _, name = attribute.rpartition('/')
        if name == 'Id[1]' and owner in component_ids:
            return _COMPONENT_ID_RULE
        if attribute in folders:
            return _FOLDER_RULE
        if not pin:
            return None
        if name == 'Id[1]' and owner in ids:
            return _ID_RULE
        if name in _FONT_PATHS and owner in fonts:
            return _FONT_RULE
        return None

    return (rule_for_path if ids or fonts or lengths or component_ids or extents or measured_extents or framed
            or folders or unassigned or origins else None)
