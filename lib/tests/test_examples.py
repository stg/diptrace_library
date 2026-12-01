"""The few public workflows run against self-contained designs in every format."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from runpy import run_path
from tempfile import TemporaryDirectory
import unittest

from diptracelib import ConversionReport, Document, parse, read, serialize, write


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
        cls.edit_file = staticmethod(workflow('schematic', 'edit.py', 'edit_file'))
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
                pin = part.one('Pins/Pin')
                net = pin.target('Net')
                self.assertEqual(net['Name'], 'ALTERNATE')
                self.assertEqual(net.one('Lines/Line').target('Endpoint1'), pin)
                self.assertEqual(len(current.select('/Schematic/Shapes/Shape')), 2)
                current.validate()
                self.assertEqual(report.errors, [])

    def test_file_conversion_example_accepts_each_input_and_output(self):
        with TemporaryDirectory(dir=Path.cwd()) as temporary, redirect_stdout(StringIO()):
            directory = Path(temporary)
            for incoming in ('dch', 'asc', 'dchxml'):
                source = directory/('source.'+incoming)
                edited = directory/('edited.'+incoming)
                write(self.build(), source, report=ConversionReport())
                self.edit_file(source, edited)
                for outgoing in ('dch', 'asc', 'dchxml'):
                    with self.subTest(incoming=incoming, outgoing=outgoing):
                        target = directory/('converted.'+outgoing)
                        report = self.convert(edited, target, units='mm')
                        current = read(target, report=report)
                        part = current.one('/Schematic/Components/Part[RefDes="J1"]')
                        self.assertEqual(part.one('Pins/Pin').target('Net')['Name'], 'ALTERNATE')
                        self.assertEqual(report.errors, [])

    def test_pcb_example_retains_trace_targets_across_formats(self):
        build = workflow('pcb', 'create.py', 'build')
        edit_file = workflow('pcb', 'edit.py', 'edit_file')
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
                    edit_file(source, edited)
                    self.assertFalse(convert(edited, target, units='mm').errors)
                    board = read(target, report=report)
                    connector = board.one('/Board/Components/Component')
                    pad = connector.one('Pattern/Pads/Pad[1]')
                    net = board.one('/Board/Nets/Net[Name="INPUT"]')
                    self.assertEqual(connector['RefDes'], 'J2')
                    self.assertEqual(pad.target('Net'), net)
                    self.assertEqual(net.one('Traces/Trace').target('Target1'), pad)
                    self.assertFalse(report.errors)

    def test_library_files_keep_edits_and_pin_links_across_formats(self):
        convert = workflow('', 'convert.py', 'convert')
        with TemporaryDirectory(dir=Path.cwd()) as temporary:
            directory = Path(temporary)
            for family, binary, xml in (('component', 'eli', 'elixml'), ('pattern', 'lib', 'libxml')):
                build = workflow(family, 'create.py', 'build')
                edit_file = workflow(family, 'edit.py', 'edit_file')
                for incoming, outgoing in ((binary, 'asc'), ('asc', xml), (xml, binary)):
                    with self.subTest(family=family, incoming=incoming, outgoing=outgoing):
                        source = directory / ('source.' + incoming)
                        edited = directory / ('edited.' + incoming)
                        target = directory / ('converted.' + outgoing)
                        report = ConversionReport()
                        write(build(), source, report=report)
                        edit_file(source, edited)
                        version = '5.3.5.1' if outgoing == xml else None
                        self.assertFalse(convert(edited, target, version=version).errors)
                        current = read(target, report=report)
                        current.validate()
                        self.assertEqual(current.family.name, family)
                        self.assertFalse(report.errors)
                        if family == 'component':
                            entry = current.one('/Library/Components/Component')
                            pin = entry.one('Parts/Part/Pins/Pin[Name="INPUT"]')
                            pad = entry.one('Pattern/Pads/Pad[2]')
                            self.assertEqual(entry['Manufacturer'], 'Example Devices Ltd')
                            self.assertEqual(pad['StringNumber'], '1')
                            self.assertEqual(pin.target('Pad'), pad)
                        else:
                            pad = current.in_units('mm').one('/Library/Patterns/Pattern/Pads/Pad[StringNumber="1"]')
                            self.assertEqual(pad['Name'], 'Signal')
                            self.assertAlmostEqual(pad['PadWidth_New'], 0.75)
