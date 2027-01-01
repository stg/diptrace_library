"""Verify XML drawing geometry across profile and unit changes."""

from collections import Counter

from diptracelib import Record
from diptracelib.common.measurements import LengthUnits, UNIT_NAMES

from .acceptance import (
    _STANDALONE_BINARY_GRID, _library_xml_drawing_key_projection, _same_xml_id, _standalone_pattern_identity,
    _standalone_pattern_identity_matches,
    _xml_attribute, _xml_contents, _xml_display_units, _xml_key, _xml_same_length, _xml_same_position, _xml_wire_pair,
    paired_standalone_xml_patterns,
)
from .component_symbol_geometry import _ELI_STROKE, _ELIXML_STROKE, elixml_positional_member_id, paired_elixml_parts
from .elixml_binary_symbols import ELIXML_BINARY_VERTEX_ELEMENTS
from .elixml_footprints import elixml_frame_pad_key_projection
from .elixml_pins import ELIXML_SYMBOL_SAVE_FRAME, _FONT_FIELDS, elixml_drawing_font_defaults
from .project_xml_positions import project_xml_positional_id, project_xml_profile_change
from .xml_binary_grid import STANDALONE_BINARY_FOOTPRINT_VERTICES, XML_VERTEX_TAGS as _VERTEX_TAGS
from .xml_footprint_frames import standalone_xml_frame_changes


_RULE = 'standalone-xml-drawing-vertex-projection'
_UNIT_RULE = 'standalone-xml-drawing-vertex-units'
_STROKE_RULE = 'standalone-xml-drawing-stroke-units'
_FRAME_RULE = 'standalone-xml-footprint-frame-translation'
_SYMBOL_PROFILE_RULE = 'component-elixml-drawing-profile-fields'
_FONT_RULE = 'standalone-xml-drawing-font-defaults'
_DRAWING_IDENTITY = ('Layer', 'Type', 'AllLayers')
_DRAWING_ID_SUFFIX = '/Id[1]/@0'


def _vertex_tables(before, after, tags):
    old_table, new_table = (row.child('Points') for row in (before, after))
    if old_table is None or new_table is None or old_table.arguments or new_table.arguments:
        return None
    previous, current = (row.children() for row in (old_table, new_table))
    if (len(previous) != len(current) or not previous
            or any(point.kind != tag or point.arguments or len(point.children()) != 2
                   for points, tag in zip((previous, current), tags, strict=True) for point in points)):
        return None
    return old_table, previous, current


def _verified_length(before, after, field, units, projected):
    if _xml_same_length(before, after, field, units):
        return True
    old, new = (_xml_attribute(row, field) for row in (before, after))
    return None not in (old, new) and _xml_wire_pair(old.path+'/@0', new.path+'/@0') in projected


def _matched_vertices(before, after, tags, units, projected=()):
    tables = _vertex_tables(before, after, tags)
    if tables is not None:
        old_table, previous, current = tables
        if all(_verified_length(a, b, axis, units, projected)
               for a, b in zip(previous, current, strict=True) for axis in 'XY'):
            return old_table.path
    return None


def _board_drawing_targets(before, after, models):
    if any(_xml_key(row, 'PadId') not in (None, -1) for row in (before, after)):
        return False
    for key, role, identity in (('Group', 'Group', ('Enabled', 'X', 'Y')), ('NetId', 'Net', ('Name',))):
        first, last = (_xml_key(row, key) for row in (before, after))
        if first != last:
            return False
        if first in (None, -1):
            continue
        if type(first) is not int or first < 0:
            return False
        source, saved = (row.get(role) for row in models)
        if (not all(isinstance(target, Record) and target.kind == role and target.ordinal == first
                    for target in (source, saved)) or source.path != saved.path
                or any(source.get(field) != saved.get(field) for field in identity)):
            return False
    return True


def _board_drawing_stroke(before, after, models, units):
    first, last = (_xml_attribute(row, 'LineWidth') for row in (before, after))
    if (first is None or last is None or first.values == last.values
            or any(field.arguments[0].kind != 'number' or field.arguments[0].unit or field.values[0] <= 0
                   for field in (first, last))
            or not _xml_same_length(before, after, 'LineWidth', units)):
        return None
    a, b = (drawing.get('PenWidth') for drawing in models)
    if a == b == units[0].to_shared(first.values[0]) == units[1].to_shared(last.values[0]):
        return first
    return None


def _board_drawing_fixed_layer_selector(before, after, models):
    first, last = (_xml_attribute(row, 'LayId') for row in (before, after))
    if first is None or last is None or last.values != ('0',) or first.values == last.values:
        return None
    key = first.values[0]
    layer = _xml_key(before, 'Layer')
    if (not isinstance(key, str) or not key.isascii() or not key.isdecimal()
            or not layer or layer != _xml_key(after, 'Layer') or models[0].get('Layer') != models[1].get('Layer')):
        return None
    if all(row.get('LayerTarget') is None and row.get('LayId') == 0 for row in models):
        return first
    return None


def project_xml_drawing_fields(before, after, patterns, *, models=None):
    """Verify drawing slots, default locks and ordered vertex spelling."""
    versions = tuple(tree.metadata.get('source_version') for tree in (before, after))
    tags = tuple(_VERTEX_TAGS.get(version) for version in versions)
    units = _xml_display_units(before, after)
    pcb = before.metadata.get('source_format') == 'dipxml'
    profile_changed = versions[0] != versions[1]
    if not all(tags) or units is None or (not profile_changed and not (pcb and models is not None)):
        return None, {}
    accepted = {}

    def drawing_tables(owners, *, cached=False, board_models=None):
        first, last = (row.select('Shapes/Shape') for row in owners)
        if len(first) != len(last):
            return
        keys = () if cached else tuple(Counter(_xml_key(row, 'Id') for row in rows) for rows in (first, last))
        if board_models is not None and not all(len(rows) == len(first) for rows in board_models):
            board_models = None
        for index, (a, b) in enumerate(zip(first, last, strict=True)):
            fields = []
            if cached:
                key = project_xml_positional_id(a, b, versions, index)
                same_key = _xml_key(a, 'Id') == _xml_key(b, 'Id') or key is not None
                if key is not None:
                    fields.append((key, 'project-xml-cached-drawing-position-id'))
                if project_xml_profile_change(versions):
                    modern, legacy = (a, b) if versions[0] == '5.3.5.1' else (b, a)
                    if _xml_key(legacy, 'Locked') is False and modern.child('Locked') is None:
                        fields.append((_xml_attribute(legacy, 'Locked'), 'project-xml-cached-drawing-default-lock'))
            else:
                same_key = _same_xml_id(a, b) and all(table[_xml_key(a, 'Id')] == 1 for table in keys)
            if not same_key:
                continue
            targets_agree = all(_xml_key(a, field) in (None, -1) for field in ('Group', 'PadId', 'NetId'))
            if board_models is not None:
                pair = tuple(rows[index] for rows in board_models)
                if all(record.get('Id') == _xml_key(row, 'Id') for record, row in zip(pair, (a, b), strict=True)):
                    targets_agree = _board_drawing_targets(a, b, pair)
                    if stroke := _board_drawing_stroke(a, b, pair, units):
                        fields.append((stroke, 'pcb-xml-board-drawing-stroke-units'))
                    if layer := _board_drawing_fixed_layer_selector(a, b, pair):
                        fields.append((layer, 'pcb-xml-fixed-drawing-layer-selector'))
            if not fields and tags[0] == tags[1]:
                continue
            omitted = tuple(field.kind for field, _ in fields)
            if (not targets_agree
                    or _xml_contents(a, omit=omitted, omit_elements=('Points',))
                    != _xml_contents(b, omit=omitted, omit_elements=('Points',))):
                continue
            old_table, new_table = (row.child('Points') for row in (a, b))
            if any(row is None or len(row.items) != len(row.children())
                   or any(len(point.items) != 2 for point in row.children()) for row in (old_table, new_table)):
                continue
            if matched := _matched_vertices(a, b, tags, units):
                for field, rule in fields:
                    for suffix in ('', '/@0', '/@content'):
                        accepted[field.path+suffix] = rule
                if tags[0] != tags[1]:
                    yield matched

    tables = set()
    if pcb and (tags[0] != tags[1] or models is not None):
        boards = [tree.select('/Source/Board') for tree in (before, after)]
        if all(len(side) == 1 for side in boards):
            board_models = (tuple(doc.select('/Board/Shapes/Shape') for doc in models)
                            if models is not None and all(hasattr(doc, 'select') for doc in models) else None)
            tables.update(drawing_tables(tuple(side[0] for side in boards), board_models=board_models))
    def same_library_frame(pair, headers):
        origins = tuple(row.child('Origin') for row in pair)
        return (all(_xml_key(header, 'Units') == unit.units and _xml_key(header, 'Version') == version
                    for header, unit, version in zip(headers, units, versions, strict=True))
                and None not in origins and _xml_same_position(*origins, units))

    if pcb and tags[0] != tags[1]:
        for pair in patterns:
            if same_library_frame(pair, (row.parent.parent for row in pair)):
                tables.update(drawing_tables(pair))

    if profile_changed:
        symbols = [tree.select('/Source/Library/Components/Component/Part') for tree in (before, after)]
        for a, b in zip(*symbols):
            labels = [(row.scalar('Name'), row.scalar('PartName'), _xml_key(row, 'RefDes')) for row in (a, b)]
            if (a.path == b.path and labels[0][0] and labels[0] == labels[1]
                    and all(_xml_key(a, field) == _xml_key(b, field) for field in ('Type', 'PartType'))
                    and same_library_frame((a, b), (a.parent.parent.parent, b.parent.parent.parent))):
                tables.update(drawing_tables((a, b), cached=True))

    def rule_for_path(path):
        owner, separator, _ = path.rpartition('/Points[1]')
        if separator and owner+separator in tables:
            return 'pcb-xml-drawing-vertex-elements' if pcb else 'schematic-xml-cached-drawing-vertex-elements'
        return None

    return (rule_for_path if tables else None), accepted


def _symbol_drawing_profile(shape, version, position):
    locked = _xml_key(shape, 'Locked')
    valid_lock = (locked is True or (shape.child('Locked') is None if version == '5.3.5.1' else locked is False))
    return elixml_positional_member_id(shape, version, position) and valid_lock


def _symbol_drawings(before, after, versions, tags, units, save_frames, checked):
    tables, fields, strokes, fonts = {}, set(), set(), set()
    units_changed = units[0].units != units[1].units
    for old, new in paired_elixml_parts(before, after):
        a, b = (row.child('Origin') for row in (old, new))
        if a is None or b is None:
            continue
        anchored = _xml_same_position(a, b, units)
        saved_frame = old.path in save_frames
        earlier, saved = (row.select('Shapes/Shape') for row in (old, new))
        if len(earlier) != len(saved):
            continue
        for index, (a, b) in enumerate(zip(earlier, saved, strict=True)):
            if (not all(_symbol_drawing_profile(row, version, index)
                        for row, version in zip((a, b), versions, strict=True))
                    or (_xml_key(a, 'Locked') is True) != (_xml_key(b, 'Locked') is True)
                    or any(_xml_key(row, 'Group') not in (None, -1) for row in (a, b))):
                continue
            font_fields = elixml_drawing_font_defaults(a, b, versions, omit=('Id', 'Locked'))
            fonts.update(font_fields)
            omitted = ('Id', 'Locked', 'LineWidth', *(_FONT_FIELDS if font_fields else ()))
            points = a.child('Points')
            binary_frame = points is not None and checked.get(points.path) == ELIXML_BINARY_VERTEX_ELEMENTS
            if (not (anchored or saved_frame or binary_frame) or _xml_contents(a, omit=omitted, omit_elements=('Points',))
                    != _xml_contents(b, omit=omitted, omit_elements=('Points',))):
                continue
            same_stroke = _xml_same_length(a, b, 'LineWidth', units)
            verified_stroke = checked.get(b.path+'/LineWidth[1]/@0') in (_ELI_STROKE, _ELIXML_STROKE)
            if any(row.child('LineWidth') is not None for row in (a, b)) and not (same_stroke or verified_stroke):
                continue
            tables_match = _vertex_tables(a, b, tags)
            if tables_match is None:
                continue
            old_table, earlier_points, saved_points = tables_match
            exact = anchored and all(_xml_same_position(u, v, units)
                                     for u, v in zip(earlier_points, saved_points, strict=True))
            if not (exact or saved_frame or binary_frame):
                continue
            table = old_table.path
            if binary_frame:
                tables[table] = ELIXML_BINARY_VERTEX_ELEMENTS
            elif tags[0] != tags[1]:
                tables[table] = _RULE
            elif not exact:
                tables[table] = ELIXML_SYMBOL_SAVE_FRAME
            elif units_changed:
                tables[table] = _UNIT_RULE
            if same_stroke and units_changed and (width := _xml_key(a, 'LineWidth')) is not None and width > 0:
                strokes.add(a.path+'/LineWidth[1]/@0')
            for name in ('Id', 'Locked'):
                first, last = (row.child(name) for row in (a, b))
                if (first is None) != (last is None):
                    fields.add((first or last).path)
    return tables, fields, strokes, fonts


def _drawing_keys(before, after, earlier, saved, versions, tags, units, *, allow_attached, projected):
    if any(_xml_key(a, 'Id') != _xml_key(b, 'Id') for a, b in zip(earlier, saved, strict=True)):
        keys, attached = _library_xml_drawing_key_projection(before, after, earlier, saved, allow_attached=allow_attached)
    else:
        return {}
    return verified_xml_drawing_keys(earlier, saved, versions, tags, units, keys, attached, projected=projected)


def verified_xml_drawing_keys(earlier, saved, versions, tags, units, keys, attached, *, projected, measured_tables=()):
    if not keys:
        return {}

    verified = set()
    for a, b in zip(earlier, saved, strict=True):
        omitted = ('Id', 'LineWidth')
        if elixml_drawing_font_defaults(a, b, versions, omit=omitted):
            omitted += _FONT_FIELDS
        if (_xml_contents(a, omit=omitted, omit_elements=('Points',))
                != _xml_contents(b, omit=omitted, omit_elements=('Points',))):
            continue
        if any(row.child('LineWidth') is not None for row in (a, b)) and not _verified_length(a, b, 'LineWidth', units, projected):
            continue
        first, last = (row.child('Points') for row in (a, b))
        measured = None not in (first, last) and _xml_wire_pair(first.path, last.path) in measured_tables
        if measured or _matched_vertices(a, b, tags, units, projected) is not None:
            verified.add(_xml_wire_pair(a.path+_DRAWING_ID_SUFFIX, b.path+_DRAWING_ID_SUFFIX))
    if len(verified) == len(earlier):
        return keys
    return {} if attached else {path: rule for path, rule in keys.items() if path in verified}


def _standalone_drawing_patterns(before, after, format, footprint_matches):
    if footprint_matches is not None:
        for old, new in footprint_matches:
            yield old, new, False
        return
    for old, new in paired_standalone_xml_patterns(before, after, format, include_unnamed=True):
        yield old, new, False
    if format != 'libxml':
        return

    earlier, saved = (tree.select('/Library/Patterns/Pattern') for tree in (before, after))
    roster, output = (tuple(map(_standalone_pattern_identity, rows)) for rows in (earlier, saved))
    if roster != output:
        return
    duplicates = {identity for identity, count in Counter(roster).items() if identity[0] and count > 1}
    for old, new, identity in zip(earlier, saved, roster, strict=True):
        if identity in duplicates:
            yield old, new, True


def standalone_xml_drawing_vertices(before, after, format, *, footprint_matches=None, checked=None, symbol_save_frames=(),
                                   verified_pad_keys=frozenset()):
    scope = '/Library/Library' if format == 'elixml' else '/Library'
    libraries = tuple(tree.select(scope) for tree in (before, after))
    if any(len(rows) != 1 for rows in libraries):
        return None
    first, last = (rows[0] for rows in libraries)
    versions = first.scalar('Version'), last.scalar('Version')
    tags = tuple(_VERTEX_TAGS.get(version) for version in versions)
    display = first.scalar('Units'), last.scalar('Units')
    units_changed = display[0] != display[1]
    same_profile = versions[0] == versions[1] and not units_changed
    projected = {path for path, rule in (checked or {}).items() if rule == _STANDALONE_BINARY_GRID}
    if (not all(tags) or (same_profile and not (projected or symbol_save_frames))
            or any(unit not in UNIT_NAMES for unit in display)):
        return None

    units = tuple(LengthUnits(unit) for unit in display)
    allow_attached = format == 'libxml' or '4.3.0.5' not in versions
    elixml_pad_keys = elixml_frame_pad_key_projection(before, after) if format == 'elixml' and not same_profile else None
    tables, strokes, frame_paths, frame_tables, fonts = {}, set(), set(), set(), set()
    local_keys = {}
    allow_unnamed = format == 'libxml' and footprint_matches is None
    for old, new, needs_frame in _standalone_drawing_patterns(before, after, format, footprint_matches):
        key = _standalone_pattern_identity(old)
        if ((footprint_matches is None and old.path != new.path)
                or not _standalone_pattern_identity_matches(key, _standalone_pattern_identity(new), allow_unnamed=allow_unnamed)
                or _xml_key(old, 'Type') != _xml_key(new, 'Type')):
            continue
        a, b = (row.child('Origin') for row in (old, new))
        if a is None or b is None:
            continue
        shifted = not _xml_same_position(a, b, units)
        translated = None
        keys = {}
        if (shifted or needs_frame) and not same_profile:
            translated = standalone_xml_frame_changes(old, new, units, format=format, allow_attached=allow_attached,
                                                      elixml_pad_keys=elixml_pad_keys, checked=checked,
                                                      verified_pad_keys=verified_pad_keys)
            if translated is not None:
                paths, keys = translated
                frame_paths.update(paths)
        if needs_frame and translated is None:
            continue
        earlier, saved = (row.select('Shapes/Shape') for row in (old, new))
        if len(earlier) != len(saved):
            continue
        anchored = not shifted or all(_verified_length(a, b, axis, units, projected) for axis in 'XY')
        if anchored:
            keys.update(_drawing_keys(old, new, earlier, saved, versions, tags, units,
                                      allow_attached=allow_attached, projected=projected))
        # Matched catalogue rows compare at the source declaration's position.
        for path, rule in keys.items():
            local_keys[path if isinstance(path, str) else path[0]] = rule
        if same_profile or (shifted and translated is None and versions[0] == versions[1]):
            continue
        for a, b in zip(earlier, saved, strict=True):
            id_path = _xml_wire_pair(a.path+_DRAWING_ID_SUFFIX, b.path+_DRAWING_ID_SUFFIX)
            fonts.update(elixml_drawing_font_defaults(a, b, versions, omit=('Id',) if id_path in keys else ()))
            if shifted and translated is None:
                continue
            if ((_xml_key(a, 'Id') != _xml_key(b, 'Id') and id_path not in keys)
                    or any(_xml_key(a, name) != _xml_key(b, name) for name in _DRAWING_IDENTITY)
                    or (translated is None and any(_xml_key(row, reference) not in (None, -1)
                                                   for row in (a, b) for reference in ('Group', 'PadId')))):
                continue
            if translated is not None:
                if (vertices := _vertex_tables(a, b, tags)) is None:
                    continue
                if tags[0] != tags[1]:
                    frame_tables.add(vertices[0].path)
            else:
                if (table := _matched_vertices(a, b, tags, units)) is None:
                    continue
                if tags[0] != tags[1]:
                    tables[table] = _RULE
                elif units_changed:
                    tables[table] = _UNIT_RULE
            if (units_changed and _xml_same_length(a, b, 'LineWidth', units)
                    and _xml_key(a, 'LineWidth') > 0):
                strokes.add(a.path+'/LineWidth[1]/@0')

    fields = set()
    if format == 'elixml' and (not same_profile or symbol_save_frames):
        roots = before.root.child('Library'), after.root.child('Library')
        if all(root.scalar('Version') == version and root.scalar('Units') == unit
               for root, version, unit in zip(roots, versions, display, strict=True)):
            symbol_tables, fields, symbol_strokes, symbol_fonts = _symbol_drawings(
                before, after, versions, tags, units, symbol_save_frames, checked or {})
            tables.update(symbol_tables)
            strokes.update(symbol_strokes)
            fonts.update(symbol_fonts)
            tables.update((path, rule) for path, rule in (checked or {}).items() if rule == ELIXML_BINARY_VERTEX_ELEMENTS)
    tables.update((path, rule) for path, rule in (checked or {}).items() if rule == STANDALONE_BINARY_FOOTPRINT_VERTICES)

    def rule_for_path(path):
        if path in local_keys:
            return local_keys[path]
        if path in strokes:
            return _STROKE_RULE
        if path in fields or (path.endswith(('/@0', '/@content')) and path.rsplit('/', 1)[0] in fields):
            return _SYMBOL_PROFILE_RULE
        if path in fonts or (path.endswith(('/@0', '/@content')) and path.rsplit('/', 1)[0] in fonts):
            return _FONT_RULE
        if path in frame_paths:
            return _FRAME_RULE
        owner, separator, _ = path.rpartition('/Points[1]')
        if not separator:
            return None
        if owner+separator in frame_tables:
            return _FRAME_RULE
        rule = tables.get(owner+separator)
        if rule in (_UNIT_RULE, ELIXML_SYMBOL_SAVE_FRAME) and not path.endswith(('/X[1]/@0', '/Y[1]/@0')):
            return None
        return rule

    # Keep one entry per drawing. The comparison still emits every original
    # removal, addition and order difference, even on a large vertex table.
    return rule_for_path if tables or fields or strokes or frame_paths or local_keys or fonts else None
