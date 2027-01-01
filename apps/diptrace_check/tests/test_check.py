"""Exercise a real file and the distinction between quantization and drift."""
from contextlib import redirect_stderr, redirect_stdout
from decimal import Decimal
import io
import json
from math import pi
from pathlib import Path
from tempfile import TemporaryDirectory, TemporaryFile
from types import SimpleNamespace
import unittest
from unittest.mock import patch
from xml.etree import ElementTree as ET

import diptracelib as lib
from diptracelib import UnsupportedFileError, new_schematic, serialize
from diptracelib.schematic import new_page
from apps.diptrace_check.check import check_file, compare_conversion, compare_step_serializations, main, write_report
from apps.diptrace_check.comparison import compare, compare_models, compare_ordered, model_state, snapshot
from apps.diptrace_check.reference import compare_serializations
from apps.diptrace_check.report_rows import DifferenceSpool, write_spooled_json
from apps.diptrace_check.stability import ProjectionStability


class CheckTests(unittest.TestCase):
    def test_interrupted_report_keeps_the_previous_result(self):
        def partial_write(stream, result):
            stream.write('{"results": [')
            raise OSError('disk full')

        with TemporaryDirectory() as directory:
            report = Path(directory) / 'check.json'
            previous = b'{"status":"clean"}\n'
            report.write_bytes(previous)
            with patch('apps.diptrace_check.check.write_spooled_json', side_effect=partial_write):
                with self.assertRaisesRegex(OSError, 'disk full'):
                    write_report(report, {'status': 'review'}, lib.ConversionReport(), spooled=True)
            self.assertEqual(report.read_bytes(), previous)
            self.assertEqual(list(report.parent.iterdir()), [report])

    def test_repeat_comparison_reuses_only_an_explicit_standalone_xml_save_token_change(self):
        types = (('pattern', 'libxml', 'Pattern'), ('component', 'elixml', 'Component'))
        for family, format, kind in types:
            with self.subTest(format=format):
                def library(token, value):
                    return (f'<Library Type="DipTrace-{kind}Library" Version="5.3.5.1" UID32="{token}">'
                            f'<Body Value="{value}"/></Library>').encode()

                baseline, second = library(2, 1), library(40, 4)
                options = dict(format=format, family=family, model_equal=False)
                repeated = {}
                compact = dict(tolerance=0, include_differences=False)
                before = compare_step_serializations(baseline, second, repeated=repeated, options=compact, **options)
                self.assertEqual(before['accepted'], {'standalone-xml-save-token': 1})
                for wire, can_reuse in ((library(500, 4), True), (library(2, 4), False), (library(500, 5), False)):
                    fresh = compare_serializations(baseline, wire, **compact, **options)
                    with patch('apps.diptrace_check.check.compare_serializations', wraps=compare_serializations) as raw:
                        later = compare_step_serializations(baseline, wire, repeated=dict(repeated), options=compact, **options)
                    self.assertEqual(raw.called, not can_reuse)
                    self.assertEqual(later, fresh)
                detail = dict(tolerance=0, include_differences=True)
                cache = {}
                compare_step_serializations(baseline, second, repeated=cache, options=detail, **options)
                wire = library(500, 4)
                actual = compare_step_serializations(baseline, wire, repeated=cache, options=detail, **options)
                self.assertEqual(actual, compare_serializations(baseline, wire, **detail, **options))
                self.assertEqual({row['after'] for row in actual['differences'] if row['kind'] == 'save-token'}, {500})

    def test_projected_xml_repeat_rechecks_the_serialized_body_and_proof(self):
        def library(token, value):
            return (f'<Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" UID32="{token}">'
                    f'<Body Value="{value}"/></Library>').encode()

        path = '/Body'
        changes = {path: ('text', '', 'before')}, {path: ('text', '', 'after')}
        proof = ProjectionStability(lambda *_: {path: 'verified-body'}, lambda _, __: {}, measure=lambda value, _: value)
        baseline = library(2, 1)
        observations = [(library(40, 4), 4), (library(200, 4), 4), (library(201, 4), 5), (library(202, 5), 5)]
        steps = [dict(format='libxml') for _ in observations]
        for step, (data, measure) in zip(steps, observations, strict=True):
            proof.observe(step, None, None, data, changes, measure)

        with patch('apps.diptrace_check.stability.compare_serializations', wraps=compare_serializations) as raw:
            self.assertTrue(proof.apply(baseline, family='pattern', model_options=dict(tolerance=0),
                                        reference_options=dict(tolerance=0)))
        self.assertEqual(raw.call_count, 3)
        for step, (data, _) in zip(steps, observations, strict=True):
            self.assertEqual(step['serialized'], compare_serializations(baseline, data, format='libxml',
                                                                         family='pattern', tolerance=0))

    def test_ordered_comparison_matches_dictionary_counts_maxima_and_examples(self):
        before = {f'a{i}': ('number', 'shared length', 0) for i in range(30)}
        after = {name: ('number', 'shared length', Decimal('.0001')) for name in before}
        before.update(integer=('serialized-number', '', 1), removed=('text', '', 'old'),
                      optional=('text', '', None), text=('text', '', 'before'),
                      angle=('number', 'radians', 1))
        after.update(integer=('serialized-number', '', 2), added=('text', '', None),
                     optional=('text', '', ''), text=('text', '', 'after'),
                     angle=('number', 'radians', Decimal('1.1')))
        for examples in (0, 2, 20):
            with self.subTest(examples=examples):
                options = dict(tolerance=Decimal('.001'), examples=examples)
                expected = compare(before, after, **options)
                self.assertEqual(compare_ordered(iter(sorted(before.items())),
                    iter(sorted(after.items())), **options), expected)
        self.assertEqual(compare_ordered([], [], tolerance=0), compare({}, {}, tolerance=0))

    def test_spooled_json_keeps_original_paths_and_comparison_order(self):
        before = (('pad', ('number', 'mm', Decimal('1.01'))),)
        after = (('pad', ('number', 'mm', Decimal('1.02'))),)
        paths = ({'pad': '/Pad[2]'}, {'pad': '/Pad[1]'})
        options = dict(tolerance=Decimal('.02'), source_paths=paths)
        expected = compare_ordered(before, after, **options, include_differences=True)
        with TemporaryFile(dir=Path(__file__).parent) as stream:
            spool = DifferenceSpool(stream)
            detail = compare_ordered(before, after, **options, include_differences=spool)
            empty = compare_ordered((), (), **options, include_differences=spool)
            altered = compare_ordered(after, before, **options, include_differences=spool)
            output = io.StringIO()
            write_spooled_json(output, [detail, empty, altered, detail])
            first, blank, reverse, repeated = json.loads(output.getvalue())
        self.assertEqual(first, json.loads(json.dumps(expected, default=str)))
        self.assertEqual(repeated, first)
        self.assertEqual(blank['differences'], [])
        self.assertEqual(reverse['differences'][0]['before'], '1.02')
        row, = first['differences']
        self.assertEqual((row['before_path'], row['after_path'], row['accepted_by']),
                         ('/Pad[2]', '/Pad[1]', 'within-numeric-tolerance'))

    def test_ordered_comparison_rejects_duplicate_and_unsorted_paths_on_either_side(self):
        fact = ('text', '', 'value')
        for paths in (('a', 'a'), ('b', 'a')):
            for side in (0, 1):
                with self.subTest(paths=paths, side=side):
                    rows = [[], []]
                    rows[side] = [(path, fact) for path in paths]
                    with self.assertRaisesRegex(ValueError, 'sorted and unique'):
                        compare_ordered(*rows, tolerance=0)

    def test_snapshots_compare_segment_targets_and_detect_retargeting(self):
        if hasattr(lib, 'RecordInit'):
            from diptracelib import schematic

            document = new_schematic()
            sheet = document.one('/Schematic/Pages/Page')
            nets = document.one('/Schematic/Nets')
            lines = nets.add('Net', schematic.new_net('Branch')).child('Lines')
            host = lines.add('Line', schematic.new_wire(sheet))
            join = lines.add('Line', schematic.new_wire(sheet))
            points = host.child('Points')
            first, second, third = [points.add('pt', lib.RecordInit('WirePoint', fields={'X': x, 'Y': 0., 'Dir': -1}))
                                    for x in (0., 1., 2.)]
            join.update({'SegmentStart1': first, 'Endpoint1': second})
            before = snapshot(document)
            clone = document.clone()
            self.assertEqual(before, snapshot(clone))
            join.update({'SegmentStart1': second, 'Endpoint1': third})
        else:
            from diptracelib import Document, Index, Segment

            document = Document()
            points = document.root.add('Points')
            first, second, third = [points.add('pt', x, 0) for x in (0, 1, 2)]
            join = document.root.add('Join', 0)
            link = document.references.bind(join, Segment(first, second), Index(join), role='wire-segment-1')
            before = snapshot(document)
            self.assertEqual(before, snapshot(document.clone()))
            document.references.retarget(link, Segment(second, third))
        changed = compare(before, snapshot(document), tolerance=Decimal(10))
        if hasattr(lib, 'RecordInit'):
            self.assertEqual(changed, compare_models(model_state(clone), model_state(document), tolerance=Decimal(10)))
        self.assertTrue(changed['needs_review'])
        self.assertTrue(any(before[item['path']][0] == 'reference' for item in changed['examples'] if item['path'] in before))

    def test_tolerance_never_hides_integer_settings_text_or_reference_changes(self):
        before = {'count': ('integer', '', 1), 'text': ('text', '', 'A'),
                  'link': ('reference', '', '/A'), 'x': ('number', 'shared length', 0)}
        after = {'count': ('integer', '', 2), 'text': ('text', '', 'B'),
                 'link': ('reference', '', '/B'), 'x': ('number', 'shared length', Decimal('.0001'))}
        result = compare(before, after, tolerance=Decimal(10))
        self.assertEqual(result['counts'], {'data': 3, 'rounding': 1})
        self.assertTrue(result['needs_review'])

    def simulated(self, positions, *, payloads=None, target='asc', **options):
        def model(x):
            return SimpleNamespace(x=Decimal(x), validate=lambda: None)
        original = model('0')
        rebuilt = [model(x) for x in positions]
        identity = SimpleNamespace(format='dch', version=46)
        with patch('pathlib.Path.read_bytes', return_value=b'file'), \
             patch('diptracelib.input_identity', return_value=identity), \
             patch('diptracelib.read', return_value=original), \
             patch('diptracelib.document_family', return_value='schematic'), \
             patch('diptracelib.serialize', return_value=b'file', side_effect=payloads), \
             patch('diptracelib.parse', side_effect=rebuilt), \
             patch('apps.diptrace_check.comparison.snapshot', side_effect=lambda d: {'x': ('number', '', d.x)}):
            return check_file('unused', formats=[target], cycles=len(positions), **options)[0]

    def test_first_quantization_followed_by_stable_saves_is_rounding(self):
        result = self.simulated(['.0004', '.0004', '.0004'], tolerance=Decimal('.001'))
        self.assertEqual(result['results'][0]['status'], 'rounding')
        self.assertFalse(result['needs_review'])

    def test_exact_defaults_keep_small_first_save_and_repeated_changes_in_review(self):
        positions = ['.0004', '.0004000001', '.0004000001']
        exact = self.simulated(positions, include_differences=True)
        lane, = exact['results']
        self.assertEqual((lane['status'], lane['stability']), ('review', 'settled'))
        for comparison in (lane['cycles'][0]['initial'], lane['cycles'][1]['stability']):
            self.assertEqual(comparison['unexplained'], 1)
            self.assertIsNone(comparison['differences'][0]['accepted_by'])

        measured = self.simulated(positions, tolerance=Decimal('.0005'), drift_tolerance=Decimal('1e-9'))
        lane, = measured['results']
        for comparison in (lane['cycles'][0]['initial'], lane['cycles'][1]['stability']):
            self.assertEqual(comparison['accepted'], {'within-numeric-tolerance': 1})
        self.assertFalse(measured['needs_review'])

    def test_small_changes_cannot_fill_the_examples_and_hide_a_data_change(self):
        before = {f'a{i}': ('number', 'shared length', 0) for i in range(30)}
        after = {name: ('number', 'shared length', Decimal('.0001')) for name in before}
        after['z'] = ('text', '', 'new data')
        result = compare(before, after, tolerance=Decimal('.001'), examples=2)
        self.assertEqual(result['examples'][0]['path'], 'z')
        self.assertTrue(result['needs_review'])

    def test_complete_comparison_records_both_accepted_and_unexplained_differences(self):
        before = {f'x{i}': ('number', 'shared length', 0) for i in range(25)}
        after = {name: ('number', 'shared length', Decimal('.0001')) for name in before}
        after['added'] = ('record', '', 'LibrarySlot')
        result = compare(before, after, tolerance=Decimal('.001'), examples=2, include_differences=True)
        self.assertEqual(len(result['examples']), 2)
        self.assertEqual(len(result['differences']), 26)
        self.assertEqual(result['accepted'], {'within-numeric-tolerance': 25})
        self.assertEqual(result['unexplained'], 1)
        added = result['differences'][0]
        self.assertEqual((added['path'], added['after_type'], added['accepted_by']), ('added', 'record', None))

    def test_reference_examples_show_changes_where_diptrace_keeps_the_input(self):
        authored = ('text', '', 'original')
        changed = ('text', '', 'changed')
        early = {f'/A{index:02}': changed for index in range(25)}
        before = early | {'/Z1': authored, '/Z2': authored}
        after = dict.fromkeys(early, authored) | {'/Z1': changed, '/Z2': changed}
        original_save = ({'/Z1': authored, '/Z2': authored}, {'/Z1': changed, '/Z2': changed})

        for complete in (False, True):
            with self.subTest(complete=complete):
                result = compare(before, after, tolerance=0, examples=2, include_differences=complete,
                                 input_delta=original_save, projection_rules={'/Z1': 'known-projection'})
                self.assertEqual([row['path'] for row in result['examples']], ['/Z2', '/A00'])
                self.assertEqual(result['examples'][0]['input_match'], 'reference')
                self.assertEqual(result['unexplained_input_matches'], {'generated': 25, 'reference': 1})
                if complete:
                    self.assertEqual([row['path'] for row in result['differences']], sorted(before))

    def test_pcb_asc_cache_supplier_rule_accepts_only_absent_fields_written_blank(self):
        owner = '/Board[1]/CacheLib[1]/Slots[1]/Slot[1]/Definition[1]/Part[1]'
        supplier = owner + '/Suppliers[1]/'
        blank = ('text', '', '')
        after = {supplier + name: blank for name in ('PartNumber', 'Manufacturer', 'Pattern', 'Supplier', 'Currency')}
        after[supplier + '@record'] = ('record', '', 'Suppliers')
        rule = 'pcb-asc-cache-supplier-defaults'
        options = dict(projection=('pcb', 'dip', 'asc'), version=53, tolerance=0, include_differences=True)

        result = compare_conversion({}, after, None, notice_owners={rule: {owner}}, **options)
        self.assertEqual(result['accepted'], {rule: 6})
        self.assertFalse(result['needs_review'])
        self.assertTrue(compare_conversion({}, after, None, **options)['needs_review'])

        path = supplier + 'Supplier'
        changed = dict(after)
        changed[path] = ('text', '', 'Preferred distributor')
        result = compare_conversion({}, changed, None, notice_owners={rule: {owner}}, **options)
        self.assertEqual(result['unexplained'], 2)
        self.assertEqual(result['accepted'], {rule: 4})
        result = compare_conversion({path: changed[path]}, after, None, notice_owners={rule: {owner}}, **options)
        change, = [item for item in result['differences'] if item['path'] == path]
        self.assertIsNone(change['accepted_by'])

    def test_pcb_dip_fixed_option_slots_require_their_owner_version_and_value(self):
        shape = '/Board[1]/Shapes[1]/Shape[1]'
        new_shape = '/Board[1]/Shapes[1]/Shape[2]'
        pin = '/Board[1]/CacheLib[1]/Slots[1]/Slot[1]/Definition[1]/Part[1]/Pins[1]/Pin[1]'
        absent = ('boolean', '', False)
        shield = ('integer', '', -1)
        before = {pin+'/NameFontMono': ('boolean', '', True)}
        after = {
            shape+'/PictureFlipped': absent, shape+'/FontMono': absent, pin+'/NameFontMono': absent,
            '/Board[1]/ShieldGroup': shield, '/Board[1]/Shapes[1]/Shape[3]/ShieldGroup': shield,
            new_shape+'/FontMono': absent, new_shape+'/@record': ('record', '', 'PcbBoardDrawing'),
        }
        flip = 'pcb-dip-picture-flip-default'
        mono = 'pcb-dip-object-monospace-default'
        group = 'pcb-dip-unassigned-shield-group'
        expected = ((56, {}), (58, {group: 1}), (59, {group: 1, flip: 1}), (61, {group: 1, flip: 1, mono: 1}))
        for version, accepted in expected:
            with self.subTest(version=version):
                result = compare_conversion(before, after, None, projection=('pcb', 'asc', 'dip'),
                                            version=version, tolerance=0, include_differences=True)
                self.assertEqual(result['accepted'], accepted)
                self.assertTrue(result['needs_review'])

        after[shape+'/FontMono'] = ('boolean', '', True)
        result = compare_conversion(before, after, None, projection=('pcb', 'asc', 'dip'),
                                    version=62, tolerance=0, include_differences=True)
        self.assertEqual(result['accepted'], {group: 1, flip: 1})

    def test_pcb_dip_empty_tables_keep_added_groups_and_supplier_data_visible(self):
        part = '/Board[1]/CacheLib[1]/Slots[1]/Slot[1]/Definition[1]/Part[1]'
        supplier = part+'/Suppliers[1]/'
        group = part+'/Groups[1]/'
        added = {supplier+name: ('text', '', '') for name in (
            'PartNumber', 'Manufacturer', 'Pattern', 'Supplier', 'SourceLocator', 'Currency',
        )}
        added.update({supplier+'@record': ('record', '', 'Suppliers'),
                      group+'@record': ('record', '', 'PcbLocalGroups')})
        options = dict(projection=('pcb', 'asc', 'dip'), version=62, tolerance=0, include_differences=True)
        result = compare_conversion({}, added, None, **options)
        self.assertEqual(result['accepted'], {'pcb-dip-empty-supplier-slots': 7, 'pcb-dip-empty-cache-groups': 1})
        self.assertFalse(result['needs_review'])

        added[supplier+'PartNumber'] = ('text', '', 'Authored component')
        added[group+'pt[1]/@record'] = ('record', '', 'PcbLocalGroup')
        self.assertFalse(compare_conversion({}, added, None, **options)['accepted'])

    def test_pcb_inherited_clearance_does_not_cover_a_retargeted_layer(self):
        layer = '/Board[1]/NetClasses[1]/NetClass[1]/LayProperties[1]/LayProperty[1]'
        table = layer+'/ClearanceDetails[1]'
        before = {layer+'/Layer': ('reference', '', '/Board[1]/Layers[1]/Layer[1]'),
                  table+'/@record': ('record', '', 'PcbClassClearanceDetails'),
                  table+'/PadToPad': ('number', 'shared length', -1)}
        after = {path: value for path, value in before.items() if not path.endswith('/PadToPad')}
        options = dict(projection=('pcb', 'dip', 'dipxml'), version=62, tolerance=0, include_differences=True)
        same = compare_conversion(before, after, None, **options)
        self.assertEqual(same['accepted'], {'pcb-net-class-inherited-clearance': 1})
        after[layer+'/Layer'] = ('reference', '', '/Board[1]/Layers[1]/Layer[2]')
        changed = compare_conversion(before, after, None, **options)
        self.assertFalse(changed['accepted'])
        self.assertEqual(changed['unexplained'], 2)

    def test_asc_quotes_are_reported_with_the_current_writer_rule(self):
        from diptracelib import pattern

        source = pattern.new_library('Catalogue')
        name = '2.5mm (3/32")'
        category = source.one('/Library/Categories').add('Category',
            lib.RecordInit('CatalogCategory', fields={'Name': name, 'Index': 7}))
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory)/'catalogue.lib'
            path.write_bytes(serialize(source, format='lib'))
            result, report = check_file(path, formats=['asc'], sequences=['asc,lib'], tolerance=0,
                                        include_differences=True)
        for comparison in (result['results'][0]['cycles'][0]['initial'],
                           result['mixed_cycles'][0]['cycles'][0]['steps'][0]['model']):
            change, = [item for item in comparison['differences'] if item['path'] == category.path + '/Name']
            self.assertEqual((change['before'], change['after'], change['accepted_by']),
                             (name, '2.5mm (3/32!)', 'asc-text-sanitization'))
        self.assertTrue(any(note.rule == 'asc-text-sanitization' for note in report.warnings))

    def test_asc_text_rule_requires_the_exact_projection_and_owner(self):
        owner = '/Library[1]/Categories[1]/Category[1]'
        before = {owner+'/Name': ('text', '', 'A"\r\n'), owner+'/Hint': ('text', '', 'B"'),
                  owner+'/Index': ('integer', '', 1), '/other/Label': ('text', '', 'D"')}
        after = {owner+'/Name': ('text', '', 'A!!!'), owner+'/Hint': ('text', '', 'C!'),
                 owner+'/Index': ('integer', '', 2), '/other/Label': ('text', '', 'D!')}
        options = dict(projection=('pattern', 'lib', 'asc'), version=26, tolerance=0, include_differences=True)
        accepted = compare_conversion(before, after, b'', notice_owners={'asc-text-sanitization': {owner}}, **options)
        self.assertEqual(accepted['accepted'], {'asc-text-sanitization': 1})
        self.assertEqual(accepted['unexplained'], 3)
        self.assertEqual(compare_conversion(before, after, b'', **options)['unexplained'], 4)

    def test_asc_text_rule_preserves_the_unresolved_catalogue_key(self):
        owner = '/Library[1]/Patterns[1]/Pattern[1]/Pattern_CategoryTypes[1]/CategoryType[1]'
        path = owner+'/SubTypeDefinition'
        index = ('integer', '', 8)
        before = ('unresolved', '', {'Index': index, 'Name': ('text', '', 'Wide "')})
        after = ('unresolved', '', {'Index': index, 'Name': ('text', '', 'Wide !')})
        options = dict(projection=('pattern', 'lib', 'asc'), version=26, tolerance=0)
        notice = {'asc-text-sanitization': {owner}}

        checked = compare_conversion({path: before}, {path: after}, b'', notice_owners=notice, **options)
        self.assertEqual(checked['accepted'], {'asc-text-sanitization': 1})
        self.assertEqual(checked['unexplained'], 0)
        self.assertEqual(compare_conversion({path: before}, {path: after}, b'', **options)['unexplained'], 1)
        for replacement in (
            ('unresolved', '', {**after[2], 'Index': ('integer', '', 9)}),
            ('unresolved', '', {**after[2], 'Name': ('text', '', 'Other !')}),
            ('reference', '', '/Library[1]/Categories[1]/Category[1]/Type[1]/Subtype[1]'),
        ):
            with self.subTest(replacement=replacement):
                checked = compare_conversion({path: before}, {path: replacement}, b'', notice_owners=notice, **options)
                self.assertEqual(checked['accepted'], {})
                self.assertEqual(checked['unexplained'], 1)

    def test_asc_encoding_rules_keep_warnings_and_require_the_exact_conversion(self):
        from diptracelib import component

        source = component.new_library('Catalogue')
        categories = source.one('/Library/Categories')
        original = ('Signal \u22642A', 'High power \u22651W "wide"')
        outputs = ('Signal =2A', 'High power =1W !wide!')
        keys = [categories.add('Category', lib.RecordInit('CatalogCategory', fields={'Name': name, 'Index': index}))
                for index, name in enumerate(original, 1)]
        rules = ['asc-text-encoding', 'asc-text-sanitization-and-encoding']
        paths = {key.path+'/Name' for key in keys}
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory)/'catalogue.eli'
            path.write_bytes(serialize(source, format='eli'))
            result, report = check_file(path, formats=['asc'], sequences=['asc,eli'], tolerance=0,
                                        include_differences=True)
        for comparison in (result['results'][0]['cycles'][0]['initial'],
                           result['mixed_cycles'][0]['cycles'][0]['steps'][0]['model']):
            changes = [row for row in comparison['differences'] if row['path'] in paths]
            self.assertEqual([(row['before'], row['after'], row['accepted_by']) for row in changes],
                             list(zip(original, outputs, rules)))
        self.assertTrue({'asc-text-encoding', 'asc-text-sanitization'} <= {note.rule for note in report.warnings})

        owner = keys[1].path
        field, target, other = owner+'/Name', owner+'/Index', keys[0].path+'/Name'
        before = {field: ('text', '', original[1]), target: ('integer', '', 1), other: ('text', '', original[0])}
        after = {field: ('text', '', outputs[1]), target: ('integer', '', 2), other: ('text', '', outputs[0])}
        options = dict(projection=('component', 'eli', 'asc'), version=20, tolerance=0)
        notices = {'asc-text-encoding': {owner}, 'asc-text-sanitization': {owner}}
        checked = compare_conversion(before, after, b'', notice_owners=notices, **options)
        self.assertEqual(checked['accepted'], {rules[1]: 1})
        self.assertEqual(checked['unexplained'], 2)
        self.assertEqual(compare_conversion(before, after, b'', notice_owners={rules[0]: {owner}},
                                            **options)['unexplained'], 3)
        after[field] = ('text', '', 'High power =2W !wide!')
        self.assertEqual(compare_conversion(before, after, b'', notice_owners=notices, **options)['unexplained'], 3)

    def test_unavailable_pad_rule_accepts_only_an_unassigned_pin_named_by_the_writer(self):
        owner = '/Schematic[1]/Components[1]/Part[1]/Pins[1]/Pin[1]'
        pad, number, name = owner+'/Pad', owner+'/Number', owner+'/Name'
        selection = ('integer', '', 2)
        before = {pad: ('unresolved', '', {'Index': selection}), number: selection, name: ('text', '', 'Input')}
        after = {pad: ('null', '', None), number: ('integer', '', -1), name: ('text', '', 'Output')}
        notice_owners = {'unresolved-pad-assignment': {owner}}
        for format in ('asc', 'dch'):
            options = dict(projection=('schematic', 'dchxml', format), version=46, tolerance=0)
            good = compare_conversion(before, after, b'', notice_owners=notice_owners, **options)
            self.assertEqual(good['accepted'], {'unresolved-pad-assignment': 2})
            self.assertEqual(good['unexplained'], 1)
            self.assertEqual(compare_conversion(before, after, b'', **options)['accepted'], {})
            rebound = {**after, pad: ('reference', '', '/Pad[2]')}
            self.assertEqual(compare_conversion(before, rebound, b'', notice_owners=notice_owners, **options)['accepted'], {})

    def test_literal_pad_rule_requires_a_null_reference_before_and_after(self):
        for family, source, destination, rule in (
            ('schematic', 'dchxml', 'dch', 'unresolved-pad-assignment'),
            ('pcb', 'dipxml', 'dip', 'unresolved-cache-pin'),
            ('pcb', 'dipxml', 'asc', 'unresolved-cached-pin'),
            ('pcb', 'dip', 'dipxml', 'unresolved-cached-pin'),
        ):
            with self.subTest(destination=destination):
                root = '/Schematic[1]' if family == 'schematic' else '/Board[1]'
                owner = root+'/CacheLib[1]/Slots[1]/Slot[1]/Definition[1]/Part[1]/Pins[1]/Pin[1]'
                pad, number = owner+'/Pad', owner+'/Number'
                before = {pad: ('null', '', None), number: ('integer', '', 0)}
                after = {pad: ('null', '', None), number: ('integer', '', -1)}
                options = dict(projection=(family, source, destination), version=46, tolerance=0)
                notices = {rule: {owner}}
                good = compare_conversion(before, after, b'', notice_owners=notices, **options)
                self.assertEqual(good['accepted'], {rule: 1})
                self.assertEqual(compare_conversion(before, after, b'', **options)['accepted'], {})
                rebound = {**after, pad: ('reference', '', '/Pad[2]')}
                for original, saved in ((before, rebound), ({**before, pad: rebound[pad]}, after)):
                    checked = compare_conversion(original, saved, b'', notice_owners=notices, **options)
                    self.assertEqual(checked['accepted'], {})
                    self.assertEqual(checked['unexplained'], 2)

    def test_xml_key_rule_checks_direct_and_inherited_pad_targets(self):
        root = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        root.find('Schematic/DesignCache').set('Count', '1')
        root.find('Library/Library/PadStyles').append(ET.fromstring(
            '<PadStyle Name="Main" Type="Surface"><MainStack Shape="rectangle" Width="1" Height="1"/></PadStyle>'))
        root.find('Library/Library/Patterns').append(ET.fromstring(
            '<Pattern PatternStyle="Package" Width="3" Height="1"><Name>Package</Name><DefPad Style="Main"/>'
            '<Pads><Pad Id="17" Style="Main" X="-1" Y="0"><Number>1</Number></Pad>'
            '<Pad Id="1" Style="Main" X="1" Y="0"><Number>2</Number></Pad></Pads>'
            '<Shapes><Shape Id="1" Type="Line" PadId="1"><Points><Point X="-1" Y="0"/>'
            '<Point X="1" Y="0"/></Points></Shape></Shapes>'
            '<Dimensions><Dimension Connected1="Pad" SubObject1="1" Point1="0"/></Dimensions></Pattern>'))
        root.find('Library/Components').append(ET.fromstring(
            '<Component ComponentStyle="Sensor">'
            '<Part><Name>Sensor</Name><PartName>A</PartName><Pins><Pin X="0" Y="0" PadId="1"/></Pins>'
            '<Pattern Style="Package"/><InternalConnections><IntCon X="1" Y="17"/></InternalConnections></Part>'
            '<Part><Name>Sensor</Name><PartName>B</PartName><Pins><Pin X="0" Y="0" PadId="1"/></Pins></Part>'
            '</Component>'))
        before = lib.parse(ET.tostring(root, encoding='utf-8'), format='dchxml')
        written = serialize(before, format='dchxml', version=52)
        options = dict(projection=('schematic', 'dchxml', 'dchxml'), version=52, tolerance=0,
                       include_differences=True)
        rule = 'dchxml-positional-pad-key'
        accepted = compare_conversion(before, lib.parse(written), written, **options)
        self.assertEqual(accepted['accepted'][rule], 3)
        self.assertEqual([x['path'].rpartition('/')[2] for x in accepted['differences']
                          if x['accepted_by'] == rule], ['Id', 'Id', 'Number'])

        # Use the same literal document on both sides, changing only keys.
        original = ET.fromstring(written)
        for pad, key in zip(original.findall('Library/Library/Patterns/Pattern/Pads/Pad'), ('17', '1')):
            pad.set('Id', key)
        for pin in original.findall('Library/Components/Component/Part/Pins/Pin'):
            pin.set('PadId', '1')
        original.find('Library/Library/Patterns/Pattern/Shapes/Shape').set('PadId', '1')
        original.find('Library/Library/Patterns/Pattern/Dimensions/Dimension').set('SubObject1', '1')
        original.find('Library/Components/Component/Part/InternalConnections/IntCon').attrib.update(X='1', Y='17')
        lexical = ET.tostring(original, encoding='utf-8')
        serialization = dict(format='dchxml', family='schematic', tolerance=0, include_differences=True)
        raw = compare_serializations(lexical, written, **serialization)
        self.assertEqual(raw['accepted'], {rule: 8})
        self.assertFalse(raw['needs_review'])
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path, reference = (Path(directory)/name for name in ('input.dchxml', 'reference.dchxml'))
            path.write_bytes(written)
            reference.write_bytes(lexical)
            outcome, _ = check_file(path, references=[reference], version=52, cycles=2)
        comparison, = outcome['results'][0]['references']
        self.assertEqual(comparison['status'], 'accepted')
        self.assertEqual(comparison['model']['accepted'], {rule: 3})
        self.assertEqual(comparison['serialized']['accepted'], {rule: 8})

        extra_user = ET.fromstring(written)
        components = extra_user.find('Library/Components')
        extra = ET.fromstring(ET.tostring(components[0]))
        extra.set('ComponentStyle', 'Extra')
        components.append(extra)
        raw = compare_serializations(lexical, ET.tostring(extra_user, encoding='utf-8'), **serialization)
        self.assertEqual(raw['accepted'], {rule: 8})
        self.assertTrue(any(x['kind'] == 'added' and x['accepted_by'] is None for x in raw['differences']))

        for variant in (0, 1):
            with self.subTest(retargeted_variant=variant):
                changed = ET.fromstring(written)
                changed.find('Library/Components/Component')[variant].find('Pins/Pin').set('PadId', '1')
                bad = ET.tostring(changed, encoding='utf-8')
                result = compare_conversion(before, lib.parse(bad), bad, **options)
                self.assertNotIn(rule, result['accepted'])
                self.assertTrue(result['needs_review'])
                raw = compare_serializations(lexical, bad, **serialization)
                self.assertNotIn(rule, raw['accepted'])
                self.assertTrue(raw['needs_review'])

        changed = ET.fromstring(written)
        changed.find('Library/Library/Patterns/Pattern/Pads/Pad').set('X', '-1.5')
        bad = ET.tostring(changed, encoding='utf-8')
        self.assertNotIn(rule, compare_conversion(before, lib.parse(bad), bad, **options)['accepted'])
        self.assertNotIn(rule, compare_serializations(lexical, bad, **serialization)['accepted'])

    def test_empty_pattern_default_is_accepted_only_at_the_documented_boundaries(self):
        path = '/Library[1]/Patterns[1]/Pattern[1]/Value'
        empty = {path: ('text', '', '')}
        nonempty = {path: ('text', '', 'user default')}
        export = compare({}, empty, tolerance=0, projection=('pattern', 'lib', 'asc'))
        self.assertEqual(export['accepted'], {'standalone-asc-empty-pattern-default': 1})
        save = compare(empty, {}, tolerance=0, projection=('pattern', 'libxml', 'lib'))
        self.assertEqual(save['accepted'], {'standalone-lib-empty-pattern-default': 1})
        for before, after, projection in (
                (nonempty, {}, ('pattern', 'libxml', 'lib')),
                (empty, {}, ('pattern', 'libxml', 'libxml')),
                (empty, {}, ('component', 'elixml', 'eli'))):
            with self.subTest(projection=projection):
                self.assertTrue(compare(before, after, tolerance=0, projection=projection)['needs_review'])

    def test_numeric_maxima_keep_length_and_angle_domains_separate(self):
        before = {'x': ('number', 'shared length', 0), 'angle': ('number', 'radians', 0)}
        after = {'x': ('number', 'shared length', Decimal('.0001')),
                 'angle': ('number', 'radians', Decimal('.0002'))}
        result = compare(before, after, tolerance=Decimal('.001'))
        self.assertEqual(result['maximum_numeric_delta_by_unit'],
                         {'shared length': Decimal('.0001'), 'radians': Decimal('.0002')})

    def test_small_but_accumulating_movement_is_drift(self):
        result = self.simulated(['.0001', '.0002', '.0003'])
        self.assertEqual(result['results'][0]['status'], 'drift')
        self.assertTrue(result['needs_review'])
        self.assertEqual(result['results'][0]['cycles'][-1]['stability']['maximum_numeric_delta_by_unit'],
                         {'unspecified model units': Decimal('.0002')})

    def test_change_in_second_save_can_settle_and_still_require_review(self):
        for positions, observation in ((['.0001', '.0002'], 'unconfirmed'),
                                       (['.0001', '.0002', '.0002'], 'settled')):
            with self.subTest(observation=observation):
                result = self.simulated(positions)
                lane, = result['results']
                self.assertEqual((lane['status'], lane['stability']), ('review', observation))
                self.assertTrue(result['needs_review'])
                self.assertEqual(lane['cycles'][-1]['stability']['unexplained'], 1)
                if observation == 'settled':
                    self.assertEqual(lane['settled_after_cycle'], 2)
                    change = lane['settling_change']
                else:
                    self.assertNotIn('settled_after_cycle', lane)
                    change = lane['first_repeat_change']
                self.assertEqual((change['cycle'], change['step'], change['model']['compared_to_cycle']), (2, 1, 1))
                self.assertEqual(change['model']['unexplained'], 1)

    def test_change_crossing_the_first_save_tolerance_later_is_not_reported_as_settled(self):
        lane, = self.simulated(['0', '.0004', '.0008'], drift_tolerance=Decimal('.0005'))['results']
        self.assertEqual((lane['status'], lane['stability']), ('review', 'unconfirmed'))
        self.assertNotIn('settled_after_cycle', lane)
        change = lane['first_repeat_change']
        self.assertEqual((change['cycle'], change['step'], change['model']['compared_to_cycle']), (3, 1, 1))
        self.assertEqual(change['model']['unexplained'], 1)
        adjacent = lane['cycles'][2]['second_save_comparison']['model']
        self.assertEqual(adjacent['accepted'], {'within-numeric-tolerance': 1})

    def test_return_to_first_saved_value_counts_as_a_later_change(self):
        lane, = self.simulated(['.0001', '.0002', '.0001'])['results']
        self.assertEqual((lane['status'], lane['stability']), ('drift', 'changing'))
        self.assertEqual(lane['cycles'][-1]['stability']['counts'], {})
        change = lane['later_change']
        self.assertEqual((change['cycle'], change['step'], change['model']['compared_to_cycle']), (3, 1, 2))
        item, = change['model']['examples']
        self.assertEqual((item['path'], item['before'], item['after']), ('x', Decimal('.0002'), Decimal('.0001')))

    def test_adjacent_model_change_can_exceed_tolerance_within_both_anchor_bounds(self):
        lane, = self.simulated(['0', '.0004', '-.0004'], drift_tolerance=Decimal('.0005'),
                               include_differences=True)['results']
        self.assertEqual((lane['status'], lane['stability']), ('drift', 'changing'))
        for cycle in lane['cycles'][1:]:
            self.assertEqual(cycle['stability']['accepted'], {'within-numeric-tolerance': 1})
        adjacent = lane['cycles'][2]['second_save_comparison']['model']
        self.assertEqual(adjacent['compared_to_cycle'], 2)
        change, = adjacent['differences']
        self.assertEqual((change['before'], change['after'], change['delta'], change['accepted_by']),
                         (Decimal('.0004'), Decimal('-.0004'), Decimal('.0008'), None))

    def test_accepted_changes_on_later_saves_are_reported(self):
        lane, = self.simulated(['0', '.0002', '.0004'], drift_tolerance=Decimal('.0005'))['results']
        self.assertEqual((lane['status'], lane['stability']), ('rounding', 'stable'))
        self.assertEqual(lane['cycles'][0]['initial']['counts'], {})
        self.assertEqual(lane['cycles'][2]['second_save_comparison']['model']['accepted'],
                         {'within-numeric-tolerance': 1})

    def test_extra_saves_distinguish_late_settling_from_oscillation(self):
        outputs = (('.0003', 'settled'), ('.0002', 'changing'))
        for last, outcome in outputs:
            with self.subTest(outcome=outcome):
                result = self.simulated(['.0001', '.0002', '.0003', last])
                lane, = result['results']
                self.assertEqual(lane['stability'], outcome)
                self.assertTrue(result['needs_review'])
                if outcome == 'settled':
                    self.assertEqual(lane['status'], 'review')
                    self.assertEqual(lane['settled_after_cycle'], 3)
                    self.assertEqual(lane['settling_change']['cycle'], 3)
                    self.assertEqual(lane['cycles'][-1]['stability']['unexplained'], 1)
                else:
                    self.assertEqual(lane['status'], 'drift')
                    self.assertEqual(lane['later_change']['cycle'], 3)

    def test_extra_saves_check_late_settling_in_serialization(self):
        result = self.simulated(['0', '0', '0', '0'],
                                payloads=[b'initial', b'first change', b'second change', b'second change'],
                                target='dch')
        lane, = result['results']
        self.assertEqual((lane['status'], lane['stability'], lane['settled_after_cycle']), ('review', 'settled', 3))
        self.assertTrue(lane['settling_change']['serialized']['unexplained'])
        self.assertTrue(lane['cycles'][-1]['serialized']['unexplained'])

    def test_report_keeps_each_adjacent_model_and_byte_change_after_the_first(self):
        result = self.simulated(['0', '1', '2', '1'], payloads=[b'file', b'fale', b'fole', b'fale'],
                                target='dch', include_differences=True)
        lane, = result['results']
        self.assertEqual((lane['status'], lane['later_change']['cycle']), ('drift', 3))
        self.assertNotIn('differences', lane['later_change']['model'])
        self.assertNotIn('differences', lane['later_change']['serialized'])
        third, fourth = lane['cycles'][2:]
        for comparison, a, b, old_hex, new_hex in (
            (third['second_save_comparison'], 1, 2, '61', '6f'),
            (fourth['previous_save_comparison'], 2, 1, '6f', '61'),
        ):
            model, = comparison['model']['differences']
            serialized, = comparison['serialized']['differences']
            self.assertEqual((model['before'], model['after']), (a, b))
            self.assertEqual((serialized['before'], serialized['after']), (old_hex, new_hex))
            self.assertIsNone(model['accepted_by'])
            self.assertIsNone(serialized['accepted_by'])

    def test_serialized_changes_are_checked_when_the_model_is_stable(self):
        for last, outcome in ((b'changed', ('review', 'settled')), (b'different', ('drift', 'changing'))):
            with self.subTest(last=last):
                result = self.simulated(['0', '0', '0'], payloads=[b'file', b'changed', last], target='dch')
                lane, = result['results']
                self.assertEqual((lane['status'], lane['stability']), outcome)
                self.assertEqual(lane['cycles'][-1]['stability']['counts'], {})
                self.assertTrue(result['needs_review'])

    def test_settling_comparison_keeps_the_accepted_second_save_difference(self):
        header = b'<Source Type="DipTrace-Schematic" Version="4.3.0.5">'
        payloads = [header + body + b'</Source>' for body in (
            b'<Schematic Name="before"/>', b'<Schematic Name="after"/>',
            b'<!-- reviewed --><Schematic Name="after"/>',
        )]
        result = self.simulated(['0', '0', '0'], payloads=payloads, target='dchxml', include_differences=True)
        lane, = result['results']
        self.assertEqual((lane['status'], lane['stability']), ('review', 'settled'))
        third = lane['cycles'][2]
        self.assertEqual(third['serialized']['unexplained'], 1)
        evidence = third['second_save_comparison']['serialized']
        self.assertEqual(evidence['accepted'], {'xml-comment-presentation': 1})
        row, = evidence['differences']
        self.assertEqual(row['accepted_by'], 'xml-comment-presentation')

    def test_adjacent_accepted_wire_only_changes_are_reported(self):
        header = b'<Source Type="DipTrace-Schematic" Version="4.3.0.5">'
        payloads = [header + body + b'<Schematic/></Source>' for body in (
            b'', b'<!-- second -->', b'<!-- third -->',
        )]
        lane, = self.simulated(['0', '0', '0'], payloads=payloads, target='dchxml',
                               include_differences=True)['results']
        self.assertEqual((lane['status'], lane['stability']), ('accepted', 'stable'))
        evidence = lane['cycles'][2]['second_save_comparison']['serialized']
        self.assertEqual(evidence['accepted'], {'xml-comment-presentation': 1})
        row, = evidence['differences']
        self.assertEqual((row['before'], row['after']), ((0, ' second '), (0, ' third ')))

    def test_repeat_structure_reuses_only_an_identical_comparison(self):
        header = b'<Source Type="DipTrace-Schematic" Version="4.3.0.5">'
        a, b, c = [header + b'<Schematic Name="'+name+b'"/></Source>' for name in (b'a', b'b', b'c')]
        with patch('apps.diptrace_check.check.compare_serializations', wraps=compare_serializations) as raw:
            result = self.simulated(['0', '0', '0', '0'], payloads=[a, b, b, c], target='dchxml', include_differences=True)
        lane, = result['results']
        self.assertEqual(lane['stability'], 'changing')
        self.assertEqual(lane['later_change']['cycle'], 4)
        second, third = lane['cycles'][1:3]
        self.assertEqual(second['serialized'], third['serialized'])
        self.assertEqual([call.args for call in raw.call_args_list], [(a, b), (a, c)])

        with patch('apps.diptrace_check.check.compare_serializations', wraps=compare_serializations) as raw:
            self.simulated(['0', '.1', '0'], payloads=[a, b, b], target='dchxml')
        self.assertEqual([call.kwargs['model_equal'] for call in raw.call_args_list], [False, True])

    def test_exact_wire_repeats_reuse_bytes_and_still_reopen_each_save(self):
        header = b'<Source Type="DipTrace-Schematic" Version="4.3.0.5">'
        first = header + b'<Schematic Name="first"/></Source>'
        mixed = header + b'<Schematic Name="mixed"/></Source>'
        changed = header + b'<Schematic Name="changed"/></Source>'
        original_wire = b'file'
        writes = [first, memoryview(first).tobytes(), changed,
                  memoryview(original_wire).tobytes(), mixed,
                  memoryview(original_wire).tobytes(), memoryview(mixed).tobytes(),
                  memoryview(original_wire).tobytes(), changed]
        original = SimpleNamespace(validate=lambda: None)
        parsed = []

        def reopen(wire, **kwargs):
            parsed.append(wire)
            return SimpleNamespace(validate=lambda: None)

        with patch('pathlib.Path.read_bytes', return_value=original_wire), \
             patch('diptracelib.input_identity', return_value=SimpleNamespace(format='dch', version=46)), \
             patch('diptracelib.read', return_value=original), \
             patch('diptracelib.document_family', return_value='schematic'), \
             patch('diptracelib.serialize', side_effect=writes), \
             patch('diptracelib.parse', side_effect=reopen), \
             patch('apps.diptrace_check.comparison.snapshot', return_value={}):
            result, _ = check_file('unused', formats=['dchxml'], sequences=['dch@46,dchxml@46'])

        self.assertIsNot(writes[1], first)
        self.assertIsNot(writes[7], mixed)
        expected = [first, first, changed, original_wire, mixed, original_wire, mixed, original_wire, changed]
        self.assertEqual(len(parsed), len(expected))
        for actual, anchor in zip(parsed, expected, strict=True):
            self.assertIs(actual, anchor)
        self.assertEqual(result['results'][0]['stability'], 'changing')
        self.assertEqual(result['mixed_cycles'][0]['stability'], 'changing')

    def test_mixed_cycles_distinguish_initial_cache_expansion_from_growth(self):
        def model(count):
            return SimpleNamespace(count=count, validate=lambda: None)

        def facts(document):
            return {f'/Schematic/CacheLib/Slots/Slot[{index}]/@record': ('record', '', 'LibrarySlot')
                    for index in range(1, document.count + 1)}

        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            source = Path(directory)/'design.dch'
            source.write_bytes(serialize(new_schematic(), format='dch'))
            for counts, outcome, repeated in (
                    ([1, 2, 2, 2, 2, 2], ('review', 'settled'), ({}, {})),
                    ([1, 2, 2, 3, 3, 4], ('drift', 'changing'), ({'added': 1}, {'added': 2})),
                    ([1, 2, 2, 2, 2, 3, 2, 3], ('review', 'settled'), ({}, {'added': 1})),
                    ([1, 2, 2, 2, 2, 3, 4, 3], ('drift', 'changing'), ({}, {'added': 1}))):
                with self.subTest(outcome=outcome), \
                     patch('diptracelib.read', return_value=model(1)), \
                     patch('diptracelib.document_family', return_value='schematic'), \
                     patch('diptracelib.serialize', return_value=b'unchanged wire bytes'), \
                     patch('diptracelib.parse', side_effect=map(model, counts)), \
                     patch('apps.diptrace_check.comparison.snapshot', side_effect=facts):
                    result, _ = check_file(source, sequences=['dch@46,dchxml@46'], cycles=len(counts)//2,
                                           include_differences=True)
                    lane, = result['mixed_cycles']
                    self.assertEqual((lane['status'], lane['stability']), outcome)
                    self.assertTrue(result['needs_review'])
                    self.assertEqual(lane['sequence'], [{'format': 'dch', 'version': 46}, {'format': 'dchxml', 'version': 46}])
                    first, second, third = lane['cycles'][:3]
                    self.assertEqual(first['steps'][0]['model']['counts'], {})
                    initial = first['steps'][1]['model']
                    self.assertEqual(initial['counts'], {'added': 1})
                    self.assertEqual(initial['unexplained'], 1)
                    self.assertEqual(second['steps'][1]['model']['counts'], repeated[0])
                    self.assertEqual(third['steps'][1]['model']['counts'], repeated[1])
                    if len(counts) == 6 and outcome[1] == 'settled':
                        change = lane['settling_change']
                        self.assertEqual((change['cycle'], change['step'], lane['settled_after_cycle']), (2, 1, 2))
                        self.assertEqual(change['model']['compared_to_cycle'], 1)
                    if len(counts) == 8 and outcome[1] == 'settled':
                        change = lane['settling_change']
                        self.assertEqual((change['cycle'], change['step'], lane['settled_after_cycle']), (3, 2, 3))
                    if len(counts) == 8 and outcome[1] == 'changing':
                        previous = lane['cycles'][3]['steps'][0]['previous_save_comparison']['model']
                        self.assertEqual((previous['compared_to_cycle'], previous['unexplained']), (3, 2))

    def test_schematic_reverse_reference_checks_geometric_text_defaults(self):
        root = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        root.find('Schematic/DesignCache').set('Count', '1')
        root.find('Library/Library/PadStyles').append(ET.fromstring(
            '<PadStyle Name="Main" Type="Surface"><MainStack Shape="rectangle" Width="1" Height="1"/></PadStyle>'))
        root.find('Library/Library/Patterns').append(ET.fromstring(
            '<Pattern PatternStyle="Package"><Name>Package</Name><DefPad Style="Main"/>'
            '<Shapes><Shape Id="1" Type="Polyline" LineWidth="0.150012"><Points><Point X="0" Y="0"/>'
            '<Point X="1.0000123" Y="0"/><Point X="1" Y="1"/></Points></Shape></Shapes></Pattern>'))
        root.find('Library/Components').append(ET.fromstring(
            '<Component ComponentStyle="Sensor"><Part RefDes="U"><Name>Sensor</Name><Pattern Style="Package"/>'
            '<Shapes><Shape Type="Line" LineWidth="0.7500366"><Points><Point X="0" Y="0"/>'
            '<Point X="1.0000123" Y="0"/></Points></Shape>'
            '<Shape Type="Text" FontVector="Y" FontSize="6"><Points><Point X="0" Y="0"/>'
            '</Points><Lines><Item>Input</Item></Lines></Shape></Shapes></Part></Component>'))
        root.find('Schematic/Components').append(ET.fromstring(
            '<Part Id="1" ComponentStyle="Sensor" Sheet="0" Group="0" Angle="4.71238898038469"><RefDes>U1</RefDes></Part>'))
        groups = root.find('Schematic/Groups')
        if groups is None:
            groups = ET.SubElement(root.find('Schematic'), 'Groups')
        ET.SubElement(groups, 'Group', Id='0')
        sheet = root.find('Schematic/Shapes')
        if sheet is None:
            sheet = ET.SubElement(root.find('Schematic'), 'Shapes')
        for y in ('1', '2'):
            sheet.append(ET.fromstring(
                f'<Shape Type="Line" Sheet="0" LineWidth="1"><Points><Point X="0" Y="{y}"/>'
                f'<Point X="1" Y="{y}"/></Points></Shape>'))
        sheet[-1].set('FontSize', '6')
        sheet[-1].set('Group', '0')
        xml = ET.tostring(root, encoding='utf-8')
        model = lib.parse(xml, format='dchxml')
        dch = serialize(model, format='dch', version=46)
        reference = lib.parse(dch, format='dch')
        part_scope = '/Schematic/CacheLib/Slots/Slot/Definition/Part'
        symbol = reference.one(part_scope+'/Shapes').child('Shape', 0)
        placed = reference.one('/Schematic/Components/Part')
        placed_symbol = placed.one('Shapes').child('Shape', 0)
        grid_rule = 'schematic-dch-symbol-drawing-grid'
        altered = reference.clone()
        altered.one(symbol.path+'/Points_New/pt[2]')['X'] = 1.0001
        altered.one(placed.path)['X'] += 0.1
        unverified = compare_conversion(model, altered, dch, projection=('schematic', 'dchxml', 'dch'),
                                        version=46, tolerance=0, include_differences=True)
        self.assertNotIn(grid_rule, unverified['accepted'])

        binary_input = reference.clone()
        vertex_path = symbol.path+'/Points_New[1]/pt[2]'
        binary_input.one(vertex_path)['X'] += .0000123

        def binary_grid(before, after):
            comparison = compare_conversion(before, after, dch, projection=('schematic', 'dch', 'dch'),
                                            version=46, tolerance=0, include_differences=True)
            return {row['path']: row['accepted_by'] for row in comparison['differences']}

        self.assertEqual(binary_grid(binary_input, reference)[vertex_path+'/X'], grid_rule)
        self.assertIsNone(binary_grid(binary_input, altered)[vertex_path+'/X'])
        close = binary_input.clone()
        close.one(vertex_path)['X'] = .0000123
        collapsed = reference.clone()
        collapsed.one(vertex_path)['X'] = 0.
        self.assertIsNone(binary_grid(close, collapsed)[vertex_path+'/X'])

        text_path = reference.one(part_scope+'/Shapes').child('Shape', 1).path
        text_anchor = text_path+'/Points_New[1]/pt[1]'
        shifted_text = reference.clone()
        shifted_text.one(text_anchor)['X'] += .0000123
        self.assertEqual(binary_grid(shifted_text, reference)[text_anchor+'/X'],
                         grid_rule)
        changed_text = reference.clone()
        changed_text.one(text_path+'/TextLine/pt[1]')['Text'] = 'Different'
        self.assertIsNone(binary_grid(shifted_text, changed_text)[
            text_anchor+'/X'])

        group = placed['GroupRef']
        group.update({'X': group['X'] + 8., 'Y': group['Y'] - 3.})
        footprint = reference.one('/Schematic/CacheLib/Slots/Slot/Definition/Pattern/Shapes').child('Shape', 1)
        for drawing in (symbol, placed_symbol):
            drawing.update(dict(FontName='Tahoma', FontSize=10., FontWidth=-2., TextVert=-1, TextHorz=-1, TextAlign=-1))
        footprint.update(dict(FontSize=0., FontWidth=0., VectorFont=False, FontScale=0., LineSpacing=0.))
        text = reference.one(part_scope+'/Shapes').child('Shape', 1)
        text['FontSize'] = 10.
        sheet_defaults, explicit_sheet_font = reference.select('/Schematic/Shapes/Shape')
        for shape in (sheet_defaults, explicit_sheet_font):
            shape.update(dict(FontSize=10., FontWidth=-2., TextVert=-1, TextHorz=-1, TextAlign=-1))
        rule = 'schematic-dch-geometric-text-default'

        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory)/'source.dchxml'
            path.write_bytes(xml)
            binary = Path(directory)/'source.dch'
            binary.write_bytes(dch)
            variants = ('defaults', 'moved', 'renamed', 'unknown', 'footprint-moved', 'stroke', 'reframed',
                        'reoriented', 'regrouped')
            paths = [Path(directory)/f'{kind}.dch' for kind in variants]
            paths[0].write_bytes(serialize(reference, format='dch', version=46))
            for target in paths[1:]:
                modified = reference.clone()
                drawing = modified.one(symbol.path)
                if target.stem == 'moved':
                    drawing.one('Points_New').child('pt', 1)['X'] = 20.
                elif target.stem == 'footprint-moved':
                    modified.one(footprint.path+'/Points_New/pt[2]')['X'] = 3.0001
                elif target.stem == 'stroke':
                    modified.one(footprint.path)['Width'] += .0001
                elif target.stem == 'reframed':
                    modified.one(footprint.path).parent.parent['OriginX'] = 0.1
                elif target.stem == 'reoriented':
                    modified.one(placed.path)['Angle'] = 180.
                elif target.stem == 'regrouped':
                    modified.one(placed.path)['GroupRef'] = None
                elif target.stem == 'renamed':
                    modified.one(part_scope)['Name'] = 'another definition'
                else:
                    drawing['FontSize'] = 11.
                target.write_bytes(serialize(modified, format='dch', version=46))
            result, _ = check_file(path, formats=['dch'], references=paths, cycles=2, include_differences=True)
            binary_result, _ = check_file(binary, references=[paths[0]], cycles=2)

        compared = {Path(row['path']).stem: row for row in result['results'][0]['references']}
        facts = compared['defaults']['model']['differences']
        self.assertEqual(compared['defaults']['model']['accepted'][rule], 22)
        accepted = {fact['path']: fact['accepted_by'] for fact in facts}
        self.assertEqual(accepted[sheet_defaults.path+'/FontSize'], rule)
        self.assertEqual(accepted[footprint.path+'/FontSize'], rule)
        self.assertEqual(accepted[symbol.path+'/FontSize'], rule)
        self.assertEqual(accepted[placed_symbol.path+'/FontSize'], rule)
        self.assertIsNone(accepted[group.path+'/X'])
        self.assertIsNone(accepted[group.path+'/Y'])
        first_save = result['results'][0]['cycles'][0]['initial']['differences']
        rounded = {row['path']: row for row in first_save}
        for drawing_path, field in ((symbol.path, 'PenWidth'), (symbol.path, 'Points_New[1]/pt[2]/X'),
                                    (footprint.path, 'Width')):
            row = rounded[drawing_path+'/'+field]
            self.assertNotEqual(row['before'], row['after'])
            self.assertEqual(row['after'], round(row['before'], 4))
        self.assertEqual(rounded[placed.path+'/Angle']['accepted_by'], 'schematic-placement-angle-grid')
        self.assertEqual(rounded[symbol.path+'/PenWidth']['accepted_by'], grid_rule)
        self.assertEqual(rounded[symbol.path+'/Points_New[1]/pt[2]/X']['accepted_by'], grid_rule)
        self.assertEqual(rounded[placed_symbol.path+'/PenWidth']['accepted_by'], grid_rule)
        self.assertIsNone(accepted[text.path+'/FontSize'])
        self.assertIsNone(accepted[explicit_sheet_font.path+'/FontSize'])
        self.assertTrue(compared['defaults']['serialized']['needs_review'])
        for key in ('moved', 'renamed', 'unknown'):
            with self.subTest(key=key):
                facts = compared[key]['model']['differences']
                self.assertTrue(any(fact['path'] == symbol.path+'/FontSize' and fact['accepted_by'] is None
                                    for fact in facts))
        moved = {row['path']: row['accepted_by'] for row in compared['footprint-moved']['model']['differences']}
        self.assertIsNone(moved[footprint.path+'/FontSize'])
        self.assertIsNone(moved[footprint.path+'/Points_New[1]/pt[2]/X'])
        changed_stroke = {row['path']: row['accepted_by'] for row in compared['stroke']['model']['differences']}
        self.assertIsNone(changed_stroke[footprint.path+'/FontSize'])
        self.assertIsNone(changed_stroke[footprint.path+'/Width'])
        reframed = {row['path']: row['accepted_by'] for row in compared['reframed']['model']['differences']}
        self.assertIsNone(reframed[footprint.path+'/FontSize'])
        reoriented = {row['path']: row['accepted_by'] for row in compared['reoriented']['model']['differences']}
        self.assertIsNone(reoriented[placed_symbol.path+'/FontSize'])
        regrouped = {row['path']: row['accepted_by'] for row in compared['regrouped']['model']['differences']}
        self.assertIsNone(regrouped[placed_symbol.path+'/FontSize'])
        self.assertNotIn(rule, binary_result['results'][0]['references'][0]['model']['accepted'])

    def test_schematic_reverse_reference_checks_unused_sheet_drawing_defaults(self):
        root = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        design = root.find('Schematic')
        shapes = design.find('Shapes')
        if shapes is None:
            shapes = ET.SubElement(design, 'Shapes')
        shapes.extend(ET.fromstring('''<Shapes>
            <Shape Type="Rectangle" Color="2241348" LineWidth="0.150012">
                <Points><Point X="1.0000123" Y="-1"/><Point X="4" Y="-3"/></Points>
            </Shape>
            <Shape Type="Text" FontColor="3456" Angle="1.5708">
                <Points><Point X="2" Y="-5"/></Points><TextLines><TextLine>Note</TextLine></TextLines>
            </Shape>
            <Shape Type="Line" PictureWidth="0" FontSize="6" Color="17" LineWidth="0.2">
                <Points><Point X="1" Y="-7"/><Point X="4" Y="-7"/></Points>
            </Shape>
            <Shape Type="Picture" PictureWidth="2" PictureHeight="3">
                <Points><Point X="7" Y="-8"/></Points>
            </Shape>
        </Shapes>'''))
        source = ET.tostring(root, encoding='utf-8')
        dch = serialize(lib.parse(source), format='dch', version=46)
        reference = lib.parse(dch)
        rectangle, label, explicit, picture = reference.select('/Schematic/Shapes/Shape')
        for drawing in (rectangle, label, explicit):
            drawing.update(dict(Picture_Width=1., Picture_Height=1., Picture_Proportions=True))
        for drawing in (rectangle, explicit):
            drawing.update(dict(FontColor=0xC0C0C0, FontSize=10., FontWidth=-2.,
                                TextVert=-1, TextHorz=-1, TextAlign=-1))
        label.update(dict(Color=0x8A8A8A, BrushColor=0x8A8A8A, PenWidth=1.))
        picture['Picture_Width'] = 1.

        changed = reference.clone()
        changed.one(rectangle.path+'/Points_New/pt[2]')['X'] += .0001
        changed.one(label.path)['FontColor'] = 3457
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory)/'source.dchxml'
            path.write_bytes(source)
            canonical, different = (Path(directory)/f'{stem}.dch' for stem in ('defaults', 'changed'))
            canonical.write_bytes(serialize(reference, format='dch', version=46))
            different.write_bytes(serialize(changed, format='dch', version=46))
            result, _ = check_file(path, formats=['dch'], references=[canonical, different], cycles=3,
                                   include_differences=True)
            shapes.find("Shape[@Type='Text']").set('Angle', '1.3')
            path.write_bytes(ET.tostring(root, encoding='utf-8'))
            angled, _ = check_file(path, formats=['dch'], references=[canonical], cycles=2, include_differences=True)

        normal, modified = result['results'][0]['references']
        unused = 'schematic-dch-unused-sheet-drawing-default'
        font = 'schematic-dch-geometric-text-default'
        self.assertEqual(normal['model']['accepted'], {unused: 9, font: 6})
        self.assertTrue(normal['serialized']['needs_review'])
        accepted = {d['path']: d['accepted_by'] for d in normal['model']['differences']}
        self.assertEqual(accepted[rectangle.path+'/Picture_Height'], unused)
        self.assertEqual(accepted[label.path+'/PenWidth'], unused)
        self.assertEqual(accepted[rectangle.path+'/FontColor'], font)
        self.assertIsNone(accepted[explicit.path+'/FontSize'])
        self.assertIsNone(accepted[explicit.path+'/Picture_Width'])
        self.assertIsNone(accepted[picture.path+'/Picture_Width'])
        modified_values = {d['path']: d['accepted_by'] for d in modified['model']['differences']}
        self.assertIsNone(modified_values[rectangle.path+'/Picture_Height'])
        self.assertIsNone(modified_values[label.path+'/PenWidth'])
        first_save = result['results'][0]['cycles'][0]['initial']['differences']
        first_save_rules = {d['path']: d['accepted_by'] for d in first_save}
        self.assertEqual(first_save_rules[label.path+'/TextAngle'], 'schematic-dch-sheet-drawing-grid')
        self.assertEqual(first_save_rules[rectangle.path+'/PenWidth'], 'schematic-dch-sheet-drawing-grid')
        angle_reference = angled['results'][0]['references'][0]
        angle_values = {d['path']: d['accepted_by'] for d in angle_reference['model']['differences']}
        self.assertIsNone(angle_values[label.path+'/PenWidth'])
        arbitrary_save = angled['results'][0]['cycles'][0]['initial']['differences']
        self.assertIsNone(next(d['accepted_by'] for d in arbitrary_save if d['path'] == label.path+'/TextAngle'))

    def test_schematic_xml_checks_unused_picture_defaults_on_the_same_sheet_drawing(self):
        version = 46
        root = ET.fromstring(serialize(new_schematic(), format='dchxml', version=version))
        shapes = ET.SubElement(root.find('Schematic'), 'Shapes')
        shapes.extend(ET.fromstring('''<Shapes>
            <Shape Type="Line"><Points><Point X="1" Y="-1"/><Point X="4" Y="-1"/></Points></Shape>
            <Shape Type="Rectangle"><Points><Point X="1" Y="-3"/><Point X="4" Y="-5"/></Points></Shape>
            <Shape Type="Picture"><Points><Point X="1" Y="-7"/></Points></Shape>
        </Shapes>'''))
        authored = lib.parse(ET.tostring(root, encoding='utf-8'))
        line, rectangle, picture = authored.select('/Schematic/Shapes/Shape')
        for drawing in (line, rectangle, picture):
            drawing.update({'Picture_Width': 1., 'Picture_Height': 1., 'Picture_Proportions': True})
        rectangle['Picture_Width'] = 2.
        source = serialize(authored, format='dch', version=version)
        original = lib.parse(source)

        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory)/'source.dch'
            path.write_bytes(source)
            checked, _ = check_file(path, formats=['dchxml'], version=version, include_differences=True)

        rule = 'schematic-xml-unused-sheet-picture-default'
        initial = checked['results'][0]['cycles'][0]['initial']
        accepted = {d['path']: d['accepted_by'] for d in initial['differences']}
        for field in ('Picture_Width', 'Picture_Height', 'Picture_Proportions'):
            self.assertEqual(accepted[line.path+'/'+field], rule)
            self.assertIsNone(accepted[rectangle.path+'/'+field])
        self.assertNotIn(picture.path+'/Picture_Width', accepted)

        generated = ET.fromstring(serialize(original, format='dchxml', version=version))
        wire_line = generated.find('Schematic/Shapes/Shape[@Type="Line"]')
        vertex = wire_line.find('Points/Point[2]')
        for element, attribute, replacement in ((vertex, 'X', '5'), (wire_line, 'PictureWidth', '0')):
            with self.subTest(attribute=attribute):
                previous = element.get(attribute)
                element.set(attribute, replacement)
                data = ET.tostring(generated, encoding='utf-8')
                changed = compare_conversion(original, lib.parse(data), data, projection=('schematic', 'dch', 'dchxml'),
                                             version=version, tolerance=0, include_differences=True)
                if previous is None:
                    del element.attrib[attribute]
                else:
                    element.set(attribute, previous)
                self.assertNotIn(rule, changed['accepted'])

    def test_schematic_xml_reports_stored_text_on_a_geometric_sheet_drawing(self):
        version = 46
        root = ET.fromstring(serialize(new_schematic(), format='dchxml', version=version))
        shapes = ET.fromstring('''<Shapes><Shape Type="Rectangle">
            <Points><Point X="1" Y="-1"/><Point X="4" Y="-3"/></Points>
            <TextLines><TextLine>Stored note</TextLine></TextLines>
        </Shape><Shape Type="Text">
            <Points><Point X="1" Y="-5"/></Points>
            <TextLines><TextLine>Visible note</TextLine></TextLines>
        </Shape><Shape Type="Line">
            <Points><Point X="1" Y="-7"/><Point X="4" Y="-7"/></Points>
            <TextLines><TextLine/></TextLines>
        </Shape></Shapes>''')
        root.find('Schematic').append(shapes)
        source = serialize(lib.parse(ET.tostring(root, encoding='utf-8')), format='dch', version=version)
        original = lib.parse(source)
        drawing = original.one('/Schematic/Shapes/Shape[1]')
        self.assertEqual(drawing.one('TextLine/pt')['Text'], 'Stored note')

        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory)/'source.dch'
            path.write_bytes(source)
            checked, report = check_file(path, formats=['dchxml'], version=version, include_differences=True)

        rule = 'non-text-drawing-content'
        warning, = (notice for notice in report.warnings if notice.rule == rule)
        self.assertEqual(warning.paths, (drawing.path,))
        initial = checked['results'][0]['cycles'][0]['initial']
        omitted, = (d for d in initial['differences'] if d['path'] == drawing.path+'/TextLine[1]/pt[1]/Text')
        self.assertEqual((omitted['before'], omitted['after'], omitted['accepted_by']), ('Stored note', None, rule))

        generated = ET.fromstring(serialize(original, format='dchxml', version=version, report=lib.ConversionReport()))
        self.assertEqual(generated.findtext('Schematic/Shapes/Shape[@Type="Text"]/TextLines/TextLine'), 'Visible note')
        generated.find('Schematic/Shapes/Shape[@Type="Rectangle"]/Points/Point[2]').set('X', '5')
        data = ET.tostring(generated, encoding='utf-8')
        changed = compare_conversion(original, lib.parse(data), data, projection=('schematic', 'dch', 'dchxml'),
                                     version=version, notice_owners={rule: {drawing.path}}, tolerance=0)
        self.assertNotIn(rule, changed['accepted'])

    def test_schematic_xml_checks_geometric_symbol_text_slots_and_exact_vertex_units(self):
        root = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        root.find('Schematic/DesignCache').set('Count', '1')
        root.find('Library/Components').append(ET.fromstring(
            '<Component ComponentStyle="Sensor"><Part RefDes="U"><Name>Sensor</Name><Shapes>'
            '<Shape Type="Line" LineWidth="1"><Points><Point X="0" Y="0"/><Point X="1" Y="1"/>'
            '</Points></Shape><Shape Type="Text" FontVector="Y" FontSize="6">'
            '<Points><Point X="0" Y="0"/></Points><Lines><Item>Input</Item></Lines></Shape>'
            '</Shapes></Part></Component>'))
        placed = ET.SubElement(root.find('Schematic/Components'), 'Part', Id='1', Sheet='0',
                               ComponentStyle='Sensor', Angle=str(pi / 2.))
        ET.SubElement(placed, 'RefDes').text = 'U1'
        scope = '/Schematic/CacheLib/Slots/Slot/Definition/Part/Shapes/Shape'
        model = lib.parse(ET.tostring(root, encoding='utf-8'), format='dchxml')
        symbol, label = model.select(scope)
        placed_line = model.one('/Schematic/Components/Part/Shapes/Shape[1]')
        for drawing in (symbol, placed_line):
            drawing.update(dict(FontSize=0., FontWidth=0., FontScale=0., VectorFont=False, PenWidth=0.9525,
                                TextVert=-1, TextHorz=-1, TextAlign=-1, TextAngle=pi))
        symbol.child('Points_New').child('pt', 1).update(dict(X=0.9525, Y=-0.9525))
        symbol.child('TextLine').add('pt', lib.RecordInit('TextLine', fields={'Text': ''}))
        source = lib.parse(serialize(model, format='dch', version=46), format='dch')
        context = lib.export_context('dchxml', family='schematic', units='inch')
        wire = serialize(source, format='dchxml', version=46, context=context)
        saved = lib.parse(wire, format='dchxml')
        text_rule = 'schematic-xml-geometric-symbol-text-default'
        units_rule = 'schematic-xml-symbol-vertex-units'
        vertex = symbol.path+'/Points_New[1]/pt[2]/X'
        width = symbol.path+'/PenWidth'

        def compared(before, after):
            result = compare_conversion(model_state(before), model_state(after), wire, version=46,
                projection=('schematic', 'dch', 'dchxml'), tolerance=0, include_differences=True)
            return {row['path']: row['accepted_by'] for row in result['differences']}

        measured = compared(source, saved)
        self.assertEqual(measured[vertex], units_rule)
        self.assertEqual(measured[width], 'schematic-xml-symbol-stroke-units')
        self.assertEqual(measured[symbol.path+'/FontSize'], text_rule)
        self.assertEqual(measured[symbol.path+'/TextLine[1]/pt[1]/Text'], text_rule)
        self.assertEqual(saved.one(symbol.path)['TextAngle'], 0.)
        self.assertEqual(measured[symbol.path+'/TextAngle'], text_rule)
        self.assertEqual(saved.one(placed_line.path)['TextAngle'], pi / 2.)
        self.assertEqual(measured[placed_line.path+'/TextAngle'], text_rule)

        changed = saved.clone()
        changed.one(symbol.path).child('Points_New').child('pt', 1)['X'] += 0.00001
        changed.one(label.path)['FontSize'] = 7.
        measured = compared(source, changed)
        self.assertIsNone(measured[vertex])
        self.assertIsNone(measured[width])
        self.assertIsNone(measured[symbol.path+'/FontSize'])
        self.assertIsNone(measured[label.path+'/FontSize'])
        self.assertIsNone(measured[symbol.path+'/TextAngle'])

        changed = saved.clone()
        changed.one(symbol.path)['PenWidth'] += 0.00001
        measured = compared(source, changed)
        self.assertIsNone(measured[width])
        self.assertIsNone(measured[symbol.path+'/FontSize'])

        supplied = source.clone()
        supplied.one(symbol.path).child('TextLine').child('pt', 0)['Text'] = 'Authored text'
        self.assertIsNone(compared(supplied, saved)[symbol.path+'/TextLine[1]/pt[1]/Text'])

        changed = saved.clone()
        changed.one(placed_line.path)['TextAngle'] = 0.
        self.assertIsNone(compared(source, changed)[placed_line.path+'/TextAngle'])

    def test_schematic_xml_drawing_presets_require_the_same_footprint_geometry_and_frame(self):
        root = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        root.find('Schematic/DesignCache').set('Count', '1')
        root.find('Library/Library/PadStyles').append(ET.fromstring(
            '<PadStyle Name="Main" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        root.find('Library/Library/Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Package" Type="Free"><Name>Package</Name><DefPad Style="Main"/>
            <Pads><Pad Id="1" Style="Main" X="0" Y="0"><Number>1</Number></Pad></Pads>
            <Shapes>
              <Shape Id="1" Type="Line" Layer="Top Silk" LineWidth="1">
                <Points><Point X="0" Y="0"/><Point X="1" Y="1"/></Points>
              </Shape>
            </Shapes>
          </Pattern>'''))
        root.find('Library/Components').append(ET.fromstring(
            '<Component ComponentStyle="Sensor"><Part RefDes="U"><Name>Sensor</Name><Pattern Style="Package"/>'
            '</Part></Component>'))
        report = lib.ConversionReport()
        original = lib.parse(ET.tostring(root, encoding='utf-8'), report=report)
        shapes = original.one('/Schematic/CacheLib/Slots/Slot/Definition/Pattern/Shapes')
        line, = shapes.children('Shape')[1:-1]
        line.update({'FontName': '', 'FontSize': 0., 'FontWidth': 0., 'FontScale': 0., 'VectorFont': False,
                     'TextVert': 0, 'TextHorz': 0, 'TextAlign': -1, 'LineSpacing': 1.2, 'Width': 0.9525})
        line.child('Points_New').child('pt', 0).update({'X': -0.9525, 'Y': 0.9525})
        line.child('Points_New').child('pt', 1).update({'X': 0.9525, 'Y': -0.9525})
        source = lib.parse(serialize(original, format='dch', version=46, report=report), report=report)
        context = lib.export_context('dchxml', family='schematic', units='inch')
        wire = serialize(source, format='dchxml', version=46, context=context, report=report)
        saved = lib.parse(wire, report=report)
        font = line.path+'/FontSize'
        width = line.path+'/Width'
        vertex = line.path+'/Points_New[1]/pt[2]/X'

        def verify(before, after):
            checked = compare_conversion(before, after, wire, version=46, projection=('schematic', 'dch', 'dchxml'),
                                         tolerance=0, include_differences=True)
            return {row['path']: row['accepted_by'] for row in checked['differences']}

        projected = verify(source, saved)
        self.assertEqual(projected[font], 'schematic-xml-geometric-footprint-text-default')
        self.assertEqual(projected[width], 'schematic-xml-footprint-stroke-units')
        self.assertEqual(projected[vertex], 'schematic-xml-footprint-vertex-units')
        changes = (
            (line.path+'/Points_New/pt[2]', 'X', 0.00001),
            (line.path, 'Width', 1),
            (line.path, 'Layer', 1),
            (line.path, 'Type', 1),
            (line.parent.parent.path, 'OriginX', 0.1),
        )
        for path, field, step in changes:
            with self.subTest(field=field):
                edited = saved.clone()
                edited.one(path)[field] += step
                self.assertIsNone(verify(source, edited)[font])
        nondefault = source.clone()
        nondefault.one(line.path)['FontSize'] = 13.
        self.assertIsNone(verify(nondefault, saved)[font])

    def test_schematic_reverse_reference_normalizes_empty_drawing_boundary_pad(self):
        root = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        root.find('Schematic/DesignCache').set('Count', '1')
        root.find('Library/Library/PadStyles').append(ET.fromstring(
            '<PadStyle Name="Main" Type="Surface"><MainStack Shape="rectangle" Width="1" Height="1"/></PadStyle>'))
        root.find('Library/Library/Patterns').append(ET.fromstring(
            '<Pattern PatternStyle="Package"><Name>Package</Name><DefPad Style="Main"/>'
            '<Pads><Pad Id="1" Style="Main" X="1" Y="0"><Number>1</Number></Pad></Pads>'
            '<Shapes><Shape Id="1" Type="Line" Layer="Top Silk"><Points><Point X="0" Y="0"/><Point X="1" Y="0"/>'
            '</Points></Shape></Shapes></Pattern>'))
        root.find('Library/Components').append(ET.fromstring(
            '<Component ComponentStyle="Sensor"><Part RefDes="U"><Name>Sensor</Name><Pattern Style="Package"/>'
            '</Part></Component>'))
        xml = ET.tostring(root, encoding='utf-8')
        original = lib.parse(xml)
        pattern_scope = '/Schematic/CacheLib/Slots/Slot/Definition/Pattern'
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            for format, wire in (('dchxml', xml), ('asc', serialize(original, format='asc', version=46))):
                with self.subTest(format=format):
                    source = Path(directory)/f'original.{format}'
                    source.write_bytes(wire)
                    model = lib.parse(wire)
                    paths = []
                    for kind in ('boundary', 'rotated-boundary', 'live', 'populated', 'rotated-populated',
                                 'moved', 'other-version'):
                        reference = model.clone()
                        pattern = reference.one(pattern_scope)
                        rows = pattern.one('Pads')
                        shape, = (r for r in pattern.select('Shapes/Shape') if r['Type'] == 1)
                        shape['Pad'] = rows.child('Pad', 1 if kind == 'live' else 0)
                        if kind in ('rotated-boundary', 'rotated-populated'):
                            rows.child('Pad')['PadAngle'] = pi / 2
                        if kind in ('populated', 'rotated-populated'):
                            rows.child('Pad')['PadWidth_New'] = 1.
                        elif kind == 'moved':
                            shape.one('Points_New').child('pt', 1)['X'] += 3.
                        path = Path(directory)/f'{kind}.dch'
                        path.write_bytes(serialize(reference, format='dch', version=52 if kind == 'other-version' else 48))
                        paths.append(path)
                    result, _ = check_file(source, references=paths, cycles=2, include_differences=True)
                    checked = {Path(r['path']).stem: r for lane in result['results'] for r in lane['references']}
                    for kind in ('boundary', 'rotated-boundary'):
                        self.assertFalse(any(row['path'].endswith('/Pad') for row in checked[kind]['model']['differences']))
                    self.assertTrue(any('/Points_New[1]/' in row['path'] and row['accepted_by'] is None
                                        for row in checked['moved']['model']['differences']))
                    for kind in ('live', 'populated', 'rotated-populated', 'other-version'):
                        with self.subTest(kind=kind):
                            self.assertTrue(any(row['path'].endswith('/Pad') and row['accepted_by'] is None
                                                for row in checked[kind]['model']['differences']))

    def test_schematic_xml_catalogues_require_existing_named_selections(self):
        root = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        root.find('Schematic/DesignCache').set('Count', '1')
        root.find('Library/Library/PadStyles').append(ET.fromstring(
            '<PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        root.find('Library/Library/Patterns').append(ET.fromstring('''
            <Pattern PatternStyle="Footprint"><Name>Footprint</Name><DefPad Style="Signal"/>
              <Pads><Pad Id="1" Style="Signal"><Number>1</Number></Pad></Pads>
              <Category Index="7"><Name>Packages</Name><CategoryTypes><CategoryType>
                <Type Index="2">Surface</Type><SubType Index="3">Small</SubType>
              </CategoryType></CategoryTypes></Category>
            </Pattern>'''))
        root.find('Library/Components').append(ET.fromstring('''
            <Component ComponentStyle="Sensor"><Part RefDes="U"><Name>Sensor</Name><Pattern Style="Footprint"/>
              <Category Index="5"><Name>Semiconductors</Name><CategoryTypes><CategoryType>
                <Type Index="3">Analog</Type><SubType Index="2">Sensors</SubType>
              </CategoryType></CategoryTypes></Category>
            </Part></Component>'''))
        report = lib.ConversionReport()
        design = lib.parse(ET.tostring(root), report=report)
        source = lib.parse(serialize(design, format='dch', version=46, report=report), report=report)
        data = serialize(source, format='dchxml', version=46, report=report)
        cache = '/Schematic[1]/CacheLib[1]'
        components, patterns = (cache+'/'+kind+'[1]/Category[1]' for kind in ('Categories', 'PatternCategories'))
        self.assertFalse(source.select(components))
        self.assertFalse(source.select(patterns))

        def compare(output, notices=None):
            actual = lib.parse(output, report=report)
            result = compare_conversion(source, actual, output, projection=('schematic', 'dch', 'dchxml'),
                                        version=46, tolerance=0, include_differences=True, notice_owners=notices)
            return {row['path']: row for row in result['differences']}

        rule = 'schematic-xml-inline-catalogue'
        changes = compare(data)
        for path, label in ((components, 'Semiconductors'), (patterns, 'Packages')):
            self.assertEqual(changes[path+'/Name']['after'], label)
            self.assertEqual(changes[path+'/Name']['accepted_by'], rule)
            self.assertEqual(changes[path+'/Type[1]/Subtype[1]/Name']['accepted_by'], rule)

        edited = ET.fromstring(data)
        owner = edited.find('Library/Components/Component/Part/Name')
        previous = owner.text
        owner.text = 'Different symbol'
        changes = compare(ET.tostring(edited))
        self.assertIsNone(changes[components+'/Name']['accepted_by'])
        self.assertIsNone(changes[patterns+'/Name']['accepted_by'])
        owner.text = previous

        catalogue = edited.find('Library/Library/Categories')
        ET.SubElement(ET.SubElement(catalogue, 'Category', Number='999'), 'Name').text = 'Unrelated'
        changes = compare(ET.tostring(edited))
        self.assertIsNone(changes[patterns+'/Name']['accepted_by'])
        self.assertEqual(changes[components+'/Name']['accepted_by'], rule)

        # A multipart package can use the same RefDes, update ID and part
        # number on several units, even when their selections are distinct.
        placements = root.find('Schematic/Components')
        for index, name in enumerate(('Unit A', 'Unit B'), 1):
            part = ET.SubElement(placements, 'Part', Id=str(index), ComponentStyle='Sensor',
                                 Sheet='0', UpdateId='1', X=str(index*10))
            for key, value in (('RefDes', 'U1'), ('PartName', name), ('PartRefDes', str(index))):
                ET.SubElement(part, key).text = value
        design = lib.parse(ET.tostring(root), report=report)
        for index, part in enumerate(design.select('/Schematic/Components/Part'), 1):
            part.one('Pattern').update({'Pattern_CategoryName': f'Terminals {index}', 'Pattern_CategoryIndex': index})
        page = design.one('/Schematic/Pages/Page')
        page['PageHiddenId'] = 481
        source = lib.parse(serialize(design, format='dch', version=46, report=report), report=report)
        report.clear()
        data = serialize(source, format='dchxml', version=46, report=report)
        ids = {path for notice in report.warnings if notice.rule == 'normal-sheet-id' for path in notice.paths}
        self.assertEqual(ids, {page.path})
        notices = {'normal-sheet-id': ids}
        self.assertEqual(compare(data, notices)[page.path+'/PageHiddenId']['accepted_by'], 'normal-sheet-id')
        self.assertIsNone(compare(data)[page.path+'/PageHiddenId']['accepted_by'])

        def terminals(output, observed=None):
            return {row['after']: row['accepted_by'] for row in compare(output, observed).values()
                    if '/PatternCategories[1]/' in row['path'] and row['after'] in ('Terminals 1', 'Terminals 2')}

        self.assertEqual(terminals(data, notices), {'Terminals 1': rule, 'Terminals 2': rule})
        self.assertEqual(terminals(data), {'Terminals 1': None, 'Terminals 2': None})
        edited = ET.fromstring(data)
        edited.find('Schematic/Components/Part/PartName').text = 'Different unit'
        self.assertEqual(terminals(ET.tostring(edited), notices), {'Terminals 1': None, 'Terminals 2': None})
        edited = ET.fromstring(data)
        edited.find('Schematic/SheetSettings/Sheets/Sheet').set('BlockId', '482')
        self.assertIsNone(compare(ET.tostring(edited), notices)[page.path+'/PageHiddenId']['accepted_by'])

    def test_schematic_asc_accounts_for_the_reported_cached_datasheet_omission(self):
        root = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        root.find('Schematic/DesignCache').set('Count', '1')
        root.find('Library/Components').append(ET.fromstring(
            '<Component ComponentStyle="Sensor"><Part RefDes="U"><Name>Sensor</Name>'
            '<Datasheet>cached.pdf</Datasheet><Pins><Pin X="0" Y="0"/></Pins></Part></Component>'))
        root.find('Schematic/Components').append(ET.fromstring(
            '<Part Id="1" ComponentStyle="Sensor" Sheet="0"><RefDes>U1</RefDes>'
            '<Datasheet>placed.pdf</Datasheet><Pins><Pin/></Pins></Part>'))
        original = lib.parse(ET.tostring(root, encoding='utf-8'), format='dchxml')
        owner = original.one('/Schematic/CacheLib/Slots/Slot/Definition/Part')
        rule = 'cached-symbol-datasheet'
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory)/'sensor.dch'
            path.write_bytes(serialize(original, format='dch'))
            result, report = check_file(path, formats=['asc'], cycles=2, include_differences=True)
        lane, = result['results']
        facts = lane['cycles'][0]['initial']['differences']
        for field in ('Datasheet', 'ModelNote'):
            loss, = (fact for fact in facts if fact['path'] == owner.path+'/'+field)
            self.assertEqual(loss['accepted_by'], rule)
            self.assertEqual((loss['before'], loss['after']), ('cached.pdf', ''))
        self.assertTrue(any(notice.rule == rule and notice.severity == 'warning' for notice in report.notices))
        prices = owner.path+'/Suppliers[1]/Prices[1]'
        empty_prices = 'schematic-asc-empty-prices'
        self.assertEqual(next(row['accepted_by'] for row in facts if row['path'] == prices+'/@record'), empty_prices)

        text = serialize(original, format='asc', report=lib.ConversionReport())
        saved = lib.parse(text, format='asc', family='schematic')
        binary = serialize(saved, format='dch', version=46, report=lib.ConversionReport())
        restored = lib.parse(binary, format='dch')
        reverse = compare_conversion(saved, restored, binary, version=46, tolerance=0, include_differences=True,
                                     projection=('schematic', 'asc', 'dch'))
        self.assertEqual(next(row['accepted_by'] for row in reverse['differences']
                              if row['path'] == prices+'/@record'), empty_prices)

        quoted = original.clone()
        table = quoted.one(owner.path+'/Suppliers').add('Prices', lib.RecordInit('Prices'))
        quote = table.add('Quote', lib.RecordInit('Quote', fields={'Quantity': 25, 'Price': 1.5}))
        quote_report = lib.ConversionReport()
        text_without_quote = serialize(quoted, format='asc', report=quote_report)
        quote_comparison = compare_conversion(quoted, lib.parse(text_without_quote), text_without_quote, version=46,
                                              tolerance=0, include_differences=True,
                                              projection=('schematic', 'dchxml', 'asc'))
        quote_loss, = (row for row in quote_comparison['differences'] if row['path'] == quote.path+'/Price')
        self.assertIsNone(quote_loss['accepted_by'])
        self.assertTrue(any(notice.rule == 'supplier-details' and notice.severity == 'warning'
                            for notice in quote_report.notices))

        for change in ('owner', 'link'):
            with self.subTest(change=change):
                edited = saved.clone()
                part = edited.one('/Schematic/CacheLib/Slots/Slot/Definition/Part')
                part['Name' if change == 'owner' else 'Datasheet'] = 'unexpected'
                comparison = compare_conversion(original, edited, text, version=46, tolerance=0,
                                                projection=('schematic', 'dchxml', 'asc'),
                                                notice_owners={rule: {owner.path}})
                self.assertNotIn(rule, comparison['accepted'])
                self.assertTrue(comparison['needs_review'])

    def test_legacy_xml_accepts_only_a_used_placement_datasheet_style(self):
        root = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        root.find('Schematic/DesignCache').set('Count', '2')
        root.find('Library').insert(1, ET.fromstring('<SubFolders><Item>Cached folder</Item></SubFolders>'))
        root.find('Library/Components').append(ET.fromstring(
            '<Component ComponentStyle="Sensor"><Part RefDes="U" SubFolderIndex="0"><Name>Sensor</Name>'
            '<Pins><Pin X="0" Y="0"/></Pins><Shapes><Shape Type="Text" FontVector="Y" TextShow="Name">'
            '<Points><Point X="0" Y="0"/></Points><TextLines><TextLine>Sensor</TextLine></TextLines>'
            '</Shape></Shapes></Part></Component>'))
        root.find('Library/Components').append(ET.fromstring(
            '<Component ComponentStyle="Other"><Part RefDes="U" SubFolderIndex="0"><Name>Sensor</Name>'
            '<Pins><Pin X="10" Y="0"/></Pins></Part></Component>'))
        root.find('Schematic/Components').append(ET.fromstring(
            '<Part Id="1" ComponentStyle="Sensor" Sheet="0"><RefDes>BATTERY30</RefDes>'
            '<Datasheet>sensor.pdf</Datasheet><Pins><Pin/></Pins>'
            '<Category Index="7"><Name>Sensors</Name><CategoryTypes><CategoryType>'
            '<Type Index="-1">Optical</Type></CategoryType></CategoryTypes></Category></Part>'))
        original = lib.parse(ET.tostring(root, encoding='utf-8'), format='dchxml')
        links = original.one('/Schematic/DesignCache_Links')
        links.child('Link', 0)['SlotIndex'] = 1
        links.child('Link', 1)['SlotIndex'] = 0
        links.add('Link', lib.RecordInit('DesignCacheLink', fields={'SlotIndex': 777}))
        binary = serialize(original, format='dch', version=46)
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory)/'sensor.dch'
            path.write_bytes(binary)
            result, _ = check_file(path, formats=['dchxml'], sequences=['dchxml@46,dch@46'],
                                   cycles=2, include_differences=True)
        lane, = result['results']
        self.assertEqual(lane['version'], 46)
        mixed = result['mixed_cycles'][0]['cycles'][0]['steps'][0]['model']
        direct = lane['cycles'][0]['initial']
        rule = 'older-dchxml-placement-datasheet-style'
        self.assertEqual(direct, mixed)
        self.assertTrue(any(fact['after'] == 'LibrarySlot' and fact['accepted_by'] == rule
                            for fact in direct['differences']))
        self.assertTrue(any('/DesignCache_Links[1]/Link[3]' in fact['path'] and fact['accepted_by'] is None
                            for fact in direct['differences']))
        self.assertNotIn(rule, lane['cycles'][1]['stability']['accepted'])

        before = lib.parse(binary, format='dch')
        xml = serialize(before, format='dchxml', version=46)
        changed_placement = ET.fromstring(xml)
        changed_placement.find('Schematic/Components/Part/Value').text = 'unexpected value'
        changed = ET.tostring(changed_placement, encoding='utf-8')
        after = lib.parse(changed, format='dchxml')
        comparison = compare_conversion(before, after, changed, version=46, tolerance=0,
                                        projection=('schematic', 'dch', 'dchxml'), include_differences=True)
        self.assertIn(rule, comparison['accepted'])
        self.assertTrue(any(fact['after'] == 'unexpected value' and fact['accepted_by'] is None
                            for fact in comparison['differences']))

        for change in ('unused', 'changed pin', 'changed link', 'changed catalogue key', 'extra folder index',
                       'invented refdes prefix', 'changed active order', 'duplicate'):
            with self.subTest(change=change):
                root = ET.fromstring(xml)
                components = root.find('Library/Components')
                carrier = components[-1]
                if change == 'unused':
                    carrier.set('ComponentStyle', 'Unreferenced')
                    root.find('Schematic/Components/Part').set('ComponentStyle', components[0].get('ComponentStyle'))
                elif change == 'changed pin':
                    carrier.find('Part/Pins/Pin').set('X', '10')
                elif change == 'changed link':
                    carrier.find('Part/Datasheet').text = 'different.pdf'
                elif change == 'changed catalogue key':
                    carrier.find('Part/Category/CategoryTypes/CategoryType/Type').set('Index', '1000')
                elif change == 'extra folder index':
                    carrier.find('Part').set('SubFolderIndex', '0')
                elif change == 'invented refdes prefix':
                    carrier.find('Part').set('RefDes', 'UNRELATED')
                elif change == 'changed active order':
                    active, following = components[0], components[1]
                    active[0], following[0] = following[0], active[0]
                else:
                    copy = ET.fromstring(ET.tostring(carrier))
                    copy.set('ComponentStyle', 'Redundant')
                    components.append(copy)
                changed = ET.tostring(root, encoding='utf-8')
                after = lib.parse(changed, format='dchxml')
                comparison = compare_conversion(before, after, changed, version=46, tolerance=0,
                                                projection=('schematic', 'dch', 'dchxml'))
                self.assertNotIn(rule, comparison['accepted'])
                self.assertTrue(comparison['needs_review'])

    def test_real_cli_preserves_the_input_and_writes_a_machine_readable_report(self):
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            source, output = Path(directory)/'design.dch', Path(directory)/'check.json'
            data = serialize(new_schematic(), format='dch')
            source.write_bytes(data)
            with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
                status = main([str(source), '--json', str(output)])
            self.assertEqual(status, 0)
            result = json.loads(output.read_text(encoding='utf-8'))
            self.assertEqual(result['family'], 'schematic')
            self.assertEqual([Decimal(result[key]) for key in ('tolerance', 'drift_tolerance', 'reference_tolerance')],
                             [0, 0, 0])
            self.assertEqual(len(result['results'][0]['cycles']), 3)
            self.assertEqual(source.read_bytes(), data)

    def test_cli_writes_mixed_cycle_steps_and_the_full_difference_report(self):
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            source, output = Path(directory)/'design.dch', Path(directory)/'check.json'
            data = serialize(new_schematic(), format='dch', version=46)
            source.write_bytes(data)
            sequence = 'asc@46,dch@46'
            arguments = [str(source), '--cycle', sequence, '--cycles', '2',
                         '--all-differences', '--json', str(output)]
            with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
                status = main(arguments)
            result = json.loads(output.read_text(encoding='utf-8'))
            self.assertEqual(result.pop('invocation'), {
                'module': 'apps.diptrace_check', 'arguments': arguments, 'working_directory': str(Path.cwd()),
            })
            expected, _ = check_file(source, sequences=[sequence], cycles=2, include_differences=True)
            self.assertEqual(status, int(result['needs_review']))
            self.assertEqual({key: value for key, value in result.items() if key != 'notices'},
                             json.loads(json.dumps(expected, default=str)))
            self.assertEqual(result['results'], [])
            lane, = result['mixed_cycles']
            self.assertEqual(len(lane['cycles']), 2)
            self.assertEqual(source.read_bytes(), data)
            self.assertTrue(all('differences' in step['model'] for cycle in lane['cycles'] for step in cycle['steps']))
            self.assertTrue(lane['cycles'][0]['steps'][0]['model']['differences'])

    def test_font_layout_is_used_for_input_references_and_every_cycle(self):
        layout = lib.font_layout({'font_scale': 1.1})
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            source, reference = Path(directory)/'design.dch', Path(directory)/'design.dchxml'
            design = new_schematic()
            source.write_bytes(serialize(design, format='dch'))
            reference.write_bytes(serialize(design, format='dchxml'))
            with patch.object(lib, 'read', wraps=lib.read) as read, \
                 patch.object(lib, 'parse', wraps=lib.parse) as parse, \
                 patch.object(lib, 'serialize', wraps=lib.serialize) as write:
                check_file(source, sequences=['dch,dchxml'], references=[reference],
                           cycles=2, text_layout=layout)
        for operation in (read, parse, write):
            self.assertTrue(operation.call_args_list)
            self.assertTrue(all(call.kwargs['context'].font_layout is layout for call in operation.call_args_list))

    def test_cli_records_adapter_options_used_only_on_the_original_import(self):
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            folder = Path(directory)
            source, reference = folder/'legacy.dch', folder/'reference.dchxml'
            options, output = folder/'import.json', folder/'report.json'
            design = new_schematic()
            payload = serialize(design, format='dch', version=46)
            source.write_bytes(payload)
            reference.write_bytes(serialize(design, format='dchxml', version=46))
            settings = {'font_size': 6}
            checked, _ = check_file(source, formats=['dch'], cycles=2, input_options=settings)
            self.assertEqual(checked['input_options'], settings)
            options.write_text(json.dumps(settings), encoding='utf-8')
            arguments = [str(source), '--reference', str(reference), '--input-options', str(options),
                         '--cycle', 'dchxml@46,dch@46', '--cycles', '2', '--json', str(output)]
            with patch.object(lib, 'read', wraps=lib.read) as read, patch.object(lib, 'parse', wraps=lib.parse) as parse, \
                    redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
                code = main(arguments)
            result = json.loads(output.read_text(encoding='utf-8'))
            self.assertEqual(code, int(result['needs_review']))
            self.assertEqual(result['input_options'], settings)
            self.assertEqual(result['invocation']['arguments'], arguments)
            context = read.call_args_list[0].kwargs['context']
            self.assertEqual(context.adapter_options, settings)
            self.assertTrue(parse.call_args_list)
            for operation in (read.call_args_list[1:], parse.call_args_list):
                self.assertTrue(all(getattr(call.kwargs.get('context'), 'adapter_options', None) is None for call in operation))
            self.assertEqual(source.read_bytes(), payload)

    def test_each_public_schematic_format_can_be_selected_without_a_version_table(self):
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            source = Path(directory)/'design.dch'
            source.write_bytes(serialize(new_schematic(), format='dch'))
            result, report = check_file(source, formats=['dch', 'asc', 'dchxml'])
            self.assertEqual([r['format'] for r in result['results']], ['dch', 'asc', 'dchxml'])
            # Other formats can materialize defaults (for example active-sheet
            # selection). Report these initial changes, while requiring later
            # saves to be stable; do not disguise them as numerical rounding.
            self.assertTrue(all(not step['stability']['needs_review']
                for lane in result['results'] for step in lane['cycles'][1:]))

    def test_schematic_active_sheet_rules_verify_omission_and_exact_fallback(self):
        source = new_schematic('Front')
        schematic = source.one('/Schematic')
        second = schematic.one('Pages').add('Page', new_page('Back'))
        schematic['ActivePage'] = second
        asc = serialize(source, format='asc')
        imported = lib.parse(asc)
        path = '/Schematic[1]/ActivePage'

        def transition(before, after, data, input_format, output_format):
            version = lib.format_capabilities(output_format, family='schematic').default_write_version
            comparison = compare_conversion(before, after, data,
                projection=('schematic', input_format, output_format), version=version,
                tolerance=0, include_differences=True)
            return next(row for row in comparison['differences'] if row['path'] == path)

        omitted = transition(source, imported, asc, 'dch', 'asc')
        self.assertEqual((omitted['before'], omitted['after'], omitted['accepted_by']),
                         (second.path, None, 'schematic-asc-omits-active-sheet'))
        changed = lib.parse(asc)
        changed.one('/Schematic/Pages/Page[2]')['Name'] = 'Renamed'
        self.assertIsNone(transition(source, changed, asc, 'dch', 'asc')['accepted_by'])

        for format in ('dch', 'dchxml'):
            with self.subTest(format=format):
                data = serialize(imported, format=format)
                result = transition(imported, lib.parse(data), data, 'asc', format)
                self.assertEqual((result['before'], result['after'], result['accepted_by']),
                                 (None, '/Schematic[1]/Pages[1]/Page[1]', 'schematic-first-sheet-default'))
                different_sheet = serialize(source, format=format)
                result = transition(imported, lib.parse(different_sheet), different_sheet, 'asc', format)
                self.assertEqual(result['after'], second.path)
                self.assertIsNone(result['accepted_by'])

    def test_unavailable_family_uses_the_library_failure(self):
        errors = io.StringIO()
        error = UnsupportedFileError('PCB support is unavailable')
        error.family, error.reason = 'pcb', 'family'
        with patch('diptracelib.read', side_effect=error), redirect_stderr(errors):
            self.assertEqual(main(['design.dip']), 1)
        self.assertIn('PCB support is unavailable', errors.getvalue())

    def test_import_error_still_writes_a_reproducible_report(self):
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            source, output = Path(directory)/'broken.dch', Path(directory)/'check.json'
            source.write_bytes(b'Not a DipTrace file')
            with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
                self.assertEqual(main([str(source), '--cycle', 'dch,dchxml', '--json', str(output)]), 1)
            result = json.loads(output.read_text(encoding='utf-8'))
            self.assertEqual(result['status'], 'error')
            self.assertEqual(result['input'], str(source))
            self.assertEqual(result['sequences'], ['dch,dchxml'])
            self.assertTrue(result['error']['message'])
            self.assertEqual(source.read_bytes(), b'Not a DipTrace file')

    def test_unsupported_version_report_keeps_the_native_error_metadata(self):
        error = UnsupportedFileError('unsupported schematic binary revision')
        error.family, error.format, error.version, error.reason = 'schematic', 'dch', 28, 'version'
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            source, output = Path(directory)/'design.dch', Path(directory)/'check.json'
            args = [str(source), '--format', 'dchxml', '--version', '46', '--json', str(output)]
            console = io.StringIO()
            with patch('diptracelib.read', side_effect=error), redirect_stdout(io.StringIO()), redirect_stderr(console):
                self.assertEqual(main(args), 1)
            result = json.loads(output.read_text(encoding='utf-8'))
        self.assertIn('DCH version 28', console.getvalue())
        self.assertEqual(result['invocation']['arguments'], args)
        self.assertEqual(result['error'], {
            'type': 'UnsupportedFileError', 'message': 'unsupported schematic binary revision',
            'family': 'schematic', 'format': 'dch', 'version': 28, 'reason': 'version',
        })

    def test_invalid_cycles_and_input_report_collision_are_usage_errors(self):
        for arguments in (['design.dch', '--cycles', '1'], ['design.dch', '--json', 'design.dch']):
            with self.subTest(arguments=arguments), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as stopped:
                main(arguments)
            self.assertEqual(stopped.exception.code, 2)

    def test_invalid_output_format_and_version_are_usage_errors(self):
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            source = Path(directory)/'design.dch'
            source.write_bytes(serialize(new_schematic(), format='dch'))
            for options in (['--format', 'unknown'], ['--version', '999'],
                            ['--cycle', 'dch,dch'], ['--cycle', 'asc@,dch'],
                            ['--cycle', 'asc,dch', '--version', '46']):
                with self.subTest(options=options), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as stopped:
                    main([str(source), *options])
                self.assertEqual(stopped.exception.code, 2)
