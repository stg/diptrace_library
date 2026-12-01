"""Standalone references retain syntax while using their actual unit policy."""
from contextlib import redirect_stderr, redirect_stdout
import io
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import diptracelib as lib
from apps.common.tests.library_cases import FAMILIES, example
from apps.diptrace_check.check import check_file, main
from apps.diptrace_check.reference import Reference, source_document, source_rows, source_snapshot


class LibraryCheckTests(unittest.TestCase):
    def test_reference_comparison_ignores_only_the_value_of_a_valid_library_save_token(self):
        def facts(header, nested):
            data = (f'<Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mm" {header}>'
                    f'<Pattern UID32="{nested}"/></Library>')
            syntax = source_document(data, format='libxml', family='pattern')
            return dict(source_rows(syntax))

        before = facts('UID32="1"', '4')
        self.assertEqual(before, facts('UID32="2"', '4'))
        self.assertNotEqual(before, facts('', '4'))
        self.assertNotEqual(before, facts('UID32="4294967296"', '4'))
        self.assertNotEqual(before, facts('UID32="1"', '5'))

    def test_asc_references_allow_the_final_empty_expression_without_unit_headers(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            for family, native, xml in FAMILIES:
                with self.subTest(family=family):
                    source, reference = root / ('source.' + native), root / 'reference.asc'
                    lib.write(example(family), source)
                    lib.write(lib.read(source), reference)
                    self.assertTrue(reference.read_bytes().rstrip().endswith(b'()'))
                    before = [(p.read_bytes(), p.stat().st_mtime_ns) for p in (source, reference)]
                    selected = Reference.load(reference, family=family)
                    self.assertIsNone(selected.units)
                    self.assertIsNone(selected.context(family))
                    raw = source_document(reference.read_bytes(), format='asc', family=family)
                    self.assertEqual(list(source_rows(raw)), sorted(source_snapshot(raw).items()))
                    result, report = check_file(source, formats=['asc'], references=[reference], cycles=2,
                                                report=lib.ConversionReport())
                    comparison = result['results'][0]['references'][0]
                    self.assertEqual('clean', comparison['status'])
                    self.assertFalse(report.errors)
                    self.assertEqual(before, [(p.read_bytes(), p.stat().st_mtime_ns) for p in (source, reference)])

    def test_xml_references_retain_their_units_and_application_version(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            for family, native, xml in FAMILIES:
                with self.subTest(family=family):
                    reference = root / ('reference.' + xml)
                    context = lib.export_context(xml, family=family, units='inch')
                    lib.write(example(family), reference, context=context)
                    selected = Reference.load(reference, family=family)
                    self.assertEqual('5.3.5.1', selected.version)
                    self.assertEqual('inch', selected.units)
                    self.assertEqual(context, selected.context(family))

    def test_cli_accepts_an_xml_application_version(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            for family, native, xml in FAMILIES:
                with self.subTest(family=family):
                    source, output = root / ('source.' + native), root / 'report.json'
                    lib.write(example(family), source)
                    with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
                        self.assertEqual(0, main([str(source), '--format', xml, '--version', '5.3.5.1',
                                                  '--cycles', '2', '--json', str(output)]))
                    result = json.loads(output.read_text(encoding='utf-8'))
                    self.assertEqual('5.3.5.1', result['results'][0]['version'])
