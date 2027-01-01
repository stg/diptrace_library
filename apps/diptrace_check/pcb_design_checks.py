"""Verify precision of saved PCB design rules and check results."""

from collections import defaultdict
import re

from diptracelib import Record
from diptracelib.common.measurements import LengthUnits, UNIT_NAMES

from .acceptance import (
    _PCB_ASC_CLEARANCE_AXES, _PCB_ASC_CLEARANCE_CELLS, _PCB_ASC_CLEARANCE_ROW, _PCB_BOARD, _PCB_BOARD_PATH,
    _PCB_DRC_CLEARANCE, _PCB_DRC_SIZE_FIELDS, _PCB_XML_RULE_LENGTH_UNITS,
    _asc_scalar, _exact_xml_length, _number_equals, _pcb_owner_unchanged, _wire_grid,
    _xml_attribute, _xml_contents, _xml_display_units, _xml_key, _xml_length_reprint, reference_xml_retained_length,
)
from .pcb_placement_precision import _wire_number


_OWNER = re.compile(rf'(?P<owner>{_PCB_BOARD_PATH}/DesignErrors\[1\]/DesignError\[\d+\])/(?P<field>.+)')
_MEASUREMENTS = ('X', 'Y', 'Value', 'Rule')
_RULE = 'pcb-positional-design-check-grid'
_DRC = _PCB_BOARD+'/DRC[1]'
_SIZE_OWNER = _DRC+'/LaySizes[1]/LaySize[1]'
_CLEARANCE_OWNER = _DRC+'/LayClearances[1]/LayClearance[1]'
_SIZE_CELLS = {_SIZE_OWNER+'/'+name: index for index, name in enumerate(_PCB_DRC_SIZE_FIELDS)}
_CLEARANCE_CELLS = {_CLEARANCE_OWNER+'/ClearanceDetails[1]/'+name: cell
                    for name, cell in _PCB_ASC_CLEARANCE_CELLS.items()}
_LENGTH = ('number', 'shared length')
_LIMIT_GRID = 'pcb-asc-drc-limit-grid'
_CHECKS = '/Board/DesignErrors/DesignError'
_CHECK_SCOPE = '/Board[1]/DesignErrors[1]'
_CHECK_REFERENCES = ('RuleLayer', 'NetClass1', 'NetClass2', 'Target1', 'TargetScope1', 'Target2', 'TargetScope2')
_XML_CHECK_ORDINAL = 'pcb-xml-design-check-ordinal'
_XML_CHECK_MEASUREMENT = 'pcb-xml-design-check-measurement-print'
_XML_CHECK_UNITS = 'pcb-xml-design-check-measurement-units'
_XML_CLEARANCE_PRINT = 'pcb-xml-reference-drc-clearance-print'
_CLASS_LENGTH_RESULTS = re.compile(
    rf'(?P<owner>{_PCB_BOARD_PATH}/NetClasses\[1\]/NetClass\[\d+\])/LengthResults\[1\]/@record'
)
_EMPTY_CLASS_LENGTH_RESULTS = {
    '/@record': ('record', '', 'PcbClassLengthResults'),
    '/AnyError': ('boolean', '', False),
    '/Rules[1]/@record': ('record', '', 'PcbLengthConnections'),
}


def pcb_dip_empty_class_length_results(before, after, left, right):
    """Verify an empty serialized result shell for an unchanged checked class."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = [m['owner'] for path in right.keys() - left.keys()
                  if (m := _CLASS_LENGTH_RESULTS.fullmatch(path))]
    if not candidates:
        return {}

    def class_nets(document):
        nets = defaultdict(list)
        for net in document.select('/Board/Nets/Net'):
            if owner := net.target('Class'):
                nets[owner.path].append((net.path, net['Name'], net.get('HiddenId', -1), net['Enabled']))
        return nets

    earlier_nets, saved_nets = map(class_nets, (before, after))
    defaults = {'Name': '', 'HiddenID': 0, 'CheckLength': False, 'FixedLength': -1., 'LengthDelta': 7.62}
    rules = {}
    for owner in candidates:
        earlier, saved = (doc.select(owner) for doc in (before, after))
        if len(earlier) != 1 or len(saved) != 1:
            continue
        earlier, saved = earlier[0], saved[0]
        if (earlier.child_count('LengthResults') or saved.child_count('LengthResults') != 1
                or not saved.get('CheckLength', False)
                or any(earlier.get(field, default) != saved.get(field, default) for field, default in defaults.items())
                or earlier_nets[owner] != saved_nets[owner]):
            continue
        results = saved.one('LengthResults')
        if results.incoming() or results.child_count('Rules') != 1 or results.one('Rules').child_count():
            continue
        facts = {results.path+suffix: value for suffix, value in _EMPTY_CLASS_LENGTH_RESULTS.items()}
        if all(path not in left and right.get(path) == value for path, value in facts.items()):
            rules.update(dict.fromkeys(facts, 'pcb-dip-empty-class-length-results'))
    return rules


def _asc_measurements(row):
    fields = [_asc_scalar(row, name) for name in _MEASUREMENTS]
    if any(field is None or field.arguments[0].kind != 'number' or field.arguments[0].unit for field in fields):
        return None
    return tuple(float(field.values[0]) for field in fields)


def _limit_relation(value, limit):
    return (value > limit) - (value < limit)


def _saved_limit_on_grid(before, after):
    if before[:2] != _LENGTH or after[:2] != _LENGTH or before == after:
        return False
    old, new = before[2], after[2]
    return (_wire_number(old) and _wire_number(new) and -1 not in (old, new)
            and _limit_relation(old, 0) == _limit_relation(new, 0) and _wire_grid(old) == new)


def pcb_asc_drc_limit_grid(before, after, left, right, *, load_asc):
    """Verify each projected all-layer limit at its ordered ASC argument."""
    candidates = {path for path in _SIZE_CELLS.keys() | _CLEARANCE_CELLS.keys()
                  if _saved_limit_on_grid(left.get(path, ()), right.get(path, ()))}
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    old, saved = (doc.select(_DRC) for doc in (before, after))
    if (len(old) != 1 or len(saved) != 1 or not all(row[0].get('AllLayers', False) for row in (old, saved))
            or any(old[0].get(field, False) != saved[0].get(field, False) for field in ('CheckClearance', 'CheckSize'))):
        return {}
    declarations = load_asc().select('/Board/Settings')
    if len(declarations) != 1 or declarations[0].scalar('DRC_AllLayers') != 'Y':
        return {}
    settings = declarations[0]

    def uniform_row(kind, owner, flag):
        first, last = (row[0].select(kind) for row in (old, saved))
        return (len(first) == len(last) == 1 and first[0].path == last[0].path == owner
                and first[0].target('Layer') is None and last[0].target('Layer') is None
                and settings.scalar('DRC_'+flag, 'N') == ('Y' if saved[0].get(flag, False) else 'N'))

    def matches(path, atom):
        return atom.kind == 'number' and not atom.unit and _number_equals(atom.value, right[path][2])

    rules = {}
    if size_paths := candidates & _SIZE_CELLS.keys():
        rows = settings.select('DRC_LaySizes/DRC_LaySize')
        if (len(rows) == 1 and not rows[0].children() and len(rows[0].arguments) == len(_SIZE_CELLS)
                and uniform_row('LaySizes/LaySize', _SIZE_OWNER, 'CheckSize')):
            rules.update((path, _LIMIT_GRID) for path in size_paths if matches(path, rows[0].arguments[_SIZE_CELLS[path]]))
    if clearance_paths := candidates & _CLEARANCE_CELLS.keys():
        rows = settings.select('DRC_LayClearances/DRC_LayClearance')
        matrix = rows[0].children('pt') if len(rows) == 1 else ()
        width = len(_PCB_ASC_CLEARANCE_AXES)
        if (len(matrix) == width-1 and all(not row.children() and len(row.arguments) == width for row in matrix)
                and uniform_row('LayClearances/LayClearance', _CLEARANCE_OWNER, 'CheckClearance')):
            for path in clearance_paths:
                row, column = _CLEARANCE_CELLS[path]
                if matches(path, matrix[row].arguments[column]):
                    rules[path] = _LIMIT_GRID
    return rules


def pcb_xml_signed_drc_clearance_units(before, after, left, right, load_wire):
    """Verify signed clearance values as lengths on the same rule layer."""
    candidates = []
    for path, a in left.items():
        if not path.startswith((_DRC+'/', _PCB_BOARD+'/LastDRC[1]/')):
            continue
        b = right.get(path)
        if (b is None or a == b or a[:2] != _LENGTH or b[:2] != _LENGTH
                or not a[2] < 0 or not b[2] < 0 or -1 in (a[2], b[2])):
            continue
        match = _PCB_DRC_CLEARANCE.fullmatch(path)
        if match is not None and match['field'] in _PCB_ASC_CLEARANCE_CELLS:
            candidates.append(match)
    if not candidates:
        return {}
    tree = load_wire()
    display = tree.metadata.get('units')
    if display not in UNIT_NAMES or after.root.get('Units') != display:
        return {}
    units = LengthUnits(display)
    rules = {}
    for match in candidates:
        original, saved = (doc.one(match['profile']) for doc in (before, after))
        written = tree.select('/Source/Board/'+match['tag'])
        if len(written) != 1:
            continue
        wire = written[0]
        uniform = original.get('AllLayers', False)
        enabled = original.get('CheckClearance', False)
        wire_enabled = _xml_key(wire, 'CheckClearance')
        if (uniform != saved.get('AllLayers', False) or _xml_key(wire, 'AllLayers') is not uniform
                or enabled != saved.get('CheckClearance', False)
                or (wire_enabled if wire_enabled is not None else False) is not enabled):
            continue
        layer_path = f"LayClearances/LayClearance[{match['row']}]"
        old_layer, new_layer = (profile.one(layer_path).target('Layer') for profile in (original, saved))
        if uniform:
            if old_layer is not None or new_layer is not None:
                continue
            layer = 0
        else:
            if old_layer is None or new_layer is None or old_layer.path != new_layer.path:
                continue
            layer = new_layer.ordinal
        rows = [row for row in wire.select('LayClearances/LayClearance') if _xml_key(row, 'Lay') == layer]
        if len(rows) == 1 and (details := rows[0].child('ClearanceDetails')) is not None:
            path = match[0]
            if _exact_xml_length(_xml_attribute(details, match['field']), left[path][2], right[path][2], units):
                rules[path] = _PCB_XML_RULE_LENGTH_UNITS
    return rules


def reference_pcb_xml_drc_clearance_print(before, after, left, right, input_delta):
    """Verify legacy printing of clearance values on the same DRC layer."""
    display = before.metadata.get('units')
    if (display not in UNIT_NAMES or any((tree.metadata.get('source_version'), tree.metadata.get('units'))
            != ('4.3.0.5', display) for tree in (before, after))
            or not _pcb_owner_unchanged(left, right, input_delta, _DRC, ('AllLayers', 'CheckClearance'))):
        return {}, {}
    candidates = [match for path in left.keys() & right.keys()
                  if '/ClearanceDetails[1]/' in path and left[path] != right[path]
                  and (match := _PCB_ASC_CLEARANCE_ROW.fullmatch(path)) is not None
                  and match['field'] in _PCB_ASC_CLEARANCE_CELLS]
    if not candidates:
        return {}, {}
    profiles = tuple(tree.select('/Source/Board/DRC') for tree in (before, after))
    if any(len(rows) != 1 for rows in profiles):
        return {}, {}
    first, last = (rows[0] for rows in profiles)
    all_layers = _xml_key(last, 'AllLayers')
    if type(all_layers) is not bool or _xml_key(first, 'AllLayers') != all_layers:
        return {}, {}
    earlier, saved = (row.select('LayClearances/LayClearance') for row in (first, last))
    selectors = tuple(tuple(_xml_key(row, 'Lay') for row in rows) for rows in (earlier, saved))
    if (selectors[0] != selectors[1] or len(set(selectors[0])) != len(selectors[0])
            or any(type(index) is not int or index < 0 for index in selectors[0])
            or (all_layers and selectors[0] != (0,))):
        return {}, {}
    units = LengthUnits(display)
    places = 6 if display == 'inch' else 4
    model, syntax = {}, {}
    for candidate in candidates:
        owner = candidate['owner']
        index = int(candidate['row']) - 1
        if (index >= len(earlier)
                or not _pcb_owner_unchanged(left, right, input_delta, owner, ('@record', 'Layer'))):
            continue
        details = tuple(row[index].children('ClearanceDetails') for row in (earlier, saved))
        if any(len(rows) != 1 for rows in details):
            continue
        match = reference_xml_retained_length(details[0][0], details[1][0], candidate['field'], 1,
                                             owner+'/ClearanceDetails[1]', units, places, left, right, input_delta,
                                             positive=True)
        if match is not None:
            path, raw, _ = match
            model[path] = syntax[raw] = _XML_CLEARANCE_PRINT
    return model, syntax


def pcb_positional_design_check_grid(before, after, left, right, *, load_asc=None):
    """Prove saved coordinates and measurements for the same ordered check result."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    changed = defaultdict(set)
    for path in left.keys() | right.keys():
        if path.startswith(_CHECK_SCOPE) and left.get(path) != right.get(path):
            if (match := _OWNER.fullmatch(path)) is None:
                return {}
            changed[match['owner']].add(match['field'])
    if not changed:
        return {}
    wire = load_asc().select('/Board/DesignErrors/DesignError') if load_asc is not None else None
    if wire is not None and len(wire) != len(after.select('/Board/DesignErrors/DesignError')):
        return {}
    rules = {}
    for path, fields in changed.items():
        if fields.difference(_MEASUREMENTS):
            continue
        earlier, saved = (doc.select(path) for doc in (before, after))
        if any(len(rows) != 1 or not rows[0].get('Enabled', True) for rows in (earlier, saved)):
            continue
        old, new = (tuple(rows[0][field] for field in _MEASUREMENTS) for rows in (earlier, saved))
        if (any(not _wire_number(a) or not _wire_number(b) or _wire_grid(a) != b for a, b in zip(old, new, strict=True))
                or _limit_relation(*old[2:]) != _limit_relation(*new[2:])
                or any(_limit_relation(a, 0) != _limit_relation(b, 0) for a, b in zip(old[2:], new[2:], strict=True))
                or (wire is not None and _asc_measurements(wire[saved[0].ordinal]) != new)):
            continue
        rules.update((path+'/'+field, _RULE) for field in fields)
    return rules


def _check_key(row):
    def target(value):
        return (value.type, value.path) if isinstance(value, Record) else value

    kinds = tuple(row[name] for name in ('Type', 'RuleType', 'ObjectType1', 'ObjectType2'))
    references = tuple(target(row.get(name)) for name in _CHECK_REFERENCES)
    layers = tuple(target(choice.get('Layer')) for choice in row.select('Layers/Layer'))
    return kinds, references, layers


def pcb_xml_design_check_units(before, after, load_wire):
    """Verify display-unit changes to measurements of the same saved result."""
    old, new = (doc.select(_CHECKS) for doc in (before, after))
    if len(old) != len(new):
        return {}

    wire, rules = None, {}
    for ordinal, (first, last) in enumerate(zip(old, new, strict=True)):
        earlier, saved = (tuple(check[field] for field in _MEASUREMENTS) for check in (first, last))
        if (earlier == saved or not first['Enabled'] or not last['Enabled'] or _check_key(first) != _check_key(last)
                or _limit_relation(*earlier[2:]) != _limit_relation(*saved[2:])):
            continue
        if wire is None:
            tree = load_wire()
            unit = tree.metadata.get('units')
            wire = tree.select('/Source'+_CHECKS)
            if unit not in UNIT_NAMES or after.root.get('Units') != unit or len(wire) != len(new):
                return {}
            units = LengthUnits(unit)
        row = wire[ordinal]
        if (_xml_key(row, 'Id') == ordinal
                and all(_exact_xml_length(_xml_attribute(row, field), a, b, units, -1 if field == 'Y' else 1)
                        for field, a, b in zip(_MEASUREMENTS, earlier, saved, strict=True))):
            rules.update((last.path+'/'+field, _XML_CHECK_UNITS)
                         for field, a, b in zip(_MEASUREMENTS, earlier, saved, strict=True) if a != b)
    return rules


def unchanged_pcb_design_checks(before, after):
    """Keep the measurements of ordered results with the same model and targets."""
    old, new = (doc.select(_CHECKS) for doc in (before, after))
    if len(old) != len(new):
        return ()
    matches = []
    for first, last in zip(old, new, strict=True):
        earlier, saved = (tuple(row[name] for name in _MEASUREMENTS) for row in (first, last))
        matches.append(saved if (first['Enabled'] and last['Enabled'] and earlier == saved
                                 and _check_key(first) == _check_key(last)) else None)
    return tuple(matches)


def _design_check_prints(before, after, values, units):
    changed = []
    for name, value in zip(_MEASUREMENTS, values, strict=True):
        old, new = (_xml_attribute(row, name) for row in (before, after))
        if old is None or new is None:
            return None
        if old.values != new.values:
            sign = -1 if name == 'Y' else 1
            if not _xml_length_reprint(old, new, value, units, sign):
                return None
            changed.append(new.path+'/@0')
    return changed


def pcb_xml_design_check_fields(before, after, unchanged):
    """Verify generated XML IDs and the exact print of retained measurements."""
    if not unchanged or (units := _xml_display_units(before, after)) is None:
        return {}
    old, new = (tree.select('/Source'+_CHECKS) for tree in (before, after))
    if not len(old) == len(new) == len(unchanged):
        return {}
    rules = {}
    for ordinal, (first, last, values) in enumerate(zip(old, new, unchanged, strict=True)):
        if values is None:
            continue
        old_id, saved_id = (_xml_attribute(row, 'Id') for row in (first, last))
        generated = (first.child('Id') is None and saved_id is not None
                     and type(saved_id.values[0]) is int and saved_id.values[0] == ordinal)
        if not generated and (old_id is None or saved_id is None or old_id.values != saved_id.values):
            continue
        omitted = ('Id', *_MEASUREMENTS) if generated else _MEASUREMENTS
        if _xml_contents(first, omit=omitted) != _xml_contents(last, omit=omitted):
            continue
        changed = _design_check_prints(first, last, values, units)
        if changed is None:
            continue
        rules.update(dict.fromkeys(changed, _XML_CHECK_MEASUREMENT))
        if generated:
            rules.update((saved_id.path+suffix, _XML_CHECK_ORDINAL) for suffix in ('', '/@0', '/@content'))
    return rules
