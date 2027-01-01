"""Verify PCB options retained from DIP and omitted by earlier XML writers."""
from collections import defaultdict
import re

from .acceptance import (
    _PCB_NET_PATH, _PCB_PAD_PATH, _PCB_PLACED_PATH, _number_equals, _order_with_insertions,
    _pcb_owner_unchanged, _pcb_xml_placement_rows, _same_pcb_pad, _same_xml_id, _xml_attribute, _xml_key,
    pcb_unlinked_net_defaults,
)


_PLACEMENT_OPTIONS = ('CustomMarkingFont', 'MarkingFontAll')
_MARKING_FIELD = re.compile(rf'(?P<owner>{_PCB_PLACED_PATH})/(?P<field>{"|".join(_PLACEMENT_OPTIONS)})')
_PAD_SETTINGS = re.compile(rf'(?P<pad_owner>{_PCB_PAD_PATH})/TeardropParams\[1\]/@record')
_NET_SETTINGS = re.compile(rf'(?P<owner>{_PCB_NET_PATH})/TeardropParams\[1\]/@record')
_TEARDROP_FIELDS = {
    **dict.fromkeys(('PadVia', 'Smd', 'Trace', 'TJunc'), ('integer', '', 0)),
    **dict.fromkeys(('PadViaWidth', 'PadViaLength', 'SmdWidth', 'SmdLength', 'TraceLength', 'TJuncLength'),
                    ('number', 'percent', 0.)),
}
_MARKING_RULE = 'pcb-xml-reference-disabled-placement-font-options'
_GRID_ALIGNMENT_RULE = 'pcb-xml-reference-pad-grid-default'
_TEARDROP_RULE = 'pcb-xml-reference-zero-pad-teardrop-settings'
_NET_TEARDROP_RULE = 'pcb-xml-reference-zero-net-teardrop-settings'


def _record_attributes(rules, attributes, rule):
    for attribute in attributes:
        rules.update(dict.fromkeys((attribute.path, attribute.path+'/@0', attribute.path+'/@content'), rule))


def _verified_teardrop_options(earlier, saved, owner, left, right, source, output):
    if not _same_xml_id(earlier, saved):
        return None
    if earlier.child('TeardropParams') is not None or len(saved.children('TeardropParams')) != 1:
        return None
    owner += '/TeardropParams[1]/'
    facts = {owner+field: value for field, value in _TEARDROP_FIELDS.items()}
    facts[owner+'@record'] = ('record', '', 'TeardropParameters')
    if any(path in left or right.get(path) != value or path in source or path in output
           for path, value in facts.items()):
        return None
    settings = saved.child('TeardropParams')
    attributes = tuple(_xml_attribute(settings, name) for name in _TEARDROP_FIELDS)
    if (len(settings.items) != len(attributes)
            or any(attr is None or not _number_equals(attr.values[0], 0) for attr in attributes)):
        return None
    return settings, attributes, facts


def _record_teardrop_omission(earlier, saved, verified, rule, model, syntax):
    settings, attributes, facts = verified
    model.update(dict.fromkeys(facts, rule))
    syntax.update(dict.fromkeys((settings.path, settings.path+'/@content'), rule))
    _record_attributes(syntax, attributes, rule)
    if _order_with_insertions(earlier, saved, {settings.path}):
        syntax[saved.path+'/@content'] = rule


def reference_pcb_legacy_placement_options(before, after, left, right, input_delta):
    """Keep authored disabled options while accounting for the older XML reference."""
    if any(doc.metadata.get('source_version') != '4.3.0.5' for doc in (before, after)):
        return {}, {}
    source, output = input_delta
    markings, pads = defaultdict(list), defaultdict(list)
    for path in right.keys() - left.keys():
        if (match := _MARKING_FIELD.fullmatch(path)) is not None:
            markings[int(match['owner'].rsplit('[', 1)[1][:-1])].append((path, match['field']))
        elif (match := _PAD_SETTINGS.fullmatch(path)) is not None and match['placed'] is not None:
            pads[int(match['placed'])].append((match['pad_owner'], int(match['pad'])))
    if not markings and not pads:
        return {}, {}
    first, first_labels, _ = _pcb_xml_placement_rows(before)
    last, last_labels, _ = _pcb_xml_placement_rows(after)
    model, syntax = {}, {}
    for index in markings.keys() | pads.keys():
        old, label = first.get(index, (None, ''))
        new, saved = last.get(index, (None, ''))
        if (not label or label != saved or first_labels[label.casefold()] != 1
                or last_labels[label.casefold()] != 1 or not _same_xml_id(old, new)):
            continue
        prefix = f'/Board[1]/Components[1]/Component[{index}]/'
        identities = [prefix+name for name in ('@record', 'Name', 'RefDes', 'Type', 'HiddenId', 'BottomSide')]
        if any(left.get(p) != right.get(p) or source.get(p) != output.get(p) for p in identities):
            continue
        for path, field in markings.get(index, ()):
            if right[path] != ('boolean', '', False) or path in source or path in output:
                continue
            attr = _xml_attribute(new, field)
            if old.child(field) is None and attr is not None and attr.values[0] is False:
                model[path] = _MARKING_RULE
                _record_attributes(syntax, (attr,), _MARKING_RULE)
        if index not in pads:
            continue
        earlier, written = (component.select('Pads[1]/Pad') for component in (old, new))
        if len(earlier) != len(written):
            continue
        for owner, number in pads[index]:
            if not 1 <= number <= len(earlier):
                continue
            if not (_same_pcb_pad(owner+'/Name', left, right) and _same_pcb_pad(owner+'/Name', source, output)):
                continue
            a, b = earlier[number-1], written[number-1]
            if verified := _verified_teardrop_options(a, b, owner, left, right, source, output):
                _record_teardrop_omission(a, b, verified, _TEARDROP_RULE, model, syntax)
    return model, syntax


def reference_pcb_legacy_net_teardrops(before, after, left, right, input_delta):
    """Keep earlier XML omissions separate from configured net teardrops."""
    profiles = {doc.metadata.get('source_version') for doc in (before, after)}
    if profiles not in ({'4.3.0.5'}, {'4.9.5.0'}):
        return {}, {}
    owners = {match['owner'] for path in right.keys() - left.keys()
              if (match := _NET_SETTINGS.fullmatch(path))}
    if not owners:
        return {}, {}
    scope = '/Source/Board/Nets/Net'
    old, new = ({net.path.removeprefix('/Source[1]'): net for net in doc.select(scope)}
                for doc in (before, after))
    source, output = input_delta
    unlinked = pcb_unlinked_net_defaults(source, output) if profiles == {'4.9.5.0'} else {}
    model, syntax = {}, {}
    for owner in owners & old.keys() & new.keys():
        a, b = old[owner], new[owner]
        link = owner+'/HiddenId'
        if (not a.scalar('Name') or a.scalar('Name') != b.scalar('Name')
                or not _pcb_owner_unchanged(left, right, input_delta, owner, ('@record', 'Name'))
                or left.get(link) != right.get(link)
                or (source.get(link) != output.get(link) and link not in unlinked)):
            continue
        members = [tuple((_xml_key(item, 'Comp'), _xml_key(item, 'Pad')) for item in net.select('Pads[1]/Item'))
                   for net in (a, b)]
        if members[0] != members[1]:
            continue
        if verified := _verified_teardrop_options(a, b, owner, left, right, *input_delta):
            _record_teardrop_omission(a, b, verified, _NET_TEARDROP_RULE, model, syntax)
    return model, syntax


def reference_pcb_legacy_grid_alignment(before, after, left, right, input_delta, *, original):
    """Verify that an omitted legacy grid choice is the retained Pad setting."""
    if original is None or any(doc.metadata.get('source_version') != '4.3.0.5' for doc in (before, after)):
        return {}, {}
    first, first_labels, _ = _pcb_xml_placement_rows(before)
    last, last_labels, _ = _pcb_xml_placement_rows(after)
    authored = {row.path: row for row in original.select('/Board/Components/Component')}
    syntax = {}
    for index in first.keys() & last.keys():
        old, label = first[index]
        new, saved = last[index]
        attr = _xml_attribute(new, 'GridAlign')
        if old.child('GridAlign') is not None or attr is None or attr.values != ('Pad',):
            continue
        hidden = _xml_key(old, 'UpdateId')
        identity = label.casefold(), hidden
        if (not label or label != saved or hidden != _xml_key(new, 'UpdateId')
                or first_labels[identity] != 1 or last_labels[identity] != 1
                or not _same_xml_id(old, new) or _xml_key(old, 'Type') != _xml_key(new, 'Type')):
            continue
        owner = new.path.removeprefix('/Source[1]')
        fields = ('@record', 'Name', 'RefDes', 'HiddenId', 'Pattern[1]/Type', 'BottomSide')
        if not _pcb_owner_unchanged(left, right, input_delta, owner, fields):
            continue
        path = owner+'/GsType'
        if (owner in authored and authored[owner].get('GsType') == 0
                and all(path not in facts for facts in (left, right, *input_delta))):
            _record_attributes(syntax, (attr,), _GRID_ALIGNMENT_RULE)
    return {}, syntax
