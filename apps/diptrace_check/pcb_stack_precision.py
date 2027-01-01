"""Verify PCB stack material print precision against the native source."""

from decimal import Decimal, ROUND_HALF_EVEN

from diptracelib.common.measurements import LengthUnits, UNIT_NAMES

from .acceptance import (
    _PCB_STACK_UNITS, _asc_scalar, _number_equals, _pcb_owner_unchanged, _wire_grid, _xml_key, reference_xml_retained_length,
)
from .pcb_placement_precision import _wire_number


_BOARD = '/Board[1]'
_STACK = _BOARD + '/LayerStackItems[1]'
_LENGTH = ('number', 'shared length')
_ASC_RULE = 'pcb-asc-stack-thickness-precision'
_XML_RULE = 'pcb-xml-stack-material-precision'
_ASC_GRID = 'pcb-asc-stack-material-grid'
_ASC_MATERIAL_VALUES = ('Thickness', 'Constant', 'TraceWidth')
_LAYERS = '/Board[1]/Layers[1]/'
_RING_GRID = 'pcb-positional-layer-ring-grid'
_XML_RING_PRINT = 'pcb-xml-reference-copper-ring-print'


def _material_owner(index, left, right, input_delta):
    stack_item = f'{_STACK}/LayerStackItem[{index}]'
    owner = stack_item + '/Material[1]'
    if (_pcb_owner_unchanged(left, right, input_delta, stack_item, ('@record', 'Layer'))
            and _pcb_owner_unchanged(left, right, input_delta, owner,
                                    ('@record', 'Name', 'Type', 'VariableThickness'))):
        return owner
    return None


def _whole_grid(value, places):
    scaled = Decimal(str(value)).scaleb(places)
    rounded = scaled.to_integral_value(rounding=ROUND_HALF_EVEN)
    return None if abs(scaled - rounded) == Decimal('0.5') else rounded.scaleb(-places)


def pcb_asc_stack_material_grid(before, after, left, right, *, load_asc):
    """Verify every value of the matching saved material row on its four-place grid."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = {path for path in left.keys() & right.keys()
                  if path.startswith(_STACK+'/') and path.rpartition('/')[2] in _PCB_STACK_UNITS
                  and left[path] != right[path]}
    if not candidates or left.get(_BOARD+'/LayerStackName') != right.get(_BOARD+'/LayerStackName'):
        return {}
    tables = load_asc().select('/Board/LayerStack')
    if len(tables) != 1:
        return {}
    table = tables[0]
    original, reopened = (doc.select('/Board/LayerStackItems/LayerStackItem') for doc in (before, after))
    written = table.children('pt')
    if (len(table.values) != 2 or not len(original) == len(reopened) == len(written)
            or table.values != (after.one('/Board').get('LayerStackName', ''), len(written))):
        return {}
    rules = {}
    for index, (old, saved, raw) in enumerate(zip(original, reopened, written, strict=True), 1):
        owner = saved.path+'/Material[1]'
        fields = {field for field in _PCB_STACK_UNITS if owner+'/'+field in candidates}
        if (not fields or old.path != saved.path or _material_owner(index, left, right, ({}, {})) != owner
                or len(raw.arguments) != 7 or raw.children()):
            continue
        first, last = (row.one('Material') for row in (old, saved))
        if raw.values[:4] != (saved['Lay'], last['Name'], last['Type'], 'Y' if last['VariableThickness'] else 'N'):
            continue
        for field, argument in zip(_ASC_MATERIAL_VALUES, raw.arguments[4:], strict=True):
            a, b = first[field], last[field]
            if (not _wire_number(a) or not _wire_number(b) or _wire_grid(a) != b
                    or (a > 0) != (b > 0) or (a < 0) != (b < 0)
                    or argument.kind != 'number' or argument.unit or not _number_equals(argument.value, b)):
                break
        else:
            rules.update((owner+'/'+field, _ASC_GRID) for field in fields
                         if left[owner+'/'+field][:2] == right[owner+'/'+field][:2] == ('number', _PCB_STACK_UNITS[field]))
    return rules


def _asc_layer_ring_matches(wire, layer, radius):
    names = tuple(field.kind for field in wire.children() if field.kind in ('HoleSize', 'HoleRing'))
    label = tuple(str(value).replace('!', ' ') for value in wire.values)
    if (names != ('HoleSize', 'HoleRing') or label != ((layer['Name'],) if layer['Name'] else ())
            or wire.scalar('Number') != layer['Number'] or wire.scalar('NetNumber') != layer['NetNumber']
            or wire.scalar('Type', 0) != layer.get('Type', 0) or wire.scalar('HoleType', 0) != layer.get('HoleType', 0)):
        return False
    for field, value in (('HoleSize', _wire_grid(2*radius)), ('HoleRing', layer['HoleRing'])):
        token = _asc_scalar(wire, field)
        if (token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
                or not _number_equals(token.values[0], value)):
            return False
    return True


def pcb_positional_layer_ring_grid(before, after, left, right, *, load_asc=None):
    """Verify the same copper layer's saved radius and its ASC diameter declaration."""
    candidates = {path for path in left.keys() & right.keys()
                  if path.startswith(_LAYERS) and path.endswith('/HoleRing') and left[path] != right[path]}
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    source, saved = (doc.select('/Board/Layers/Layer') for doc in (before, after))
    if len(source) != len(saved):
        return {}
    raw = load_asc().select('/Board/Layers/Name') if load_asc is not None else None
    if raw is not None and len(raw) != len(saved):
        return {}
    rules = {}
    identity = ('@record', 'Name', 'Type', 'HoleType', 'Net', 'Enabled', 'Locked')
    for index, (old, new) in enumerate(zip(source, saved, strict=True)):
        owner = old.path
        path = owner+'/HoleRing'
        if (path not in candidates or owner != new.path
                or any(left.get(owner+'/'+field) != right.get(owner+'/'+field) for field in identity)):
            continue
        a, b = old['HoleRing'], new['HoleRing']
        if (left[path] == (*_LENGTH, a) and right[path] == (*_LENGTH, b)
                and _wire_number(a) and b > 0 and _wire_grid(a) == b
                and (raw is None or _asc_layer_ring_matches(raw[index], new, a))):
            rules[path] = _RING_GRID
    return rules


def reference_pcb_asc_stack_precision(before, after, left, right, input_delta):
    if not any(path.startswith(_STACK) and path.endswith('/Thickness') for path in left.keys() & right.keys()):
        return {}, {}
    tables = tuple(tree.select('/Board/LayerStack') for tree in (before, after))
    if any(len(side) != 1 for side in tables):
        return {}, {}
    old, new = (side[0] for side in tables)
    rows = (old.children('pt'), new.children('pt'))
    if (old.values != new.values or len(old.values) != 2 or old.values[1] != len(rows[0])
            or len(rows[0]) != len(rows[1]) or not _pcb_owner_unchanged(left, right, input_delta, _BOARD, ('LayerStackName',))):
        return {}, {}
    if any(len(first.arguments) != 7 or len(last.arguments) != 7 or first.values[:4] != last.values[:4]
           for first, last in zip(*rows, strict=True)):
        return {}, {}
    modeled, serialized = {}, {}
    source, output = input_delta
    for index, (first, last) in enumerate(zip(*rows, strict=True), 1):
        if (owner := _material_owner(index, left, right, input_delta)) is None:
            continue
        path = owner + '/Thickness'
        canonical, generated = left.get(path), right.get(path)
        if canonical is None or generated is None or canonical[:2] != _LENGTH or generated[:2] != _LENGTH:
            continue
        authored = source.get(path, None if path in output else generated)
        a, b = first.arguments[4], last.arguments[4]
        if (authored is None or authored[:2] != _LENGTH or authored[2] <= 0 or canonical[2] <= 0 or generated[2] <= 0
                or any(atom.kind != 'number' or atom.unit for atom in (a, b))
                or not _number_equals(a.value, canonical[2]) or not _number_equals(b.value, generated[2])):
            continue
        value = Decimal(str(authored[2]))
        if a.value == _whole_grid(value, 3) and b.value in (value, _whole_grid(value, 4)):
            modeled[path] = serialized[last.path+'/@4'] = _ASC_RULE
    return modeled, serialized


def _xml_material_identity(row):
    material = row.child('Material')
    if material is None:
        return None
    variable = _xml_key(material, 'VariableThickness')
    return (_xml_key(row, 'Lay'), _xml_key(material, 'Type'), material.scalar('Name'),
            False if variable is None else variable)


def reference_pcb_xml_ring_print(before, after, left, right, input_delta):
    """Verify the saved PlaneRing against the same copper layer and net."""
    candidates = {path.removesuffix('/HoleRing') for path in left.keys() & right.keys()
                  if path.startswith(_LAYERS) and path.endswith('/HoleRing') and left[path] != right[path]}
    display = before.metadata.get('units')
    if (not candidates or display not in UNIT_NAMES or any(
            (tree.metadata.get('source_version'), tree.metadata.get('units')) != ('4.3.0.5', display)
            for tree in (before, after))):
        return {}, {}
    earlier, saved = (tree.select('/Source/Board/CopperLayers/Lay') for tree in (before, after))
    layer_ids = tuple(tuple(_xml_key(row, 'Id') for row in rows) for rows in (earlier, saved))
    if layer_ids[0] != layer_ids[1] or layer_ids[0] != tuple(range(len(earlier))):
        return {}, {}
    units = LengthUnits(display)
    places = 6 if display == 'inch' else 4
    model, syntax = {}, {}
    identity = ('@record', 'Name', 'Type', 'HoleType', 'Net', 'Enabled', 'Locked')
    for index, (old, new) in enumerate(zip(earlier, saved, strict=True), 1):
        owner = f'{_LAYERS}Layer[{index}]'
        if (owner not in candidates or not _pcb_owner_unchanged(left, right, input_delta, owner, identity)
                or old.scalar('Name') != new.scalar('Name')
                or any(_xml_key(old, key) != _xml_key(new, key) for key in ('Type', 'PlanePad', 'NetId'))):
            continue
        match = reference_xml_retained_length(old, new, 'PlaneRing', 1, owner, units, places, left, right, input_delta,
                                             model_field='HoleRing', positive=True)
        if match is not None:
            path, raw, _ = match
            model[path] = syntax[raw] = _XML_RING_PRINT
    return model, syntax


def reference_pcb_xml_stack_precision(before, after, left, right, input_delta):
    if not any(path.startswith(_STACK) for path in left.keys() | right.keys()):
        return {}, {}
    display = before.metadata.get('units')
    if (display not in UNIT_NAMES or any((tree.metadata.get('source_version'), tree.metadata.get('units'))
            != ('4.3.0.5', display) for tree in (before, after))):
        return {}, {}
    tables = tuple(tree.select('/Source/Board') for tree in (before, after))
    if any(len(side) != 1 for side in tables):
        return {}, {}
    old, new = (side[0] for side in tables)
    if (old.scalar('LayerStackName') != new.scalar('LayerStackName')
            or not _pcb_owner_unchanged(left, right, input_delta, _BOARD, ('LayerStackName',))):
        return {}, {}
    rows = tuple(board.select('LayerStackItems/LayerStackItem') for board in (old, new))
    earlier, written = (tuple(map(_xml_material_identity, side)) for side in rows)
    if None in earlier or earlier != written:
        return {}, {}
    units = LengthUnits(display)
    places = 6 if display == 'inch' else 4
    modeled, serialized = {}, {}
    for index, (first, last) in enumerate(zip(*rows, strict=True), 1):
        if (owner := _material_owner(index, left, right, input_delta)) is None:
            continue
        for field in ('Thickness', 'TraceWidth'):
            match = reference_xml_retained_length(first.child('Material'), last.child('Material'), field, 1, owner,
                                                 units, places, left, right, input_delta, positive=True)
            if match is not None:
                path, raw, changed = match
                if changed:
                    modeled[path] = _XML_RULE
                serialized[raw] = _XML_RULE
    return modeled, serialized
