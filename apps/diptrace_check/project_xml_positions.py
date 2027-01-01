"""Verify generated IDs and empty fields in project XML."""

from collections import Counter

from diptracelib.common import xml

from .acceptance import SCHEMATIC_XML_BASE_NAME, _same_xml_id, _xml_attribute, _xml_contents, _xml_key, _xml_records


SCHEMATIC_XML_PLACEMENT_FIELD_NOTICES = {
    'BaseName': 'component-base-name', 'BaseRefDes': 'component-base-reference', 'PartString': 'component-part-string',
}


def project_xml_profile_change(versions):
    return '5.3.5.1' in versions and bool({'4.3.0.5', '4.9.5.0'}.intersection(versions))


def project_xml_positional_id(first, last, versions, position):
    if not project_xml_profile_change(versions):
        return None
    modern, legacy = (first, last) if versions[0] == '5.3.5.1' else (last, first)
    field = _xml_attribute(modern, 'Id')
    if (legacy.child('Id') is None and field is not None
            and type(field.values[0]) is int and field.values[0] == position):
        return field
    return None


def project_xml_part_identity(part):
    return (part.scalar('Name'), part.scalar('PartName'),
            *(_xml_key(part, field) for field in ('RefDes', 'Type', 'PartType')))


def schematic_xml_placement_pairs(before, after):
    """Match current DCHXML placements by saved identity, independently of local XML IDs."""
    profiles = tuple((doc.metadata.get('source_version'), doc.metadata.get('units')) for doc in (before, after))
    if profiles[0] != profiles[1] or profiles[0][0] != '5.3.5.1' or profiles[0][1] is None:
        return None
    tables = [doc.select('/Source/Schematic/Components') for doc in (before, after)]
    if any(len(side) != 1 for side in tables):
        return None
    first, last = (side[0] for side in tables)
    if first.path != last.path:
        return None
    parts = (first.children('Part'), last.children('Part'))
    if any(len(table.items) != len(rows) for table, rows in zip((first, last), parts, strict=True)):
        return None

    def unique(rows, key):
        indexed = [(key(row), row) for row in rows]
        counts = Counter(k for k, _ in indexed)
        return {k: row for k, row in indexed if k is not None and counts[k] == 1}

    def placements(document, rows):
        sheets = unique(document.select('/Source/Schematic/SheetSettings/Sheets/Sheet'), lambda row: row.scalar('Id'))
        sheet_keys = {i: (row.scalar('Name'), row.scalar('Type'), row.scalar('BlockId') or 0) for i, row in sheets.items()}
        key_counts = Counter(sheet_keys.values())
        ids = Counter(_xml_key(row, 'Id') for row in rows)

        def identity(row):
            local = _xml_key(row, 'Id')
            saved = _xml_key(row, 'UpdateId')
            sheet_id = _xml_key(row, 'Sheet')
            sheet = sheet_keys.get(sheet_id) if type(sheet_id) is int and sheet_id >= 0 else None
            labels = tuple(row.scalar(field) or '' for field in ('RefDes', 'PartName', 'PartRefDes'))
            if (type(local) is int and local >= 0 and ids[local] == 1 and
                    type(saved) is int and saved > 0 and sheet and sheet[0] and sheet[1] and key_counts[sheet] == 1 and labels[0]):
                return sheet, saved, *labels
            return None

        return unique(rows, identity)

    older, saved = (placements(document, rows) for document, rows in zip((before, after), parts, strict=True))
    return first, last, [(row, saved[key]) for key, row in older.items() if key in saved]


def project_xml_catalogue_ids(before, after):
    versions = tuple(document.metadata.get('source_version') for document in (before, after))
    if not project_xml_profile_change(versions):
        return {}
    libraries = tuple(document.select('/Source/Library') for document in (before, after))
    if any(len(side) != 1 or _xml_key(side[0], 'Version') != version
           for side, version in zip(libraries, versions, strict=True)):
        return {}

    old, new = (side[0].select('Components/Component') for side in libraries)
    pcb = before.metadata.get('source_format') == 'dipxml'
    style_counts = tuple(Counter(_xml_key(row, 'ComponentStyle') for row in rows) for rows in (old, new))
    rosters = tuple([tuple(map(project_xml_part_identity, row.children('Part'))) for row in rows]
                    for rows in (old, new))
    roster_counts = tuple(Counter(side) for side in rosters)
    accepted = {}
    for index, (first, last) in enumerate(zip(old, new)):
        earlier_style, written_style = (_xml_key(row, 'ComponentStyle') for row in (first, last))
        unique_styles = (earlier_style and written_style
                         and style_counts[0][earlier_style] == style_counts[1][written_style] == 1)
        roster = rosters[0][index]
        same_roster = (any(any(key[:3]) for key in roster) and roster == rosters[1][index]
                       and all(counts[roster] == 1 for counts in roster_counts))
        unnamed_pcb = (pcb and first.child('ComponentStyle') is None and last.child('ComponentStyle') is None
                       and same_roster and all(part[0] for part in roster))
        if not (unnamed_pcb or (unique_styles and (earlier_style == written_style or same_roster))):
            continue
        if field := project_xml_positional_id(first, last, versions, index):
            for suffix in ('', '/@0', '/@content'):
                accepted[field.path+suffix] = 'project-xml-component-position-id'
        old_parts, new_parts = first.children('Part'), last.children('Part')
        if len(old_parts) != len(new_parts):
            continue
        for position, (old_part, new_part) in enumerate(zip(old_parts, new_parts, strict=True)):
            a, b = rosters[0][index][position], rosters[1][index][position]
            if a == b and (field := project_xml_positional_id(old_part, new_part, versions, position)):
                for suffix in ('', '/@0', '/@content'):
                    accepted[field.path+suffix] = 'project-xml-cached-part-position-id'
    return accepted


def _placement_elements(part, omit='PartString'):
    return tuple(node.kind for node in part.children()
                 if xml.syntax_role(node) == 'element' and node.kind != omit)


def _placement_part_string_rule(earlier, saved, versions):
    if len(earlier) + len(saved) == 1:
        field = (earlier or saved)[0]
        if not field.items and xml.syntax_role(field) == 'element':
            return 'schematic-xml-empty-part-string'
    if len(earlier) == len(saved) == 1:
        first, last = earlier[0], saved[0]
        roles = (xml.syntax_role(first), xml.syntax_role(last))
        if (set(roles) == {'attribute', 'element'} and versions[roles.index('attribute')] == '5.3.5.1'
                and len(first.items) == len(last.items) == len(first.arguments) == len(last.arguments) == 1
                and first.values == last.values and isinstance(first.values[0], str)):
            return 'schematic-xml-part-string-attribute'
    return None


def schematic_xml_initialized_base_name(first, last):
    """Find the base-name field that only gained the unchanged placed label."""
    earlier, saved = (row.children('BaseName') for row in (first, last))
    if (len(earlier) > 1 or len(saved) != 1 or any(xml.syntax_role(row) != 'element' or row.children()
                                                    for row in (*earlier, *saved))
            or (earlier and earlier[0].values not in ((), ('',)))):
        return None
    labels = [row.children('Name') for row in (first, last)]
    if any(len(side) != 1 or side[0].children() for side in labels):
        return None
    label = labels[0][0].values
    if (len(label) == 1 and isinstance(label[0], str) and label[0]
            and labels[1][0].values == saved[0].values == label):
        return saved[0]
    return None


def schematic_xml_omitted_placement_fields(before, after, left, right, notices, version, load_wire):
    """Verify reported fields omitted from the same written placement."""
    candidates = {}
    for field, rule in SCHEMATIC_XML_PLACEMENT_FIELD_NOTICES.items():
        if field in ('BaseName', 'PartString') and (type(version) is not int or version >= 52):
            continue
        for owner in notices.get(rule, ()):
            path = owner+'/'+field
            earlier = left.get(path)
            if earlier and earlier[:2] == ('text', '') and earlier[2] and right.get(path) == ('text', '', ''):
                candidates.setdefault(owner, {})[field] = rule
    if not candidates or not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    scope = '/Schematic/Components/Part'
    original, reopened = ({part.path: part for part in doc.select(scope) if part.path in candidates}
                          for doc in (before, after))
    rows = load_wire().select('/Source'+scope)
    keys = Counter(_xml_key(row, 'Id') for row in rows)
    written = {_xml_key(row, 'Id'): row for row in rows if keys[_xml_key(row, 'Id')] == 1}
    labels = {'Name': 'Name', 'RefDes': 'RefDes', 'PartName': 'PartName', 'PartDescriptor': 'PartRefDes'}
    identity = ('Enabled', 'Type', 'PartType', 'HiddenId', 'PartNumber', *labels)
    rules = {}
    for owner in original.keys() & reopened.keys():
        old, saved = original[owner], reopened[owner]
        row = written.get(saved.ordinal)
        if (row is None or any(old[field] != saved[field] for field in identity)
                or not saved['Enabled'] or _xml_key(row, 'UpdateId') != saved['HiddenId']
                or _xml_key(row, 'PartNumber') != saved['PartNumber']
                or any((row.scalar(tag, '') or '') != saved[field] for field, tag in labels.items())):
            continue
        old_sheet, sheet = old.target('Sheet'), saved.target('Sheet')
        if old_sheet is None or sheet is None or old_sheet.path != sheet.path or _xml_key(row, 'Sheet') != sheet.ordinal:
            continue
        rules.update((owner+'/'+field, rule) for field, rule in candidates[owner].items() if row.child(field) is None)
    return rules


def schematic_xml_placement_fields(before, after):
    versions = tuple(document.metadata.get('source_version') for document in (before, after))
    modern_ids = project_xml_profile_change(versions)
    old, new = (document.select('/Source/Schematic/Components/Part') for document in (before, after))
    identities = tuple(Counter(_xml_key(row, 'Id') for row in rows) for rows in (old, new))
    previous = {row.path: row for row in old}
    accepted = {}
    for part in new:
        first = previous.get(part.path)
        key = _xml_key(part, 'Id')
        refdes = part.scalar('RefDes')
        if (first is None or not _same_xml_id(first, part) or not refdes or first.scalar('RefDes') != refdes
                or any(counts[key] != 1 for counts in identities)
                or any(_xml_key(first, field) != _xml_key(part, field) for field in ('Sheet', 'UpdateId', 'PartNumber'))):
            continue
        earlier, saved = (row.children('PartString') for row in (first, part))
        if rule := _placement_part_string_rule(earlier, saved, versions):
            for field in (*earlier, *saved):
                accepted[field.path] = accepted[field.path+'/@content'] = rule
                if field.arguments:
                    accepted[field.path+'/@0'] = rule
            if (not first.arguments and not part.arguments
                    and _placement_elements(first) == _placement_elements(part)):
                accepted[part.path+'/@content'] = rule
        if versions == ('5.3.5.1', '5.3.5.1') and (base_name := schematic_xml_initialized_base_name(first, part)):
            accepted.update((base_name.path+suffix, SCHEMATIC_XML_BASE_NAME) for suffix in ('', '/@0', '/@content'))
            if (first.child('BaseName') is None and not first.arguments and not part.arguments
                    and _placement_elements(first, 'BaseName') == _placement_elements(part, 'BaseName')):
                accepted[part.path+'/@content'] = SCHEMATIC_XML_BASE_NAME
        if not modern_ids or any(_xml_key(first, field) != _xml_key(part, field)
                                 for field in ('ComponentStyle', 'ComponentPart')):
            continue
        a, b = (_xml_records(row, 'Pins', 'Pin') for row in (first, part))
        if len(a) != len(b):
            continue
        for index, (old_pin, new_pin) in enumerate(zip(a, b, strict=True)):
            field = project_xml_positional_id(old_pin, new_pin, versions, index)
            if field is not None and _xml_contents(old_pin, ('Id',)) == _xml_contents(new_pin, ('Id',)):
                for suffix in ('', '/@0', '/@content'):
                    accepted[field.path+suffix] = 'schematic-xml-placed-pin-position-id'
    return accepted
