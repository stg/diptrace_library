"""Exercise the converter and schematic applications against native records."""
from contextlib import redirect_stdout
from importlib.util import find_spec
import io
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from xml.etree import ElementTree

from apps.diptrace_bom.build_bom import build_bom
from apps.diptrace_convert.convert import main as convert_main
from apps.diptrace_db.build_db import build_db
from apps.diptrace_db.database import assemble_database
from apps.diptrace_git.config import CONFIG, new_config
from apps.diptrace_git.files import json_bytes
from apps.diptrace_git.git import Repository
from apps.diptrace_git.sync import synchronize


def schematic(api):
    design = api.schematic.new_schematic('Control')
    sheet = design.one('/Schematic/Pages/Page')
    components = design.one('/Schematic/Components')
    for ref in ('R10', 'R002'):
        part = components.add('Part', api.schematic.new_part(sheet, 'Resistor', ref))
        part['Value'] = '10k'
        part.child('Pattern')['Name'] = 'R_0603'
    return design


@unittest.skipUnless(find_spec('diptracelib._diptrace_native') is not None, 'native extension is not built')
class NativeAppsTests(unittest.TestCase):
    def test_converter_resolves_json_units_on_the_selected_adapter(self):
        from diptracelib import native_api as api

        families = ((schematic(api), 'dch', 'dchxml'), (api.pcb.new_document(), 'dip', 'dipxml'),
                    (api.component.new_library(), 'eli', 'elixml'), (api.pattern.new_library(), 'lib', 'libxml'))
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            root = Path(directory)
            settings = root / 'export.json'
            settings.write_text(json.dumps({'units': 'inch', 'text_layout': {'font_scale': 1.25}}), encoding='utf-8')
            for design, binary, xml in families:
                with self.subTest(format=binary), redirect_stdout(io.StringIO()):
                    source, target = root / 'control.data', root / ('output.' + xml)
                    api.write(design, source, format=binary)
                    before = source.read_bytes()
                    self.assertEqual(convert_main([str(source), str(target), '--context', str(settings)], api=api), 0)
                    self.assertEqual(ElementTree.parse(target).getroot().attrib['Units'], 'inch')
                    self.assertEqual(api.document_family(api.read(target)), api.document_family(design))
                    self.assertEqual(source.read_bytes(), before)

    def test_bom_and_usage_database_share_native_component_facts(self):
        from diptracelib import native_api as api

        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            root = Path(directory).resolve()
            source = root / 'input.dch'
            api.write(schematic(api), source)
            before = source.read_bytes()
            rows, complete = build_bom(source, api=api)
            self.assertTrue(complete)
            self.assertEqual(rows, [{'RefDes': 'R002, R10', 'Name': 'Resistor', 'Value': '10k', 'Pattern': 'R_0603'}])
            first = build_db(root, api=api)
            self.assertEqual(first.failures, [])
            database = assemble_database(root, first.files)
            self.assertEqual(database['components'], [
                {'name': 'Resistor', 'value': '10k', 'pattern': 'R_0603', 'files': ['input.dch']},
            ])
            second = build_db(root, previous=database, api=api)
            self.assertEqual((first.read_count, second.read_count, second.reused_count), (1, 0, 1))
            self.assertEqual(source.read_bytes(), before)

    def test_git_sync_reopens_all_families_with_both_companion_formats(self):
        from diptracelib import native_api as api

        families = ((schematic(api), 'dch'), (api.pcb.new_document(), 'dip'),
                    (api.component.new_library(), 'eli'), (api.pattern.new_library(), 'lib'))
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            for text in ('xml', 'asc'):
                with self.subTest(text=text):
                    root = Path(directory) / text
                    subprocess.run(['git', 'init', '-q', str(root)], check=True)
                    repo = Repository(root)
                    config = new_config(text)
                    config['rules'] = [{'enabled': True, 'pathspecs': ['*.' + binary for _, binary in families]}]
                    (root / CONFIG).write_bytes(json_bytes(config))
                    paths = {}
                    for design, binary in families:
                        path = root / ('design.' + binary)
                        api.write(design, path)
                        paths[path] = (api.document_family(design), api.input_identity(path.read_bytes()).version)
                    binary_before = {path: (path.read_bytes(), path.stat().st_mtime_ns) for path in paths}

                    self.assertEqual(len(synchronize(repo, api=api).actions), 4)
                    companions = {root / (path.name + '.git.' + text) for path in paths}
                    text_before = {path: (path.read_bytes(), path.stat().st_mtime_ns) for path in companions}
                    (repo.state_dir / 'state.json').unlink()
                    self.assertTrue(all(message.startswith('verify ') for message in synchronize(repo, api=api).actions))
                    self.assertEqual(binary_before, {path: (path.read_bytes(), path.stat().st_mtime_ns) for path in paths})
                    for path in paths:
                        path.unlink()
                    self.assertEqual(len(synchronize(repo, api=api).actions), 4)
                    for path, (family, version) in paths.items():
                        identity = api.input_identity(path.read_bytes())
                        self.assertEqual((identity.family, identity.version), (family, version))
                        api.read(path).validate()
                    self.assertEqual(text_before, {path: (path.read_bytes(), path.stat().st_mtime_ns) for path in companions})
