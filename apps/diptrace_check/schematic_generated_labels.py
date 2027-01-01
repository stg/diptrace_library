"""Verify generated schematic labels through their source and reconstructed drawings."""

from collections import Counter, defaultdict
from decimal import Decimal
from math import pi
import re

from diptracelib import (
    ConversionReport, ImportContext, Record, UnresolvedReference, export_context, format_capabilities, parse, serialize,
)

from apps.common.cli import PROCESSING_ERRORS

from .acceptance import _ASC_QUOTED_TEXT, _wire_grid, schematic_placement_angle_grid
from .comparison import compare_omitted_members, model_changes
from .schematic_marking_precision import is_printed_quarter_turn
from .schematic_pin_precision import _placed_pin_binding


RULE = 'schematic-dch-materialized-label'
ASC_RULE = 'schematic-asc-materialized-label'
VECTOR_FONT_RULE = 'schematic-dch-vector-caption-font'
CAPTION_VECTOR_MODE_RULE = 'schematic-dch-caption-vector-mode'
CAPTION_EDGE_TIE_RULE = 'schematic-dch-caption-edge-tie'
CAPTION_OPPOSITE_EDGE_RULE = 'schematic-dch-caption-opposite-edge'
RECONSTRUCTED_XML_LABEL = 'dchxml-reconstructed-placed-label'
XML_MARKING_ATTRIBUTES = 'generated-marking-attributes'
_XML_MARKING_DECORATION = frozenset(('FontName', 'FontColor', 'PenWidth', 'LineSpacing', 'TextAlign', 'Locked', 'Group'))
_LEGACY_GLOBAL_SLOT_RULE = 'schematic-asc-unused-global-marking-slot'
_GLOBAL_MARKINGS = (
    ('ShowRefDes_Global', 3, (2,)), ('ShowName_Global', 3, (1, 4)), ('ShowValue_Global', 2, (3,)),
    ('ShowManufacturer_Global', 2, (6,)), ('ShowDatasheet_Global', 2, (7,)),
)
_SHAPE = re.compile(
    r'(?P<shape>(?P<part>/Schematic\[1\]/Components\[1\]/Part\[\d+\])'
    r'/Shapes\[1\]/Shape\[(?P<slot>[1-9]\d*)\])/.+')
_CAPTION = {1: 'Name', 2: 'RefDes', 3: 'Value', 5: 'Manufacturer', 6: 'Datasheet'}
_PART_IDENTITY = ('@record', 'Enabled', 'Type', 'PartType', 'Name', 'Value', 'RefDes', 'PartName', 'PartDescriptor',
                  'AllowParts', 'PartNumber', 'Sheet', 'HiddenId', 'HorzFlip', 'VertFlip')
_PLACEMENT_FIELDS = tuple(field for field in _PART_IDENTITY if field not in ('@record', 'Sheet'))
_PACKAGE_FIELDS = ('Name', 'BaseName', 'BaseRefDes')
_LENGTH = ('number', 'shared length')
_VACANT_DRAWING_ANGLES = (0., pi / 2., pi, 3. * pi / 2.)
_CAPTION_POINT = '/Points_New[1]/pt[1]'
_OPPOSITE_EDGE_FIELDS = frozenset(('/TextVert', _CAPTION_POINT+'/X', _CAPTION_POINT+'/Y'))


def reference_unused_asc_global_label(before, after):
    """Verify a stale second compatibility slot against the current global choices."""
    headers = [tree.root.children('Source') for tree in (before, after)]
    if any(len(side) != 1 for side in headers):
        return {}
    first, last = (side[0].values for side in headers)
    if (first != last or len(first) != 2 or first[0] != 'DipTrace-Schematic'
            or type(first[1]) is not int or first[1] < 40):
        return {}
    bodies = [tree.root.children('Schematic') for tree in (before, after)]
    if any(len(side) != 1 for side in bodies):
        return {}
    old, new = (side[0] for side in bodies)

    def fields(name, kinds):
        pairs = [body.children(name) for body in (old, new)]
        if any(len(side) != 1 for side in pairs):
            return ()
        rows = tuple(side[0] for side in pairs)
        if any(len(row.items) != len(kinds)
               or tuple(token.kind for token in row.arguments) != kinds
               or any(token.unit or (token.kind == 'number' and type(token.value) is not int)
                      for token in row.arguments) for row in rows):
            return ()
        return rows

    slot = fields('ShowText2', ('number',))
    if not slot or slot[1].values != (0,):
        return {}
    disabled_modes, enabled = set(), 0
    for name, width, modes in _GLOBAL_MARKINGS:
        rows = fields(name, ('number',)*width)
        if not rows or rows[0].values != rows[1].values or rows[0].values[0] not in (0, 1, 2):
            return {}
        if rows[0].values[0] == 1:
            enabled += 1
        else:
            disabled_modes.update(modes)
    if enabled > 1 or slot[0].values[0] not in disabled_modes:
        return {}
    for name, kind in (('ShowText', 'number'), ('TextAlign', 'number'), ('TextAlign2', 'number'),
                       ('FieldName1', 'string'), ('FieldName2', 'string')):
        rows = fields(name, (kind,))
        if not rows or rows[0].values != rows[1].values:
            return {}
    users = [body.children('ShowUserfield_Global') for body in (old, new)]
    if any(len(side) != 1 or side[0].arguments or len(side[0].items) != len(side[0].children()) for side in users):
        return {}
    choices = [table[0].children() for table in users]
    if any(row.kind != 'pt' or len(row.items) != 4 or len(row.arguments) != 4 or row.values[2] not in (0, 2)
           for side in choices for row in side) or [row.values for row in choices[0]] != [row.values for row in choices[1]]:
        return {}
    return {slot[0].path+'/@0': _LEGACY_GLOBAL_SLOT_RULE}


def _placement_identity(part):
    sheet = part.get('Sheet')
    if not isinstance(sheet, Record):
        return None
    return (sheet.path, part.type, *(part.get(field) for field in _PLACEMENT_FIELDS))


def _generated_caption(row):
    return row['Enabled'] and row['Type'] == 10 and row.get('MarkingGenerated', False)


def _caption_facts(shape):
    """Use every stored drawing field, including optional appearance and vertices."""
    owner = shape.path
    facts = {}
    for row in shape.walk(include_self=True):
        if row.incoming():
            return None
        relative = row.path.removeprefix(owner)
        fields = {}
        for field in row.field_names():
            value = row.get(field)
            if isinstance(value, (Record, UnresolvedReference)):
                return None
            if not relative and field == 'Index' and value == row.ordinal:
                continue
            fields[field] = value
        facts[relative] = row.type, fields
    return facts


def _restored_caption_matches(original, restored):
    if original == restored:
        return True
    anchor = '/Points_New[1]/pt[1]'
    tail = '/Points_New[1]/pt[2]'
    return (restored is not None and anchor in restored and tail not in restored
            and original == (restored | {tail: ('Point', {'X': 0., 'Y': 0.})}))


def _caption_reconstruction_losses(original, restored, warned):
    if _restored_caption_matches(original, restored):
        return set()
    if not warned or original is None or restored is None or '' not in original or '' not in restored:
        return None
    old, new = original[''][1], restored[''][1]
    lost = {field for field in _XML_MARKING_DECORATION if old.get(field) != new.get(field)}
    before = original | {'': (original[''][0], {key: value for key, value in old.items() if key not in lost})}
    after = restored | {'': (restored[''][0], {key: value for key, value in new.items() if key not in lost})}
    return lost if _restored_caption_matches(before, after) else None


def _matching_xml_label_omissions(before, after, owners):
    candidates = {}
    for owner in sorted(owners):
        first, last = (doc.select(owner) for doc in (before, after))
        if len(first) != 1 or len(last) != 1:
            continue
        old, new = first[0], last[0]
        identity = _placement_identity(old)
        if identity is None or identity != _placement_identity(new):
            continue
        earlier, saved = (part.select('Shapes/Shape') for part in (old, new))
        if len(saved) >= len(earlier) or any(_generated_caption(row) for row in saved):
            continue
        omitted = [row for row in earlier if _generated_caption(row)]
        if not omitted:
            continue
        kept = [row for row in earlier if not _generated_caption(row)]
        if len(kept) != len(saved) or any((a['Type'], a['FontType']) != (b['Type'], b['FontType'])
                                         for a, b in zip(kept, saved, strict=True)):
            continue
        roles = Counter(row['FontType'] for row in earlier if row['Enabled'] and row['Type'] == 10)
        if any(roles[row['FontType']] != 1 for row in omitted):
            continue
        facts = {row['FontType']: _caption_facts(row) for row in omitted}
        if None not in facts.values():
            candidates[owner] = identity, earlier, tuple(zip(kept, saved, strict=True)), omitted, facts
    return candidates


def reconstructed_schematic_xml_labels(before, after, left, right, *, version, font_layout, attribute_owners=()):
    """Compare a DCHXML projection after proving that its omissions can be rebuilt."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}, {}, {}
    owners = {match['part'] for path, fact in left.items()
              if path.endswith('/MarkingGenerated') and fact == ('boolean', '', True) and right.get(path) != fact
              and (match := _SHAPE.fullmatch(path)) is not None}
    if not owners or not format_capabilities('dch').supports_write(version):
        return {}, {}, {}
    candidates = _matching_xml_label_omissions(before, after, owners)
    if not candidates:
        return {}, {}, {}
    try:
        report = ConversionReport()
        binary = serialize(after, format='dch', version=version, context=export_context('dch', text_layout=font_layout), report=report)
        reopened = parse(binary, context=ImportContext(font_layout=font_layout), report=report)
    except (*PROCESSING_ERRORS, OverflowError):
        # A document can be writable in XML even if its binary caption projection fails.
        return {}, {}, {}

    eligible = []
    lost_attributes = set()
    for owner, (identity, earlier, kept, omitted, facts) in candidates.items():
        parts = reopened.select(owner)
        if len(parts) != 1 or identity != _placement_identity(parts[0]):
            continue
        captions = [row for row in parts[0].select('Shapes/Shape') if _generated_caption(row)]
        expected = {row['FontType']: _caption_facts(row) for row in captions}
        if len(captions) != len(expected) or expected.keys() != facts.keys():
            continue
        losses = set()
        for row in omitted:
            role = row['FontType']
            fields = _caption_reconstruction_losses(facts[role], expected[role], row.path in attribute_owners)
            if fields is None:
                break
            losses.update(row.path+'/'+field for field in fields)
        else:
            eligible.append((earlier, kept, omitted))
            lost_attributes.update(losses)
    if not eligible:
        return {}, {}, {}

    projected = before.clone()
    for row in [projected.one(omit.path) for _, _, removed in eligible for omit in removed]:
        row.erase()
    omission = model_changes(before, projected)
    aligned = model_changes(projected, after)
    rule = RECONSTRUCTED_XML_LABEL
    rules, exposed = compare_omitted_members(left, right, omission, aligned, {}, omission_rule=rule, compound_rule=rule)
    rules.update((path, XML_MARKING_ATTRIBUTES) for path in lost_attributes & rules.keys())
    shifted = {}
    for earlier, kept, _ in eligible:
        order = earlier[0].parent.path + '/@order'
        exposed[order] = ('order', '', tuple(row.path for row in earlier)), ('order', '', tuple(old.path for old, _ in kept))
        rules[order] = rule
        shifted.update((saved.path, old.path) for old, saved in kept if old.path != saved.path)

    original_paths = {}
    a, b = aligned
    for path in a.keys() | b.keys():
        if (match := _SHAPE.fullmatch(path)) is not None and (original := shifted.get(match['shape'])) is not None:
            # Reveal a changed surviving drawing using its original address.
            exposed[path] = a.get(path), b.get(path)
            original_paths[path] = original + path[len(match['shape']):]
            rules.pop(path, None)
    return rules, exposed, original_paths


def _bound_text(part, design, kind):
    property_name = _CAPTION[kind]
    choice = part['Show'+property_name]
    shared = design['Show'+property_name+'_Global']
    if (choice[0] or shared[0]) != 1:
        return None
    text = part.get(property_name) or ''
    suffix = ''
    if kind in (1, 2) and part['AllowParts']:
        selection = choice[1] or shared[1]
        if not selection:
            return None
        if selection == 1:
            suffix = part['PartName' if kind == 1 else 'PartDescriptor']
    if suffix.strip(' '):
        return (text+' ('+suffix+')', True) if kind == 1 else (text+'.'+suffix, True)
    return text, False


def _caption_edge(part, axis, sign):
    dimension = 'Width' if axis == 'X' else 'Height'
    orientation = ('X', 'Y').index(axis) + (2 if sign > 0 else 0)
    reach = max((Decimal(str(pin['Length'])) for pin in part.select('Pins/Pin')
                 if pin['Enabled'] and pin['Orientation'] == orientation), default=Decimal(0))
    return sign * (Decimal(str(part[dimension])) / 2 + max(Decimal(0), reach))


def binary_marking_family_projection(after, left, right):
    """Verify a global family is still recoverable from the saved labels."""
    path = '/Schematic[1]/Settings[1]/MarkingFontName'
    family = left.get(path)
    vector = '/Schematic[1]/PartFontVector'
    if (family is None or family[:2] != ('text', '') or not family[2] or path in right
            or left.get(vector) != right.get(vector) or not hasattr(after, 'select')):
        return {}
    families = {shape['FontName'] for part in after.select('/Schematic/Components/Part') if part['Enabled']
                for shape in part.select('Shapes/Shape') if shape['Enabled'] and shape.get('MarkingGenerated')}
    return {path: 'schematic-dch-marking-family'} if families == {family[2]} else {}


def binary_caption_projection(before, after, left, right, *, reference_source=None):
    """Verify inherited vector mode and exact half-step ties on automatic edges."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    changed = defaultdict(list)
    for path in left.keys() | right.keys():
        if left.get(path) != right.get(path) and (match := _SHAPE.fullmatch(path)):
            changed[match['shape']].append((path, match['part']))
    anchor = '/Points_New[1]/pt[1]/'
    rules = {}
    for owner, fields in changed.items():
        if len(fields) != 1:
            continue
        (path, part_path), = fields
        field = path.removeprefix(owner)
        if field not in ('/VectorFont', anchor+'X', anchor+'Y') or path not in left or path not in right:
            continue
        documents = (before, after) if reference_source is None else (before, after, reference_source)
        designs = [doc.one('/Schematic') for doc in documents]
        rows = [doc.select(owner) for doc in documents]
        if any(len(side) != 1 for side in rows):
            continue
        captions = [side[0] for side in rows]
        if not all(map(_generated_caption, captions)):
            continue
        parts = [caption.parent.parent for caption in captions]
        identity = _placement_identity(parts[0])
        if identity is None or any(_placement_identity(part) != identity for part in parts[1:]):
            continue
        first_caption = captions[0]
        kind = first_caption['FontType']
        if kind not in _CAPTION or any(caption['FontType'] != kind for caption in captions[1:]):
            continue
        lines = first_caption.select('TextLine/pt')
        if len(lines) != 1:
            continue
        text = lines[0]['Text'], first_caption['ShowPart']
        if any(_bound_text(part, design, kind) != text for part, design in zip(parts, designs, strict=True)):
            continue
        if reference_source is not None and _caption_facts(captions[2]) != _caption_facts(first_caption):
            continue
        if field == '/VectorFont':
            vector = designs[0]['PartFontVector']
            if (reference_source is None and vector == designs[1]['PartFontVector']
                    and right[path] == ('boolean', '', vector)):
                rules[path] = CAPTION_VECTOR_MODE_RULE
            continue
        a, b = left[path], right[path]
        if a[:2] != _LENGTH or b[:2] != _LENGTH:
            continue
        first, last = Decimal(str(a[2])), Decimal(str(b[2]))
        if abs(first - last) != Decimal('.0001'):
            continue
        mark = 'Show' + _CAPTION[kind]
        position = 2 if kind in (1, 2) else 1
        choices = [(part[mark][position] or design[mark+'_Global'][-1])
                   for part, design in zip(parts, designs, strict=True)]
        axis = field[-1]
        midpoint = (first + last) / 2
        sign = -1 if midpoint < 0 else 1
        edge = {('X', -1): 4, ('X', 1): 5, ('Y', -1): 2, ('Y', 1): 3}[axis, sign]
        other_axis = 'Y' if axis == 'X' else 'X'
        if (choices[0] not in (edge, 7) or len(set(choices)) != 1
                or any(caption['TextVert'] != -sign or caption['TextHorz'] != 0
                       or caption.one('Points_New/pt[1]')[other_axis] != 0 for caption in captions)):
            continue
        if all(_caption_edge(part, axis, sign) == midpoint for part in parts):
            rules[path] = CAPTION_EDGE_TIE_RULE
    return rules


def _same_part(part, source, written, canonical, generated, verified_source, verified_reference,
               *, shared_package=False):
    for field in (*_PART_IDENTITY, 'X', 'Y', 'Angle'):
        path = part+'/'+field
        if (canonical.get(path) != generated.get(path) and path not in verified_reference
                and not (field == 'HiddenId' and shared_package)):
            return False
        first, last = source.get(path), written.get(path)
        if first == last or path in verified_source:
            continue
        if (field not in ('X', 'Y') or first is None or last is None
                or first[:2] != last[:2] or first[:2] != _LENGTH or _wire_grid(first[2]) != last[2]):
            return False
    return True


def _caption_package_owners(before, reference, after, candidates, input_delta, reference_delta, verified_source):
    """Corroborate a label when a native save gives its package one ID."""
    if not hasattr(reference, 'select'):
        return set()
    source, written = input_delta
    canonical, generated = reference_delta
    if not any(canonical.get(owner+'/HiddenId') != generated.get(owner+'/HiddenId') for owner in candidates):
        return set()

    packages, identities = [], []
    for doc in (before, reference, after):
        groups, ids = defaultdict(list), Counter()
        for row in doc.select('/Schematic/Components/Part'):
            groups[row['RefDes']].append(row)
            ids[row['HiddenId']] += 1
        packages.append(groups)
        identities.append(ids)

    verified = set()
    for refdes in {before.one(owner)['RefDes'] for owner in candidates} - {''}:
        original, saved, output = (table.get(refdes, ()) for table in packages)
        if len(original) < 2 or not (len(original) == len(saved) == len(output)):
            continue
        names = {row['PartName'] for row in original}
        base = original[0]
        sheet = base.target('Sheet')
        package = tuple(base[field] for field in _PACKAGE_FIELDS)
        if (sheet is None or '' in names or len(names) != len(original) or not base['Name']
                or any(not row['Enabled'] or not row['AllowParts'] or row['PartType'] != 0
                       or tuple(row[field] for field in _PACKAGE_FIELDS) != package or row.target('Sheet') != sheet
                       for row in original)):
            continue
        original_ids = [row['HiddenId'] for row in original]
        anchor = original_ids[0]
        if (len(set(original_ids)) != len(original) or any(value <= 0 for value in original_ids)
                or [row['HiddenId'] for row in output] != original_ids or any(row['HiddenId'] != anchor for row in saved)
                or identities[1][anchor] != len(saved)
                or any(identities[i][value] != 1 for i in (0, 2) for value in original_ids)):
            continue

        def member_agrees(first, old, new):
            if (not first.path == old.path == new.path
                    or any(tuple(row[field] for field in _PACKAGE_FIELDS) != package for row in (old, new))
                    or not _same_part(first.path, source, written, canonical, generated, verified_source, (), shared_package=True)):
                return False
            pins = tuple(first.select('Pins/Pin'))
            binding = tuple(map(_placed_pin_binding, pins))
            return (bool(binding) and None not in binding and any(pin.target('Net') or pin.target('Pad') for pin in pins)
                    and all(binding == tuple(map(_placed_pin_binding, row.select('Pins/Pin'))) for row in (old, new)))

        if all(member_agrees(*rows) for rows in zip(original, saved, output, strict=True)):
            verified.update(row.path for row in original[1:])
    return verified


def _materialized_label_slots(source, written, *, reuse_empty_slots=False):
    for path, fact in written.items():
        appended = fact == ('record', '', 'SymbolDrawing') and path not in source
        reused = (reuse_empty_slots and fact == ('boolean', '', True) and path.endswith('/MarkingGenerated')
                  and source.get(path) == ('boolean', '', False)
                  and source.get(path.removesuffix('MarkingGenerated')+'Type') == ('integer', '', 0))
        if (appended or reused) and (match := _SHAPE.fullmatch(path)):
            yield match, reused


def has_dch_label_changes(input_delta):
    source, written = input_delta
    return (next(_materialized_label_slots(source, written, reuse_empty_slots=True), None) is not None
            or next(_changed_caption_alignments(source, written), None) is not None)


def _changed_caption_alignments(source, written):
    for path in source.keys() & written.keys():
        if path.endswith('/TextVert') and source[path] != written[path] and (match := _SHAPE.fullmatch(path)):
            yield match


def _empty_caption_slot(shape):
    facts = _caption_facts(shape)
    if facts is None:
        return False
    fields = facts[''][1]
    width, scale = fields.get('FontWidth'), fields.get('FontScale')
    angle = fields.get('TextAngle')
    if angle not in _VACANT_DRAWING_ANGLES or (width, scale) not in ((-2., 1.), (0., 0.)):
        return False
    return facts == {
        '': ('SymbolDrawing', dict(Enabled=False, Type=0, FontSize=0., FontColor=0, FontName='', PenWidth=.75,
            TextAngle=angle, TextHorz=-1, TextVert=-1, TextAlign=-1, LineSpacing=1.2, ShowPart=True,
            MarkingGenerated=False, Locked=False, VectorFont=False, FontWidth=width, FontScale=scale,
            FontMono=False, GroupRef=None, UserField=None, Group=-1, FontType=0)),
        '/Points_New[1]': ('Points', {}),
        '/TextLine[1]': ('TextLines', {}),
        '/TextLine[1]/pt[1]': ('TextLine', {'Text': ''}),
    }


def _caption_matches_source(row, part, design):
    kind = row['FontType']
    if (kind not in _CAPTION or not _generated_caption(row) or row['Locked'] or row.get('GroupRef') is not None
            or len(row.select('Points_New/pt')) != 1):
        return False
    lines = row.select('TextLine/pt')
    return len(lines) == 1 and _bound_text(part, design, kind) == (lines[0]['Text'], row['ShowPart'])


def _caption_edge_sign(drawing, part):
    point = drawing.one('Points_New/pt')
    angle = drawing['TextAngle']
    sign = -drawing['TextVert']
    if angle not in (0., pi / 2.) or drawing['TextHorz'] != 0 or sign not in (-1, 1):
        return None
    axis, perpendicular = ('Y', 'X') if angle == 0. else ('X', 'Y')
    coordinate = Decimal(str(point[axis]))
    if point[perpendicular] == 0. and sign * coordinate > 0 and coordinate == _caption_edge(part, axis, sign):
        return sign
    return None


def _caption_edge_geometry(part):
    pins = tuple((pin['Orientation'], pin['Length']) for pin in part.select('Pins/Pin') if pin['Enabled'])
    return part['Width'], part['Height'], pins


def corroborated_schematic_caption_edges(before, after, input_delta, reference_delta, *, reference_model,
                                         asc_reference=False):
    """Verify a saved automatic caption that moves to the opposite symbol edge."""
    source, written = input_delta
    canonical, generated = reference_delta
    candidates = tuple(_changed_caption_alignments(source, written))
    if not candidates:
        return {}
    verified_source = schematic_placement_angle_grid(source, written)
    verified_reference = (_asc_caption_owner_fields(canonical, generated, {match['part'] for match in candidates})
                          if asc_reference else ())
    documents = before, after, reference_model
    designs = tuple(document.one('/Schematic') for document in documents)
    rules = {}
    for match in candidates:
        owner, shape = match['part'], match['shape']
        paths = {shape+field for field in _OPPOSITE_EDGE_FIELDS if source.get(shape+field) != written.get(shape+field)}
        if len(paths) < 2 or not _same_part(owner, source, written, canonical, generated, verified_source, verified_reference):
            continue
        matches = tuple(document.select(shape) for document in documents)
        if any(len(rows) != 1 for rows in matches):
            continue
        first, saved, reference = (rows[0] for rows in matches)
        captions = first, saved, reference
        parts = tuple(row.parent.parent for row in captions)
        kind = first['FontType']
        if (kind not in _CAPTION or any(caption['FontType'] != kind or not _caption_matches_source(caption, part, design)
                                       for caption, part, design in zip(captions, parts, designs, strict=True))):
            continue
        field = 'Show'+_CAPTION[kind]
        local = tuple(part[field] for part in parts)
        common = tuple(design[field+'_Global'] for design in designs)
        position = 2 if kind in (1, 2) else 1
        if len(set(local)) != 1 or len(set(common)) != 1 or (local[0][position] or common[0][-1]) != 7:
            continue
        old_fields, new_fields, reference_fields = map(_caption_facts, captions)
        if old_fields is None or new_fields is None or new_fields != reference_fields:
            continue
        typ, appearance = old_fields['']
        aligned = typ, appearance | {'TextVert': saved['TextVert']}
        if (old_fields | {'': aligned, _CAPTION_POINT: new_fields[_CAPTION_POINT]} != new_fields
                or len(set(map(_caption_edge_geometry, parts))) != 1):
            continue
        edge = _caption_edge_sign(first, parts[0])
        if edge is None or _caption_edge_sign(saved, parts[1]) != -edge or _caption_edge_sign(reference, parts[2]) != -edge:
            continue
        rules.update(dict.fromkeys(paths, CAPTION_OPPOSITE_EDGE_RULE))
    return rules


def dch_label_reference_coverage(before, after, input_delta, verified):
    """Count source-bound labels whose geometry can be verified by a reference."""
    slots = tuple(_materialized_label_slots(*input_delta, reuse_empty_slots=True))
    if not slots:
        return None
    design = before.one('/Schematic')
    candidates = 0
    checked = 0
    for match, reused in slots:
        parts = before.select(match['part'])
        if len(parts) != 1:
            continue
        part = parts[0]
        count = part.child('Shapes').child_count('Shape') if part.child_count('Shapes') else 0
        path = match['shape']
        row = after.one(path)
        if (_caption_matches_source(row, part, design)
                and (_empty_caption_slot(before.one(path)) if reused else int(match['slot']) > count)):
            candidates += 1
            checked += path+'/MarkingGenerated' in verified
    if candidates:
        return dict(candidates=candidates, verified=checked, unverified=candidates-checked)
    return None


def _asc_caption_angle(printed, exact):
    radians = ('number', 'radians')
    if not printed or not exact or printed[:2] != exact[:2] or exact[:2] != radians:
        return False
    projected, angle = (Decimal(str(fact[2])) for fact in (printed, exact))
    return projected == round(angle, 4) and is_printed_quarter_turn(projected, angle)


def _asc_caption_owner_fields(canonical, generated, owners):
    verified = set(schematic_placement_angle_grid(canonical, generated))
    for owner in owners:
        path = owner+'/Name'
        name = generated.get(path)
        if (name and name[:2] == ('text', '') and isinstance(name[2], str)
                and canonical.get(path) == ('text', '', name[2].translate(_ASC_QUOTED_TEXT))):
            verified.add(path)
    return verified


def corroborated_schematic_labels(before, after, input_delta, reference_delta, *, vector_font_default=False,
                                  asc_reference=False, verified_fonts=(), projected_source_text=(), reference_model=None,
                                  reuse_empty_slots=False):
    """Verify materialized labels and the unused system family on vector labels."""
    source, written = input_delta
    canonical, generated = reference_delta
    candidates = defaultdict(list)
    for match, reused in _materialized_label_slots(source, written, reuse_empty_slots=reuse_empty_slots):
        candidates[match['part']].append((match['shape'], int(match['slot']), reused))
    if not candidates:
        return set(), {}
    changed = defaultdict(set)
    for path in canonical.keys() | generated.keys():
        if canonical.get(path) != generated.get(path) and (match := _SHAPE.fullmatch(path)):
            changed[match['shape']].add(path)
    verified_source = schematic_placement_angle_grid(source, written).keys() | projected_source_text
    packages = _caption_package_owners(before, reference_model, after, candidates, input_delta, reference_delta, verified_source)
    verified_reference = _asc_caption_owner_fields(canonical, generated, candidates) if asc_reference else ()
    design = before.one('/Schematic')
    inactive_family = (vector_font_default and design['PartFontVector'] and after.one('/Schematic')['PartFontVector']
                       and not design.one('Settings').get('MarkingFontName'))
    verified, fonts = set(), {}
    for part, shapes in candidates.items():
        if not _same_part(part, source, written, canonical, generated, verified_source, verified_reference,
                          shared_package=part in packages):
            continue
        old = before.one(part)
        count = old.child('Shapes').child_count('Shape') if old.child_count('Shapes') else 0
        for path, slot, reused in shapes:
            row = after.one(path)
            if reused:
                if not _empty_caption_slot(before.one(path)):
                    continue
            elif slot <= count:
                continue
            if not _caption_matches_source(row, old, design):
                continue
            fields = changed.get(path, set())
            font = path+'/FontName'
            dormant_font = (font in fields and inactive_family and row['VectorFont']
                            and canonical.get(font) == ('text', '', 'Tahoma')
                            and generated.get(font) == ('text', '', ''))
            if font in verified_fonts or dormant_font:
                fields = fields - {font}
            angle = path+'/TextAngle'
            if asc_reference and _asc_caption_angle(canonical.get(angle), generated.get(angle)):
                fields = fields - {angle}
            if asc_reference and reference_model is not None and len(fields) == 1:
                field, = fields
                if field in (path+'/Points_New[1]/pt[1]/X', path+'/Points_New[1]/pt[1]/Y'):
                    left, right = canonical.get(field), generated.get(field)
                    if left is not None and right is not None:
                        tie = binary_caption_projection(reference_model, after, {field: left}, {field: right})
                        if tie.get(field) == CAPTION_EDGE_TIE_RULE:
                            fields = set()
            if fields:
                continue
            if dormant_font:
                fonts[font] = VECTOR_FONT_RULE
            verified.add(path)
    changed_paths = {path for path in source.keys() | written.keys() if source.get(path) != written.get(path)
                     and (match := _SHAPE.fullmatch(path)) and match['shape'] in verified}
    return changed_paths, fonts
