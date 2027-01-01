"""Verify PCB board settings and empty tables introduced or omitted on save."""

import re

from diptracelib.common.measurements import LengthUnits, UNIT_NAMES

from .acceptance import (
    _PCB_ASC_CLASS_RULE_PRECISION, _PCB_BOARD, _PCB_PANEL_FIELDS, _PCB_SETTINGS, _PCB_SHEET, _PCB_TABLE_PATH, _PCB_UNASSIGNED,
    _asc_scalar, _exact_xml_length, _number_equals, _pcb_asc_printed_length, _pcb_owner_unchanged,
    _positive_length_change, _wire_grid, _xml_attribute, _xml_contents, _xml_element_scalar, _xml_key,
    _xml_measured_rounding, _xml_subtree_rules, reference_xml_retained_length, viewport_scale_grid,
)
from .pcb_placement_precision import _wire_number


PCB_APPLICATION_PREFERENCES = 'application-preferences'
PCB_ASC_BORDER_ZONES = 'sheet-border-zones'
PCB_ASC_VIEWPORT = 'viewport-position'
PCB_DIP_PANEL_SIDE_GAPS = 'panel-side-gaps'
PCB_XML_ROUTING_OPTIONS = 'routing-default-options'
PCB_XML_OUTLINE_VISIBILITY = 'xml-board-outline-visibility'
PCB_NET_CLASS_PRIORITY = 'pcb-net-class-priority-minimum'
_PCB_NET_CLASS_PRIORITY_DEFAULT = 'pcb-net-class-priority-default'
_PCB_ASC_PANEL_GAPS = 'panel-gaps'
_PCB_ASC_SCHEMNETCLASSES = 'board-schemnetclasses'
_PCB_ASC_COMPFONTMONO = 'board-compfontmono'
PCB_ASC_BOARD_OMISSION_NOTICES = (_PCB_ASC_PANEL_GAPS, _PCB_ASC_SCHEMNETCLASSES, _PCB_ASC_COMPFONTMONO)
_ASC_DISABLED_BOARD_OPTIONS = (
    ('SchemNetClasses', _PCB_ASC_SCHEMNETCLASSES, 'pcb-asc-disabled-schematic-net-classes'),
    ('CompFontMono', _PCB_ASC_COMPFONTMONO, 'pcb-asc-proportional-marking-font'),
)

_ROUTING = _PCB_SETTINGS+'/Routing[1]'
_LAYER_PANEL = _PCB_SETTINGS+'/LayerPanel[1]'
_PANEL = _PCB_BOARD+'/Panel[1]'
_BORDER = _PCB_SHEET+'/BorderZones[1]'
_CACHE_FOLDERS = _PCB_BOARD+'/CacheLib[1]/Subfolders[1]'
_TABLES = _PCB_BOARD+'/Tables[1]'
_XML_TABLE_FIELD = re.compile(rf'(?P<table>{_PCB_TABLE_PATH})(?:/Cells\[1\]/Cell\[\d+\])?/(?:[XY][12]|(?:Def)?FontMono)')
_TABLE_COORDINATES = ('X1', 'Y1', 'X2', 'Y2')
_TABLE_AXES = (('ColWidths/pt', 'Width'), ('RowHeights/pt', 'Height'))
_XML_TABLE_FONTS = ('FontName', 'VectorFont', 'FontSize', 'FontWidth', 'FontScale', 'LineSpacing')
_TABLE_IDENTITY = ('@record', 'Name', 'Layer', 'NonSignalLayer', 'Group', 'Enabled', 'Locked', 'Orientation', 'DefAlign')
_XML_TABLE_PRINT = 'pcb-xml-reference-table-position-print'
_DISABLED = ('boolean', '', False)
_LENGTH = ('number', 'shared length')
_OMITTED_PREFERENCES = {'GridSnap': ('boolean', ''), 'AssemblyWidth': _LENGTH, 'CompOutlineWidth': _LENGTH,
                        'CourtyardWidth': _LENGTH}
_PANEL_GAPS = {'LeftGap': 'PanelDX', 'RightGap': 'PanelDX', 'TopGap': 'PanelDY', 'BottomGap': 'PanelDY'}
_DIP_CURRENT_PANEL_GAP = 7.2
_DIP_DEFAULTS = {
    _PCB_BOARD+'/SchemNetClasses': _DISABLED,
    _PCB_BOARD+'/UserField1': ('text', '', ''),
    _PCB_BOARD+'/UserField2': ('text', '', ''),
}
_DIP_DISABLED_BORDER_ZONES = {
    '@record': ('record', '', 'PcbBorderZones'), 'Visible': _DISABLED, 'Border': _DISABLED,
    'HorzZones': ('integer', '', 0), 'VertZones': ('integer', '', 0), 'Standard': ('integer', '', 0),
    'FontName': ('text', '', ''), 'FontSize': ('number', 'font size', 2.),
    'HorzBorderSize': (*_LENGTH, 0.), 'VertBorderSize': (*_LENGTH, 0.), 'FontLineWidth': (*_LENGTH, .3),
}
_ROUTING_DEFAULTS = {'ViaApply': ('integer', '', 0), 'PadClearance': (*_LENGTH, 0.)}
_DISPLAY_LENGTHS = ('GridSize', 'YGridSize', 'SilkLineWidth', 'TableLineWidth', 'TitlesLineWidth', 'BoardOutlineWidth',
                    'SolderMaskSwell', 'PasteMaskShrink')
_ASC_DISPLAY_LENGTHS = (*_DISPLAY_LENGTHS, 'AssemblyWidth', 'CompOutlineWidth', 'CourtyardWidth')
_ROUTING_LENGTHS = ('FanoutLength', 'ViaHole', 'ViaSize', 'PadClearance', 'BoardClearance', 'TraceWidth', 'TraceClearance')
_XML_ROUTING_LENGTHS = ('FanoutLength', 'ViaHole', 'ViaSize', 'BoardClearance')
_SHEET_LENGTHS = {
    _PCB_SHEET: ('SheetWidth', 'SheetHeight', 'LeftMargin', 'TopMargin', 'RightMargin', 'BottomMargin'),
    _BORDER: ('HorzBorderSize', 'VertBorderSize'),
}
_DEFAULT_CLASS_DIMENSIONS = {'TraceWidth': 'Width', 'TraceClearance': 'Clearance'}
_DEFAULT_CLASS_ID = ('Name', 'HiddenID', 'Type', 'AllLayers')
_NET_CLASS_PATH = re.compile(r'/Board\[1\]/NetClasses\[1\]/NetClass\[\d+\]')
_ROUTING_PRIORITY_ID = {'Name': '', 'Type': 0, 'RoutePriority': False}
_PANEL_BOARD_LENGTHS = ('PanelDX', 'PanelDY', 'RailLeft', 'RailRight', 'RailTop', 'RailBottom')
_PANEL_TAB_LENGTHS = ('TabWidth', 'TabRadius', 'TabStep', 'HoleDiam', 'HoleStep', 'HoleInset', 'HoleKeepout',
                      'CombinedRadius')
_PANEL_AXES = {'HorzTabsX': 'Panelize_HorzTabX', 'VertTabsY': 'Panelize_VertTabY'}
_PANEL_GRID = 'pcb-positional-panel-grid'
_ASC_BOARD_SETTING_PRINT = 'pcb-asc-reference-board-setting-print'
_XML_BOARD_SETTING_PRINT = 'pcb-xml-reference-board-setting-print'
_LEGACY_REFERENCE_LAYER_PANEL = 'pcb-reference-legacy-layer-panel'
_XML_GROUP_DEFAULTS = {'Enabled': True, 'Selected': False}
_XML_GROUP_DEFAULT_RULE = 'pcb-xml-reference-group-defaults'
_XML_SETTINGS_SCOPE = '/Source/Board/Settings'
_XML_SETTINGS_LENGTHS = (
    (_PCB_SETTINGS, _XML_SETTINGS_SCOPE+'/Grid', {'GridSize': 'Size', 'YGridSize': 'YSize'}),
    (_PCB_SETTINGS, _XML_SETTINGS_SCOPE+'/LineWidth', {
        'SilkLineWidth': 'Silk', 'TableLineWidth': 'Table', 'TitlesLineWidth': 'Titles',
        'BoardOutlineWidth': 'BoardOutline', 'AssemblyWidth': 'Assembly',
        'CompOutlineWidth': 'CompOutline', 'CourtyardWidth': 'Courtyard',
    }),
    (_PCB_SETTINGS, _XML_SETTINGS_SCOPE, {field: field for field in ('SolderMaskSwell', 'PasteMaskShrink')}),
    (_ROUTING, _XML_SETTINGS_SCOPE+'/Routing', {field: field for field in _XML_ROUTING_LENGTHS}),
    ('', '/Source/Board/SheetSettings', {'Xpos': 'Xpos', 'Ypos': 'Ypos'}),
)


def pcb_net_class_priority_projection(before, after, left, right, owners, version):
    rules = {}
    if version is None or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return rules
    minimum = version >= 60
    if not minimum:
        owners = (path.removesuffix('/PriorityValue') for path in right.keys() - left.keys()
                  if path.endswith('/PriorityValue') and right[path] == ('integer', '', 0))
    for path in owners:
        field = path+'/PriorityValue'
        if (not _NET_CLASS_PATH.fullmatch(path) or right.get(field) != ('integer', '', int(minimum))
                or left.get(field) == right[field]):
            continue
        original, saved = (doc.select(path) for doc in (before, after))
        if len(original) != 1 or len(saved) != 1:
            continue
        earlier, written = original[0], saved[0]
        if earlier.get('PriorityValue', 0) >= 1 or any(
                earlier.get(key, default) != written.get(key, default) for key, default in _ROUTING_PRIORITY_ID.items()):
            continue
        if not minimum and earlier.has('PriorityValue'):
            continue
        if earlier.has('HiddenID') and earlier.get('HiddenID') != written.get('HiddenID'):
            continue
        if {(use.source.path, use.name) for use in earlier.incoming()} != {
                (use.source.path, use.name) for use in written.incoming()}:
            continue
        rules[field] = PCB_NET_CLASS_PRIORITY if minimum else _PCB_NET_CLASS_PRIORITY_DEFAULT
    return rules


def _same_owner(left, right, path):
    marker = path+'/@record'
    return left.get(marker) == right.get(marker)


def _xml_table_display_fields(old, saved, wire, units, *, font_prefix=''):
    if not all(_wire_number(old.get(field)) and _wire_number(saved.get(field)) and
               _exact_xml_length(_xml_attribute(wire, field), old[field], saved[field], units,
                                 -1 if field.startswith('Y') else 1) for field in _TABLE_COORDINATES):
        return {}
    rules = {saved.path+'/'+field: 'pcb-xml-table-position-units' for field in _TABLE_COORDINATES
             if old[field] != saved[field]}
    mono = font_prefix+'FontMono'
    raw_mono = _xml_key(wire, 'FontMono')
    if (old.get(mono) is None and saved.get(mono) is False and (raw_mono is None or raw_mono is False)
            and all(old.get(font_prefix+field) == saved.get(font_prefix+field) for field in _XML_TABLE_FONTS)):
        rules[saved.path+'/'+mono] = 'pcb-xml-table-proportional-font'
    return rules


def _xml_table_grid(table):
    widths, heights = (table.select(axis+'/Item') for axis in ('ColWidths', 'RowHeights'))
    columns = table.select('Cells/Cell')
    if (any(len(item.arguments) != 1 or item.children() for item in (*widths, *heights))
            or len(columns) != len(widths) or any(len(column.children('Cell')) != len(heights) for column in columns)):
        return None
    return (widths, heights), table.select('Cells/Cell/Cell')


def pcb_xml_table_fields(before, after, left, right, load_wire):
    """Verify table bounds and default font spacing on the same saved grid."""
    if not hasattr(before, 'select') or not hasattr(after, 'select') or not before.select(_TABLES+'/Table'):
        return {}
    candidates = {match['table'] for path in left.keys() | right.keys() if left.get(path) != right.get(path)
                  and (match := _XML_TABLE_FIELD.fullmatch(path)) is not None}
    if not candidates:
        return {}
    document = load_wire()
    unit = document.metadata.get('units')
    if unit not in UNIT_NAMES:
        return {}
    units = LengthUnits(unit)
    raw_tables = document.select('/Source/Board/Tables/Table')
    rules = {}
    for path in sorted(candidates):
        old, saved = (doc.select(path) for doc in (before, after))
        if len(old) != 1 or len(saved) != 1 or not 0 <= saved[0].ordinal < len(raw_tables):
            continue
        first, last = old[0], saved[0]
        table = raw_tables[last.ordinal]
        key = _xml_key(table, 'Id')
        if (not first['Name'] == last['Name'] == table.scalar('Name', '') or type(key) is not int or key != last.ordinal
                or not first['Enabled'] or not last['Enabled'] or any(
                    left.get(path+'/'+field) != right.get(path+'/'+field) for field in _TABLE_IDENTITY)):
            continue
        grid = _xml_table_grid(table)
        if grid is None:
            continue
        axes, wire = grid
        for (collection, field), items in zip(_TABLE_AXES, axes, strict=True):
            earlier, later = (row.select(collection) for row in (first, last))
            if not len(items) == len(earlier) == len(later) or not all(
                    _exact_xml_length(item, a[field], b[field], units)
                    for item, a, b in zip(items, earlier, later, strict=True)):
                break
        else:
            previous, reopened = (row.select('Cells/Cell') for row in (first, last))
            if not len(wire) == len(previous) == len(reopened):
                continue
            rules.update(_xml_table_display_fields(first, last, table, units, font_prefix='Def'))
            for a, b, row in zip(previous, reopened, wire, strict=True):
                if a.get('Text', '') == b.get('Text', '') and a.get('Align', 0) == b.get('Align', 0):
                    rules.update(_xml_table_display_fields(a, b, row, units))
    return rules


def reference_pcb_xml_table_print(before, after, left, right, input_delta):
    """Follow the older print of table and cell bounds back to their binary design."""
    display = before.metadata.get('units')
    if (display not in UNIT_NAMES or any((tree.metadata.get('source_version'), tree.metadata.get('units'))
            != ('4.3.0.5', display) for tree in (before, after))):
        return {}, {}
    units = LengthUnits(display)
    places = 6 if display == 'inch' else 4
    old_tables, new_tables = (tree.select('/Source/Board/Tables/Table') for tree in (before, after))
    if len(old_tables) != len(new_tables):
        return {}, {}
    model, syntax = {}, {}

    def verify_bounds(old, new, owner):
        for field in _TABLE_COORDINATES:
            sign = -1 if field.startswith('Y') else 1
            match = reference_xml_retained_length(old, new, field, sign, owner, units, places, left, right, input_delta)
            if match is not None:
                path, raw, changed = match
                if changed:
                    model[path] = _XML_TABLE_PRINT
                syntax[raw] = _XML_TABLE_PRINT

    for old, new in zip(old_tables, new_tables, strict=True):
        owner = new.path.removeprefix('/Source[1]')
        if (old.path != new.path or _xml_key(old, 'Id') != _xml_key(new, 'Id')
                or old.scalar('Name', '') != new.scalar('Name', '')
                or not _pcb_owner_unchanged(left, right, input_delta, owner, _TABLE_IDENTITY)):
            continue
        earlier, saved = map(_xml_table_grid, (old, new))
        if earlier is None or saved is None or any(len(a) != len(b) or any(
                x.values != y.values and not _xml_measured_rounding(x, y, places, include_zero=True)
                for x, y in zip(a, b, strict=True)) for a, b in zip(earlier[0], saved[0], strict=True)):
            continue
        verify_bounds(old, new, owner)
        for position, (a, b) in enumerate(zip(earlier[1], saved[1], strict=True), 1):
            cell = f'{owner}/Cells[1]/Cell[{position}]'
            if _pcb_owner_unchanged(left, right, input_delta, cell, ('@record', 'Text', 'Align')):
                verify_bounds(a, b, cell)
    return model, syntax


def _saved_length_on_grid(original, saved):
    return (_wire_number(original) and _wire_number(saved)
            and (original > 0) == (saved > 0) and (original < 0) == (saved < 0)
            and _wire_grid(original) == saved)


def pcb_dip_table_coordinate_grid(before, after, left, right):
    """Verify DIP table bounds and cell boxes on their exact positional grid."""
    collection = _TABLES+'/Table'
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    old_tables, saved_tables = (doc.select(collection) for doc in (before, after))
    if len(old_tables) != len(saved_tables):
        return {}
    rules = {}

    def unchanged(owner, fields):
        return all(left.get(owner+'/'+field) == right.get(owner+'/'+field) for field in fields)

    def verified_coordinates(old, saved):
        original, output = ({field: row.get(field) for field in _TABLE_COORDINATES} for row in (old, saved))
        if not all(_saved_length_on_grid(original[field], output[field]) for field in _TABLE_COORDINATES):
            return None
        for a, b in (('X1', 'X2'), ('Y1', 'Y2')):
            if ((original[a] < original[b], original[a] > original[b])
                    != (output[a] < output[b], output[a] > output[b])):
                return None
        return {saved.path+'/'+field: 'pcb-dip-table-coordinate-grid' for field in _TABLE_COORDINATES
                if original[field] != output[field]}

    for old, saved in zip(old_tables, saved_tables, strict=True):
        if not unchanged(saved.path, _TABLE_IDENTITY):
            continue
        bounds = verified_coordinates(old, saved)
        if bounds is None:
            continue
        shape = []
        for axis, field in _TABLE_AXES:
            previous, reopened = (table.select(axis) for table in (old, saved))
            if len(previous) != len(reopened) or any(
                    not _saved_length_on_grid(a.get(field), b.get(field))
                    for a, b in zip(previous, reopened, strict=True)):
                break
            shape.append(len(reopened))
        else:
            previous, reopened = (table.select('Cells/Cell') for table in (old, saved))
            if len(previous) != len(reopened) or len(reopened) != shape[0] * shape[1]:
                continue
            rules.update(bounds)
            for a, b in zip(previous, reopened, strict=True):
                if unchanged(b.path, ('@record', 'Column', 'Row', 'Text', 'Align')):
                    rules.update(verified_coordinates(a, b) or {})
    return rules


def _asc_written_length(node, expected):
    return (node is not None and not node.children() and len(node.arguments) == 1
            and node.arguments[0].kind == 'number' and not node.arguments[0].unit
            and _number_equals(node.values[0], expected))


def pcb_xml_omitted_routing_preferences(left, right, notices, *, load_wire):
    """Verify the two preferences that DIPXML leaves unavailable on import."""
    if not _same_owner(left, right, _ROUTING):
        return {}
    rules = {}
    warned = _ROUTING in notices.get(PCB_XML_ROUTING_OPTIONS, ())
    for field, default in _ROUTING_DEFAULTS.items():
        path = _ROUTING+'/'+field
        original = left.get(path, ())
        if original[:2] != default[:2] or path in right:
            continue
        if original == default:
            rules[field] = 'pcb-xml-neutral-routing-defaults'
        elif warned:
            rules[field] = PCB_XML_ROUTING_OPTIONS
    if not rules:
        return {}
    written = load_wire().select('/Source/Board/Settings/Routing')
    if len(written) != 1:
        return {}
    return {_ROUTING+'/'+field: rule for field, rule in rules.items() if written[0].child(field) is None}


def reference_pcb_asc_board_setting_print(before, after, left, right, input_delta, *, actual, verified):
    """Verify the legacy print of grid and routing lengths against the native source."""
    settings = tuple(tree.select('/Board/Settings') for tree in (before, after))
    if any(len(side) != 1 for side in settings):
        return {}, {}
    old, saved = (side[0] for side in settings)
    modeled, serialized = {}, {}

    def verify(owner, field):
        path = owner+'/'+field
        first, last = (_asc_scalar(row, field) for row in (old, saved))
        if (first is not None and last is not None and first.path == last.path
                and _pcb_asc_printed_length(path, first.arguments[0], last.arguments[0], left, right, input_delta,
                                           positive=True, generated_grid=True)):
            modeled[path] = serialized[last.path+'/@0'] = _ASC_BOARD_SETTING_PRINT

    if _pcb_owner_unchanged(left, right, input_delta, _PCB_SETTINGS, ('@record', 'GridEnabled', 'YGridIdentical')):
        for field in ('GridSize', 'YGridSize'):
            verify(_PCB_SETTINGS, field)
    if _pcb_owner_unchanged(left, right, input_delta, _ROUTING, ('@record', 'ViaApply', 'ViaHole')):
        verify(_ROUTING, 'ViaSize')
    if (hasattr(actual, 'one') and _pcb_owner_unchanged(left, right, input_delta, _ROUTING, ('@record',))
            and _pcb_owner_unchanged(left, right, input_delta, _PCB_BOARD, ('DefaultClass',))):
        default = actual.one('/Board').target('DefaultClass')
        if default is not None and default.get('AllLayers'):
            rows = default.select('LayProperties/LayProperty')
            if len(rows) == 1:
                for field, member in _DEFAULT_CLASS_DIMENSIONS.items():
                    if verified.get(rows[0].path+'/'+member) == _PCB_ASC_CLASS_RULE_PRECISION:
                        verify(_ROUTING, field)
    return modeled, serialized


def reference_pcb_legacy_layer_panel(before, after, left, right, input_delta, *, format, source_version):
    """Verify visibility fields supplied by the editor's session for an older DIP."""
    if source_version >= 47:
        return {}, {}
    prefix = _LAYER_PANEL+'/'
    if any(path.startswith(prefix) for facts in (right, *input_delta) for path in facts):
        return {}, {}
    asc = format == 'asc'
    fields = _PCB_PANEL_FIELDS if asc else tuple(name for name in _PCB_PANEL_FIELDS if name != 'Board')
    if {path for path in left if path.startswith(prefix)} != {prefix+name for name in (*fields, '@record')}:
        return {}, {}
    values = {name: left[prefix+name] for name in fields}
    if left[prefix+'@record'] != ('record', '', 'PcbLayerPanel') or any(
            value[:2] != ('boolean', '') or type(value[2]) is not bool for value in values.values()):
        return {}, {}

    if asc:
        old, new = (tree.select('/Board') for tree in (before, after))
        if len(old) != 1 or len(new) != 1 or values['Board'][2] is not True:
            return {}, {}
        rows = []
        for name, value in values.items():
            key = 'LayerPanel_'+name
            node = _asc_scalar(old[0], key)
            if (node is None or new[0].children(key) or node.arguments[0].unit
                    or node.values != ('Y' if value[2] else 'N',)):
                return {}, {}
            rows.append(node)
    else:
        path = '/Source/Board/Settings/LayerPanel'
        old = before.select(path)
        if len(old) != 1 or after.select(path):
            return {}, {}
        panel = old[0]
        if panel.arguments or len(panel.items) != len(values) or any(
                _xml_key(panel, name) is not value[2] for name, value in values.items()):
            return {}, {}
        rows = old

    rule = _LEGACY_REFERENCE_LAYER_PANEL
    modeled = dict.fromkeys((prefix+name for name in (*fields, '@record')), rule)
    serialized = {field: kind for row in rows for field, kind in _xml_subtree_rules(row, rule).items()}
    return modeled, serialized


def reference_pcb_xml_board_setting_print(before, after, left, right, input_delta):
    """Verify legacy display-unit print for the same stored board setting."""
    display = before.metadata.get('units')
    if (display not in UNIT_NAMES or any((tree.metadata.get('source_version'), tree.metadata.get('units'))
            != ('4.3.0.5', display) for tree in (before, after))):
        return {}, {}
    units = LengthUnits(display)
    places = 6 if display == 'inch' else 4
    model, syntax = {}, {}
    for owner, scope, fields in _XML_SETTINGS_LENGTHS:
        identity = ('@record', 'Scale') if not owner else ('@record',)
        if not _pcb_owner_unchanged(left, right, input_delta, owner, identity):
            continue
        candidates = {}
        for field, tag in fields.items():
            path = owner+'/'+field
            a, b = left.get(path, ()), right.get(path, ())
            if a[:2] == b[:2] == _LENGTH and a != b and a[2]*b[2] > 0:
                candidates[field] = tag
        if not candidates:
            continue
        earlier, saved = (tree.select(scope) for tree in (before, after))
        if len(earlier) != 1 or len(saved) != 1:
            continue
        for field, tag in candidates.items():
            sign = -1 if field == 'Ypos' else 1
            match = reference_xml_retained_length(earlier[0], saved[0], tag, sign, owner, units, places, left, right,
                                                 input_delta, model_field=field, read_field=_xml_element_scalar)
            if match is not None:
                path, raw, _ = match
                model[path] = syntax[raw] = _XML_BOARD_SETTING_PRINT
    return model, syntax


def pcb_xml_reference_group_state(original, reference, generated):
    """Keep groups with the same ordered membership and editor flags."""
    if not hasattr(original, 'select'):
        return {}
    groups = tuple(document.select('/Board/Groups/Group') for document in (original, reference, generated))
    if not len(groups[0]) == len(groups[1]) == len(groups[2]):
        return {}
    proved = {}
    for index, rows in enumerate(zip(*groups, strict=True)):
        flags = [tuple(row.get(field) for field in _XML_GROUP_DEFAULTS) for row in rows]
        if not flags[0] == flags[1] == flags[2]:
            continue
        memberships = [{(link.source.path, link.name) for link in row.incoming()} for row in rows]
        if memberships[0] == memberships[1] == memberships[2]:
            proved[index] = dict(zip(_XML_GROUP_DEFAULTS, flags[0], strict=True))
    return proved


def reference_pcb_xml_group_flag_defaults(before, after, _left, _right, _input_delta, *, groups):
    """Verify legacy omitted group flags against the reopened defaults."""
    if not groups:
        return {}, {}
    earlier, saved = (tree.select('/Source/Board/Groups/Group') for tree in (before, after))
    keys = tuple(tuple(_xml_key(row, 'Id') for row in side) for side in (earlier, saved))
    if keys[0] != keys[1] or keys[0] != tuple(range(len(earlier))):
        return {}, {}
    rules = {}
    for index, (first, last) in enumerate(zip(earlier, saved, strict=True)):
        if index not in groups:
            continue
        attributes = {_xml_attribute(last, field): field for field, value in _XML_GROUP_DEFAULTS.items()
                      if first.child(field) is None and _xml_key(last, field) is groups[index][field] is value}
        if attributes and _xml_contents(first) == _xml_contents(last, omit=attributes.values()):
            for attribute in attributes:
                rules.update(dict.fromkeys((attribute.path, attribute.path+'/@0', attribute.path+'/@content'),
                                           _XML_GROUP_DEFAULT_RULE))
    return {}, rules


def _default_class_top_rows(before, after, tree):
    boards = tuple(document.one(_PCB_BOARD) for document in (before, after))
    classes = tuple(board.target('DefaultClass') for board in boards)
    wire = tree.select('/Source/Board/NetClasses/NetClass[1]')
    if None in classes or len(wire) != 1:
        return None
    old, saved = classes
    raw, = wire
    identity = tuple(saved.get(field) for field in _DEFAULT_CLASS_ID)
    declared_kind = _xml_key(raw, 'Type')
    expected_kind = {0: 'Normal', 1: 'Differential Pair'}.get(saved['Type'])
    if (tuple(old.get(field) for field in _DEFAULT_CLASS_ID) != identity
            or any(sum(tuple(row.get(field) for field in _DEFAULT_CLASS_ID) == identity
                       for row in board.select('NetClasses/NetClass')) != 1 for board in boards)
            or _xml_key(raw, 'Id') != 0 or saved.ordinal != 0
            or _xml_key(raw, 'UpdateId') != saved['HiddenID']
            or (raw.scalar('Name', '') or '') != saved['Name']
            or expected_kind is None or declared_kind != expected_kind
            or _xml_key(raw, 'AllLayers') is not saved['AllLayers']):
        return None
    properties = tuple(row.select('LayProperties/LayProperty') for row in (old, saved, raw))
    if saved['AllLayers']:
        return tuple(rows[0] for rows in properties) if all(len(rows) == 1 for rows in properties) else None
    tops = tuple(board.select('Layers/Layer[1]') for board in boards)
    if any(len(rows) != 1 for rows in tops) or tops[0][0]['Name'] != tops[1][0]['Name']:
        return None
    selected = [tuple(row for row in rows if row.target('Layer') == top[0])
                for rows, top in zip(properties[:2], tops, strict=True)]
    selected.append(tuple(row for row in properties[2] if row.scalar('LayerName') == tops[1][0]['Name']))
    return tuple(rows[0] for rows in selected) if all(len(rows) == 1 for rows in selected) else None


def pcb_xml_routing_setting_units(before, after, left, right, *, load_wire):
    """Verify direct dimensions and the effective dimensions of the selected default class."""
    if not _same_owner(left, right, _ROUTING):
        return {}
    candidates = {}
    for field in (*_XML_ROUTING_LENGTHS, *_DEFAULT_CLASS_DIMENSIONS):
        key = _ROUTING+'/'+field
        first, last = left.get(key), right.get(key)
        if _positive_length_change(first, last):
            candidates[field] = first[2], last[2]
    if not candidates or not hasattr(after, 'select'):
        return {}
    tree = load_wire()
    display = tree.metadata.get('units')
    routing = tree.select('/Source/Board/Settings/Routing')
    if display not in UNIT_NAMES or after.root.get('Units') != display or len(routing) != 1:
        return {}
    written, = routing
    units = LengthUnits(display)
    rules = {}
    for field, (first, last) in candidates.items():
        if field in _XML_ROUTING_LENGTHS and _exact_xml_length(_xml_element_scalar(written, field), first, last, units):
            rules[_ROUTING+'/'+field] = 'pcb-xml-routing-setting-units'
    if candidates.keys() & _DEFAULT_CLASS_DIMENSIONS.keys():
        properties = _default_class_top_rows(before, after, tree)
        if properties is not None:
            original, reopened, raw = properties
            for field, member in _DEFAULT_CLASS_DIMENSIONS.items():
                if field not in candidates:
                    continue
                first, last = candidates[field]
                if (original.get(member) == first and reopened.get(member) == last
                        and _exact_xml_length(_xml_attribute(raw, member), first, last, units)
                        and _exact_xml_length(_xml_element_scalar(written, field), first, last, units)):
                    rules[_ROUTING+'/'+field] = 'pcb-xml-default-class-routing-units'
    return rules


def pcb_xml_board_selector_defaults(left, right, *, load_wire):
    """Verify neutral outline shielding and disabled synchronization slots."""
    shield = _PCB_BOARD+'/ShieldGroup'
    sync = _PCB_BOARD+'/SchemNetClasses'
    if not _same_owner(left, right, _PCB_BOARD):
        return {}
    shield_added = shield not in left and right.get(shield) == _PCB_UNASSIGNED
    sync_removed = left.get(sync) == _DISABLED and sync not in right
    if not shield_added and not sync_removed:
        return {}
    tree = load_wire()
    rules = {}
    if shield_added:
        outlines = tree.select('/Source/Board/BoardOutline')
        if len(outlines) == 1 and outlines[0].child('ShieldGroup') is None:
            rules[shield] = 'pcb-xml-outline-unassigned-shielding'
    if sync_removed and tree.metadata.get('source_version') in ('4.3.0.5', '4.9.5.0', '5.2.0.1'):
        settings = tree.select('/Source/Board/Settings')
        if len(settings) == 1 and settings[0].child('SchemNetClasses') is None:
            rules[sync] = 'pcb-xml-disabled-schematic-net-classes'
    return rules


def pcb_xml_omitted_outline_visibility(left, right, notices, *, load_wire):
    """Account for the reported layout display toggle omitted by DIPXML."""
    path = _LAYER_PANEL+'/Board'
    if (left.get(path, ())[:2] != _DISABLED[:2] or path in right or not _same_owner(left, right, _LAYER_PANEL)
            or _LAYER_PANEL not in notices.get(PCB_XML_OUTLINE_VISIBILITY, ())):
        return {}
    written = load_wire().select('/Source/Board/Settings/LayerPanel')
    if len(written) == 1 and written[0].child('Board') is None:
        return {path: PCB_XML_OUTLINE_VISIBILITY}
    return {}


def pcb_xml_sheet_length_units(after, left, right, *, load_wire):
    """Verify dimensions of the same sheet or border in the written units."""
    candidates = {}
    for owner, fields in _SHEET_LENGTHS.items():
        if not _same_owner(left, right, owner):
            continue
        for field in fields:
            path = owner+'/'+field
            old, new = left.get(path), right.get(path)
            if _positive_length_change(old, new):
                candidates.setdefault(owner, {})[field] = old[2], new[2]
    if not candidates or not hasattr(after, 'select'):
        return {}
    tree = load_wire()
    display = tree.metadata.get('units')
    if display not in UNIT_NAMES or after.root.get('Units') != display:
        return {}
    units = LengthUnits(display)
    rules = {}
    for owner, fields in candidates.items():
        rows = tree.select('/Source'+owner)
        if len(rows) == 1:
            rules.update((owner+'/'+field, 'pcb-xml-sheet-length-units')
                         for field, (old, new) in fields.items()
                         if _exact_xml_length(_xml_element_scalar(rows[0], field), old, new, units))
    return rules


def pcb_xml_empty_board_members(before, after, left, right, *, load_wire):
    """Verify omitted empty user fields and empty board or cache collections."""
    cache = _PCB_BOARD+'/CacheLib[1]'
    folders_marker = _CACHE_FOLDERS+'/@record'
    fields = {name for name in ('UserField1', 'UserField2')
              if left.get(_PCB_BOARD+'/'+name) == ('text', '', '') and _PCB_BOARD+'/'+name not in right}
    empty_folders = (left.get(folders_marker) == ('record', '', 'Subfolders') and folders_marker not in right
                     and _same_owner(left, right, cache))
    cache_markers = {cache+'/@record': ('record', '', 'CacheLibrary'),
                     cache+'/Slots[1]/@record': ('record', '', 'Slots')}
    empty_cache = all(path not in left and right.get(path) == fact for path, fact in cache_markers.items())
    tables_marker = _TABLES+'/@record'
    empty_tables = tables_marker not in left and right.get(tables_marker) == ('record', '', 'PcbTables')
    if not (fields or empty_folders or empty_cache or empty_tables):
        return {}
    tree = load_wire()
    rules = {}
    boards = tree.select('/Source/Board') if fields or empty_tables else ()
    if len(boards) == 1 and _same_owner(left, right, _PCB_BOARD):
        rules.update((_PCB_BOARD+'/'+name, 'empty-document-fields')
                     for name in fields if not boards[0].children(name))
        if empty_tables:
            written = boards[0].children('Tables')
            original, reopened = (doc.select(_TABLES) for doc in (before, after))
            if (not original and len(reopened) == 1 and not reopened[0].child_count()
                    and (not written or (len(written) == 1 and not written[0].items))):
                rules[tables_marker] = 'pcb-xml-empty-board-tables'
    if empty_folders or empty_cache:
        libraries = tree.select('/Source/Library')
        if len(libraries) != 1:
            return rules
        library, = libraries
        if empty_folders and not library.children('SubFolders'):
            old, new = (doc.select(_CACHE_FOLDERS) for doc in (before, after))
            if len(old) == 1 and not new and not old[0].child_count() and not old[0].incoming():
                rules[folders_marker] = 'pcb-xml-empty-cache-folders'
        if empty_cache and not any(row.children() or row.arguments for row in library.children('Components')):
            directory = after.one(cache)
            tables = [row for name in ('Slots', 'Categories', 'PatternCategories') for row in directory.children(name)]
            if (directory.child_count() == len(tables) and directory.child_count('Slots') == 1
                    and not directory.incoming() and all(not row.child_count() and not row.incoming() for row in tables)):
                rules.update(dict.fromkeys(cache_markers, 'pcb-xml-empty-cache-directory'))
    return rules


def pcb_xml_panel_gap_defaults(before, after, left, right, *, load_wire):
    """Verify that an omitted gap is the same as the surviving copy spacing."""
    candidates = {name for name in _PANEL_GAPS
                  if left.get(_PANEL+'/'+name, ())[:2] == _LENGTH and _PANEL+'/'+name not in right}
    if not candidates or not _same_owner(left, right, _PANEL):
        return {}
    tree = load_wire()
    display = tree.metadata.get('units')
    panels = tree.select('/Source/Board/Panel')
    if tree.metadata.get('source_version') != '4.3.0.5' or display not in UNIT_NAMES or len(panels) != 1:
        return {}
    units = LengthUnits(display)
    written, = panels
    old, new = (doc.one(_PCB_BOARD) for doc in (before, after))
    old_layout, new_layout = (board.one('Panel') for board in (old, new))
    if (any(old.get(field) != new.get(field) or _xml_key(written, tag) != new.get(field)
            for field, tag in (('PanelX', 'Columns'), ('PanelY', 'Rows'), ('RailShow', 'RailShow')))
            or any(old_layout.get(field) != new_layout.get(field) for field in ('Type', 'PanelizeSingle'))):
        return {}
    spacings = {'PanelDX': 'ColumnSpacing', 'PanelDY': 'RowSpacing'}
    rules = {}
    for name in candidates:
        spacing = _PANEL_GAPS[name]
        a, b = old.get(spacing, 0.), new.get(spacing, 0.)
        path = _PANEL+'/'+name
        if (not written.children(name) and left[path] == (*_LENGTH, a)
                and _exact_xml_length(_xml_attribute(written, spacings[spacing]), a, b, units)):
            rules[path] = 'pcb-xml-inherited-panel-gap'
    return rules


def pcb_xml_viewport_units(left, right, *, load_wire):
    """Verify the written viewport coordinates on the destination's display scale."""
    fields = {axis for axis in 'XY' if (path := '/'+axis+'pos') in left and path in right
              and left[path] != right[path] and left[path][:2] == right[path][:2] == _LENGTH}
    if not fields or left.get('/Scale') != right.get('/Scale'):
        return {}
    tree = load_wire()
    display = tree.metadata.get('units')
    sheets = tree.select('/Source/Board/SheetSettings')
    if display not in UNIT_NAMES or len(sheets) != 1:
        return {}
    units = LengthUnits(display)
    rules = {}
    for axis, sign in (('X', 1), ('Y', -1)):
        if axis not in fields:
            continue
        name = axis+'pos'
        path = '/'+name
        if _exact_xml_length(_xml_element_scalar(sheets[0], name), left[path][2], right[path][2], units, sign):
            rules[path] = 'pcb-xml-viewport-position-units'
    return rules


def pcb_dip_routing_defaults(left, right):
    """Verify fixed zero slots in the saved DIP routing settings."""
    if not _same_owner(left, right, _ROUTING):
        return {}
    return {_ROUTING+'/'+field: 'pcb-dip-empty-board-setting' for field, default in _ROUTING_DEFAULTS.items()
            if _ROUTING+'/'+field not in left and right.get(_ROUTING+'/'+field) == default}


def pcb_default_marking_axes(left, right):
    """Verify the explicit board-aligned default on conversion from PCB ASC."""
    path = _PCB_BOARD+'/CompRotate'
    if _same_owner(left, right, _PCB_BOARD) and path not in left and right.get(path) == _DISABLED:
        return {path: 'pcb-board-marking-axes-default'}
    return {}


def pcb_dip_application_preference_omissions(left, right, notices):
    if _PCB_SETTINGS not in notices.get(PCB_APPLICATION_PREFERENCES, ()) or not _same_owner(left, right, _PCB_SETTINGS):
        return {}
    return {path: left[path] for field, kind in _OMITTED_PREFERENCES.items()
            if (path := _PCB_SETTINGS+'/'+field) not in right and left.get(path, ())[:2] == kind}


def pcb_dip_board_defaults(before, after, left, right, notices, *, version):
    """Verify fixed empty DIP fields and absent gaps derived from board spacing."""
    rules = {path: 'pcb-dip-empty-board-setting' for path, fact in _DIP_DEFAULTS.items()
             if path not in left and right.get(path) == fact and _same_owner(left, right, path.rsplit('/', 1)[0])}
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return rules
    if (_same_owner(left, right, _PCB_SHEET) and not before.select(_BORDER)
            and not any(path.startswith(_BORDER+'/') for path in left)):
        written = {path.removeprefix(_BORDER+'/'): fact for path, fact in right.items() if path.startswith(_BORDER+'/')}
        if written == _DIP_DISABLED_BORDER_ZONES:
            rules.update((_BORDER+'/'+field, 'pcb-dip-disabled-border-zones') for field in written)
    old_panel, new_panel = (doc.select(_PANEL) for doc in (before, after))
    if len(old_panel) == len(new_panel) == 1 and _same_owner(left, right, _PANEL):
        source, saved = (doc.one(_PCB_BOARD) for doc in (before, after))
        use_copy_spacing = version < 62
        legacy_gap_projection = (version < 55 and _PANEL in notices.get(PCB_DIP_PANEL_SIDE_GAPS, ())
                                 and _same_saved_panel(left, right))
        for field, spacing in _PANEL_GAPS.items():
            path = _PANEL+'/'+field
            expected = source.get(spacing, 0.) if use_copy_spacing else _DIP_CURRENT_PANEL_GAP
            if (not _wire_number(expected) or right.get(path) != (*_LENGTH, _wire_grid(expected))
                    or (use_copy_spacing and right[path][2] != saved.get(spacing, 0.)) or not new_panel[0].has(field)):
                continue
            if path not in left and not old_panel[0].has(field):
                rules[path] = 'pcb-dip-panel-gap-default'
            elif (legacy_gap_projection and left.get(path, ())[:2] == _LENGTH and left[path] != right[path]
                    and old_panel[0].get(field) == left[path][2] and left[path][2] != expected):
                rules[path] = PCB_DIP_PANEL_SIDE_GAPS
    rules.update(dict.fromkeys(pcb_dip_application_preference_omissions(left, right, notices), PCB_APPLICATION_PREFERENCES))
    return rules


def pcb_dip_grid_ratio(left, right):
    """Verify the display grid's stored numerator and integer divisor."""
    path = _PCB_SETTINGS+'/GridSize'
    a, b = left.get(path), right.get(path)
    if (not a or not b or a == b or a[:2] != _LENGTH or b[:2] != _LENGTH
            or not _wire_number(a[2]) or not _wire_number(b[2]) or a[2] <= 0 or b[2] <= 0
            or not _same_owner(left, right, _PCB_SETTINGS)):
        return {}

    def reopen(size):
        divisor = min(100_000, max(1, round(1000. / size))) if size >= .000001 else 100_000
        numerator = size * divisor
        return _wire_grid(numerator) / divisor if _wire_number(numerator) else None

    if reopen(a[2]) == b[2] == reopen(b[2]):
        return {path: 'pcb-dip-grid-ratio'}
    return {}


def pcb_dip_through_via_style_grid(before, after, left, right):
    """Verify the saved copper and drill diameters of the same through style."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    scope = '/Board/ViaStyles/ViaStyle'
    source, saved = (doc.select(scope) for doc in (before, after))
    if len(source) != len(saved):
        return {}
    rules = {}
    for first, last in zip(source, saved, strict=True):
        fields = ('Size', 'HoleSize')
        changed = [last.path+'/'+field for field in fields if left.get(first.path+'/'+field) != right.get(last.path+'/'+field)]
        if (not changed or first['Name'] != last['Name']
                or not all(row['Through'] and 0 < row['HoleSize'] < row['Size'] for row in (first, last))
                or any(not _saved_length_on_grid(first[field], last[field]) for field in fields)):
            continue
        if {(use.source.path, use.name) for use in first.incoming()} != {(use.source.path, use.name) for use in last.incoming()}:
            continue
        rules.update(dict.fromkeys(changed, 'pcb-dip-through-via-style-grid'))
    return rules


def pcb_positional_board_lengths(left, right, *, load_asc=None):
    """Check board, display, routing and sheet lengths against the saved grid."""
    display = _ASC_DISPLAY_LENGTHS if load_asc is not None else _DISPLAY_LENGTHS
    settings = ((_PCB_SETTINGS, display), (_ROUTING, _ROUTING_LENGTHS))
    if load_asc is None:
        settings += ((_PCB_BOARD, ('OriginX', 'OriginY')), *_SHEET_LENGTHS.items())
    rules = {}
    for owner, fields in settings:
        if not _same_owner(left, right, owner):
            continue
        for field in fields:
            path = owner+'/'+field
            a, b = left.get(path), right.get(path)
            if (a is None or b is None or a == b or a[:2] != _LENGTH or b[:2] != _LENGTH
                    or not _saved_length_on_grid(a[2], b[2])):
                continue
            if load_asc is not None:
                declarations = load_asc().select('/Board/Settings')
                node = _asc_scalar(declarations[0], field) if len(declarations) == 1 else None
                if not _asc_written_length(node, b[2]):
                    continue
            rules[path] = 'pcb-positional-board-setting-grid'
    return rules


def _same_saved_panel(left, right):
    single = _PANEL+'/PanelizeSingle'
    identity = [(_PCB_BOARD, field) for field in ('PanelX', 'PanelY', 'RailShow')]
    identity += [(_PANEL, field) for field in ('Type', 'KeepMaterial', 'TabsDone', 'BorderTabs')]
    return (_same_owner(left, right, _PCB_BOARD) and _same_owner(left, right, _PANEL)
            and left.get(single, _DISABLED) == right.get(single, _DISABLED)
            and all(left.get(owner+'/'+field) == right.get(owner+'/'+field) for owner, field in identity))


def pcb_positional_panel_grid(before, after, left, right, *, version, load_asc=None):
    """Verify panel settings and ordered tab positions on the positional storage grid."""
    if not _same_saved_panel(left, right):
        return {}

    panel_fields = _PANEL_TAB_LENGTHS
    if load_asc is None and version >= 55:
        panel_fields += tuple(_PANEL_GAPS)
    dimensions = [(f'{_PCB_BOARD}/{field}', field) for field in _PANEL_BOARD_LENGTHS]
    dimensions += [(f'{_PANEL}/{field}', f'Panelize_{field}') for field in panel_fields]
    candidates = {}
    for path, name in dimensions:
        a, b = left.get(path, ()), right.get(path, ())
        if a != b and a[:2] == b[:2] == _LENGTH and _saved_length_on_grid(a[2], b[2]):
            candidates[path] = name, b[2]
    axes = []
    if hasattr(before, 'select') and hasattr(after, 'select'):
        for axis, spelling in _PANEL_AXES.items():
            query = f'{_PANEL}/{axis}[1]/Item'
            original = before.select(query)
            paths = [item.path+'/Position' for item in original]
            changes = [path for path in paths if path in left and path in right and left[path] != right[path]]
            if changes:
                axes.append((spelling, query, original, changes))
    if not candidates and not axes:
        return {}

    written = None
    if load_asc is not None:
        boards = load_asc().select('/Board')
        if len(boards) != 1:
            return {}
        written = boards[0]
    rules = {path: _PANEL_GRID for path, (name, value) in candidates.items()
             if written is None or _asc_written_length(_asc_scalar(written, name), value)}
    for spelling, query, original, paths in axes:
        saved = after.select(query)
        if len(original) != len(saved):
            continue
        a = [item.get('Position') for item in original]
        b = [item.get('Position') for item in saved]
        if not all(_saved_length_on_grid(x, y) for x, y in zip(a, b)) or len(set(a)) != len(set(b)):
            continue
        if written is not None:
            tables = written.children(spelling)
            if len(tables) != 1 or tables[0].arguments:
                continue
            raw_tabs = tables[0].children()
            if len(raw_tabs) != len(b) or not all(node.kind == 'pt' and _asc_written_length(node, value)
                                                   for node, value in zip(raw_tabs, b)):
                continue
        rules.update((path, _PANEL_GRID) for path in paths)
    return rules


def pcb_positional_viewport(left, right, *, load_asc=None, owners=()):
    """Verify viewport fields on the destination's saved numerical grid."""
    destination = 'asc' if load_asc is not None else 'dip'
    rules = viewport_scale_grid(left, right, family='pcb', destination=destination, load_asc=load_asc)
    if load_asc is not None and '/' not in owners:
        return rules
    for field in ('Xpos', 'Ypos'):
        path = '/'+field
        original, saved = left.get(path, ()), right.get(path, ())
        if (original[:2] != _LENGTH or saved[:2] != _LENGTH or original == saved
                or not _wire_number(original[2])):
            continue
        if load_asc is None:
            if _wire_grid(original[2]) == saved[2]:
                rules[path] = 'pcb-dip-viewport-grid'
            continue
        if round(original[2]) != saved[2]:
            continue
        declarations = load_asc().select(path)
        if (len(declarations) == 1 and len(declarations[0].arguments) == 1
                and type(declarations[0].values[0]) is int and not declarations[0].arguments[0].unit
                and declarations[0].values[0] == saved[2]):
            rules[path] = PCB_ASC_VIEWPORT
    return rules


def pcb_positional_empty_board_tables(before, after, left, right, *, load_asc=None):
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    rules = {}
    folders_marker = _CACHE_FOLDERS+'/@record'
    if (folders_marker not in left and right.get(folders_marker) == ('record', '', 'Subfolders')
            and _same_owner(left, right, _PCB_BOARD+'/CacheLib[1]')):
        original, saved = (doc.select(_CACHE_FOLDERS) for doc in (before, after))
        wire = load_asc().select('/Board/CacheLib/cl_Subfolders') if load_asc is not None else None
        if (not original and len(saved) == 1 and not saved[0].child_count()
                and (wire is None or (len(wire) == 1 and wire[0].values == (0,) and not wire[0].children()))):
            rules[folders_marker] = 'pcb-positional-empty-board-table'
    tables_marker = _TABLES+'/@record'
    if _same_owner(left, right, _PCB_BOARD):
        present, absent = (left, right) if load_asc is not None else (right, left)
        if present.get(tables_marker) == ('record', '', 'PcbTables') and tables_marker not in absent:
            original, reopened = (doc.select(_TABLES) for doc in (before, after))
            tables, omitted = (original, reopened) if load_asc is not None else (reopened, original)
            wire = load_asc().select('/Board/Tables') if load_asc is not None else ()
            if (len(tables) == 1 and not omitted and not tables[0].child_count()
                    and (not wire or (len(wire) == 1 and not wire[0].items))):
                rules[tables_marker] = 'pcb-positional-empty-board-table'
    return rules


def pcb_asc_board_setting_omissions(before, after, left, right, notices, *, load_asc):
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    rules = {}
    if (_BORDER in notices.get(PCB_ASC_BORDER_ZONES, ()) and _same_owner(left, right, _PCB_SHEET)
            and left.get(_BORDER+'/@record') == ('record', '', 'PcbBorderZones')
            and not any(path.startswith(_BORDER+'/') for path in right)):
        old, new = (doc.select(_BORDER) for doc in (before, after))
        if len(old) == 1 and not old[0].child_count() and not new and not load_asc().select('/Board/SheetSettings/BorderZones'):
            rules.update((path, PCB_ASC_BORDER_ZONES) for path in left if path.startswith(_BORDER+'/'))
    shield = _PCB_BOARD+'/ShieldGroup'
    if (left.get(shield) == ('integer', '', -1) and shield not in right and _same_owner(left, right, _PCB_BOARD)
            and not load_asc().select('/Board/ShieldGroup')):
        rules[shield] = 'pcb-asc-board-unassigned-shielding'

    for field, notice, rule in _ASC_DISABLED_BOARD_OPTIONS:
        path = _PCB_BOARD+'/'+field
        if (_PCB_BOARD in notices.get(notice, ()) and left.get(path) == _DISABLED and path not in right
                and _same_owner(left, right, _PCB_BOARD) and not load_asc().select('/Board/'+field)):
            rules[path] = rule

    if _PANEL in notices.get(_PCB_ASC_PANEL_GAPS, ()) and _same_saved_panel(left, right):
        source, saved = (doc.one(_PCB_BOARD) for doc in (before, after))
        boards = load_asc().select('/Board')
        panels = source.select('Panel')
        if len(boards) == len(panels) == 1:
            written = boards[0]
            panel = panels[0]
            current_defaults = all(panel.get(field, _DIP_CURRENT_PANEL_GAP) == _DIP_CURRENT_PANEL_GAP for field in _PANEL_GAPS)
            for field, spacing in _PANEL_GAPS.items():
                path = _PANEL+'/'+field
                original, reopened = source.get(spacing), saved.get(spacing)
                if path in right or written.children(field):
                    continue
                if current_defaults and left.get(path) == (*_LENGTH, _DIP_CURRENT_PANEL_GAP):
                    rules[path] = 'pcb-asc-current-panel-edge-gap-default'
                elif (left.get(path) == (*_LENGTH, original)
                        and _saved_length_on_grid(original, reopened)
                        and _asc_written_length(_asc_scalar(written, spacing), reopened)):
                    rules[path] = ('pcb-asc-zero-panel-edge-gap' if original == 0.
                                   else 'pcb-asc-inherited-panel-edge-gap')
    return rules
