"""Check decoded fill fields separately from their compressed representation."""
import base64
from decimal import Decimal
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from xml.etree import ElementTree as ET
import zlib

from diptracelib import native_api as api
from diptracelib.source_syntax import load_text_source
from apps.diptrace_check.check import check_file, compare_conversion, save_and_reopen
from apps.diptrace_check.comparison import model_changes, model_state
from apps.diptrace_check.pcb_fill import pcb_xml_unavailable_fill_return
from apps.diptrace_check.reference import Reference, compare_serializations


_XML = b'''<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board>
  <CopperLayers><Lay Id="0"><Name>Top</Name></Lay><Lay Id="1"><Name>Bottom</Name></Lay></CopperLayers>
  <CopperPours><CopperPour Id="0" Lay="0" Poured="Y" RegionsDone="Y"><Points>
    <Point X="-10" Y="-10"/><Point X="10" Y="-10"/><Point X="10" Y="10"/>
  </Points></CopperPour></CopperPours>
  <CopperPourFillsZ/>
</Board></Source>'''
_PAYLOAD = b'F 0\nL 1 0.4114667 -0.5 2 3 2\nS 1 0.1234667 1 2 3 0.0184667 2\nP 2 3 0.4099667 0 2 0 1 2\n'
_ELEMENT = './Board/CopperPourFillsZ'
_RAW = '/Source[1]/Board[1]/CopperPourFillsZ[1]'
_MODEL = '/Board[1]/CopperPours[1]/CopperPour[1]/Fill[1]'


def with_fill(xml, payload, level=6):
    document = ET.fromstring(xml)
    export = zlib.compressobj(level=level, wbits=-zlib.MAX_WBITS)
    document.find(_ELEMENT).text = base64.b64encode(export.compress(payload)+export.flush()).decode('ascii')
    return ET.tostring(document)


def differences(reference, actual):
    report = compare_serializations(reference, actual, format='dipxml', family='pcb', tolerance=0,
                                    include_differences=True)
    return {row['path']: row for row in report['differences']}


class PcbFillTests(unittest.TestCase):
    def test_older_xml_accounts_for_the_reported_whole_fill_only(self):
        rule = 'pour-fill-recalculation'
        original = api.parse(with_fill(_XML, _PAYLOAD))
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            source = Path(directory)/'fill.dip'
            api.write(original, source, version=62, report=api.ConversionReport())
            checked, report = check_file(source, formats=['dipxml'], version=54,
                                         cycles=3, include_differences=True, report=api.ConversionReport())
            initial = checked['results'][0]['cycles'][0]['initial']
            removed = [row for row in initial['differences'] if row['path'].startswith(_MODEL+'/')]
            self.assertGreater(len(removed), 20)
            self.assertEqual({row['accepted_by'] for row in removed}, {rule})
            self.assertTrue(any(row.rule == rule and row.severity == 'info' for row in report.notices))

            binary = api.read(source)
            data = api.serialize(binary, format='dipxml', version=54, report=api.ConversionReport())
            saved = api.parse(data)

            def compare(owners):
                return compare_conversion(binary, saved, data, projection=('pcb', 'dip', 'dipxml'),
                                          version=54, notice_owners=owners, tolerance=0, include_differences=True)

            self.assertNotIn(rule, compare({})['accepted'])
            point = saved.one('/Board/CopperPours/CopperPour/Points/pt[1]')
            point['X'] += 3.
            changed = compare({rule: {_MODEL}})
            self.assertNotIn(rule, changed['accepted'])
            self.assertTrue(any(row['path'] == point.path+'/X' and row['accepted_by'] is None
                                for row in changed['differences']))

    def test_binary_accounts_for_unavailable_fill_only_on_the_retained_boundary(self):
        rule = 'pour-fill-unavailable'
        root = ET.fromstring(_XML)
        root.find('./Board').remove(root.find(_ELEMENT))
        root.find('./Board/CopperPours/CopperPour').attrib.pop('RegionsDone')
        source = ET.tostring(root)
        pour = _MODEL.removesuffix('/Fill[1]')
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory)/'unavailable.dipxml'
            path.write_bytes(source)
            checked, report = check_file(path, formats=['dip'], version=62,
                                         cycles=2, include_differences=True, report=api.ConversionReport())
            changes = checked['results'][0]['cycles'][0]['initial']['differences']
            self.assertEqual(next(row['accepted_by'] for row in changes if row['path'] == pour+'/Poured'), rule)
            self.assertEqual(next(row['accepted_by'] for row in changes if row['path'] == _MODEL+'/@record'), rule)
            self.assertTrue(any(row.rule == rule and row.severity == 'info' for row in report.notices))

        original = api.parse(source)
        with_geometry = api.parse(with_fill(_XML, _PAYLOAD))
        point = original.one(pour+'/Points/pt[1]')
        point['X'] += .00001
        original.one(pour)['Clearance'] = .601213
        data = api.serialize(original, format='dip', version=62, report=api.ConversionReport())
        reopened = api.parse(data)
        options = dict(projection=('pcb', 'dipxml', 'dip'), version=62, tolerance=0, include_differences=True)
        rounded = compare_conversion(original, reopened, data, notice_owners={rule: {pour}}, **options)
        self.assertIn(rule, rounded['accepted'])
        self.assertEqual(next(row['accepted_by'] for row in rounded['differences'] if row['path'] == point.path+'/X'),
                         'pcb-dip-unavailable-fill-boundary-grid')
        self.assertEqual(next(row['accepted_by'] for row in rounded['differences'] if row['path'] == pour+'/Clearance'),
                         'pcb-positional-pour-clearance-grid')
        self.assertNotIn('pcb-positional-pour-clearance-grid', compare_conversion(original, reopened, data, **options)['accepted'])

        compared = compare_conversion(with_geometry, reopened, data, notice_owners={rule: {pour}}, **options)
        self.assertNotIn(rule, compared['accepted'])
        self.assertTrue(any(row['path'] == _MODEL+'/Lines[1]/Line[1]/@record' and row['accepted_by'] is None
                            for row in compared['differences']))

        reopened.one(pour+'/Points/pt[1]')['X'] += 3.
        compared = compare_conversion(original, reopened, data, notice_owners={rule: {pour}}, **options)
        self.assertNotIn(rule, compared['accepted'])

    def test_mixed_xml_return_accounts_for_the_verified_unfilled_flag(self):
        root = ET.fromstring(_XML)
        root.find('./Board').remove(root.find(_ELEMENT))
        root.find('./Board/CopperPours/CopperPour').attrib.pop('RegionsDone')
        source = ET.tostring(root)
        pour = _MODEL.removesuffix('/Fill[1]')
        flag = pour+'/Poured'
        wire_flag = '/Source[1]'+flag+'[1]/@0'
        rule = 'pour-fill-unavailable'
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory)/'unavailable.dipxml'
            path.write_bytes(source)
            checked, _ = check_file(path, sequences=['dipxml@54,dip@62'], cycles=3, tolerance=0,
                                    include_differences=True, report=api.ConversionReport())
        lane, = checked['mixed_cycles']
        for cycle in lane['cycles'][1:]:
            step = cycle['steps'][0]
            for view, expected in (('model', flag), ('serialized', wire_flag)):
                self.assertEqual(next(row['accepted_by'] for row in step[view]['differences']
                                      if row['path'] == expected), rule)

        report = api.ConversionReport()
        first = api.serialize(api.parse(source), format='dipxml', version=54, report=report)
        original = api.parse(first)
        binary = api.parse(api.serialize(original, format='dip', version=62, report=report))
        returned = api.serialize(binary, format='dipxml', version=54, report=report)
        saved = api.parse(returned)
        left, right = model_changes(original, saved)
        old = load_text_source(first, format='dipxml', family='pcb')
        changed = ET.fromstring(returned)
        changed.find('Board/CopperPours/CopperPour/Points/Point').set('X', '13')
        edited = load_text_source(ET.tostring(changed), format='dipxml', family='pcb')
        self.assertEqual(pcb_xml_unavailable_fill_return(old, edited, left, right, original, saved, {flag}), ({}, {}))

    def test_compression_order_geometry_and_region_are_independent(self):
        original = with_fill(_XML, _PAYLOAD, level=0)
        recompressed = with_fill(_XML, _PAYLOAD, level=9)
        equivalent = differences(original, recompressed)
        self.assertEqual(list(equivalent), [_RAW+'/@0'])
        self.assertEqual(equivalent[_RAW+'/@0']['accepted_by'], 'pcb-xml-fill-compression')

        header, hatch, spoke, polygon = _PAYLOAD.splitlines()
        changed = b'\n'.join((header, hatch.replace(b'2 3 2', b'2 3 7'), polygon.replace(b'2 0 1 2', b'2 0 1 3'),
                              spoke.replace(b'0.0184667', b'0.0284667')))
        measured = differences(original, with_fill(_XML, changed))
        paths = {path.removeprefix(_RAW+'/Pour[0]/') for path, row in measured.items() if not row['accepted_by']}
        self.assertEqual(paths, {'@record-order', 'HatchLines/Line[1]/Region', 'Polygon[1]/Vertex[3]/Y',
                                 'SpokeLines/Line[1]/Width'})

        # A later vertex, a second pour and a missing dataset are structural facts.
        larger = _PAYLOAD.replace(b'P 2 3 ', b'P 2 12 ').rstrip()+b' 3 4'*9+b'\nF 1\n'
        rows = differences(original, with_fill(_XML, larger))
        self.assertIn(_RAW+'/Pour[0]/Polygon[1]/Vertex[12]/Y', rows)
        self.assertIn(_RAW+'/Pour[1]', rows)
        self.assertIsNone(rows[_RAW+'/@pour-order']['accepted_by'])

        malformed = with_fill(_XML, _PAYLOAD+b'P 2 3 1\n')
        opaque = differences(original, malformed)
        self.assertEqual(list(opaque), [_RAW+'/@0'])
        self.assertIsNone(opaque[_RAW+'/@0']['accepted_by'])

    def test_canonical_fill_precision_uses_input_geometry_and_reports_edits(self):
        document = api.parse(with_fill(_XML, _PAYLOAD))
        report = api.ConversionReport()
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            source, reference = (Path(directory)/name for name in ('fill.dip', 'printed.dipxml'))
            source.write_bytes(api.serialize(document, format='dip', version=62, report=report))
            generated = api.serialize(api.read(source, report=report), format='dipxml', version=62, report=report)
            xml = ET.fromstring(generated)
            payload = zlib.decompress(base64.b64decode(xml.find(_ELEMENT).text), wbits=-zlib.MAX_WBITS)
            header, hatch, polygon, spoke = payload.splitlines()
            self.assertEqual([row.split()[0] for row in (header, hatch, polygon, spoke)], [b'F', b'L', b'P', b'S'])
            rounded = hatch.split()
            precise = Decimal(rounded[2].decode('ascii'))
            self.assertNotEqual(precise, precise.quantize(Decimal('.00001')))
            rounded[2] = str(precise.quantize(Decimal('.00001'))).encode('ascii')
            altered = b'\n'.join((header, b' '.join(rounded), polygon, spoke.replace(b' 2', b' 5', 1)+b'\n'))
            reference.write_bytes(with_fill(generated, altered))
            checked, _ = check_file(source, references=[reference], sequences=['dipxml@62,dip@62'],
                                    cycles=3, include_differences=True, report=report)
            comparison, = checked['results'][0]['references']
            rule = 'pcb-xml-canonical-fill-precision'
            modeled = {row['path']: row['accepted_by'] for row in comparison['model']['differences']}
            raw = {row['path']: row['accepted_by'] for row in comparison['serialized']['differences']}
            self.assertEqual(modeled[_MODEL+'/Lines[1]/Line[1]/X1'], rule)
            self.assertEqual(raw[_RAW+'/Pour[0]/HatchLines/Line[1]/X1'], rule)
            self.assertIsNone(raw[_RAW+'/Pour[0]/SpokeLines/Line[1]/X2'])
            self.assertEqual(comparison['status'], 'review')

            rounded[2] = str(Decimal(rounded[2].decode('ascii'))+Decimal('.00001')).encode('ascii')
            off_grid = b'\n'.join((header, b' '.join(rounded), polygon, spoke))
            reference.write_bytes(with_fill(generated, off_grid))
            checked, _ = check_file(source, references=[reference], include_differences=True, report=report)
            comparison, = next(lane for lane in checked['results'] if lane['format'] == 'dipxml')['references']
            self.assertNotIn(rule, comparison['model']['accepted'])
            self.assertNotIn(rule, comparison['serialized']['accepted'])

    def test_fill_unit_projection_requires_the_exact_reopened_coordinate(self):
        original = api.parse(with_fill(_XML, _PAYLOAD))
        coordinate = _MODEL+'/Polygons[1]/Poly[1]/Points[1]/pt[1]/X'
        owner = coordinate.removesuffix('/X')
        original.one(owner)['X'] = -22.4722
        data = api.serialize(original, format='dipxml', version=62,
                             context=api.ExportContext(adapter_options={'units': 'mil'}), report=api.ConversionReport())
        saved = api.parse(data)

        def result():
            checked = compare_conversion(original, saved, data, projection=('pcb', 'dip', 'dipxml'),
                                         version=62, tolerance=0, include_differences=True)
            return next(row['accepted_by'] for row in checked['differences'] if row['path'] == coordinate)

        self.assertEqual(result(), 'pcb-xml-fill-display-units')
        saved.one(owner)['X'] += 0.0001
        self.assertIsNone(result())

    def test_empty_xml_fill_segment_tables_require_a_retained_fill_and_omitted_blocks(self):
        source = b'F 0\nL 0\nS 0\nP 2 3 0.4099667 0 2 0 1 2\n'
        original = api.parse(with_fill(_XML, source))
        wire = api.serialize(original, format='dipxml', version=62, report=api.ConversionReport())
        reopened = api.parse(wire)
        rule = 'pcb-xml-empty-fill-segment-table'
        hatch, spokes = (_MODEL+'/'+field+'[1]/@record' for field in ('Lines', 'SpokeLine'))

        def verify(before=original, after=reopened, output=wire):
            result = compare_conversion(before, after, output, projection=('pcb', 'dipxml', 'dipxml'),
                                        version=62, tolerance=0, include_differences=True)
            return {row['path']: row['accepted_by'] for row in result['differences']}

        verified = verify()
        self.assertEqual((verified[hatch], verified[spokes]), (rule, rule))
        self.assertEqual((verify(output=with_fill(wire, source))[hatch], verify(output=with_fill(wire, source))[spokes]),
                         (None, None))

        populated = api.parse(with_fill(_XML, _PAYLOAD))
        rejected = verify(before=populated)
        self.assertEqual((rejected[hatch], rejected[spokes]), (None, None))

        altered = reopened.clone()
        altered.one(_MODEL+'/Polygons/Poly/Points/pt[1]')['X'] += .1
        following = verify(after=altered)
        self.assertEqual((following[hatch], following[spokes]), (None, None))

    def test_pour_outline_requires_the_editor_grid_and_complete_ordered_geometry(self):
        rule = 'pcb-xml-copper-pour-outline-precision'
        design = api.parse(with_fill(_XML, _PAYLOAD))
        coordinate = '/Board[1]/CopperPours[1]/CopperPour[1]/Points[1]/pt[1]/X'
        design.one(coordinate.removesuffix('/X'))['X'] = 435.4835
        report = api.ConversionReport()
        binary = api.serialize(design, format='dip', version=62, report=report)
        identity = api.input_identity(binary)
        source = api.parse(binary)
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            for version, tick in ((54, Decimal('.0001')), (62, Decimal('.00001'))):
                context = api.export_context('dipxml', units='mm')
                data = api.serialize(source, format='dipxml', version=version, context=context, report=report)
                written = api.parse(data, report=report)
                path = Path(directory)/'outline.dipxml'

                def check(edit=None):
                    tree = ET.fromstring(data)
                    pour = tree.find('Board/CopperPours/CopperPour')
                    points = pour.find('Points')
                    number = Decimal(points[0].get('X')).quantize(tick)
                    points[0].set('X', str(number))
                    if edit == 'wrong-grid-point':
                        points[0].set('X', str(number+tick))
                    if edit == 'edited-vertex':
                        points[1].set('Y', '12')
                    if edit == 'reordered-vertices':
                        first = points[0]
                        points.remove(first)
                        points.append(first)
                    if edit == 'changed-layer':
                        pour.set('Lay', '1')
                    path.write_bytes(ET.tostring(tree, encoding='utf-8'))
                    return Reference.load(path, family='pcb').check(
                        data, actual=written, family='pcb', tolerance=0, source_tolerance=0,
                        report=report, include_differences=True, input_identity=identity,
                        input_delta=source._comparison_delta(written))

                verified = check()
                self.assertEqual(verified['model']['accepted'], {rule: 1})
                self.assertEqual(verified['serialized']['accepted'], {rule: 1})
                self.assertEqual(verified['model']['differences'][0]['path'], coordinate)
                for edit in ('wrong-grid-point', 'edited-vertex', 'reordered-vertices', 'changed-layer'):
                    with self.subTest(version=version, edit=edit):
                        rejected = check(edit)
                        self.assertNotIn(rule, rejected['model']['accepted'])
                        self.assertNotIn(rule, rejected['serialized']['accepted'])
                        self.assertTrue(rejected['serialized']['needs_review'])

    def test_board_outline_precision_keeps_order_and_arc_flags(self):
        tree = ET.fromstring(_XML)
        board = tree.find('Board')
        outline = board.find('CopperPours/CopperPour')
        outline.tag = 'BoardOutline'
        outline.attrib.clear()
        outline.find('Points')[0].set('Arc', 'Y')
        board.remove(board.find('CopperPours'))
        board.append(outline)
        source = api.parse(ET.tostring(tree, encoding='utf-8'))
        coordinate = '/Board[1]/Points[1]/pt[1]/X'
        source.one(coordinate.removesuffix('/X'))['X'] = 435.4835
        report = api.ConversionReport()
        binary = api.serialize(source, format='dip', version=62, report=report)
        source, identity = api.parse(binary), api.input_identity(binary)
        rule = 'pcb-xml-board-outline-precision'
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory)/'outline.dipxml'
            for unit in ('mm', 'mil'):
                context = api.export_context('dipxml', units=unit)
                data = api.serialize(source, format='dipxml', version=54, context=context, report=report)
                written = api.parse(data)

                def check(edit=None):
                    tree = ET.fromstring(data)
                    points = tree.find('Board/BoardOutline/Points')
                    tick = Decimal('.0001')
                    number = Decimal(points[0].get('X')).quantize(tick)
                    points[0].set('X', str(number))
                    if edit == 'wrong-grid-point':
                        points[0].set('X', str(number+tick))
                    elif edit == 'changed-arc':
                        points[0].set('Arc', 'N')
                    elif edit == 'reordered-vertices':
                        point = points[0]
                        points.remove(point)
                        points.append(point)
                    path.write_bytes(ET.tostring(tree, encoding='utf-8'))
                    return Reference.load(path, family='pcb').check(
                        data, actual=written, family='pcb', tolerance=0, source_tolerance=0, report=report,
                        include_differences=True, input_identity=identity,
                        input_delta=source._comparison_delta(written))

                with self.subTest(unit=unit):
                    verified = check()
                    self.assertEqual(verified['model']['accepted'].get(rule), 1)
                    self.assertEqual(verified['serialized']['accepted'].get(rule), 1)
                    self.assertEqual(verified['model']['differences'][0]['path'], coordinate)
                for edit in ('wrong-grid-point', 'changed-arc', 'reordered-vertices'):
                    with self.subTest(unit=unit, edit=edit):
                        rejected = check(edit)
                        self.assertNotIn(rule, rejected['model']['accepted'])
                        self.assertNotIn(rule, rejected['serialized']['accepted'])
                        self.assertTrue(rejected['serialized']['needs_review'])

    def test_xml_board_outline_display_conversion_verifies_the_ordered_geometry(self):
        rule = 'pcb-xml-board-outline-display-units'
        original_wire = b'''<Source Type="DipTrace-PCB" Version="4.3.0.5" Units="mm"><Board>
          <BoardOutline><Points><Point X="0.125" Y="0"/><Point X="2" Y="-1" Arc="Y"/>
          <Point X="4" Y="0"/><Point X="4" Y="4"/><Point X="0" Y="4"/></Points></BoardOutline>
        </Board></Source>'''
        original = api.parse(original_wire)
        data = api.serialize(original, format='dipxml', version=62, context=api.export_context('dipxml', units='mil'),
                             report=api.ConversionReport())
        model_x = '/Board[1]/Points[1]/pt[1]/X'
        wire_x = '/Source[1]/Board[1]/BoardOutline[1]/Points[1]/Point[1]/X[1]/@0'

        def verify(wire):
            reopened = api.parse(wire)
            model = compare_conversion(original, reopened, wire, projection=('pcb', 'dipxml', 'dipxml'),
                                       version=62, tolerance=0, include_differences=True)
            serialized = compare_serializations(original_wire, wire, format='dipxml', family='pcb', tolerance=0,
                include_differences=True, first_save_models=(original, reopened))
            return tuple({row['path']: row['accepted_by'] for row in comparison['differences']}
                         for comparison in (model, serialized))

        model, serialized = verify(data)
        self.assertEqual(model[model_x], rule)
        self.assertEqual(serialized[wire_x], rule)
        self.assertIsNone(serialized[wire_x.removesuffix('X[1]/@0')+'Arc[1]/@0'])
        for edit in ('moved', 'arc', 'reordered'):
            with self.subTest(edit=edit):
                changed = ET.fromstring(data)
                points = changed.find('Board/BoardOutline/Points')
                if edit == 'moved':
                    points[0].set('X', '5')
                elif edit == 'arc':
                    points[1].set('Arc', 'N')
                else:
                    first = points[0]
                    points.remove(first)
                    points.append(first)
                model, serialized = verify(ET.tostring(changed))
                self.assertIsNone(model[model_x])
                self.assertIsNone(serialized[wire_x])

    def test_pour_outline_unit_projection_preserves_the_rest_of_the_boundary(self):
        rule = 'pcb-xml-copper-pour-outline-units'
        outline = '/Board[1]/CopperPours[1]/CopperPour[1]/Points[1]'
        coordinate = outline+'/pt[1]/X'
        original = api.parse(with_fill(_XML, _PAYLOAD))
        original.one(coordinate.removesuffix('/X'))['X'] = -22.4722
        data = api.serialize(original, format='dipxml', version=62,
                             context=api.export_context('dipxml', units='mil'), report=api.ConversionReport())
        actual = api.parse(data)

        def result(reopened):
            compared = compare_conversion(original, reopened, data, projection=('pcb', 'dip', 'dipxml'),
                                          version=62, tolerance=0, include_differences=True)
            return {row['path']: row['accepted_by'] for row in compared['differences']}

        self.assertEqual(result(actual)[coordinate], rule)
        actual.one(outline+'/pt[2]')['Y'] += .0001
        changed = result(actual)
        self.assertIsNone(changed[coordinate])
        self.assertIsNone(changed[outline+'/pt[2]/Y'])

    def test_pour_setting_quantization_and_xml_display_units_require_the_same_pour(self):
        original = api.parse(_XML)
        pour = original.one('/Board/CopperPours/CopperPour')
        lengths = {'LineWidth': .457201, 'Clearance': .457201, 'LineSpacing': .457203,
                   'SpokeWidth': .989998, 'SMD_SpokeWidth': .990001, 'BoardClearance': 1.980001}
        pour.update(lengths | {'MinimumArea': 6.8225463})
        report = api.ConversionReport()
        for format, version in (('dip', 62), ('asc', 53)):
            data, saved, _, notices = save_and_reopen(original, model_state(original), api=api, format=format,
                version=version, context=None, read_context=None, label='pour settings', first_conversion=True, report=report)
            if format == 'dip':
                binary = saved

            def positional(output, wire=data):
                result = compare_conversion(original, output, wire, projection=('pcb', 'dipxml', format),
                                            version=version, notice_owners=notices, tolerance=0, include_differences=True)
                return {row['path']: row['accepted_by'] for row in result['differences']}

            with self.subTest(format=format):
                verified = positional(saved)
                for field in lengths:
                    rule = 'pcb-positional-pour-clearance-grid' if field == 'Clearance' else 'pcb-positional-pour-length-grid'
                    self.assertEqual(verified[pour.path+'/'+field], rule)
                area = pour.path+'/MinimumArea'
                self.assertEqual(verified[area], 'pcb-positional-pour-area-grid')

                changed = saved.clone()
                changed.one(pour.path)['MinimumArea'] += .0001
                self.assertIsNone(positional(changed)[area])
                changed.one(pour.path)['Layer'] = changed.one('/Board/Layers/Layer[2]')
                self.assertIsNone(positional(changed)[pour.path+'/LineWidth'])
                if format == 'asc':
                    before = b'(LineWidth 0.4572)'
                    self.assertIn(before, data)
                    self.assertIsNone(positional(saved, data.replace(before, b'(LineWidth 0.4573)', 1))[pour.path+'/LineWidth'])

        binary_pour = binary.one(pour.path)
        for field in ('ShieldGroup', 'TraceShieldGroup'):
            if binary_pour.has(field):
                del binary_pour[field]
        wire = api.serialize(binary, format='dipxml', version=54,
                             context=api.export_context('dipxml', units='mil'), report=report)
        written = api.parse(wire)

        def display(output, data=wire):
            result = compare_conversion(binary, output, data, projection=('pcb', 'dip', 'dipxml'),
                                        version=54, tolerance=0, include_differences=True)
            return {row['path']: row['accepted_by'] for row in result['differences']}

        verified = display(written)
        for field in (*lengths, 'MinimumArea'):
            self.assertEqual(verified[pour.path+'/'+field], 'pcb-xml-copper-pour-setting-units')
        for field in ('ShieldGroup', 'TraceShieldGroup'):
            self.assertEqual(verified[pour.path+'/'+field], 'pcb-xml-pour-unassigned-shielding')

        tree = ET.fromstring(wire)
        first = tree.find('Board/CopperPours/CopperPour')
        first.set('LineWidth', '6.001')
        self.assertIsNone(display(written, ET.tostring(tree, encoding='utf-8'))[pour.path+'/LineWidth'])
        first.set('ShieldGroup', '5')
        shielding = display(written, ET.tostring(tree, encoding='utf-8'))
        self.assertIsNone(shielding[pour.path+'/ShieldGroup'])
        self.assertEqual(shielding[pour.path+'/TraceShieldGroup'], 'pcb-xml-pour-unassigned-shielding')
        altered = written.clone()
        altered.one(pour.path+'/Points/pt[2]')['X'] += .01
        self.assertIsNone(display(altered)[pour.path+'/LineWidth'])
        self.assertIsNone(display(altered)[pour.path+'/TraceShieldGroup'])

    def test_pcb_asc_pour_outline_grid_requires_the_same_written_boundary(self):
        rule = 'pcb-asc-pour-outline-grid'
        shielding = 'pcb-asc-pour-unassigned-shielding'
        clearance = 'pcb-positional-pour-clearance-grid'
        original = api.parse(_XML.replace(b'Poured="Y" RegionsDone="Y"', b'Poured="N"'))
        pour = original.one('/Board/CopperPours/CopperPour')
        pour.update({'ShieldGroup': -1, 'TraceShieldGroup': -1, 'UseNetClearance': False, 'Clearance': .601213})
        point = pour.one('Points/pt[1]')
        point['X'] = -29.99976
        data = api.serialize(original, format='asc', version=53, report=api.ConversionReport())
        saved = api.parse(data)

        def proof(output, wire=data):
            checked = compare_conversion(original, output, wire, projection=('pcb', 'dipxml', 'asc'),
                                         version=53, tolerance=0, include_differences=True)
            return {row['path']: row['accepted_by'] for row in checked['differences']}

        neutral = [pour.path+'/'+name for name in ('ShieldGroup', 'TraceShieldGroup')]
        clearance_path = pour.path+'/Clearance'
        verified = proof(saved)
        self.assertEqual(verified[point.path+'/X'], rule)
        self.assertEqual([verified[path] for path in neutral], [shielding]*2)
        self.assertEqual(verified[clearance_path], clearance)
        old_point = b'(pt -29.9998 30)'
        self.assertEqual(data.count(old_point), 1)
        altered_wire = data.replace(old_point, b'(pt -29.9997 30)')
        changed = proof(saved, altered_wire)
        self.assertIsNone(changed[point.path+'/X'])
        self.assertIsNone(changed[clearance_path])
        self.assertEqual([changed[path] for path in neutral], [None]*2)

        altered = saved.clone()
        altered.one(pour.path)['Layer'] = altered.one('/Board/Layers/Layer[2]')
        changed = proof(altered)
        self.assertIsNone(changed[point.path+'/X'])
        self.assertEqual([changed[path] for path in neutral], [None]*2)
        altered = saved.clone()
        altered.one(pour.path+'/Points/pt[2]')['Y'] += .0001
        self.assertIsNone(proof(altered)[point.path+'/X'])
        altered = saved.clone()
        altered.one(pour.path)['UseNetClearance'] = True
        self.assertIsNone(proof(altered)[clearance_path])

        active = original.clone()
        active.one(pour.path)['ShieldGroup'] = 1
        report = api.ConversionReport()
        projected = api.serialize(active, format='asc', version=53, report=report)
        comparison = compare_conversion(active, api.parse(projected), projected, projection=('pcb', 'dipxml', 'asc'),
                                        version=53, tolerance=0, include_differences=True)
        active_result = {row['path']: row['accepted_by'] for row in comparison['differences']}
        self.assertIsNone(active_result[neutral[0]])
        self.assertEqual(active_result[neutral[1]], shielding)
        self.assertTrue(any(note.rule == 'copper-pour-options' and note.severity == 'warning' for note in report.notices))

        binary = api.serialize(original, format='dip', version=62, report=api.ConversionReport())
        comparison = compare_conversion(original, api.parse(binary), binary, projection=('pcb', 'dipxml', 'dip'),
                                        version=62, tolerance=0, include_differences=True)
        binary_result = {row['path']: row['accepted_by'] for row in comparison['differences']}
        self.assertEqual(binary_result[clearance_path], clearance)

    def test_pcb_positional_board_outline_grid_requires_the_same_arcs_and_written_vertices(self):
        design = api.parse(b'''<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board>
            <BoardOutline><Points><Point X="0" Y="0"/><Point X="2" Y="-1.000012" Arc="Y"/>
              <Point X="4" Y="0"/><Point X="4" Y="4"/><Point X="0" Y="4"/></Points></BoardOutline>
          </Board></Source>''')
        vertex = design.one('/Board/Points/pt[2]')
        coordinate = vertex.path+'/Y'
        rule = 'pcb-positional-board-outline-grid'
        for format, version in (('dip', 62), ('asc', 53)):
            with self.subTest(format=format):
                data = api.serialize(design, format=format, version=version, report=api.ConversionReport())
                saved = api.parse(data)

                def verify(output, wire=data):
                    result = compare_conversion(design, output, wire, projection=('pcb', 'dipxml', format),
                                                version=version, tolerance=0, include_differences=True)
                    return {row['path']: row['accepted_by'] for row in result['differences']}

                self.assertEqual(verify(saved)[coordinate], rule)
                changed = saved.clone()
                changed.one(vertex.path)['Arc'] = False
                self.assertIsNone(verify(changed)[coordinate])
                if format == 'asc':
                    original = b'(pt 6 3 "Y")'
                    self.assertEqual(data.count(original), 1)
                    self.assertIsNone(verify(saved, data.replace(original, b'(pt 6 3.0001 "Y")'))[coordinate])
