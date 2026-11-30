"""The few public workflows run against self-contained designs in every format."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from runpy import run_path
from tempfile import TemporaryDirectory
import unittest

from lib import ConversionReport, Document, parse, read, serialize, write


def workflow(family, script, operation):
    path = Path(__file__).resolve().parents[2] / 'examples' / family / script
    return run_path(str(path))[operation]


@unittest.skipUnless(Document.__module__.rsplit('.', 1)[-1] == '_diptrace_native',
                     'requires the native public library')
class ExampleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.build = staticmethod(workflow('schematic', 'create.py', 'build'))
        cls.edit = staticmethod(workflow('schematic', 'edit.py', 'edit'))
        cls.convert = staticmethod(workflow('schematic', 'convert.py', 'convert'))

    def test_create_edit_and_each_format_keep_current_facts(self):
        with redirect_stdout(StringIO()):
            design = self.edit(self.build())
        for kind in ('dch', 'asc', 'dchxml'):
            with self.subTest(kind=kind):
                report = ConversionReport()
                current = parse(serialize(design, format=kind, report=report),
                                format=kind, report=report)
                part = current.one('/Schematic/Components/Part')
                self.assertEqual(part['Value'], 'Edited input')
                self.assertEqual(part.one('UserFields/UserField')['Value'], 'Fit')
                first, second = part.select('Pins/Pin')
                self.assertIsNone(first['Net'])
                self.assertEqual(second['Net']['Name'], 'ALTERNATE')
                self.assertEqual(len(current.select('/Schematic/Shapes/Shape')), 2)
                current.validate()
                self.assertEqual(report.errors, [])

    def test_file_conversion_example_accepts_each_input_and_output(self):
        with TemporaryDirectory(dir=Path.cwd()) as temporary, redirect_stdout(StringIO()):
            directory = Path(temporary)
            for incoming in ('dch', 'asc', 'dchxml'):
                source = directory/('source.'+incoming)
                write(self.build(), source, report=ConversionReport())
                for outgoing in ('dch', 'asc', 'dchxml'):
                    with self.subTest(incoming=incoming, outgoing=outgoing):
                        target = directory/('converted.'+outgoing)
                        report = self.convert(source, target, units='mm')
                        current = read(target, report=report)
                        self.assertEqual(current.one('/Schematic/Components/Part')['RefDes'], 'J1')
                        self.assertEqual(report.errors, [])

    def test_pcb_example_retains_trace_targets_across_formats(self):
        build = workflow('pcb', 'create.py', 'build')
        edit = workflow('pcb', 'edit.py', 'edit')
        convert = workflow('pcb', 'convert.py', 'convert')
        routes = (('dip', 'asc'), ('asc', 'dipxml'), ('dipxml', 'dip'))
        with TemporaryDirectory(dir=Path.cwd()) as temporary, redirect_stdout(StringIO()):
            directory = Path(temporary)
            for incoming, outgoing in routes:
                with self.subTest(incoming=incoming, outgoing=outgoing):
                    source = directory / ('board.' + incoming)
                    edited = directory / ('edited.' + incoming)
                    target = directory / ('converted.' + outgoing)
                    report = ConversionReport()
                    write(build(), source, report=report)
                    write(edit(read(source, report=report)), edited, report=report)
                    self.assertFalse(convert(edited, target, units='mm').errors)
                    board = read(target, report=report)
                    connector = board.one('/Board/Components/Component')
                    pad = connector.one('Pattern/Pads/Pad[1]')
                    net = board.one('/Board/Nets/Net[Name="INPUT"]')
                    self.assertEqual(connector['RefDes'], 'J2')
                    self.assertEqual(pad.target('Net'), net)
                    self.assertEqual(net.one('Traces/Trace').target('Target1'), pad)
                    self.assertFalse(report.errors)

    def test_library_examples_save_editable_pads_and_pin_links(self):
        report = ConversionReport()
        parts = workflow('component', 'create.py', 'build')()
        for format in ('eli', 'asc', 'elixml'):
            with self.subTest(format=format, family='component'):
                current = parse(serialize(parts, format=format, report=report), report=report)
                component = current.one('/Library/Components/Component')
                self.assertEqual(component.one('Parts/Part/Pins/Pin[1]').target('Pad'),
                                 component.one('Pattern/Pads/Pad[1]'))
        footprints = workflow('pattern', 'create.py', 'build')()
        for format in ('lib', 'asc', 'libxml'):
            with self.subTest(format=format, family='pattern'):
                current = parse(serialize(footprints, format=format, report=report), report=report)
                pads = current.select('/Library/Patterns/Pattern/Pads/Pad')
                self.assertEqual([pad['StringNumber'] for pad in pads], ['1', '2'])
        self.assertFalse(report.errors)
