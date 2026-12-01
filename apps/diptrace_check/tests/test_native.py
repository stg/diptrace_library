"""The checker can save, reopen and compare each family on the native model."""
from importlib.util import find_spec
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from apps.diptrace_check.check import check_file


@unittest.skipUnless(find_spec('diptracelib._diptrace_native') is not None, 'native extension is not built')
class NativeCheckTests(unittest.TestCase):
    def test_all_families_compare_native_reopens_and_supplied_exports(self):
        from diptracelib import native_api as api

        schematic = api.schematic.new_schematic('Control')
        schematic.one('/Schematic/Nets').add('Net', api.schematic.new_net('GND'))
        pcb = api.pcb.new_document()
        pcb.one('/Board/Nets').add('Net', api.pcb.new_net('GND'))
        components = api.component.new_library()
        components.one('/Library/Components').add('Component', api.component.new_component('Control', 'U'))
        patterns = api.pattern.new_library()
        patterns.one('/Library/Patterns').add('Pattern', api.pattern.new_pattern('Control'))

        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            root = Path(directory)
            families = ((schematic, 'dch', 'dchxml'), (pcb, 'dip', 'dipxml'),
                        (components, 'eli', 'elixml'), (patterns, 'lib', 'libxml'))
            for document, binary, xml in families:
                with self.subTest(format=binary):
                    source, asc_reference, xml_reference = (root / ('control.' + ext) for ext in (binary, 'asc', xml))
                    api.write(document, source)
                    original = api.read(source)
                    api.write(original, asc_reference)
                    api.write(original, xml_reference, context=api.export_context(xml, units='inch'))
                    inputs = [source, asc_reference, xml_reference]
                    before = [(p.read_bytes(), p.stat().st_mtime_ns) for p in inputs]

                    result, report = check_file(source, formats=[binary, 'asc', xml],
                                                references=inputs[1:], cycles=2, api=api)

                    self.assertEqual([binary, 'asc', xml], [lane['format'] for lane in result['results']])
                    for lane in result['results']:
                        self.assertFalse(lane['cycles'][-1]['stability']['needs_review'], lane)
                    for lane in result['results'][1:]:
                        reference, = lane['references']
                        self.assertEqual('clean', reference['status'], reference)
                    self.assertFalse(report.errors)
                    self.assertEqual(before, [(p.read_bytes(), p.stat().st_mtime_ns) for p in inputs])
