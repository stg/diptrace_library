"""Reference accuracy is independent from self-consistency and drift."""
from contextlib import redirect_stderr, redirect_stdout
from copy import deepcopy
from decimal import Decimal
import io
import json
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch
from xml.etree import ElementTree as ET

from diptracelib import ConversionReport, RecordInit, export_context, new_schematic, parse, pcb, read, schematic, serialize
from diptracelib.common import asc
from apps.common.tests.design_cases import add_schematic_part, pcb_layout
from apps.diptrace_check.acceptance import (
    pcb_asc_pad_angle_precision, pcb_serialized_projection, schematic_asc_placement_angle_grid,
)
from apps.diptrace_check.check import check_file, main
from apps.diptrace_check.comparison import compare, compare_ordered, model_changes
from apps.diptrace_check.reference import (
    Reference, compare_binary, compare_serializations, pcb_asc_legacy_placement_clearance,
    pcb_asc_serialized_supplier_defaults, source_document, source_rows, source_snapshot,
)


class ReferenceTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory(dir=Path(__file__).parent)
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)

    def pair(self, family='schematic', format='dchxml', version=52, units='mm'):
        if family == 'schematic':
            document = new_schematic()
            part = add_schematic_part(document, 'Resistor', 'R1')
            part['Value'] = '10k'
            native, native_version = 'dch', 46
        else:
            document = pcb_layout()
            native, native_version = 'dip', 54
        source = self.root / ('source.'+native)
        source.write_bytes(serialize(document, format=native, version=native_version, report=ConversionReport()))
        original = read(source, report=ConversionReport())
        reference = self.root / 'reference.data'  # Content identifies the format.
        context = export_context(format, family=family, units=units)
        reference.write_bytes(serialize(original, format=format, version=version,
                                        context=context, report=ConversionReport()))
        return source, reference

    def reference_result(self, source, reference, **options):
        result, _ = check_file(source, references=[reference], report=ConversionReport(), **options)
        return result, next(item for lane in result['results'] for item in lane['references'])

    def test_pcb_xml_reports_footprint_sharing_without_accepting_geometry(self):
        source = b'''<Source Type="DipTrace-PCB" Version="4.3.0.5" Units="mm">
          <Library Type="DipTrace-ComponentLibrary" Version="4.3.0.5" Units="mm">
            <Components><Component><Part RefDes="J" PartType="Normal" Type="Free">
              <Name>Header</Name><Pattern Style="Shared"/>
            </Part></Component></Components>
            <Library Type="DipTrace-PatternLibrary" Version="4.3.0.5" Units="mm">
              <Patterns><Pattern PatternStyle="Shared" Type="Free"><Name>Header</Name>
                <Shapes><Shape Type="Line"><Points><Item X="0" Y="0"/><Item X="2" Y="0"/></Points></Shape></Shapes>
              </Pattern></Patterns>
            </Library>
          </Library>
          <Board><Components>
            <Component Id="1" PatternStyle="Shared"><RefDes>J1</RefDes></Component>
            <Component Id="2" PatternStyle="Shared"><RefDes>J2</RefDes></Component>
          </Components></Board>
        </Source>'''
        tree = ET.fromstring(source)
        patterns = tree.find('Library/Library/Patterns')
        added = deepcopy(patterns[0])
        added.set('PatternStyle', 'Separate')
        added.find('Shapes/Shape/Points/Item').set('X', '1')
        patterns.append(added)
        tree.find('Board/Components/Component[@Id="2"]').set('PatternStyle', 'Separate')
        tree.find('Library/Components/Component/Part/Pattern').set('Style', 'Separate')
        saved = ET.tostring(tree, encoding='utf-8')
        path = '/Source[1]/Library[1]/Library[1]/Patterns[1]/Pattern'
        options = dict(format='dipxml', family='pcb', tolerance=0, include_differences=True)

        split = compare_serializations(source, saved, **options)
        report = split['footprint_sharing']
        self.assertEqual(report['counts'], {'split': 1})
        split_example = dict(change='split', before=[path+'[1]'], after=[path+'[1]', path+'[2]'],
                             placements=2, cached_parts=1)
        self.assertEqual(report['examples'], [split_example])
        self.assertTrue(any('/Pattern[2]/Shapes[' in row.get('after_path', row['path'])
                            and row['after'] == 1 and row['accepted_by'] is None for row in split['differences']))

        merged = compare_serializations(saved, source, **options)
        self.assertEqual(merged['footprint_sharing']['counts'], {'merge': 1})
        self.assertEqual(merged['footprint_sharing']['examples'],
                         [dict(split_example, change='merge', before=split_example['after'], after=split_example['before'])])

        tree.find('Board/Components/Component[@Id="2"]/RefDes').text = 'J3'
        changed_owners = compare_serializations(source, ET.tostring(tree), **options)
        self.assertNotIn('footprint_sharing', changed_owners)

    def test_schematic_xml_supplemental_styles_keep_membership_and_order_visible(self):
        for version in (46, 52):
            with self.subTest(version=version):
                self.assert_schematic_xml_supplemental_comparison(version)

    def assert_schematic_xml_supplemental_comparison(self, version):
        tree = ET.fromstring(serialize(new_schematic(), format='dchxml', version=version))
        tree.find('Schematic/DesignCache').set('Count', '1')
        catalogue = tree.find('Library/Components')
        for index, (style, name, x) in enumerate((('Active', 'Active', '0'), ('First', 'Repeated', '2'),
                                                 ('Second', 'Repeated', '4'), ('Old', 'Removed', '6'))):
            component = ET.SubElement(catalogue, 'Component', {'Id': str(index), 'ComponentStyle': style})
            part = ET.SubElement(component, 'Part', {'Id': '0', 'RefDes': 'U', 'PartType': 'Normal'})
            ET.SubElement(part, 'Name').text = name
            ET.SubElement(part, 'PartName').text = 'A'
            ET.SubElement(ET.SubElement(part, 'Pins'), 'Pin', {'X': x, 'Y': '0'})
            if style == 'First':
                ET.SubElement(ET.SubElement(part, 'Shapes'), 'Shape', {'Id': '0', 'Type': 'Text', 'Angle': '4.7124'})
        placements = tree.find('Schematic/Components')
        for index, style in enumerate(('First', 'Second', 'Old')):
            part = ET.SubElement(placements, 'Part', {'Id': str(index), 'Sheet': '0', 'ComponentStyle': style,
                                                      'ComponentPart': '0'})
            ET.SubElement(part, 'RefDes').text = f'U{index+1}'

        saved = deepcopy(tree)
        table = saved.find('Library/Components')
        first, second, removed = table[1:]
        first.find('Part/Pins/Pin').set('X', '3')
        first.find('Part/Shapes/Shape').set('Angle', '4.71238898038469')
        first.set('ComponentStyle', 'FirstWritten')
        second.set('ComponentStyle', 'SecondWritten')
        table[1:] = [second, first, removed]
        removed.set('ComponentStyle', 'New')
        removed.find('Part/Name').text = 'Added'
        for index, component in enumerate(table):
            component.set('Id', str(index))
        for placement, style in zip(saved.findall('Schematic/Components/Part'),
                                    ('FirstWritten', 'SecondWritten', 'New'), strict=True):
            placement.set('ComponentStyle', style)

        def compare_saved():
            result = compare_serializations(ET.tostring(tree), ET.tostring(saved), format='dchxml', family='schematic',
                                            tolerance=0, include_differences=True)
            return {row['path']: row for row in result['differences']}

        scope = '/Source[1]/Library[1]/Components[1]'
        first = scope+'/Component[2]'
        fields = compare_saved()
        edit = fields[first+'/Part[1]/Pins[1]/Pin[1]/X[1]/@0']
        self.assertEqual((edit['before'], edit['after'], edit['accepted_by']), (2, 3, None))
        self.assertEqual(edit['after_path'], edit['path'].replace('Component[2]', 'Component[3]'))
        angle = fields[first+'/Part[1]/Shapes[1]/Shape[1]/Angle[1]/@0']
        self.assertEqual(angle['accepted_by'], 'schematic-xml-text-drawing-angle-print')
        self.assertEqual(angle['after_path'], angle['path'].replace('Component[2]', 'Component[3]'))
        order = fields[first+'/@position']
        self.assertEqual((order['before'], order['after'], order['accepted_by']), (2, 3, None))
        self.assertEqual(fields[scope+'/Component[4]']['kind'], 'removed')
        added, = [row for row in fields.values() if row.get('after_path') == scope+'/Component[4]'
                  and row['kind'] == 'added' and row['after_type'] == 'record' and row['after'] == 'Component']
        self.assertIsNone(added['accepted_by'])
        key = '/Source[1]/Schematic[1]/Components[1]/Part[1]/ComponentStyle[1]/@0'
        self.assertIsNone(fields[key]['accepted_by'])

        saved.findall('Schematic/Components/Part')[1].set('Id', '0')
        ambiguous = compare_saved()
        self.assertFalse(any(row['kind'] == 'catalogue-position' for row in ambiguous.values()))
        self.assertNotIn(first+'/@position', ambiguous)
        self.assertEqual(ambiguous[first+'/Part[1]/Pins[1]/Pin[1]/X[1]/@0']['after'], 4)

    def test_legacy_schematic_xml_matches_footprints_by_their_placed_owners(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46))
        library = source.find('Library/Library')
        style = ET.SubElement(library.find('PadStyles'), 'PadStyle', {'Name': 'Main', 'Type': 'Surface'})
        ET.SubElement(style, 'MainStack', {'Shape': 'Rectangle', 'Width': '1', 'Height': '1'})
        for index, key in enumerate(('First', 'Second')):
            footprint = ET.SubElement(library.find('Patterns'), 'Pattern', {'PatternStyle': key})
            ET.SubElement(footprint, 'Name').text = 'Repeated footprint'
            ET.SubElement(footprint, 'DefPad', {'Style': 'Main'})
            pad = ET.SubElement(ET.SubElement(footprint, 'Pads'), 'Pad',
                                {'Id': '1', 'X': str(1 + 10*index), 'Y': '0', 'Style': 'Main'})
            ET.SubElement(pad, 'Number').text = '1'
            component = ET.SubElement(source.find('Library/Components'), 'Component', {'ComponentStyle': key})
            part = ET.SubElement(component, 'Part', {'RefDes': 'U', 'PartType': 'Normal'})
            ET.SubElement(part, 'Name').text = 'Repeated symbol'
            ET.SubElement(part, 'PartName').text = 'A'
            ET.SubElement(part, 'Pattern', {'Style': key})
            placed = ET.SubElement(source.find('Schematic/Components'), 'Part',
                                   {'ComponentStyle': key, 'ComponentPart': '0', 'Id': str(index), 'Sheet': '0'})
            ET.SubElement(placed, 'RefDes').text = f'U{index + 1}'

        saved = deepcopy(source)
        catalogue = saved.find('Library/Library/Patterns')
        catalogue[0].find('Pads/Pad').set('X', '2')
        catalogue[1].find('Pads/Pad').set('X', '12')
        catalogue[:] = reversed(catalogue)

        def compare():
            result = compare_serializations(ET.tostring(source), ET.tostring(saved), format='dchxml', family='schematic',
                                            tolerance=0, include_differences=True)
            return {row['path']: row for row in result['differences']}

        first = '/Source[1]/Library[1]/Library[1]/Patterns[1]/Pattern[1]'
        coordinate = first+'/Pads[1]/Pad[1]/X[1]/@0'
        for profile in ('4.3.0.5', '4.9.5.0', '5.2.0.1', '5.3.5.1'):
            with self.subTest(profile=profile):
                for header in (saved, saved.find('Library'), saved.find('Library/Library')):
                    header.set('Version', profile)
                fields = compare()
                edit = fields[coordinate]
                self.assertEqual((edit['before'], edit['after'], edit['accepted_by']), (1, 2, None))
                self.assertEqual(edit['after_path'], coordinate.replace('Pattern[1]', 'Pattern[2]'))
                order = fields[first+'/@position']
                self.assertEqual((order['after'], order['accepted_by']), (2, None))

        saved.findall('Schematic/Components/Part')[1].set('Id', '0')
        fields = compare()
        self.assertNotIn(first+'/@position', fields)
        self.assertEqual(fields[coordinate]['after'], 12)

    def test_schematic_xml_aligns_complete_placed_units_while_reporting_their_changes(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        catalogue = source.find('Library/Components')
        package = ET.SubElement(catalogue, 'Component', {'Id': '0', 'ComponentStyle': 'Package'})
        placements = source.find('Schematic/Components')
        for index, name in enumerate(('A', 'B')):
            unit = ET.SubElement(package, 'Part', {'Id': str(index), 'PartType': 'Normal'})
            ET.SubElement(unit, 'PartName').text = name
            ET.SubElement(ET.SubElement(unit, 'Pins'), 'Pin', {'X': '2', 'Y': '0'})
            place = ET.SubElement(placements, 'Part', {
                'Id': str(index), 'UpdateId': '17', 'AllowParts': 'Y', 'Sheet': '0',
                'ComponentStyle': 'Package', 'ComponentPart': str(index),
            })
            ET.SubElement(place, 'RefDes').text = 'U1'
            ET.SubElement(place, 'PartName').text = name
        unrelated = ET.SubElement(catalogue, 'Component', {'Id': '1', 'ComponentStyle': 'Unrelated'})
        ET.SubElement(ET.SubElement(unrelated, 'Part'), 'PartName').text = 'Spare'

        saved = deepcopy(source)
        written = saved.find('Library/Components')
        written[:] = [written[1], written[0]]
        unit = written[1].findall('Part')[1]
        unit.set('RefDes', 'U')
        ET.SubElement(unit, 'Name').text = 'Device'
        unit.find('Pins/Pin').set('X', '5')

        def compare_saved():
            return compare_serializations(ET.tostring(source), ET.tostring(saved), format='dchxml',
                                          family='schematic', tolerance=0, include_differences=True)['differences']

        before = '/Source[1]/Library[1]/Components[1]/Component[1]/Part[2]'
        after = before.replace('Component[1]', 'Component[2]')
        differences = compare_saved()
        edit, = [diff for diff in differences if diff['path'] == before+'/Pins[1]/Pin[1]/X[1]/@0']
        self.assertEqual((edit['before'], edit['after'], edit['accepted_by']), (2, 5, None))
        self.assertEqual(edit['after_path'], after+'/Pins[1]/Pin[1]/X[1]/@0')
        for field in ('RefDes[1]/@0', 'Name[1]/@0'):
            row, = [diff for diff in differences if diff.get('after_path') == after+'/'+field]
            self.assertIsNone(row['accepted_by'])

        saved.findall('Schematic/Components/Part')[1].set('UpdateId', '18')
        self.assertFalse(any(diff['path'] == edit['path'] and diff.get('after_path') == edit['after_path']
                             for diff in compare_saved()))

    def test_schematic_xml_matches_renumbered_placements_by_saved_identity(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        catalogue = source.find('Library/Components')
        placements = source.find('Schematic/Components')
        for index in range(2):
            style = f'Style{index}'
            component = ET.SubElement(catalogue, 'Component', {'Id': str(index), 'ComponentStyle': style})
            unit = ET.SubElement(component, 'Part', {'Id': '0', 'RefDes': 'U', 'PartType': 'Normal'})
            ET.SubElement(unit, 'Name').text = 'Repeated'
            ET.SubElement(ET.SubElement(unit, 'Pins'), 'Pin', {'X': str(2+index), 'PadId': '0'})
            row = ET.SubElement(placements, 'Part', {
                'Id': str(index), 'UpdateId': str(17+index), 'Sheet': '0', 'ComponentStyle': style, 'ComponentPart': '0',
            })
            ET.SubElement(row, 'RefDes').text = f'U{index+1}'
            ET.SubElement(ET.SubElement(row, 'Pins'), 'Pin', {'NetId': str(index)})

        saved = deepcopy(source)
        parts = saved.find('Schematic/Components')
        parts[:] = [parts[1], parts[0]]
        parts[0].set('Id', '10')
        parts[1].set('Id', '11')
        parts[1].find('Pins/Pin').set('NetId', '3')
        definitions = saved.find('Library/Components')
        definitions[:] = [definitions[1], definitions[0]]
        definitions[1].find('Part/Pins/Pin').set('X', '5')

        def compare_saved():
            return {row['path']: row for row in compare_serializations(
                ET.tostring(source), ET.tostring(saved), format='dchxml', family='schematic',
                tolerance=0, include_differences=True)['differences']}

        result = compare_saved()
        part = '/Source[1]/Schematic[1]/Components[1]/Part[1]'
        moved = part.replace('Part[1]', 'Part[2]')
        for field, a, b in (('/Id[1]/@0', 0, 11), ('/@position', 1, 2), ('/Pins[1]/Pin[1]/NetId[1]/@0', 0, 3)):
            fact = result[part+field]
            self.assertEqual((fact['before'], fact['after'], fact['accepted_by']), (a, b, None))
            self.assertEqual(fact['after_path'], moved+('' if field == '/@position' else field))
        style = '/Source[1]/Library[1]/Components[1]/Component[1]/Part[1]/Pins[1]/Pin[1]/X[1]/@0'
        fact = result[style]
        self.assertEqual((fact['before'], fact['after'], fact['accepted_by']), (2, 5, None))
        self.assertEqual(fact['after_path'], style.replace('Component[1]', 'Component[2]'))

        parts[1].set('Id', '10')
        self.assertNotIn(part+'/@position', compare_saved())
        parts[1].set('Id', '11')
        sheet = saved.find('Schematic/SheetSettings/Sheets/Sheet/Name')
        sheet.text = 'Different sheet'
        self.assertNotIn(part+'/@position', compare_saved())

    def test_schematic_xml_pin_net_keys_require_the_same_complete_pin_membership(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        catalogue = source.find('Library/Components')
        component = ET.SubElement(catalogue, 'Component', {'Id': '0', 'ComponentStyle': 'Component'})
        unit = ET.SubElement(component, 'Part', {'Id': '0', 'PartType': 'Normal'})
        pin = ET.SubElement(ET.SubElement(unit, 'Pins'), 'Pin', {'Id': '0', 'PadId': '1', 'Orientation': '0'})
        ET.SubElement(pin, 'Name').text = 'Signal'
        ET.SubElement(pin, 'PadNumber').text = '1'
        placements = source.find('Schematic/Components')
        for index in range(2):
            part = ET.SubElement(placements, 'Part', {
                'Id': str(index), 'UpdateId': str(21+index), 'Sheet': '0',
                'ComponentStyle': 'Component', 'ComponentPart': '0',
            })
            ET.SubElement(part, 'RefDes').text = f'U{index+1}'
            ET.SubElement(ET.SubElement(part, 'Pins'), 'Pin', {'Id': '0', 'NetId': '1'})
        nets = source.find('Schematic/Nets')
        if nets is None:
            nets = ET.SubElement(source.find('Schematic'), 'Nets')
        for index, name in enumerate(('Signal', 'Ground'), 1):
            net = ET.SubElement(nets, 'Net', {'Id': str(index), 'HiddenId': str(30+index)})
            ET.SubElement(net, 'Name').text = name

        saved = deepcopy(source)
        parts = saved.find('Schematic/Components')
        parts[:] = [parts[1], parts[0]]
        for index, row in enumerate(parts, 10):
            row.set('Id', str(index))
            row.find('Pins/Pin').set('NetId', '5')
        saved.find('Schematic/Nets/Net').set('Id', '5')

        def compare_saved():
            return {row['path']: row for row in compare_serializations(
                ET.tostring(source), ET.tostring(saved), format='dchxml', family='schematic',
                tolerance=0, include_differences=True)['differences']}

        first = '/Source[1]/Schematic[1]/Components[1]/Part[1]/Pins[1]/Pin[1]/NetId[1]/@0'
        second = first.replace('/Part[1]/', '/Part[2]/')
        result = compare_saved()
        for path, target in ((first, second), (second, first)):
            fact = result[path]
            self.assertEqual((fact['before'], fact['after']), (1, 5))
            self.assertEqual(fact['after_path'], target)
            self.assertEqual(fact['accepted_by'], 'schematic-xml-placed-pin-net-key')
        self.assertIsNone(result['/Source[1]/Schematic[1]/Nets[1]/Net[1]/Id[1]/@0']['accepted_by'])

        parts[0].find('Pins/Pin').set('NetId', '2')
        result = compare_saved()
        self.assertTrue(all(result[path]['accepted_by'] is None for path in (first, second)))
        parts[0].find('Pins/Pin').set('NetId', '5')
        saved.find('Library/Components/Component/Part/Pins/Pin').set('PadId', '2')
        self.assertIsNone(compare_saved()[first]['accepted_by'])
        saved.find('Library/Components/Component/Part/Pins/Pin').set('PadId', '1')
        saved.findall('Schematic/Nets/Net')[1].find('Name').text = 'Signal'
        self.assertIsNone(compare_saved()[first]['accepted_by'])

    def test_schematic_xml_pin_net_keys_follow_the_resolved_hierarchy_connector(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        children = source.find('Schematic/SheetSettings/Sheets')
        sheet = ET.SubElement(children, 'Sheet')
        for field, value in {'Id': '1', 'Name': 'Child', 'Type': 'Hierarchy Block', 'BlockId': '25'}.items():
            ET.SubElement(sheet, field).text = value
        catalogue = source.find('Library/Components')
        block = ET.SubElement(catalogue, 'Component', {'Id': '0', 'ComponentStyle': 'Block'})
        unit = ET.SubElement(block, 'Part', {'Id': '0', 'PartType': 'Hierarchy Block', 'Int1': '1'})
        pin = ET.SubElement(ET.SubElement(unit, 'Pins'), 'Pin', {'Id': '0', 'PadId': '1', 'Orientation': '0'})
        ET.SubElement(pin, 'Name').text = 'Signal'
        ET.SubElement(pin, 'PadNumber').text = 'Connector'
        port = ET.SubElement(catalogue, 'Component', {'Id': '1', 'ComponentStyle': 'Port'})
        ET.SubElement(port, 'Part', {'Id': '0', 'PartType': 'Hierarchy Connector'})
        placements = source.find('Schematic/Components')
        placed = ET.SubElement(placements, 'Part', {
            'Id': '0', 'UpdateId': '81', 'Sheet': '0', 'BlockId': '25', 'ComponentStyle': 'Block', 'ComponentPart': '0',
        })
        ET.SubElement(placed, 'RefDes').text = 'U1'
        ET.SubElement(ET.SubElement(placed, 'Pins'), 'Pin', {'Id': '0', 'NetId': '1'})
        for index in (1, 2):
            connector = ET.SubElement(placements, 'Part', {
                'Id': str(index), 'UpdateId': str(81+index), 'Sheet': '1', 'ComponentStyle': 'Port', 'ComponentPart': '0',
            })
            ET.SubElement(connector, 'RefDes').text = 'Connector'
        nets = source.find('Schematic/Nets')
        if nets is None:
            nets = ET.SubElement(source.find('Schematic'), 'Nets')
        net = ET.SubElement(nets, 'Net', {'Id': '1', 'HiddenId': '30'})
        ET.SubElement(net, 'Name').text = 'Signal'

        saved = deepcopy(source)
        parts = saved.findall('Schematic/Components/Part')
        parts[1].set('Id', '11')
        parts[2].set('Id', '12')
        selected = saved.find('Library/Components/Component/Part/Pins/Pin')
        selected.set('PadId', '11')
        parts[0].find('Pins/Pin').set('NetId', '5')
        saved.find('Schematic/Nets/Net').set('Id', '5')

        def compare_saved():
            return {row['path']: row for row in compare_serializations(
                ET.tostring(source), ET.tostring(saved), format='dchxml', family='schematic',
                tolerance=0, include_differences=True)['differences']}

        pin_net = '/Source[1]/Schematic[1]/Components[1]/Part[1]/Pins[1]/Pin[1]/NetId[1]/@0'
        pin_connector = '/Source[1]/Library[1]/Components[1]/Component[1]/Part[1]/Pins[1]/Pin[1]/PadId[1]/@0'
        differences = compare_saved()
        self.assertEqual(differences[pin_net]['accepted_by'], 'schematic-xml-placed-pin-net-key')
        self.assertIsNone(differences[pin_connector]['accepted_by'])

        selected.set('PadId', '12')
        self.assertIsNone(compare_saved()[pin_net]['accepted_by'])
        selected.set('PadId', '11')
        parts[0].set('BlockId', '26')
        self.assertIsNone(compare_saved()[pin_net]['accepted_by'])

    def test_project_xml_footprint_alignment_keeps_changed_fields_and_positions_visible(self):
        for family, format, document in (('schematic', 'dchxml', new_schematic()),
                                         ('pcb', 'dipxml', pcb_layout())):
            with self.subTest(family=family):
                original = ET.fromstring(serialize(document, format=format, report=ConversionReport()))
                catalogue = original.find('Library/Library/Patterns')
                catalogue.clear()
                for key, name, x in (('A', 'Package A', '1'), ('B', 'Package B', '2'),
                                     ('C1', 'Repeated package', '3'), ('C2', 'Repeated package', '4')):
                    pattern = ET.SubElement(catalogue, 'Pattern', {'PatternStyle': key})
                    ET.SubElement(pattern, 'Name').text = name
                    ET.SubElement(pattern, 'Origin', {'X': x, 'Y': '0'})
                components = original.find('Library/Components')
                components.clear()
                part = ET.SubElement(ET.SubElement(components, 'Component'), 'Part')
                ET.SubElement(part, 'Pattern', {'Style': 'A'})

                saved = deepcopy(original)
                target = saved.find('Library/Library/Patterns')
                a, b, ca, cb = list(target)
                target[:] = [cb, b, a, ca]
                a.find('Origin').set('X', '8')
                a.set('PatternStyle', 'A2')
                saved.find('Library/Components/Component/Part/Pattern').set('Style', 'A2')

                result = compare_serializations(ET.tostring(original), ET.tostring(saved), format=format,
                                                family=family, tolerance=0, include_differences=True)
                scope = '/Source[1]/Library[1]/Library[1]/Patterns[1]'
                fields = {row['path']: row for row in result['differences']}
                coordinate = '/Origin[1]/X[1]/@0'
                width = fields[scope+'/Pattern[1]'+coordinate]
                self.assertEqual((width['before'], width['after']), (1, 8))
                self.assertEqual(width['after_path'], scope+'/Pattern[3]'+coordinate)
                self.assertIsNone(width['accepted_by'])
                self.assertEqual([path for path in fields if path.endswith(coordinate)],
                                 [scope+'/Pattern[1]'+coordinate])
                for i in (1, 3, 4):
                    self.assertIsNone(fields[scope+f'/Pattern[{i}]/@position']['accepted_by'])
                self.assertIsNone(fields[scope+'/Pattern[1]/PatternStyle[1]/@0']['accepted_by'])
                selector = '/Source[1]/Library[1]/Components[1]/Component[1]/Part[1]/Pattern[1]/Style[1]/@0'
                self.assertIsNone(fields[selector]['accepted_by'])

                cached = [root.find('Library/Components') for root in (original, saved)]
                for table in cached:
                    for index, key in enumerate(('C1', 'C2'), 1):
                        part = ET.SubElement(ET.SubElement(table, 'Component'), 'Part', {'RefDes': 'U'})
                        ET.SubElement(part, 'Name').text = f'Cached part {index}'
                        ET.SubElement(part, 'Pattern', {'Style': key})
                cb.find('Origin').set('X', '5')
                changed = compare_serializations(ET.tostring(original), ET.tostring(saved), format=format,
                                                 family=family, tolerance=0, include_differences=True)
                row, = [row for row in changed['differences'] if row['path'] == scope+'/Pattern[4]'+coordinate]
                self.assertEqual((row['before'], row['after']), (4, 5))
                self.assertEqual(row['after_path'], scope+'/Pattern[1]'+coordinate)
                self.assertIsNone(row['accepted_by'])
                for table in cached:
                    del table[-2:]
                cb.find('Origin').set('X', '4')

                if family == 'pcb':
                    for root in (original, saved):
                        placements = root.find('Board/Components')
                        placements.clear()
                        for index, key in enumerate(('C1', 'C2'), 1):
                            placed = ET.SubElement(placements, 'Component', {'Id': str(index), 'PatternStyle': key})
                            ET.SubElement(placed, 'RefDes').text = f'U{index}'
                    cb.find('Origin').set('X', '5')
                    changed = compare_serializations(ET.tostring(original), ET.tostring(saved), format=format,
                                                     family=family, tolerance=0, include_differences=True)
                    moved, = [row for row in changed['differences'] if row['path'] == scope+'/Pattern[4]'+coordinate]
                    self.assertEqual((moved['before'], moved['after']), (4, 5))
                    self.assertEqual(moved['after_path'], scope+'/Pattern[1]'+coordinate)
                    self.assertIsNone(moved['accepted_by'])
                    cb.find('Origin').set('X', '4')

                target.remove(ca)
                fifth = deepcopy(ca)
                fifth.find('Name').text = 'Added package'
                target.insert(1, fifth)
                changed = compare_serializations(ET.tostring(original), ET.tostring(saved), format=format,
                                                 family=family, tolerance=0, include_differences=True)
                self.assertTrue(any(row['kind'] == 'removed' and row['path'] == scope+'/Pattern[3]'
                                    for row in changed['differences']))
                self.assertTrue(any(row['kind'] == 'added' and row.get('after_path') == scope+'/Pattern[2]'
                                    for row in changed['differences']))

    def test_schematic_xml_pairs_same_named_footprints_by_their_placed_units(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        patterns = source.find('Library/Library/Patterns')
        symbols = source.find('Library/Components')
        placements = source.find('Schematic/Components')
        for index, key in enumerate(('Left', 'Right'), 1):
            pattern = ET.SubElement(patterns, 'Pattern', {'PatternStyle': key})
            ET.SubElement(pattern, 'Name').text = 'Same name'
            ET.SubElement(pattern, 'Origin', X=str(5*index), Y='0')
            declaration = ET.SubElement(symbols, 'Component', {'ComponentStyle': f'Symbol{index}'})
            for label in ('A', 'B'):
                part = ET.SubElement(declaration, 'Part', RefDes='U', PartType='Normal')
                ET.SubElement(part, 'Name').text = 'Same symbol'
                ET.SubElement(part, 'PartName').text = label
                if label == 'A':
                    ET.SubElement(part, 'Pattern', Style=key)
            placed = ET.SubElement(placements, 'Part', Id=str(index), Sheet='0', UpdateId=str(20+index),
                                   ComponentStyle=f'Symbol{index}', ComponentPart='1')
            ET.SubElement(placed, 'RefDes').text = f'U{index}'

        generated = deepcopy(source)
        catalogue = generated.find('Library/Library/Patterns')
        left, right = catalogue
        catalogue[:] = [right, left]
        left.find('Origin').set('X', '6')
        right.find('Origin').set('X', '11')
        left.set('PatternStyle', 'LeftSaved')
        right.set('PatternStyle', 'RightSaved')
        symbols = generated.find('Library/Components')
        for index, symbol in enumerate(symbols, 1):
            symbol.set('ComponentStyle', f'SavedSymbol{index}')
            selector = symbol.find('Part/Pattern')
            selector.set('Style', selector.get('Style') + 'Saved')
        generated_placements = generated.findall('Schematic/Components/Part')
        for index, placed in enumerate(generated_placements, 1):
            placed.set('ComponentStyle', f'SavedSymbol{index}')

        def verify():
            return compare_serializations(ET.tostring(source), ET.tostring(generated), format='dchxml',
                                          family='schematic', tolerance=0, include_differences=True)['differences']

        rows = verify()
        prefix = '/Source[1]/Library[1]/Library[1]/Patterns[1]'
        changes = {row['path']: row for row in rows}
        x = '/Origin[1]/X[1]/@0'
        for first, last, before, after in ((1, 2, 5, 6), (2, 1, 10, 11)):
            path = prefix+f'/Pattern[{first}]'
            coordinate = changes[path+x]
            self.assertEqual((coordinate['before'], coordinate['after'], coordinate['accepted_by']), (before, after, None))
            self.assertEqual(coordinate['after_path'], prefix+f'/Pattern[{last}]'+x)
            self.assertIsNone(changes[path+'/@position']['accepted_by'])
            self.assertIsNone(changes[path+'/PatternStyle[1]/@0']['accepted_by'])

        generated_placements[1].set('Id', '1')
        self.assertFalse(any(row['path'].endswith('/@position') for row in verify()))
        generated_placements[1].set('Id', '2')
        generated_placements[1].set('ComponentStyle', 'SavedSymbol1')
        self.assertFalse(any(row['path'].endswith('/@position') for row in verify()))

    def test_schematic_xml_pairs_cache_only_footprints_by_the_complete_symbol(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        source.find('Schematic/DesignCache').set('Count', '2')
        patterns = source.find('Library/Library/Patterns')
        symbols = source.find('Library/Components')
        for index, secondary in enumerate(('B', 'C'), 1):
            pattern = ET.SubElement(patterns, 'Pattern', {'PatternStyle': f'Package{index}'})
            ET.SubElement(pattern, 'Name').text = 'Repeated footprint'
            ET.SubElement(pattern, 'Origin', X=str(5*index), Y='0')
            symbol = ET.SubElement(symbols, 'Component', {'ComponentStyle': f'Symbol{index}'})
            for label in ('A', secondary):
                part = ET.SubElement(symbol, 'Part', RefDes='U', PartType='Normal')
                ET.SubElement(part, 'Name').text = 'Repeated symbol'
                ET.SubElement(part, 'PartName').text = label
                if label == 'A':
                    ET.SubElement(part, 'Pattern', Style=f'Package{index}')

        generated = deepcopy(source)
        catalogue = generated.find('Library/Library/Patterns')
        left, right = catalogue
        catalogue[:] = [right, left]
        left.find('Origin').set('X', '6')
        right.find('Origin').set('X', '11')
        symbols = generated.find('Library/Components')
        first, second = symbols
        symbols[:] = [second, first]

        def verify():
            return compare_serializations(ET.tostring(source), ET.tostring(generated), format='dchxml',
                                          family='schematic', tolerance=0, include_differences=True)['differences']

        rows = verify()
        prefix = '/Source[1]/Library[1]/Library[1]/Patterns[1]'
        geometry, = (row for row in rows if row['path'] == prefix+'/Pattern[1]/Origin[1]/X[1]/@0')
        self.assertEqual((geometry['before'], geometry['after'], geometry['accepted_by']), (5, 6, None))
        self.assertEqual(geometry['after_path'], prefix+'/Pattern[2]/Origin[1]/X[1]/@0')
        self.assertEqual(sum(row['path'].endswith('/@position') for row in rows), 2)

        second.findall('Part')[1].find('PartName').text = 'B'
        self.assertFalse(any(row['path'].endswith('/@position') for row in verify()))
        second.findall('Part')[1].find('PartName').text = 'C'
        second.find('Part/Pattern').set('Style', 'Package1')
        self.assertFalse(any(row['path'].endswith('/@position') for row in verify()))

    def test_legacy_shared_footprint_verifies_recovery_switches_and_hole_sizes(self):
        tree = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46))
        tree.find('Schematic/DesignCache').set('Count', '2')
        library = tree.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="3" Height="3"/></PadStyle>'))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Physical"><Name>Contact footprint</Name><DefPad Style="Signal"/>
            <Origin X="0.5" Y="0.5"/>
            <Pads><Pad Id="1" X="0" Y="0" Style="Signal"><Number>1</Number></Pad></Pads>
            <Holes><Hole Id="1" X="0" Y="0.21043333333333334" Diam="1.0734333333333334" HoleDiam="0.5769333333333333"/></Holes>
            <RecoveryCode Generator="N" Model="N"/>
          </Pattern>'''))
        for index in range(2):
            tree.find('Library/Components').append(ET.fromstring(f'''
              <Component ComponentStyle="Symbol{index}"><Part RefDes="U" PartType="Normal">
                <Name>Part {index}</Name><Pins><Pin X="0" Y="0" PadId="1"/></Pins><Pattern Style="Physical"/>
              </Part></Component>'''))
            tree.find('Schematic/Components').append(ET.fromstring(f'''
              <Part ComponentStyle="Symbol{index}" Id="{index}" Sheet="0"><RefDes>U{index+1}</RefDes><Pins><Pin/></Pins></Part>'''))
        native = self.root/'switches.dch'
        reference = self.root/'reference.dchxml'
        native.write_bytes(serialize(parse(ET.tostring(tree)), format='dch', version=52, report=ConversionReport()))
        generated = serialize(read(native), format='dchxml', version=46, report=ConversionReport())
        canonical = ET.fromstring(generated)
        patterns = canonical.find('Library/Library/Patterns')
        physical, = patterns
        physical.remove(physical.find('RecoveryCode'))
        physical.find('Holes/Hole').attrib.update({'Y': '0.2104', 'Diam': '1.0734', 'HoleDiam': '0.5769'})
        alias = deepcopy(physical)
        alias.set('PatternStyle', 'EditorCopy')
        patterns.append(alias)
        canonical.find('Library/Components/Component[2]/Part/Pattern').set('Style', 'EditorCopy')
        switches = 'dchxml-preserved-recovery-switches'
        sharing = 'schematic-xml-shared-footprint-declaration'
        hole_rule = 'dchxml-footprint-hole-precision'

        def verify():
            reference.write_bytes(ET.tostring(canonical, encoding='utf-8'))
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return result

        omitted = verify()
        self.assertEqual(omitted['model']['accepted'][switches], 8)
        self.assertTrue(any(row['path'].endswith('/RecoveryCode[1]/Model[1]/@0') and row['accepted_by'] == switches
                            for row in omitted['serialized']['differences']))
        self.assertEqual(omitted['model']['accepted'][hole_rule], 12)
        self.assertEqual(omitted['serialized']['accepted'][hole_rule], 3)
        self.assertTrue(any(row['path'].endswith('/Hole[1]/Y[1]/@0') and row['accepted_by'] == hole_rule
                            for row in omitted['serialized']['differences']))
        self.assertIn(sharing, omitted['serialized']['accepted'])

        for footprint in (physical, alias):
            footprint.find('Holes/Hole').set('HoleDiam', '0.58')
        resized = verify()
        self.assertEqual(resized['model']['accepted'][hole_rule], 8)
        self.assertTrue(any(row['path'].endswith('/HoleDiam') and row['accepted_by'] is None
                            for row in resized['model']['differences']))
        self.assertNotIn(sharing, resized['serialized']['accepted'])
        for footprint in (physical, alias):
            footprint.find('Holes/Hole').set('HoleDiam', '0.5769')

        for axis, offset in (('X', '0.1'), ('Y', '0.2105')):
            coordinate = physical.find('Holes/Hole').get(axis)
            for footprint in (physical, alias):
                footprint.find('Holes/Hole').set(axis, offset)
            moved = verify()
            self.assertNotIn(hole_rule, moved['model']['accepted'])
            self.assertNotIn(hole_rule, moved['serialized']['accepted'])
            self.assertNotIn(sharing, moved['serialized']['accepted'])
            for footprint in (physical, alias):
                footprint.find('Holes/Hole').set(axis, coordinate)

        ET.SubElement(alias, 'RecoveryCode', Generator='Y', Model='Y')
        explicit = verify()
        self.assertEqual(explicit['model']['accepted'][switches], 4)
        self.assertNotIn(sharing, explicit['serialized']['accepted'])

    def test_schematic_xml_reports_shared_footprint_rows_only_with_verified_users(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        source.find('Schematic/DesignCache').set('Count', '2')
        source.find('Library/Library/PadStyles').append(ET.fromstring(
            '<PadStyle Name="Main" Type="Through" Hole="0.5"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        patterns = source.find('Library/Library/Patterns')
        symbols = source.find('Library/Components')
        placements = source.find('Schematic/Components')
        for index, key in enumerate(('Package1', 'Package2')):
            pattern = ET.fromstring(f'''
              <Pattern PatternStyle="{key}" Id="{index}" Width="5.1"><Name>Same package</Name>
                <DefPad Style="Main"/><Origin X="0" Y="0"/><Pads>
                  <Pad Id="1" X="1" Y="0"><Number>1</Number></Pad>
                  <Pad Id="2" X="3" Y="0"><Number>2</Number></Pad>
                </Pads>
              </Pattern>''')
            patterns.append(pattern)
            symbols.append(ET.fromstring(f'''
              <Component ComponentStyle="Symbol{index}"><Part RefDes="U" PartType="Normal">
                <Name>Part {index}</Name><Pins><Pin Id="0" PadId="1"><Name>Input {index}</Name></Pin></Pins>
                <Pattern Style="{key}"/>
              </Part></Component>'''))
            placements.append(ET.fromstring(f'''
              <Part ComponentStyle="Symbol{index}" ComponentPart="0" Id="{index}" Sheet="0">
                <RefDes>U{index+1}</RefDes>
              </Part>'''))
        generated = deepcopy(source)
        catalogue = generated.find('Library/Library/Patterns')
        survivor, alias = catalogue
        catalogue.remove(alias)
        survivor.attrib.pop('Id')
        survivor.set('Width', '5')
        generated.find('Library/Components/Component[@ComponentStyle="Symbol1"]/Part/Pattern').set('Style', 'Package1')
        style = generated.find('Library/Library/PadStyles/PadStyle')
        style.set('Side', 'Top')
        style.set('HoleH', '0.5')
        rule = 'schematic-xml-shared-footprint-declaration'

        def verify(first=source, last=generated):
            return compare_serializations(ET.tostring(first), ET.tostring(last), format='dchxml',
                                          family='schematic', tolerance=0, include_differences=True)

        result = verify()
        rows = {row['path']: row for row in result['differences']}
        prefix = '/Source[1]/Library[1]/Library[1]/Patterns[1]'
        old_paths, new_paths = [prefix+'/Pattern[1]', prefix+'/Pattern[2]'], [prefix+'/Pattern[1]']
        usage = dict(placements=2, cached_parts=2)
        self.assertEqual(result['footprint_sharing'],
                         dict(counts={'merge': 1}, examples=[dict(change='merge', before=old_paths, after=new_paths, **usage)]))
        self.assertEqual(verify(generated, source)['footprint_sharing'],
                         dict(counts={'split': 1}, examples=[dict(change='split', before=new_paths, after=old_paths, **usage)]))
        self.assertEqual(rows[prefix+'/Pattern[2]']['kind'], 'removed')
        self.assertEqual(rows[prefix+'/Pattern[2]']['accepted_by'], rule)
        self.assertEqual(rows[prefix+'/Pattern[2]/Pads[1]/Pad[1]/X[1]/@0']['accepted_by'], rule)
        self.assertIsNone(rows[prefix+'/Pattern[1]/Width[1]/@0']['accepted_by'])
        selector = '/Source[1]/Library[1]/Components[1]/Component[2]/Part[1]/Pattern[1]/Style[1]/@0'
        self.assertEqual((rows[selector]['before'], rows[selector]['after'], rows[selector]['accepted_by']),
                         ('Package2', 'Package1', rule))

        for row, field, altered in (
            (survivor.find('Pads/Pad'), 'X', '1.1'),
            (style, 'HoleH', '0.4'),
            (generated.find('Library/Components/Component[@ComponentStyle="Symbol1"]/Part/Pins/Pin'), 'PadId', '2'),
            (generated.find('Schematic/Components/Part[@Id="1"]'), 'ComponentStyle', 'Symbol0'),
        ):
            actual = row.get(field)
            row.set(field, altered)
            changed = verify()
            self.assertNotIn(rule, changed['accepted'])
            if field in ('X', 'HoleH'):
                self.assertEqual(changed['footprint_sharing'], result['footprint_sharing'])
                self.assertTrue(any(fact['after'] == Decimal(altered) and fact['accepted_by'] is None
                                    for fact in changed['differences']))
            else:
                self.assertNotIn('footprint_sharing', changed)
            row.set(field, actual)

        measured_source, measured_saved = map(deepcopy, (source, generated))
        for doc, width, offset, diameter, stroke in (
            (measured_source, '7.874', '3.5433', '127.9528', '1.9685'),
            (measured_saved, '7.8740000000000006', '3.5433000000000003', '127.95280000000001', '1.9685000000000001'),
        ):
            doc.set('Units', 'mil')
            library = doc.find('Library/Library')
            library.set('Units', 'mil')
            pad = library.find('PadStyles/PadStyle')
            pad.find('MainStack').set('Width', width)
            ET.SubElement(ET.SubElement(pad, 'Terminals'), 'Terminal', Shape='Rectangle',
                          X=offset, Y='0', Width=width, Height='1')
            for package in library.findall('Patterns/Pattern'):
                ET.SubElement(ET.SubElement(package, 'Holes'), 'Hole', Id='1', X='2', Y='0', Diam='2', HoleDiam=diameter)
                drawing = ET.SubElement(ET.SubElement(package, 'Shapes'), 'Shape', Id='1', Type='Line', LineWidth=stroke)
                points = ET.SubElement(drawing, 'Points')
                ET.SubElement(points, 'Point', X='0', Y='0')
                ET.SubElement(points, 'Point', X='3', Y='0')

        self.assertIn(rule, verify(measured_source, measured_saved)['accepted'])
        for row, field in (
            (measured_saved.find('Library/Library/PadStyles/PadStyle/Terminals/Terminal'), 'Width'),
            (measured_saved.find('Library/Library/Patterns/Pattern/Holes/Hole'), 'HoleDiam'),
            (measured_saved.find('Library/Library/Patterns/Pattern/Shapes/Shape'), 'LineWidth'),
        ):
            actual = row.get(field)
            row.set(field, str(Decimal(actual) + Decimal('0.001')))
            self.assertNotIn(rule, verify(measured_source, measured_saved)['accepted'])
            row.set(field, actual)

        extra_symbol = deepcopy(source.find('Library/Components/Component[@ComponentStyle="Symbol1"]'))
        extra_symbol.set('ComponentStyle', 'Supplemental')
        symbols.append(extra_symbol)
        self.assertNotIn(rule, verify()['accepted'])

        # A redundant supplemental declaration can disappear when its users
        # keep their own inline classification and select the active symbol.
        active = symbols.find('Component[@ComponentStyle="Symbol1"]')
        active_saved = generated.find('Library/Components/Component[@ComponentStyle="Symbol1"]')
        for owner in (active, active_saved):
            owner.find('Part').append(ET.fromstring('<Category Index="1">Logic</Category>'))
        extra_symbol.find('Part').append(ET.fromstring('<Category Index="0">Other logic</Category>'))
        retained = deepcopy(extra_symbol)
        retained.set('ComponentStyle', 'Retained')
        retained.find('Part/Name').text = 'Retained symbol'
        symbols.append(retained)
        saved = deepcopy(retained)
        saved.set('ComponentStyle', 'Saved')
        saved.find('Part/Pattern').set('Style', 'Package1')
        generated.find('Library/Components').append(saved)
        for doc, folded_key, retained_key in ((source, 'Supplemental', 'Retained'), (generated, 'Symbol1', 'Saved')):
            table = doc.find('Schematic/Components')
            for index, key in enumerate((folded_key, retained_key), 2):
                table.append(ET.fromstring(f'''
                  <Part ComponentStyle="{key}" Id="{index}" Sheet="0" ComponentPart="0">
                    <RefDes>U{index+1}</RefDes><Category Index="0">Other logic</Category>
                    <Pins><Pin Id="0" NetId="4"/></Pins>
                  </Part>'''))

        differences = verify()['differences']
        self.assertTrue(any(row['path'] == prefix+'/Pattern[2]' and row['accepted_by'] == rule for row in differences))
        self.assertTrue(any(row['path'].endswith('/Component[4]/Part[1]/Pattern[1]/Style[1]/@0')
                            and row['accepted_by'] == rule for row in differences))
        self.assertTrue(any(row['path'].endswith('/Component[3]') and row['kind'] == 'removed'
                            and row['accepted_by'] is None for row in differences))

        placement = generated.find('Schematic/Components/Part[@Id="2"]')
        earlier = source.find('Schematic/Components/Part[@Id="2"]')
        for owner in (earlier, placement):
            ET.SubElement(owner, 'Name').text = 'Placed logic'
        ET.SubElement(earlier, 'BaseName')
        base_name = ET.SubElement(placement, 'BaseName')
        base_name.text = 'Placed logic'
        self.assertIn(rule, verify()['accepted'])
        base_name.text = 'Changed base name'
        self.assertNotIn(rule, verify()['accepted'])
        base_name.text = 'Placed logic'

        for owner, attr, value in ((placement.find('Category'), 'Index', '1'),
                                   (placement.find('Pins/Pin'), 'NetId', '5'),
                                   (extra_symbol.find('Part/Pins/Pin'), 'PadId', '2')):
            original = owner.get(attr)
            owner.set(attr, value)
            self.assertNotIn(rule, verify()['accepted'])
            owner.set(attr, original)

        extra_use = ET.SubElement(source.find('Schematic'), 'Unknown', ComponentStyle='Supplemental')
        self.assertNotIn(rule, verify()['accepted'])
        source.find('Schematic').remove(extra_use)

        symbols.remove(extra_symbol)
        symbols.append(extra_symbol)
        self.assertIn(rule, verify()['accepted'])

    def test_legacy_shared_footprint_uses_authored_drill_and_contour_proofs_for_supplemental_symbols(self):
        document = new_schematic()
        for index in (1, 2):
            part = add_schematic_part(document, f'Header {index}', f'J{index}')
            for pin in (1, 2):
                part.child('Pins').add('Pin', schematic.new_pin()).update({
                    'Name': f'Contact {index}.{pin}', 'Number': pin, 'StringNumber': str(pin),
                })
        tree = ET.fromstring(serialize(document, format='dchxml', version=46))
        library = tree.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring('''
          <PadStyle Name="Round drill" Type="Through" HoleType="Round" Hole="1.6" HoleH="0.3">
            <MainStack Shape="Ellipse" Width="1.7" Height="1.7">
              <Points><Item X="0" Y="0"/><Item X="1" Y="0"/><Item X="0" Y="1"/></Points>
            </MainStack>
          </PadStyle>'''))
        library.find('PadStyles').append(ET.fromstring('''
          <PadStyle Name="Slot" Type="Through" HoleType="Obround" Hole="0.6" HoleH="1.4">
            <MainStack Shape="Rectangle" Width="1" Height="2"/>
          </PadStyle>'''))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Header" Width="3.7" Height="1.7"><Name>Header footprint</Name>
            <DefPad Style="Round drill"/><Origin X="0" Y="0"/>
            <Pads>
              <Pad Id="1" Style="Round drill" X="-1" Y="0"><Number>1</Number></Pad>
              <Pad Id="2" Style="Slot" X="1" Y="0"><Number>2</Number></Pad>
            </Pads>
          </Pattern>'''))
        for symbol in tree.findall('Library/Components/Component/Part'):
            ET.SubElement(symbol, 'Pattern', Style='Header')
            for index, pin in enumerate(symbol.findall('Pins/Pin'), 1):
                pin.set('PadId', str(index))

        native = self.root / 'headers.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(parse(ET.tostring(tree)), format='dch', version=52))
        generated = serialize(read(native), format='dchxml', version=46)
        canonical = ET.fromstring(generated)
        self.assertEqual(canonical.find('Schematic/DesignCache').get('Count'), '0')
        catalogue = canonical.find('Library/Library/Patterns')
        survivor, = catalogue
        alias = deepcopy(survivor)
        alias.set('PatternStyle', 'PatType1')
        catalogue.append(alias)
        placements = canonical.findall('Library/Components/Component/Part/Pattern')
        self.assertEqual(len(placements), 2)
        placements[1].set('Style', 'PatType1')
        style = canonical.find('Library/Library/PadStyles/PadStyle[@HoleType="Round"]')
        slot = canonical.find('Library/Library/PadStyles/PadStyle[@HoleType="Obround"]')
        style.set('Hole', '1.6')
        style.attrib.pop('HoleH')
        stack = style.find('MainStack')
        stack.remove(stack.find('Points'))
        stack.text = None
        slot.set('HoleH', '1.4')
        rule = 'schematic-xml-shared-footprint-declaration'
        drill = 'dchxml-through-drill-display-units'
        body = '/Source[1]/Library[1]/Library[1]/Patterns[1]/Pattern[2]'

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return result['serialized']

        raw = compare_serializations(ET.tostring(canonical), generated, format='dchxml', family='schematic', tolerance=0)
        self.assertNotIn(rule, raw['accepted'])
        result = verify()
        self.assertIn('dchxml-preserved-inactive-drill', result['accepted'])
        self.assertIn('dchxml-preserved-inactive-contour', result['accepted'])
        for field in ('Hole', 'HoleH'):
            self.assertTrue(any(row['path'].endswith(f'/{field}[1]/@0') and row['accepted_by'] == drill
                                for row in result['differences']))
        self.assertTrue(any(row['path'] == body and row['accepted_by'] == rule for row in result['differences']))

        for row, field, altered in ((style, 'Hole', '1.0'), (slot, 'HoleH', '1.3'),
                                     (alias.find('Pads/Pad'), 'X', '-1.1')):
            actual = row.get(field)
            row.set(field, altered)
            changed = verify()
            self.assertNotIn(rule, changed['accepted'])
            self.assertTrue(any(item['path'].endswith(f'/{field}[1]/@0') and item['before'] == Decimal(altered)
                                and item['accepted_by'] is None for item in changed['differences']))
            row.set(field, actual)

    def test_legacy_shared_footprint_combines_verified_fields_from_identical_source_declarations(self):
        canonical = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46))
        canonical.find('Schematic/DesignCache').set('Count', '1')
        library = canonical.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        patterns = library.find('Patterns')
        for key in ('Primary', 'Supplemental'):
            patterns.append(ET.fromstring(f'''
              <Pattern PatternStyle="{key}" Float1="0.95"><Name>Contact footprint</Name>
                <DefPad Style="Signal"/><Origin X="0" Y="0"/>
                <Pads><Pad Id="1" X="0" Y="0" Angle="1.5708"><Number>1</Number></Pad>
                  <Pad Id="2" X="1" Y="0"><Number>2</Number></Pad></Pads>
              </Pattern>'''))
        components = canonical.find('Library/Components')
        components.extend(ET.fromstring('''
          <Components>
            <Component ComponentStyle="Active">
              <Part RefDes="U" PartType="Normal" Type="Free"><Name>Dual contact</Name><PartName>A</PartName>
                <Pins><Pin Id="1" PadId="1"><Name>Input</Name></Pin></Pins><Pattern Style="Primary"/></Part>
              <Part PartType="Normal" Type="Free"><PartName>B</PartName>
                <Pins><Pin Id="1" PadId="2"><Name>Supply</Name></Pin></Pins></Part>
            </Component>
            <Component ComponentStyle="Extra">
              <Part RefDes="J" PartType="Normal" Type="Free"><Name>Mounted contact</Name><PartName>A</PartName>
                <Pins><Pin Id="1" PadId="1"><Name>Input</Name></Pin></Pins><Pattern Style="Supplemental"/></Part>
              <Part PartType="Normal" Type="Free"><PartName>B</PartName>
                <Pins><Pin Id="1" PadId="2"><Name>Supply</Name></Pin></Pins></Part>
            </Component>
          </Components>'''))
        canonical.find('Schematic/Components').extend(ET.fromstring('''
          <Components>
            <Part ComponentStyle="Extra" ComponentPart="0" Id="0" UpdateId="1" Sheet="0" AllowParts="Y">
              <RefDes>J1</RefDes><PartName>A</PartName></Part>
            <Part ComponentStyle="Extra" ComponentPart="1" Id="1" UpdateId="1" Sheet="0" AllowParts="Y">
              <RefDes>J1</RefDes><PartName>B</PartName></Part>
          </Components>'''))
        generated = deepcopy(canonical)
        saved_patterns = generated.find('Library/Library/Patterns')
        survivor, redundant = saved_patterns
        saved_patterns.remove(redundant)
        survivor.attrib.update({'PatternStyle': 'Shared', 'Float1': '0.9500000000000001'})
        survivor.find('Pads/Pad').set('Angle', '1.5707963267948966')
        secondary = generated.find('Library/Components/Component[@ComponentStyle="Active"]/Part[2]')
        secondary.set('RefDes', 'U')
        name = ET.SubElement(secondary, 'Name')
        name.text = 'Dual contact'
        mounted = generated.find('Library/Components/Component[@ComponentStyle="Extra"]/Part[2]')
        mounted.set('RefDes', 'J')
        ET.SubElement(mounted, 'Name').text = 'Mounted contact'
        for selector in generated.findall('Library/Components/Component/Part/Pattern'):
            selector.set('Style', 'Shared')

        rule = 'schematic-xml-shared-footprint-declaration'
        angle = 'dchxml-cached-pad-angle-precision'
        spacing = 'dchxml-footprint-setting-mm-precision'
        body = '/Source[1]/Library[1]/Library[1]/Patterns[1]'
        angle_path = '/Pads[1]/Pad[1]/Angle[1]/@0'
        spacing_path = '/Float1[1]/@0'

        def verify(*, complete=True):
            # Supply field proofs from different identical declarations, as
            # when the active and placed readbacks cover different fields.
            def projected(_, __):
                first, second = body+'/Pattern[1]', body+'/Pattern[2]'
                verified = {first+angle_path: angle}
                if complete:
                    verified[(second+spacing_path, first+spacing_path)] = spacing
                return verified

            return compare_serializations(ET.tostring(canonical), ET.tostring(generated), format='dchxml',
                                          family='schematic', tolerance=0, include_differences=True, projection=projected)

        result = verify()
        rows = {row['path']: row for row in result['differences']}
        self.assertEqual(rows[body+'/Pattern[1]']['accepted_by'], rule)
        self.assertEqual(rows[body+'/Pattern[2]'+angle_path]['accepted_by'], angle)
        self.assertEqual(rows[body+'/Pattern[2]'+spacing_path]['accepted_by'], spacing)
        self.assertEqual(sum(row['accepted_by'] == rule and row['path'].endswith('/Style[1]/@0')
                             for row in result['differences'] if '/Components[1]/' in row['path']), 2)
        header = '/Source[1]/Library[1]/Components[1]/Component[1]/Part[2]/Name[1]'
        self.assertIsNone(rows[header]['accepted_by'])
        self.assertNotIn(rule, verify(complete=False)['accepted'])

        name.text = 'Independent contact'
        self.assertNotIn(rule, verify()['accepted'])
        name.text = 'Dual contact'
        for node, field, changed in ((secondary.find('Pins/Pin'), 'PadId', '1'),
                                     (mounted.find('Pins/Pin'), 'PadId', '1'),
                                     (patterns[1].find('Pads/Pad'), 'X', '0.1')):
            original = node.get(field)
            node.set(field, changed)
            self.assertNotIn(rule, verify()['accepted'])
            node.set(field, original)

    def test_legacy_schematic_pad_selector_checks_the_body_and_keeps_unmatched_uses_visible(self):
        document = new_schematic()
        part = add_schematic_part(document, 'Contact', 'J1')
        part.one('Pins').add('Pin', schematic.new_pin()).update({'Number': 1, 'StringNumber': '1'})
        staged = ET.fromstring(serialize(document, format='dchxml', version=46, report=ConversionReport()))
        library = staged.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring('''
          <PadStyle Name="Signal" Type="Surface" HoleType="Round" Hole="0.2" HoleH="0.15">
            <MainStack Shape="Rectangle" Width="1" Height="2"/>
          </PadStyle>'''))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Physical"><Name>Contact footprint</Name><DefPad Style="Signal"/>
            <Pads><Pad Id="1" Style="Signal"><Number>1</Number></Pad></Pads>
          </Pattern>'''))
        symbol = staged.find('Library/Components/Component/Part')
        ET.SubElement(symbol, 'Pattern', Style='Physical')
        symbol.find('Pins/Pin').set('PadId', '1')
        native = self.root / 'pad.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(parse(ET.tostring(staged)), format='dch', version=52, report=ConversionReport()))
        canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, report=ConversionReport()))
        library = canonical.find('Library/Library')
        patterns = library.find('Patterns')
        footprint, = patterns
        physical_key = footprint.find('Pads/Pad').get('Style')
        self.assertEqual(footprint.find('DefPad').get('Style'), physical_key)
        style = library.find(f'PadStyles/PadStyle[@Name="{physical_key}"]')
        style.set('Name', 'PadT9')
        for field in ('HoleType', 'Hole', 'HoleH'):
            style.attrib.pop(field)
        footprint.find('DefPad').set('Style', 'PadT9')
        footprint.find('Pads/Pad').set('Style', 'PadT9')
        library.find('PadStyles').insert(0, ET.fromstring(
            '<PadStyle Name="PadT88" Type="Surface"><MainStack Shape="Rectangle" Width="3" Height="3"/></PadStyle>'))

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return {row['path']: row for row in result['serialized']['differences']}

        scope = '/Source[1]/Library[1]/Library[1]'
        style_path = scope+'/PadStyles[1]/PadStyle[2]'
        selector = scope+'/Patterns[1]/Pattern[1]/Pads[1]/Pad[1]/Style[1]/@0'
        rows = verify()
        self.assertEqual(rows[selector]['accepted_by'], 'dchxml-pad-style-keys')
        self.assertEqual(rows[style_path+'/Name[1]/@0']['accepted_by'], 'dchxml-pad-style-keys')
        self.assertEqual(rows[style_path+'/@position']['accepted_by'], 'dchxml-pad-style-keys')
        self.assertEqual(rows[style_path+'/Hole[1]/@0']['accepted_by'], 'dchxml-preserved-inactive-drill')
        self.assertEqual(rows[style_path+'/HoleType[1]/@0']['accepted_by'], 'dchxml-pad-style-round-drill-default')

        patterns.append(ET.fromstring(
            '<Pattern PatternStyle="Unused"><Name>Unmatched footprint</Name><DefPad Style="PadT9"/></Pattern>'))
        rows = verify()
        self.assertEqual(rows[selector]['accepted_by'], 'dchxml-pad-style-selector')
        self.assertIsNone(rows[style_path+'/Name[1]/@0']['accepted_by'])
        self.assertIsNone(rows[style_path+'/@position']['accepted_by'])
        self.assertIsNone(rows[scope+'/Patterns[1]/Pattern[2]/DefPad[1]/Style[1]/@0']['accepted_by'])

        copper = style.find('MainStack')
        original_width = copper.get('Width')
        copper.set('Width', '1.1')
        changed = verify()
        self.assertIsNone(changed[selector]['accepted_by'])
        self.assertIsNone(changed[style_path+'/MainStack[1]/Width[1]/@0']['accepted_by'])
        copper.set('Width', original_width)
        style.set('HoleType', 'Obround')
        self.assertIsNone(verify()[selector]['accepted_by'])

    def test_legacy_cached_pad_same_print_proves_retained_contour_after_style_moves(self):
        staged = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46))
        staged.find('Schematic/DesignCache').set('Count', '1')
        library = staged.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring('''
          <PadStyle Name="Stored" Type="Through" HoleType="Round" Hole="1" HoleH="0.3">
            <MainStack Shape="Rectangle" Width="2" Height="1">
              <Points><Item X="-1" Y="-0.5"/><Item X="1" Y="-0.5"/>
                <Item X="1" Y="0.5"/><Item X="-1" Y="0.5"/></Points>
            </MainStack>
          </PadStyle>'''))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Physical"><Name>Cached geometry</Name><DefPad Style="Stored"/>
            <Origin X="0" Y="0"/><Pads>
              <Pad Id="1" X="-4.085" Y="0" Style="Stored"><Number>1</Number></Pad>
              <Pad Id="2" X="4.085" Y="0" Style="Stored"><Number>2</Number></Pad>
            </Pads>
          </Pattern>'''))
        staged.find('Library/Components').append(ET.fromstring('''
          <Component ComponentStyle="Component"><Part RefDes="U" PartType="Normal" Type="Free">
            <Name>Cached symbol</Name><PartName>Part 1</PartName><Pattern Style="Physical"/>
          </Part></Component>'''))
        native = self.root / 'cached.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(parse(ET.tostring(staged)), format='dch', version=52, report=ConversionReport()))
        original = read(native)
        generated = serialize(original, format='dchxml', version=46, report=ConversionReport())
        pad = original.one('/Schematic/CacheLib/Slots/Slot/Definition/Pattern/Pads/Pad[2]')
        self.assertNotEqual(pad['X'], parse(generated).one(pad.path)['X'])
        canonical = ET.fromstring(generated)
        library = canonical.find('Library/Library')
        styles = library.find('PadStyles')
        style, = styles
        style.set('Name', 'PadT9')
        style.attrib.pop('HoleH')
        stack = style.find('MainStack')
        points = stack.find('Points')
        stack.remove(points)
        stack.text = None
        styles.insert(0, ET.fromstring(
            '<PadStyle Name="PadT88" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        footprint = library.find('Patterns/Pattern')
        footprint.find('DefPad').set('Style', 'PadT9')
        for selected in footprint.findall('Pads/Pad'):
            selected.set('Style', 'PadT9')

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return ({row['path']: row for row in result['model']['differences']},
                    {row['path']: row for row in result['serialized']['differences']})

        contour = 'dchxml-preserved-inactive-contour'
        drill = 'dchxml-preserved-inactive-drill'
        first_vertex = pad.path+'/PadPoints_New[1]/pt[1]/X'
        body = '/Source[1]/Library[1]/Library[1]/PadStyles[1]/PadStyle[2]'
        matched, serialized = verify()
        self.assertEqual(matched[first_vertex]['accepted_by'], contour)
        self.assertEqual(matched[pad.path+'/PadHoleH']['accepted_by'], drill)
        self.assertEqual(serialized[body+'/MainStack[1]/Points[1]']['accepted_by'], contour)
        self.assertEqual(serialized[body+'/Name[1]/@0']['accepted_by'], 'dchxml-pad-style-keys')

        raw_pad = footprint.find('Pads/Pad[@Id="1"]')
        raw_pad.set('X', '-4.1')
        changed, _ = verify()
        self.assertIsNone(changed[pad.path+'/X']['accepted_by'])
        self.assertIsNone(changed[first_vertex]['accepted_by'])
        raw_pad.set('X', '-4.085')

        points.find('Item').set('X', '-1.1')
        stack.append(points)
        changed, serialized = verify()
        self.assertIsNone(changed[first_vertex]['accepted_by'])
        self.assertIsNone(serialized[body+'/Name[1]/@0']['accepted_by'])

    def test_legacy_cached_drawing_print_follows_the_unnamed_slot_and_text_anchor(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46))
        source.find('Schematic/DesignCache').set('Count', '1')
        source.find('Library/Components').append(ET.fromstring('''
          <Component ComponentStyle="CompType0">
            <Part RefDes="U" PartType="Normal" Type="Free"><Name>Primary</Name><PartName>A</PartName></Part>
            <Part PartType="Normal" Type="Free">
            <PartName>B</PartName><Origin X="0" Y="0"/><Shapes>
              <Shape Type="Line" LineWidth="0.08346666666666667"><Points>
                <Item X="0.41146666666666665" Y="0.6707666666666666"/><Item X="2" Y="3"/>
              </Points></Shape>
              <Shape Type="Text"><Points><Item X="0.41146666666666665" Y="0.6707666666666666"/></Points>
                <Lines><Item>Note</Item></Lines>
              </Shape>
            </Shapes></Part></Component>'''))
        native = self.root / 'cached-drawing.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(parse(ET.tostring(source)), format='dch', version=46, report=ConversionReport()))
        original = read(native)
        settings = export_context('dchxml', family='schematic', units='mil')
        canonical = ET.fromstring(serialize(original, format='dchxml', version=46, context=settings))
        line, text = canonical.findall('Library/Components/Component/Part[2]/Shapes/Shape')
        self.assertFalse(canonical.findtext('Library/Components/Component/Part[2]/Name'))
        part = original.one('/Schematic/CacheLib/Slots/Slot/Definition[2]/Part')
        stroke = part.one('Shapes/Shape[1]').path+'/PenWidth'
        anchor = part.one('Shapes/Shape[2]/Points_New/pt').path+'/Y'
        rule = 'schematic-xml-cached-drawing-precision'

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return {row['path']: row['accepted_by'] for row in result['model']['differences']}

        tick = Decimal('.0001')
        line.set('LineWidth', str(Decimal(line.get('LineWidth')).quantize(tick)))
        for shape in (line, text):
            for point in shape.findall('Points/Item'):
                for axis in 'XY':
                    point.set(axis, str(Decimal(point.get(axis)).quantize(tick)))
        self.assertEqual(verify()[stroke], rule)
        self.assertEqual(verify()[anchor], rule)

        text.find('Lines/Item').text = 'Changed'
        changed = verify()
        self.assertIsNone(changed[anchor])
        self.assertEqual(changed[stroke], rule)
        text.find('Lines/Item').text = 'Note'

        font_width = text.get('FontWidth')
        text.set('FontWidth', '0.5')
        self.assertIsNone(verify()[anchor])
        text.set('FontWidth', font_width)

        vertex = line.find('Points/Item')
        vertex.set('X', str(Decimal(vertex.get('X')) + tick))
        moved = verify()
        self.assertEqual(moved[anchor], rule)
        self.assertIsNone(moved[stroke])

    def test_legacy_schematic_net_class_print_requires_the_written_rules_and_binding(self):
        design = new_schematic()
        classes = design.one('/Schematic/NetClasses')
        route_class = classes.one('NetClass[1]')
        route_class.update({'Name': 'Clock class', 'Width': .4567, 'Clearance': .3017, 'Type': 1,
                            'DifClearance': .9841, 'Phase': .1187, 'Phase_ErrorLength': .2377})
        alternate = classes.add('NetClass', RecordInit('NetClass', fields={
            'Name': 'Another class', 'Width': .775, 'Clearance': .7777, 'Type': 0, 'UpdateId': 5,
            'DifClearance': -1., 'MaxUncoupledLength': 0., 'Tolerance': 0., 'Phase': 0., 'Phase_ErrorLength': 0.,
        }))
        net = design.one('/Schematic/Nets').add('Net', schematic.new_net('Clock'))
        net['Class'] = route_class
        native = self.root / 'net-class.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(design, format='dch', version=52, report=ConversionReport()))
        rule = 'schematic-xml-net-class-length-precision'

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return ({row['path']: row['accepted_by'] for row in result['model']['differences']},
                    result['serialized']['accepted'])

        for units, tick in (('mm', Decimal('.0001')), ('mil', Decimal('.0001')), ('inch', Decimal('.000001'))):
            with self.subTest(units=units):
                settings = export_context('dchxml', family='schematic', units=units)
                canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, context=settings))
                raw_class = canonical.find('Schematic/NetClasses/NetClass')
                dimensions = ('Width', 'Clearance', 'DifClearance', 'Phase', 'Phase_ErrorLength')
                for field in dimensions:
                    raw_class.set(field, str(Decimal(raw_class.get(field)).quantize(tick)))
                matched, serialized = verify()
                for field in dimensions:
                    self.assertEqual(matched[route_class.path+'/'+field], rule)
                for field in ('Width', 'Clearance'):
                    self.assertEqual(matched[net.path+'/'+field], rule)
                self.assertEqual(serialized[rule], len(dimensions))

                width = raw_class.get('Width')
                raw_class.set('Width', str(Decimal(width) + tick))
                changed, _ = verify()
                self.assertIsNone(changed[route_class.path+'/Width'])
                self.assertIsNone(changed[net.path+'/Width'])
                self.assertEqual(changed[net.path+'/Clearance'], rule)
                raw_class.set('Width', width)

                canonical.find('Schematic/Nets/Net').set('NetClass', str(alternate.ordinal))
                changed, _ = verify()
                self.assertEqual(changed[route_class.path+'/Width'], rule)
                self.assertIsNone(changed[net.path+'/Width'])
                self.assertIsNone(changed[net.path+'/Class'])

    def test_legacy_cached_pad_sizes_require_the_authored_imperial_footprint_origin(self):
        staged = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46))
        staged.find('Schematic/DesignCache').set('Count', '1')
        library = staged.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring('''
          <PadStyle Name="Stored" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="2"/>
            <MaskPaste TopPaste="Segments"><TopSegments>
              <Item X1="-0.41146666666666665" Y1="0.6707666666666666" X2="0.41146666666666665" Y2="0.9"/>
            </TopSegments></MaskPaste>
          </PadStyle>'''))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Physical"><Name>Cached geometry</Name><DefPad Style="Stored"/>
            <Origin X="0" Y="0"/><Pads>
              <Pad Id="1" X="-1" Y="0" Style="Stored"><Number>1</Number></Pad>
              <Pad Id="2" X="1" Y="0" Style="Stored"><Number>1</Number></Pad>
            </Pads>
          </Pattern>'''))
        staged.find('Library/Components').append(ET.fromstring('''
          <Component ComponentStyle="Component"><Part RefDes="U" PartType="Normal" Type="Free">
            <Name>Cached symbol</Name><PartName>Part 1</PartName><Pattern Style="Physical"/>
          </Part></Component>'''))
        authored = parse(ET.tostring(staged))
        footprint = authored.one('/Schematic/CacheLib/Slots/Slot/Definition/Pattern')
        footprint['OriginX'] = .1829
        pad = footprint.one('Pads/Pad[2]')
        for member in footprint.select('Pads/Pad')[1:-1]:
            member.update({'PadWidth_New': 3.7923, 'PadHeight_New': 2.5623})
        native = self.root / 'cached.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(authored, format='dch', version=52, report=ConversionReport()))

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return ({row['path']: row['accepted_by'] for row in result['model']['differences']},
                    result['serialized']['accepted'])

        for units, tick in (('mil', Decimal('0.0001')), ('inch', Decimal('0.000001'))):
            with self.subTest(units=units):
                context = export_context('dchxml', family='schematic', units=units)
                canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, context=context,
                                                    report=ConversionReport()))
                raw_footprint = canonical.find('Library/Library/Patterns/Pattern')
                origin = raw_footprint.find('Origin')
                raw_pad = raw_footprint.find('Pads/Pad')
                key = raw_pad.get('Style')
                pad_style = canonical.find(f'Library/Library/PadStyles/PadStyle[@Name="{key}"]')
                stack = pad_style.find('MainStack')
                segment = pad_style.find('MaskPaste/TopSegments/Item')
                for row, fields in ((origin, ('X',)), (stack, ('Width', 'Height'))):
                    for field in fields:
                        row.set(field, str(Decimal(row.get(field)).quantize(tick)))
                for field in ('X1', 'Y1', 'X2', 'Y2'):
                    segment.set(field, str(Decimal(segment.get(field)).quantize(tick)))
                matched, serialized = verify()
                self.assertEqual(matched[footprint.path+'/OriginX'], 'dchxml-footprint-origin-unit-precision')
                self.assertEqual(matched[pad.path+'/PadWidth_New'], 'dchxml-pad-copper-size-scale')
                self.assertEqual(matched[pad.path+'/PadHeight_New'], 'dchxml-pad-copper-size-scale')
                self.assertEqual(serialized['dchxml-footprint-origin-unit-precision'], 1)
                self.assertEqual(serialized['dchxml-pad-copper-size-scale'], 2)

                paste_rule = 'dchxml-pad-paste-precision'
                endpoint = pad.path+'/PadMask_TopSegments[1]/pt[1]/X1'
                self.assertEqual(matched[endpoint], paste_rule)
                self.assertGreater(serialized[paste_rule], 0)
                x1 = segment.get('X1')
                segment.set('X1', str(Decimal(x1) + tick))
                changed, _ = verify()
                self.assertIsNone(changed[endpoint])
                self.assertEqual(changed[pad.path+'/PadMask_TopSegments[1]/pt[1]/Y1'], paste_rule)
                segment.set('X1', x1)

                width = stack.get('Width')
                stack.set('Width', str(Decimal(width) + tick))
                changed, _ = verify()
                self.assertIsNone(changed[pad.path+'/PadWidth_New'])
                self.assertEqual(changed[pad.path+'/PadHeight_New'], 'dchxml-pad-copper-size-scale')
                stack.set('Width', width)

                x = origin.get('X')
                origin.set('X', str(Decimal(x) + tick))
                changed, _ = verify()
                self.assertIsNone(changed[footprint.path+'/OriginX'])
                self.assertIsNone(changed[pad.path+'/PadWidth_New'])
                origin.set('X', x)

                other_pad = raw_footprint.find('Pads/Pad[@Id="2"]')
                other_x = other_pad.get('X')
                other_pad.set('X', raw_pad.get('X'))
                coincident, _ = verify()
                self.assertIsNone(coincident[pad.path+'/PadWidth_New'])
                other_pad.set('X', other_x)

                raw_pad.set('X', '0.1')
                changed, _ = verify()
                self.assertIsNone(changed[pad.path+'/X'])
                self.assertIsNone(changed[pad.path+'/PadWidth_New'])

    def test_legacy_schematic_footprint_classification_requires_the_authored_ordered_names(self):
        document = new_schematic()
        part = add_schematic_part(document, 'Header', 'J1')
        part.child('Pins').add('Pin', schematic.new_pin()).update({'Number': 1, 'StringNumber': '1'})
        tree = ET.fromstring(serialize(document, format='dchxml', version=46))
        library = tree.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Header"><Name>Header footprint</Name><DefPad Style="Signal"/>
            <Pads><Pad Id="1" Style="Signal"><Number>1</Number></Pad></Pads>
            <Category Index="7"><Name>Packages</Name><CategoryTypes>
              <CategoryType><Type Index="2">Surface</Type><SubType Index="3">Small</SubType></CategoryType>
              <CategoryType><Type Index="8">Low profile</Type></CategoryType>
            </CategoryTypes></Category>
          </Pattern>'''))
        symbol = tree.find('Library/Components/Component/Part')
        ET.SubElement(symbol, 'Pattern', Style='Header')
        symbol.find('Pins/Pin').set('PadId', '1')
        tree.find('Schematic/DesignCache').set('Count', '1')

        native = self.root / 'headers.dch'
        reference = self.root / 'reference.dchxml'
        design = parse(ET.tostring(tree))
        design.one('/Schematic/Pages/Page')['PageHiddenId'] = 42
        native.write_bytes(serialize(design, format='dch', version=52))
        authored = read(native)
        self.assertEqual(authored.one('/Schematic/Pages/Page')['PageHiddenId'], 42)
        self.assertFalse(authored.select('/Schematic/CacheLib/PatternCategories/Category'))
        original = serialize(authored, format='dchxml', version=46, report=ConversionReport())
        rule = 'dchxml-footprint-classification-key'
        catalogue_rule = 'dchxml-pattern-catalogue-keys'

        def rekey():
            canonical = ET.fromstring(original)
            library = canonical.find('Library/Library')
            numbers = {'Category': {'7': '12'}, 'Type': {'2': '15', '8': '18'}, 'SubType': {'3': '19'}}
            for tag, mapping in numbers.items():
                for container, attr in (('Categories', 'Number'), ('Patterns', 'Index')):
                    for row in library.findall(container+'//'+tag):
                        old = row.get(attr)
                        row.set(attr, mapping[old])
            return canonical

        def verify(canonical):
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return result

        matched = verify(rekey())
        self.assertEqual(matched['model']['accepted'][rule], 8)
        self.assertEqual(matched['serialized']['accepted'][rule], 4)
        self.assertTrue(all(row['path'].endswith('/Index[1]/@0') for row in matched['serialized']['differences']
                            if row['accepted_by'] == rule))
        self.assertEqual(matched['model']['accepted'][catalogue_rule], 4)
        self.assertEqual(matched['serialized']['accepted'][catalogue_rule], 4)

        renamed = rekey()
        renamed.find('Library/Library/Categories//Type[@Number="15"]/Name').text = 'Changed type'
        renamed.find('Library/Library/Patterns//Type[@Index="15"]').text = 'Changed type'
        reordered = rekey()
        types = reordered.find('Library/Library/Patterns//CategoryTypes')
        types[:] = list(reversed(types))
        misbound = rekey()
        misbound.find('Library/Library/Patterns//Type[@Index="15"]').set('Index', '18')
        for case, variant in (('renamed type', renamed), ('reordered types', reordered), ('misbound type', misbound)):
            with self.subTest(case=case):
                changed = verify(variant)
                self.assertNotIn(rule, changed['model']['accepted'])
                self.assertNotIn(rule, changed['serialized']['accepted'])
                self.assertNotIn(catalogue_rule, changed['model']['accepted'])
                self.assertNotIn(catalogue_rule, changed['serialized']['accepted'])

        catalogue_reordered = rekey()
        types = catalogue_reordered.find('Library/Library/Categories/Category/Types')
        types[:] = list(reversed(types))
        changed = verify(catalogue_reordered)
        self.assertIn(rule, changed['model']['accepted'])
        self.assertNotIn(catalogue_rule, changed['model']['accepted'])
        self.assertNotIn(catalogue_rule, changed['serialized']['accepted'])

        changed_sheet = rekey()
        changed_sheet.find('Schematic/SheetSettings/Sheets/Sheet/Name').text = 'Different sheet'
        remaining = [row['path'] for row in verify(changed_sheet)['model']['differences'] if row['accepted_by'] == rule]
        self.assertEqual(len(remaining), 4)
        self.assertTrue(all('/CacheLib[1]/' in path for path in remaining))

        renamed_cache = rekey()
        renamed_cache.find('Library/Components/Component/Part/Name').text = 'Different cache owner'
        matched_cache = [row for row in verify(renamed_cache)['model']['differences']
                         if row['accepted_by'] == rule and '/CacheLib[1]/' in row['path']]
        self.assertFalse(matched_cache)

        cached = design.one('/Schematic/CacheLib/Slots/Slot/Definition/Part')
        cached['Name'] = ''
        native.write_bytes(serialize(design, format='dch', version=52))
        original = serialize(read(native), format='dchxml', version=46, report=ConversionReport())
        unnamed = verify(rekey())
        retained = [row['path'] for row in unnamed['model']['differences']
                    if row['accepted_by'] == rule and '/CacheLib[1]/' in row['path']]
        self.assertEqual(len(retained), 4)
        self.assertEqual(unnamed['serialized']['accepted'][catalogue_rule], 4)

    def test_schematic_xml_shares_only_supplemental_symbols_defined_by_their_placements(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        patterns = source.find('Library/Library/Patterns')
        patterns.append(ET.fromstring('''
          <Pattern PatternStyle="OriginalPackage" Id="0"><Name>Test package</Name>
            <Pads><Pad Id="1"><Number>1</Number></Pad></Pads>
          </Pattern>'''))
        components = source.find('Library/Components')
        placements = source.find('Schematic/Components')
        for index, value in enumerate(('10k', '33k')):
            components.append(ET.fromstring(f'''
              <Component ComponentStyle="Style{index}" Id="{index}"><Part RefDes="R" PartType="Normal">
                <Pattern Style="OriginalPackage"/><Value>{value}</Value>
                <Pins><Pin Id="0" PadId="1"><Name>Terminal</Name></Pin></Pins>
              </Part></Component>'''))
            placements.append(ET.fromstring(f'''
              <Part ComponentStyle="Style{index}" ComponentPart="0" Id="{index}" Sheet="0">
                <RefDes>R{index+1}</RefDes><Value>{value}</Value><Pins><Pin Id="0" NetId="4"/></Pins>
              </Part>'''))
        saved = deepcopy(source)
        generated = saved.find('Library/Components')
        survivor, alias = generated
        generated.remove(alias)
        survivor.set('ComponentStyle', 'Shared')
        symbol = survivor.find('Part')
        attachment = symbol.find('Pattern')
        symbol.remove(attachment)
        symbol.remove(symbol.find('Value'))
        symbol.append(attachment)
        attachment.set('Style', 'SavedPackage')
        saved.find('Library/Library/Patterns/Pattern').set('PatternStyle', 'SavedPackage')
        for row in saved.findall('Schematic/Components/Part'):
            row.set('ComponentStyle', 'Shared')

        rule = 'schematic-xml-shared-supplemental-symbol'

        def verify():
            return compare_serializations(ET.tostring(source), ET.tostring(saved), format='dchxml',
                                          family='schematic', tolerance=0, include_differences=True)

        rows = verify()['differences']
        alias_path = '/Source[1]/Library[1]/Components[1]/Component[2]'
        self.assertTrue(any(row['path'] == alias_path+'/Part[1]/Value[1]/@0'
                            and row['accepted_by'] == rule and row['before'] == '33k' for row in rows))
        self.assertEqual(sum(row['accepted_by'] == rule and row['path'].endswith('/ComponentStyle[1]/@0')
                             and row['path'].startswith('/Source[1]/Schematic[1]') for row in rows), 2)

        # A separate declaration can appear in the same save. The rule only
        # covers the complete original symbol that every placement can rebuild.
        unrelated = ET.SubElement(generated, 'Component', Id='1', ComponentStyle='Unrelated')
        ET.SubElement(ET.SubElement(unrelated, 'Part'), 'Name').text = 'Unrelated symbol'
        rows = verify()['differences']
        self.assertTrue(any(row['path'] == alias_path and row['kind'] == 'removed' and row['accepted_by'] == rule for row in rows))
        self.assertTrue(any(row.get('after_path') == alias_path and row['kind'] == 'added'
                            and row['after_type'] == 'record' and row['after'] == 'Component'
                            and row['accepted_by'] is None for row in rows))

        for owner, attribute, replacement in (
            (symbol.find('Pins/Pin'), 'PadId', '2'),
            (saved.find('Library/Library/Patterns/Pattern/Pads/Pad'), 'Id', '4'),
            (saved.find('Schematic/Components/Part[@Id="1"]/Pins/Pin'), 'NetId', '5'),
            (saved.find('Schematic/Components/Part[@Id="1"]'), 'UpdateId', '8'),
        ):
            original = owner.get(attribute)
            owner.set(attribute, replacement)
            self.assertNotIn(rule, verify()['accepted'])
            if original is None:
                owner.attrib.pop(attribute)
            else:
                owner.set(attribute, original)

        earlier = components.find('Component[@ComponentStyle="Style1"]/Part/Value')
        earlier.text = 'Independent cached value'
        self.assertNotIn(rule, verify()['accepted'])
        earlier.text = '33k'
        saved.find('Schematic/Components/Part[@Id="1"]/Value').text = '47k'
        self.assertNotIn(rule, verify()['accepted'])
        saved.find('Schematic/Components/Part[@Id="1"]/Value').text = '33k'
        ET.SubElement(source.find('Schematic'), 'Unknown', ComponentStyle='Style1')
        self.assertNotIn(rule, verify()['accepted'])

    def test_schematic_xml_active_symbol_reuse_preserves_both_footprint_and_cached_value(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52,
                                         context=export_context('dchxml', family='schematic', units='mil')))
        source.find('Schematic/DesignCache').set('Count', '1')
        catalogue = source.find('Library/Library/Patterns')
        components = source.find('Library/Components')
        placements = source.find('Schematic/Components')
        for index, key in enumerate(('Active', 'Supplemental')):
            catalogue.append(ET.fromstring(f'''
              <Pattern PatternStyle="{key}Package" Id="{index}" Width="5" Height="1">
                <Name>Resistor package</Name><Origin X="0" Y="0"/>
                <Pads><Pad Id="1" X="1" Y="0"><Number>1</Number></Pad></Pads>
                <Model3D Type="File"><Offset Z="-3.937"/></Model3D>
              </Pattern>'''))
            value = ('10k', '33k')[index]
            components.append(ET.fromstring(f'''
              <Component ComponentStyle="{key}" Id="{index}"><Part RefDes="R" PartType="Normal">
                <Pattern Style="{key}Package"/><Value>{value}</Value>
                <Pins><Pin Id="0" PadId="1"><Name>Terminal</Name></Pin></Pins>
              </Part></Component>'''))
            placed_value = '12k' if index == 0 else value
            placements.append(ET.fromstring(f'''
              <Part ComponentStyle="{key}" ComponentPart="0" Id="{index}" Sheet="0">
                <RefDes>R{index+1}</RefDes><Value>{placed_value}</Value><Pins><Pin Id="0" NetId="4"/></Pins>
              </Part>'''))
        saved = deepcopy(source)
        saved.find('Library/Components').remove(saved.find('Library/Components/Component[@ComponentStyle="Supplemental"]'))
        patterns = saved.find('Library/Library/Patterns')
        patterns.remove(patterns.find('Pattern[@PatternStyle="SupplementalPackage"]'))
        saved.find('Schematic/Components/Part[@Id="1"]').set('ComponentStyle', 'Active')
        rule = 'schematic-xml-supplemental-active-reuse'

        def verify():
            return compare_serializations(ET.tostring(source), ET.tostring(saved), format='dchxml',
                                          family='schematic', tolerance=0, include_differences=True)

        rows = verify()['differences']
        alias = '/Source[1]/Library[1]/Components[1]/Component[2]'
        selector = '/Source[1]/Schematic[1]/Components[1]/Part[2]/ComponentStyle[1]/@0'
        self.assertTrue(any(row['path'] == alias and row['kind'] == 'removed'
                            and row['accepted_by'] == rule for row in rows))
        self.assertTrue(any(row['path'] == selector and (row['before'], row['after'], row['accepted_by'])
                            == ('Supplemental', 'Active', rule) for row in rows))

        active = patterns.find('Pattern')
        active.set('Width', '5.1')
        rows = verify()['differences']
        self.assertTrue(any(row['path'] == alias and row['accepted_by'] == rule for row in rows))
        self.assertTrue(any(row['path'].endswith('/Patterns[1]/Pattern[1]/Width[1]/@0')
                            and row['accepted_by'] is None for row in rows))
        active.set('Width', '5')

        offset = active.find('Model3D/Offset')
        offset.set('Z', '-3.9370000000000003')
        comparison = verify()
        self.assertIn(rule, comparison['accepted'])
        self.assertTrue(any(row['path'].endswith('/Model3D[1]/Offset[1]/Z[1]/@0')
                            and row['accepted_by'] is None for row in comparison['differences']))
        for node, field, changed in (
            (catalogue.find('Pattern[@PatternStyle="SupplementalPackage"]'), 'Width', '5.1'),
            (active.find('Pads/Pad'), 'X', '1.1'),
            (offset, 'Z', '-3.9371'),
            (saved.find('Schematic/Components/Part[@Id="1"]/Pins/Pin'), 'NetId', '5'),
        ):
            original = node.get(field)
            node.set(field, changed)
            self.assertNotIn(rule, verify()['accepted'])
            node.set(field, original)

        for footprint in (*catalogue.findall('Pattern'), active):
            height = '15.748000000000001' if footprint is active else '15.748'
            footprint.find('Model3D').attrib.update(Type='IPC-7351', AutoHeight=height)
        self.assertIn(rule, verify()['accepted'])
        model = active.find('Model3D')
        model.set('AutoHeight', '15.749')
        self.assertNotIn(rule, verify()['accepted'])
        model.set('AutoHeight', '15.748000000000001')
        offset.set('Z', '-3.938')
        self.assertNotIn(rule, verify()['accepted'])
        offset.set('Z', '-3.9370000000000003')
        model.set('Type', 'Outline')
        self.assertNotIn(rule, verify()['accepted'])
        model.set('Type', 'IPC-7351')

        cached_value = saved.find('Library/Components/Component/Part/Value')
        cached_value.text = '33k'
        self.assertNotIn(rule, verify()['accepted'])
        cached_value.text = '10k'
        alias_value = components.find('Component[@ComponentStyle="Supplemental"]/Part/Value')
        alias_value.text = '10k'
        self.assertIn(rule, verify()['accepted'])
        placed = saved.find('Schematic/Components/Part[@Id="1"]/Value')
        placed.text = '47k'
        self.assertNotIn(rule, verify()['accepted'])
        placed.text = '33k'
        ET.SubElement(source.find('Schematic'), 'Unknown', ComponentStyle='Supplemental')
        self.assertNotIn(rule, verify()['accepted'])

    def test_legacy_schematic_xml_tracks_a_retired_style_when_its_key_is_reused(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46,
                                         context=export_context('dchxml', family='schematic', units='mil')))
        source.find('Schematic/DesignCache').set('Count', '1')
        components = source.find('Library/Components')
        patterns = source.find('Library/Library/Patterns')
        placements = source.find('Schematic/Components')
        for index, key in enumerate(('Active', 'Alias')):
            patterns.append(ET.fromstring(f'''
                <Pattern PatternStyle="{key}Footprint" Width="2" Height="1">
                  <Name>Connector footprint</Name><Origin X="0" Y="0"/>
                  <Pads><Pad Id="1" X="1" Y="0"><Number>1</Number></Pad></Pads>
                  <Shapes><Shape Id="{2 - index}" Type="Line"/><Shape Id="{1 + index}" Type="Rectangle"/></Shapes>
                </Pattern>'''))
            components.append(ET.fromstring(f'''
                <Component ComponentStyle="{key}"><Part RefDes="J" PartType="Normal">
                  <Name>Connector</Name><PartName>Part 1</PartName><Pattern Style="{key}Footprint"/>
                  <Pins><Pin Id="0" PadId="1" X="0" Y="0"><Name>Terminal</Name></Pin></Pins>
                  <Shapes><Shape Type="Line" LineWidth="1"><Points><Item X="0" Y="0"/>
                    <Item X="2" Y="0"/></Points></Shape></Shapes>
                </Part></Component>'''))
            placement = ET.SubElement(placements, 'Part', Id=str(index), ComponentStyle=key,
                                      ComponentPart='0', Sheet='0')
            ET.SubElement(placement, 'RefDes').text = f'J{index + 1}'
        components.append(ET.fromstring('''
            <Component ComponentStyle="Spare"><Part RefDes="U" PartType="Normal">
              <Name>Buffer</Name><PartName>Part 1</PartName>
            </Part></Component>'''))
        buffer = ET.SubElement(placements, 'Part', Id='2', ComponentStyle='Spare', ComponentPart='0', Sheet='0')
        ET.SubElement(buffer, 'RefDes').text = 'U1'
        saved = deepcopy(source)
        saved_components = saved.find('Library/Components')
        saved_components.remove(saved_components.find('Component[@ComponentStyle="Alias"]'))
        saved_components.find('Component[@ComponentStyle="Spare"]').set('ComponentStyle', 'Alias')
        saved_patterns = saved.find('Library/Library/Patterns')
        saved_patterns.remove(saved_patterns.find('Pattern[@PatternStyle="AliasFootprint"]'))
        for index, shape in enumerate(saved_patterns.findall('Pattern/Shapes/Shape'), 1):
            shape.set('Id', str(index))
        saved.find('Schematic/Components/Part[@Id="1"]').set('ComponentStyle', 'Active')
        saved.find('Schematic/Components/Part[@Id="2"]').set('ComponentStyle', 'Alias')
        rule = 'schematic-xml-supplemental-active-reuse'

        def verify(*, binary_reference=True):
            return compare_serializations(ET.tostring(source), ET.tostring(saved), format='dchxml',
                                          family='schematic', tolerance=0, include_differences=True,
                                          schematic_binary_reference=binary_reference)

        rows = verify()['differences']
        alias = '/Source[1]/Library[1]/Components[1]/Component[2]'
        selector = '/Source[1]/Schematic[1]/Components[1]/Part[2]/ComponentStyle[1]/@0'
        changed = {row['path']: row for row in rows}
        self.assertEqual(changed[alias]['accepted_by'], rule)
        self.assertEqual((changed[selector]['before'], changed[selector]['after'], changed[selector]['accepted_by']),
                         ('Alias', 'Active', rule))
        direct = {row['path']: row for row in verify(binary_reference=False)['differences']}
        self.assertEqual(direct[alias]['accepted_by'], rule)
        self.assertEqual(direct[selector]['accepted_by'], rule)
        renamed = '/Source[1]/Schematic[1]/Components[1]/Part[3]/ComponentStyle[1]/@0'
        self.assertEqual(changed[renamed]['accepted_by'], 'schematic-xml-component-style-keys')
        spare = saved.find('Schematic/Components/Part[@Id="2"]')
        pin_list = ET.SubElement(spare, 'Pins')
        ET.SubElement(pin_list, 'Pin', Id='0', NetId='1')
        changed = {row['path']: row for row in verify()['differences']}
        self.assertIsNone(changed[renamed]['accepted_by'])
        spare.remove(pin_list)

        point = saved_components.find('Component[@ComponentStyle="Active"]/Part/Shapes/Shape/Points/Item[2]')
        point.set('X', '3')
        self.assertNotIn(rule, verify()['accepted'])
        self.assertNotIn(rule, verify(binary_reference=False)['accepted'])
        point.set('X', '2')

        for component in components.findall('Component')[:2]:
            component.find('Part/Shapes/Shape/Points/Item[2]').set('X', '450')
            component.find('Part/Pins/Pin').set('Y', '1750')
        cached_pin = saved_components.find('Component[@ComponentStyle="Active"]/Part/Pins/Pin')
        point.set('X', '449.99999999999994')
        cached_pin.set('Y', '1749.9999999999998')
        self.assertIn(rule, verify(binary_reference=False)['accepted'])
        cached_pin.set('Y', '1750.000000000001')
        self.assertNotIn(rule, verify(binary_reference=False)['accepted'])
        cached_pin.set('Y', '1749.9999999999998')
        point.set('X', '450.000000000001')
        self.assertNotIn(rule, verify(binary_reference=False)['accepted'])
        point.set('X', '450')
        cached_pin.set('Y', '1750')
        pad = saved_patterns.find('Pattern/Pads/Pad')
        pad.set('X', '4')
        self.assertNotIn(rule, verify()['accepted'])
        self.assertNotIn(rule, verify(binary_reference=False)['accepted'])
        pad.set('X', '1')
        for pattern in (*patterns.findall('Pattern'), saved_patterns.find('Pattern')):
            dims = ET.SubElement(pattern, 'Dimensions')
            ET.SubElement(dims, 'Dimension', Connected1='Shape', SubObject1='1', Point1='0')
        self.assertNotIn(rule, verify()['accepted'])
        for pattern in (*patterns.findall('Pattern'), saved_patterns.find('Pattern')):
            pattern.remove(pattern.find('Dimensions'))
        alias_name = components.find('Component[@ComponentStyle="Alias"]/Part/Name')
        alias_name.text = 'Placed connector'
        earlier_name, saved_name = (ET.SubElement(document.find('Schematic/Components/Part[@Id="1"]'), 'Name')
                                    for document in (source, saved))
        earlier_name.text = saved_name.text = alias_name.text
        self.assertIn(rule, verify(binary_reference=False)['accepted'])
        saved_name.text = 'Changed connector'
        self.assertNotIn(rule, verify(binary_reference=False)['accepted'])
        saved.find('Schematic/Components/Part[@Id="1"]').remove(saved_name)
        self.assertNotIn(rule, verify(binary_reference=False)['accepted'])
        source.find('Schematic/Components/Part[@Id="1"]').remove(earlier_name)
        alias_name.text = 'Connector'

        saved.find('Schematic/Components/Part[@Id="1"]').set('ComponentStyle', 'Alias')
        self.assertNotIn(rule, verify()['accepted'])

        saved.find('Schematic/Components/Part[@Id="1"]').set('ComponentStyle', 'Active')
        active = saved_components.find('Component[@ComponentStyle="Active"]')
        for component in (components.find('Component[@ComponentStyle="Active"]'),
                          components.find('Component[@ComponentStyle="Alias"]'), active):
            unit = ET.SubElement(component, 'Part', PartType='Normal')
            ET.SubElement(unit, 'PartName').text = 'Part 2'
        unit.set('RefDes', 'J')
        ET.SubElement(unit, 'Name').text = 'Connector'
        for document in (source, saved):
            selected = deepcopy(document.find('Schematic/Components/Part[@Id="1"]'))
            selected.attrib.update(Id='3', ComponentPart='1')
            document.find('Schematic/Components').append(selected)
        self.assertIn(rule, verify()['accepted'])
        unit.find('Name').text = 'Independent name'
        self.assertNotIn(rule, verify()['accepted'])

    def test_schematic_xml_direct_component_rekey_preserves_physical_pin_target(self):
        seed = new_schematic()
        part = add_schematic_part(seed, 'Connector', 'J1')
        part.one('Pins').add('Pin', schematic.new_pin()).update({'Name': 'Signal', 'Enabled': True})
        draft = ET.fromstring(serialize(seed, format='dchxml', version=46))
        library = draft.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring('''
            <PadStyle Name="Main" Type="Through"><MainStack Shape="Ellipse" Width="1" Height="1"/></PadStyle>
        '''))
        library.find('Patterns').append(ET.fromstring('''
            <Pattern PatternStyle="Header"><Name>Header</Name><DefPad Style="Main"/>
              <Pads><Pad Style="Main" Id="1" X="-2" Y="0"><Number>1</Number></Pad>
                <Pad Style="Main" Id="2" X="2" Y="0"><Number>2</Number></Pad></Pads>
            </Pattern>
        '''))
        symbol = draft.find('Library/Components/Component/Part')
        ET.SubElement(symbol, 'Pattern', Style='Header')
        symbol.find('Pins/Pin').set('PadId', '1')
        source = ET.fromstring(serialize(parse(ET.tostring(draft)), format='dchxml', version=46))
        source.find('Library/Components/Component').set('ComponentStyle', 'PriorStyle')
        source.find('Schematic/Components/Part').set('ComponentStyle', 'PriorStyle')
        before = ET.tostring(source)
        path = self.root / 'rekey.dchxml'
        path.write_bytes(before)
        checked, _ = check_file(path, formats=['dchxml'])
        comparison = checked['results'][0]['cycles'][0]['serialized']
        rule = 'schematic-xml-component-style-keys'
        self.assertEqual(comparison['accepted'], {rule: 2})
        self.assertEqual(comparison['unexplained'], 0)

        original = parse(before)
        saved = ET.fromstring(serialize(original, format='dchxml', version=46))
        saved.find('Library/Library/Patterns/Pattern/Pads/Pad[@Id="1"]').set('X', '-3')
        changed = ET.tostring(saved)
        reopened = parse(changed)
        pin = '/Schematic/Components/Part/Pins/Pin'
        self.assertNotEqual(original.one(pin).target('Pad')['X'], reopened.one(pin).target('Pad')['X'])
        comparison = compare_serializations(before, changed, format='dchxml', family='schematic', tolerance=0,
                                            first_save_models=(original, reopened))
        self.assertNotIn(rule, comparison['accepted'])
        self.assertTrue(comparison['needs_review'])

    def test_schematic_xml_reprint_keeps_wire_geometry_and_free_endpoint(self):
        source = new_schematic()
        net = source.one('/Schematic/Nets').add('Net', schematic.new_net('Signal'))
        sheet = source.one('/Schematic/Pages/Page')
        wire = net.one('Lines').add('Line', schematic.new_wire(sheet))
        wire['Region'] = -1
        for y, direction in ((0., 0), (3., 1)):
            wire.one('Points').add('pt', RecordInit('WirePoint', fields={'X': 64.77000000000001, 'Y': y, 'Dir': direction}))
        neighbour = net.one('Lines').add('Line', schematic.new_wire(sheet))
        neighbour['Region'] = -1
        for x in (0., 3.):
            neighbour.one('Points').add('pt', RecordInit('WirePoint', fields={'X': x, 'Y': 6., 'Dir': 0}))
        context = export_context('dchxml', family='schematic', units='mil')
        saved = serialize(source, format='dchxml', version=46, context=context)
        input_tree = ET.fromstring(saved)
        line = input_tree.find('Schematic/Nets/Net/Wires/Wire')
        line.attrib.update(Object1='4', SubObject1='3')
        for point in line.findall('Points/Point'):
            point.set('X', '850')
        before = ET.tostring(input_tree)
        original = parse(before)
        path = self.root / 'wire.dchxml'
        path.write_bytes(before)
        checked, _ = check_file(path, formats=['dchxml'])
        comparison = checked['results'][0]['cycles'][0]['serialized']
        coordinates = 'schematic-xml-route-coordinate-scale'
        selectors = 'schematic-xml-free-net-selectors'
        self.assertEqual(comparison['accepted'][coordinates], 2)
        self.assertEqual(comparison['accepted'][selectors], 2)
        self.assertEqual(comparison['unexplained'], 0)

        output_tree = ET.fromstring(saved)
        point = output_tree.find('Schematic/Nets/Net/Wires/Wire/Points/Point')
        for field, altered in (('X', '851'), ('Dir', '1')):
            with self.subTest(field=field):
                initial = point.get(field)
                point.set(field, altered)
                changed = ET.tostring(output_tree)
                result = compare_serializations(before, changed, format='dchxml', family='schematic', tolerance=0,
                                                first_save_models=(original, parse(changed)))
                self.assertNotIn(coordinates, result['accepted'])
                self.assertNotIn(selectors, result['accepted'])
                self.assertTrue(result['needs_review'])
                point.set(field, initial)

        output_tree.find('Schematic/Nets/Net/Wires/Wire').attrib.update(
            Connected1='Wire', Bus1='0', Object1='1', SubObject1='1')
        changed = ET.tostring(output_tree)
        actual = parse(changed)
        self.assertIsNotNone(actual.one('/Schematic/Nets/Net/Lines/Line[1]').target('Endpoint1'))
        result = compare_serializations(before, changed, format='dchxml', family='schematic', tolerance=0,
                                        first_save_models=(original, actual))
        self.assertNotIn(coordinates, result['accepted'])
        self.assertNotIn(selectors, result['accepted'])
        self.assertTrue(result['needs_review'])

    def test_schematic_xml_generated_selection_size_retains_both_widths(self):
        seed = new_schematic()
        part = add_schematic_part(seed, 'Resistor', 'R1')
        part.update({'Width': 13.0, 'Height': 6.0, 'HiddenId': 17})
        envelope = ET.fromstring(serialize(seed, format='dchxml', version=46))
        envelope.find('Library/Components/Component/Part/Shapes').append(ET.fromstring('''
            <Shape Type="Line" LineWidth="0"><Points><Item X="-2" Y="-1"/><Item X="2" Y="1"/></Points></Shape>
        '''))
        source = ET.fromstring(serialize(parse(ET.tostring(envelope)), format='dchxml', version=46))
        source.find('Schematic/DesignCache').set('Count', '1')
        before = ET.tostring(source)
        original = parse(before)
        saved = ET.fromstring(serialize(original, format='dchxml', version=46))
        rule = 'schematic-xml-placed-selection-size'

        def verify():
            written = ET.tostring(saved)
            return compare_serializations(before, written, format='dchxml', family='schematic', tolerance=0,
                                          include_differences=True, first_save_models=(original, parse(written)))

        actual = parse(ET.tostring(saved))
        for document in (original, actual):
            cached = document.one('/Schematic/CacheLib/Slots/Slot/Definition/Part')
            self.assertEqual(cached['Width'], 12.0)
            self.assertEqual(document.one('/Schematic/Components/Part')['Width'], 13.0)
        report = verify()
        self.assertIn(rule, report['accepted'])
        self.assertEqual(report['unexplained'], 0)
        path = self.root / 'input.dchxml'
        path.write_bytes(before)
        checked, _ = check_file(path)
        initial = next(lane for lane in checked['results'] if lane['format'] == 'dchxml')['cycles'][0]
        self.assertIn(rule, initial['serialized']['accepted'])
        self.assertEqual(initial['serialized']['unexplained'], 0)

        extra = saved.find('Library/Components/Component[@ComponentStyle="CompType1"]/Part')
        width = extra.get('Width')
        extra.set('Width', '5')
        self.assertNotIn(rule, verify()['accepted'])
        extra.set('Width', width)
        vertex = extra.find('Shapes/Shape/Points/Item[2]')
        vertex.set('X', '3')
        self.assertNotIn(rule, verify()['accepted'])
        vertex.set('X', '2')
        ET.SubElement(saved.find('Schematic'), 'Unknown', ComponentStyle='CompType0')
        report = compare_serializations(before, ET.tostring(saved), format='dchxml', family='schematic',
                                        tolerance=0, first_save_models=(original, actual))
        self.assertNotIn(rule, report['accepted'])

    def test_schematic_xml_active_multipart_reuse_checks_each_named_unit_and_package(self):
        source = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        source.find('Schematic/DesignCache').set('Count', '1')
        source.find('Library/Library/Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Package" Id="0" Width="3" Height="1">
            <Name>Network package</Name><Origin X="0" Y="0"/>
            <Pads><Pad Id="1"><Number>1</Number></Pad><Pad Id="2"><Number>2</Number></Pad>
              <Pad Id="3"><Number>3</Number></Pad></Pads>
          </Pattern>'''))
        components = source.find('Library/Components')
        for index, key, order in ((0, 'Active', ('A', 'B', 'C')), (1, 'Alias', ('C', 'B'))):
            component = ET.SubElement(components, 'Component', Id=str(index), ComponentStyle=key)
            for position, unit in enumerate(order):
                part = ET.SubElement(component, 'Part', Id=str(position), PartType='Normal')
                if position == 0:
                    part.set('RefDes', 'U')
                    ET.SubElement(part, 'Name').text = 'Network'
                    ET.SubElement(part, 'Pattern', Style='Package')
                ET.SubElement(part, 'PartName').text = unit
                ET.SubElement(part, 'Value').text = '10k' if key == 'Alias' else '5k'
                pin = ET.SubElement(ET.SubElement(part, 'Pins'), 'Pin', Id='0', PadId=str('ABC'.index(unit) + 1))
                ET.SubElement(pin, 'Name').text = 'Terminal '+unit
        placed = source.find('Schematic/Components')
        for package in (1, 2):
            for index, unit in enumerate(('C', 'B')):
                placed.append(ET.fromstring(f'''
                  <Part Id="{2*(package-1)+index}" Sheet="0" ComponentStyle="Alias" ComponentPart="{index}"
                        UpdateId="{package}" AllowParts="Y">
                    <RefDes>U{package}</RefDes><Name>Network</Name><PartName>{unit}</PartName><Value>10k</Value>
                    <Pins><Pin Id="0" NetId="{index}"/></Pins>
                  </Part>'''))
        saved = deepcopy(source)
        styles = saved.find('Library/Components')
        styles.remove(styles[1])
        for row in saved.findall('Schematic/Components/Part'):
            row.set('ComponentStyle', 'Active')
            row.set('ComponentPart', str('ABC'.index(row.findtext('PartName'))))
        rule = 'schematic-xml-supplemental-active-reuse'

        def verify():
            return compare_serializations(ET.tostring(source), ET.tostring(saved), format='dchxml',
                                          family='schematic', tolerance=0, include_differences=True)

        rows = [row for row in verify()['differences'] if row['accepted_by'] == rule]
        self.assertTrue(any(row['kind'] == 'removed' and row['path'].endswith('/Components[1]/Component[2]')
                            for row in rows))
        placements = [row for row in rows if row['path'].startswith('/Source[1]/Schematic[1]/Components[1]/Part[')]
        self.assertEqual(sum(row['path'].endswith('/ComponentStyle[1]/@0') for row in placements), 4)
        self.assertEqual([(row['before'], row['after']) for row in placements if row['path'].endswith('/ComponentPart[1]/@0')],
                         [(0, 2), (0, 2)])

        selected = saved.find('Schematic/Components/Part[@Id="0"]')
        for node, field, changed in (
            (selected, 'ComponentPart', '1'),
            (selected, 'AllowParts', 'N'),
            (selected.find('Pins/Pin'), 'NetId', '3'),
            (styles[0].find('Part[@Id="2"]/Pins/Pin'), 'PadId', '2'),
        ):
            original = node.get(field)
            node.set(field, changed)
            self.assertNotIn(rule, verify()['accepted'])
            node.set(field, original)

        omitted = placed.find('Part[@Id="0"]')
        placed.remove(omitted)
        self.assertNotIn(rule, verify()['accepted'])
        placed.insert(0, omitted)
        unit = components[1].find('Part[@Id="1"]')
        independent = ET.SubElement(unit, 'Name')
        independent.text = 'Independent unit name'
        self.assertNotIn(rule, verify()['accepted'])
        unit.remove(independent)

        active = styles[0]
        active[:] = [active[0], active[2], active[1]]
        for index, variant in enumerate(active):
            variant.set('Id', str(index))
        for row in saved.findall('Schematic/Components/Part'):
            row.set('ComponentPart', str('ACB'.index(row.findtext('PartName'))))
        self.assertNotIn(rule, verify()['accepted'])

    def test_pcb_xml_drawing_vertex_spelling_requires_the_same_drawing_and_frame(self):
        original = ET.fromstring(serialize(pcb_layout(), format='dipxml', version=54, report=ConversionReport()))
        board_shapes = original.find('Board/Shapes')
        if board_shapes is None:
            board_shapes = ET.SubElement(original.find('Board'), 'Shapes')
        board_shapes.clear()
        patterns = original.find('Library/Library/Patterns')
        patterns.clear()
        pattern = ET.SubElement(patterns, 'Pattern', {'PatternStyle': 'DrawingFootprint'})
        ET.SubElement(pattern, 'Name').text = 'Drawing footprint'
        ET.SubElement(pattern, 'Origin', {'X': '0', 'Y': '0'})
        components = original.find('Library/Components')
        components.clear()
        component = ET.SubElement(components, 'Component', {'ComponentStyle': 'Cached'})
        part = ET.SubElement(component, 'Part', {'RefDes': 'U'})
        ET.SubElement(part, 'Name').text = 'Cached symbol'
        ET.SubElement(part, 'Origin', {'X': '0', 'Y': '0'})
        part_shapes = ET.SubElement(part, 'Shapes')
        for table in (board_shapes, ET.SubElement(pattern, 'Shapes'), part_shapes):
            shape = ET.SubElement(table, 'Shape', {'Id': '0', 'Type': 'Line', 'Layer': 'Top Silk', 'LineWidth': '1'})
            if table is part_shapes:
                del shape.attrib['Id']
                shape.set('Locked', 'N')
            vertices = ET.SubElement(shape, 'Points')
            for x in ('1', '3'):
                ET.SubElement(vertices, 'Item', {'X': x, 'Y': '2'})

        saved = deepcopy(original)
        for path in ('.', 'Library', 'Library/Library'):
            saved.find(path).set('Version', '5.3.5.1')
        for vertex in saved.findall('.//Shapes/Shape/Points/Item'):
            vertex.tag = 'Point'
        saved_component = saved.find('Library/Components/Component')
        saved_component.set('Id', '0')
        saved_component.set('ComponentStyle', 'Generated')
        saved_component.find('Part').set('Id', '0')
        cached = saved.find('Library/Components/Component/Part/Shapes/Shape')
        cached.set('Id', '0')
        del cached.attrib['Locked']

        rule = 'pcb-xml-drawing-vertex-elements'
        board = '/Source[1]/Board[1]/Shapes[1]/Shape[1]/Points[1]'
        library = '/Source[1]/Library[1]/Library[1]/Patterns[1]/Pattern[1]/Shapes[1]/Shape[1]/Points[1]'
        symbol = '/Source[1]/Library[1]/Components[1]/Component[1]/Part[1]/Shapes[1]/Shape[1]/Points[1]'

        def verify():
            result = compare_serializations(ET.tostring(original), ET.tostring(saved), format='dipxml', family='pcb',
                                            tolerance=0, include_differences=True)
            return {row['path']: row['accepted_by'] for row in result['differences']}

        suffix = '/Point[1]/X[1]/@0'
        verified = verify()
        self.assertEqual((verified[board+suffix], verified[library+suffix], verified[symbol+suffix]), (rule, rule, rule))
        drawing = symbol.removesuffix('/Points[1]')
        self.assertEqual(verified[drawing+'/Id[1]/@0'], 'project-xml-cached-drawing-position-id')
        self.assertEqual(verified[drawing+'/Locked[1]/@0'], 'project-xml-cached-drawing-default-lock')
        self.assertEqual(verified['/Source[1]/Library[1]/Components[1]/Component[1]/Id[1]/@0'],
                         'project-xml-component-position-id')
        part_id = '/Source[1]/Library[1]/Components[1]/Component[1]/Part[1]/Id[1]/@0'
        self.assertEqual(verified[part_id], 'project-xml-cached-part-position-id')
        saved_component.find('Part').set('Id', '4')
        self.assertIsNone(verify()[part_id])
        saved_component.find('Part').set('Id', '0')
        cached.set('Id', '4')
        self.assertIsNone(verify()[drawing+'/Id[1]/@0'])
        self.assertIsNone(verify()[symbol+suffix])
        cached.set('Id', '0')
        cached.set('Locked', 'Y')
        self.assertIsNone(verify()[drawing+'/Locked[1]/@0'])
        del cached.attrib['Locked']
        saved.find('Board/Shapes/Shape/Points/Point').set('X', '1.001')
        changed = verify()
        self.assertIsNone(changed[board+suffix])
        self.assertEqual(changed[library+suffix], rule)
        saved.find('Library/Library/Patterns/Pattern/Origin').set('Y', '0.01')
        self.assertIsNone(verify()[library+suffix])
        saved.find('Library/Components/Component/Part/Name').text = 'A different symbol'
        self.assertIsNone(verify()[symbol+suffix])
        self.assertIsNone(verify()[part_id])

    def test_pcb_xml_board_drawing_vertices_check_resolved_targets_and_stroke_units(self):
        document = pcb_layout()
        document.one('/Board/Nets').add('Net', pcb.new_net('Copper trace'))
        legacy = ET.fromstring(serialize(document, format='dipxml', version=54,
                                         context=export_context('dipxml', units='mm'), report=ConversionReport()))
        board = legacy.find('Board')
        groups = board.find('Groups')
        if groups is None:
            groups = ET.SubElement(board, 'Groups')
        for key in ('0', '1'):
            ET.SubElement(groups, 'Group', {'Id': key})
        shapes = board.find('Shapes')
        if shapes is None:
            shapes = ET.SubElement(board, 'Shapes')
        shape = ET.SubElement(shapes, 'Shape', {
            'Id': '0', 'Type': 'Line', 'Layer': 'Signal/Plane', 'LayId': '0', 'AllLayers': 'N',
            'LineWidth': '0.4', 'Group': '0', 'NetId': '0',
        })
        points = ET.SubElement(shape, 'Points')
        ET.SubElement(points, 'Item', {'X': '13.16', 'Y': '2'})
        ET.SubElement(points, 'Item', {'X': '55.7667', 'Y': '3'})
        original = ET.tostring(legacy)
        authored = parse(original, report=ConversionReport())
        current = ET.fromstring(serialize(authored, format='dipxml', version=62, report=ConversionReport()))
        saved = current.find('Board/Shapes/Shape')
        self.assertNotEqual(saved.get('LineWidth'), shape.get('LineWidth'))
        owner = '/Source[1]/Board[1]/Shapes[1]/Shape[1]'
        width = owner+'/LineWidth[1]/@0'
        vertex = owner+'/Points[1]/Point[1]/X[1]/@0'
        group = owner+'/Group[1]/@0'

        def verify():
            generated = ET.tostring(current)
            result = compare_serializations(original, generated, format='dipxml', family='pcb', tolerance=0,
                                            first_save_models=(authored, parse(generated, report=ConversionReport())),
                                            include_differences=True)
            return {row['path']: row['accepted_by'] for row in result['differences']}

        verified = verify()
        self.assertEqual(verified[width], 'pcb-xml-board-drawing-stroke-units')
        self.assertEqual(verified[vertex], 'pcb-xml-drawing-vertex-elements')

        saved.set('Group', '1')
        changed_group = verify()
        self.assertIsNone(changed_group[group])
        self.assertIsNone(changed_group[vertex])
        saved.set('Group', '0')

        target_table = current.find('Board/Groups')
        ordered = list(target_table)
        target_table[:] = ordered[::-1]
        self.assertIsNone(verify()[vertex])
        target_table[:] = ordered

        net_name = current.find('Board/Nets/Net/Name')
        net_name.text = 'Different trace'
        self.assertIsNone(verify()[vertex])
        net_name.text = 'Copper trace'

        saved.set('LineWidth', '0.41')
        changed_width = verify()
        self.assertIsNone(changed_width[width])
        self.assertIsNone(changed_width[vertex])
        saved.set('LineWidth', '0.4000000000000001')

        saved.find('Points/Point').set('X', '13.161')
        self.assertIsNone(verify()[vertex])

    def test_pcb_xml_fixed_drawing_layer_selector_requires_the_same_drawing(self):
        report = ConversionReport()
        legacy = ET.fromstring(serialize(pcb_layout(), format='dipxml', version=54, report=report))
        board = legacy.find('Board')
        shapes = board.find('Shapes')
        if shapes is None:
            shapes = ET.SubElement(board, 'Shapes')
        for key, layer in (('0', 'Top Mask'), ('1', 'Signal/Plane')):
            shape = ET.SubElement(shapes, 'Shape', {
                'Id': key, 'Type': 'Line', 'Layer': layer, 'LayId': '1', 'AllLayers': 'N',
            })
            points = ET.SubElement(shape, 'Points')
            ET.SubElement(points, 'Item', {'X': '4', 'Y': '3'})
            ET.SubElement(points, 'Item', {'X': '9', 'Y': '3'})
        source = ET.tostring(legacy)
        original = parse(source, report=report)
        shape_scope = '/Source[1]/Board[1]/Shapes[1]/Shape'
        fixed_layer = shape_scope+'[1]/LayId[1]/@0'
        copper_layer = shape_scope+'[2]/LayId[1]/@0'
        fixed_vertex = shape_scope+'[1]/Points[1]/Point[1]/X[1]/@0'
        rule = 'pcb-xml-fixed-drawing-layer-selector'

        def verify(written):
            return {row['path']: row['accepted_by'] for row in compare_serializations(
                source, written, format='dipxml', family='pcb', tolerance=0, include_differences=True,
                first_save_models=(original, parse(written, report=report)))['differences']}

        self.assertEqual(verify(serialize(original, format='dipxml', version=54, report=report))[fixed_layer], rule)
        current = ET.fromstring(serialize(original, format='dipxml', version=62, report=report))
        mask, copper = current.findall('Board/Shapes/Shape')
        verified = verify(ET.tostring(current))
        self.assertEqual(verified[fixed_layer], rule)
        self.assertEqual(verified[fixed_vertex], 'pcb-xml-drawing-vertex-elements')

        copper.set('LayId', '0')
        self.assertIsNone(verify(ET.tostring(current))[copper_layer])
        mask.find('Points/Point').set('X', '5')
        changed = verify(ET.tostring(current))
        self.assertIsNone(changed[fixed_layer])
        self.assertIsNone(changed[fixed_vertex])

    def test_pcb_xml_design_checks_verify_ids_measurements_and_targets(self):
        document = pcb_layout()
        board = document.one('/Board')
        components = board.one('Components')
        components.add('Component', pcb.new_component('Connector', 'J2'))
        targets = [component.one('Pattern/Pads').add('Pad', pcb.new_pad('1'))
                   for component in components.children('Component')]
        checks = board.add('DesignErrors', RecordInit('PcbDesignErrors'))
        for value in (1.7, 7.319):
            row = checks.add('DesignError', RecordInit('PcbDesignError', fields={
                'Enabled': True, 'Type': 0, 'RuleType': 0, 'ObjectType1': 4, 'ObjectType2': 4,
                'X': 1.7, 'Y': -7.319, 'Value': value, 'Rule': 11.181,
            }))
            row.update({'Target1': targets[0], 'Target2': targets[1]})
            row.add('Layers', RecordInit('PcbErrorLayers'))

        report = ConversionReport()
        context = export_context('dipxml', units='mil')
        original = ET.fromstring(serialize(document, format='dipxml', version=54, context=context, report=report))
        earlier, next_check = original.findall('Board/DesignErrors/DesignError')
        del earlier.attrib['Id']
        earlier.set('X', '1.7')
        earlier.set('Value', '1.7')
        next_check.set('Value', '7.319')
        source = ET.tostring(original, encoding='utf-8')
        authored = parse(source, report=report)
        saved = serialize(authored, format='dipxml', version=62, context=context, report=report)
        path = self.root/'earlier.dipxml'
        path.write_bytes(source)

        def verify(written=saved, *, reference=False, reopened=None):
            if reopened is None:
                reopened = parse(written, report=report)
            if reference:
                result = Reference.load(path, family='pcb').check(
                    written, actual=reopened, family='pcb', tolerance=0, source_tolerance=0,
                    report=report, include_differences=True)['serialized']
            else:
                result = compare_serializations(source, written, format='dipxml', family='pcb', tolerance=0,
                                                include_differences=True, first_save_models=(authored, reopened))
            return {row['path']: row['accepted_by'] for row in result['differences']}

        order = 'pcb-xml-design-check-ordinal'
        precision = 'pcb-xml-design-check-measurement-print'
        owner = '/Source[1]/Board[1]/DesignErrors[1]/DesignError'
        for reference in (False, True):
            accepted = verify(reference=reference)
            self.assertEqual(accepted[owner+'[1]/Id[1]/@0'], order)
            self.assertEqual(accepted[owner+'[1]/X[1]/@0'], precision)
            self.assertEqual(accepted[owner+'[1]/Value[1]/@0'], precision)
            self.assertEqual(accepted[owner+'[2]/Value[1]/@0'], precision)

        for field, value in (('Object1', '1'), ('Value', '1.701'), ('Id', '9')):
            with self.subTest(field=field):
                tree = ET.fromstring(saved)
                tree.find('Board/DesignErrors/DesignError').set(field, value)
                changed = verify(ET.tostring(tree, encoding='utf-8'))
                self.assertIsNone(changed[owner+'[1]/Id[1]/@0'])
                self.assertIsNone(changed[owner+'[1]/X[1]/@0'])
                self.assertEqual(changed[owner+'[2]/Value[1]/@0'], precision)

        tree = ET.fromstring(saved)
        mask = tree.find('Board/DesignErrors/DesignError/Lays/Item')
        self.assertEqual(mask.text, 'N')
        mask.text = 'Y'
        self.assertIsNone(verify(ET.tostring(tree, encoding='utf-8'))[owner+'[1]/Id[1]/@0'])

        retargeted = parse(saved, report=report)
        retargeted.one('/Board/DesignErrors/DesignError[1]')['Target1'] = retargeted.one(targets[1].path)
        self.assertIsNone(verify(reopened=retargeted)[owner+'[1]/Id[1]/@0'])

    def test_pcb_xml_pour_without_fill_preserves_poured_state_and_boundary(self):
        blank = serialize(pcb.new_document(), format='asc', version=53)
        pours = b'''(CopperPours
          (CopperPour (Poured Y) (Layer 0) (OldNumber 0) (Group -1) (NetNumber -1) (MinimumArea 0)
            (Points (pt -1 -2) (pt 4 -2) (pt 4 5) (pt -1 5)))
          (CopperPour (Poured Y) (Layer 0) (OldNumber 1) (Group -1) (NetNumber -1) (MinimumArea 0)
            (Points (pt 8 8) (pt 12 8) (pt 12 12) (pt 8 12))
            (Lines (pt 9 9 11 9 7)) (Regions_Counted Y)))'''
        self.assertIn(b'(CopperPours\n  )', blank)
        report = ConversionReport()
        document = parse(blank.replace(b'(CopperPours\n  )', pours), report=report)
        context = export_context('dipxml', units='mil')
        first_save = serialize(document, format='dipxml', version=62, context=context, report=report)
        initialized = parse(first_save, report=report)
        tree = ET.fromstring(serialize(initialized, format='dipxml', version=62, context=context, report=report))
        first, second = tree.findall('Board/CopperPours/CopperPour')
        self.assertEqual(second.get('RegionsDone'), 'Y')
        first.set('RegionsDone', 'Y')
        for flag in ('Selected', 'Locked', 'PanelExclude'):
            first.attrib.pop(flag, None)
        first.find('Points/Point').set('X', '1.7')
        source = ET.tostring(tree, encoding='utf-8')
        authored = parse(source, report=report)
        saved = serialize(authored, format='dipxml', version=62, context=context, report=report)
        reopened = parse(saved, report=report)
        pour = reopened.one('/Board/CopperPours/CopperPour[1]')
        self.assertTrue(pour['Poured'])
        self.assertFalse(pour.children('Fill'))
        path = self.root/'earlier.dipxml'
        path.write_bytes(source)

        def verify(written=saved, *, reference=False):
            actual = parse(written, report=report)
            if reference:
                result = Reference.load(path, family='pcb').check(
                    written, actual=actual, family='pcb', tolerance=0, source_tolerance=0,
                    report=report, include_differences=True)['serialized']
            else:
                result = compare_serializations(source, written, format='dipxml', family='pcb', tolerance=0,
                                                include_differences=True, first_save_models=(authored, actual))
            return {row['path']: row['accepted_by'] for row in result['differences']}

        owner = '/Source[1]/Board[1]/CopperPours[1]/CopperPour'
        region = owner+'[1]/RegionsDone[1]/@0'
        lock = owner+'[1]/Locked[1]/@0'
        vertex = owner+'[1]/Points[1]/Point[1]/X[1]/@0'
        for reference in (False, True):
            accepted = verify(reference=reference)
            self.assertEqual(accepted[region], 'pcb-xml-copper-pour-unused-region-flag')
            self.assertEqual(accepted[lock], 'pcb-xml-copper-pour-default-flags')
            self.assertEqual(accepted[vertex], 'pcb-xml-copper-pour-outline-print')

        for field in ('Poured', 'Locked', 'Lay', 'X'):
            with self.subTest(field=field):
                changed = ET.fromstring(saved)
                a, b = changed.findall('Board/CopperPours/CopperPour')
                del b.attrib['RegionsDone']
                if field == 'X':
                    a.find('Points/Point').set(field, '1.701')
                else:
                    a.set(field, {'Poured': 'N', 'Locked': 'Y', 'Lay': '1'}[field])
                fields = verify(ET.tostring(changed, encoding='utf-8'))
                self.assertIsNone(fields[region])
                self.assertIsNone(fields[lock])
                self.assertIsNone(fields[vertex])
                self.assertIsNone(fields[owner+'[2]/RegionsDone[1]/@0'])

    def test_pcb_xml_unnamed_cache_ids_require_a_unique_ordered_part_list(self):
        before = ET.fromstring(b'''<Source Type="DipTrace-PCB" Version="4.3.0.5" Units="mm">
          <Library Type="DipTrace-ComponentLibrary" Version="4.3.0.5" Units="mm">
            <Components><Component>
              <Part RefDes="U"><Name>Amplifier</Name><PartName>Channel</PartName></Part>
              <Part RefDes="U"><Name>Amplifier</Name><PartName>Supply</PartName></Part>
            </Component></Components>
          </Library>
        </Source>''')
        after = deepcopy(before)
        after.set('Version', '5.3.5.1')
        after.find('Library').set('Version', '5.3.5.1')
        saved = after.find('Library/Components/Component')
        saved.set('Id', '0')
        for index, part in enumerate(saved):
            part.set('Id', str(index))
        component_rule = 'project-xml-component-position-id'
        part_rule = 'project-xml-cached-part-position-id'

        def verify(first=before, last=after):
            return compare_serializations(ET.tostring(first), ET.tostring(last), format='dipxml', family='pcb',
                                          tolerance=0, include_differences=True)

        self.assertEqual(verify()['accepted'], {component_rule: 3, part_rule: 6})
        self.assertEqual(verify(after, before)['accepted'], {component_rule: 3, part_rule: 6})
        saved[0].find('PartName').text = 'Changed channel'
        self.assertNotIn(component_rule, verify()['accepted'])
        self.assertNotIn(part_rule, verify()['accepted'])
        saved[0].find('PartName').text = 'Channel'
        saved[:] = list(reversed(list(saved)))
        self.assertNotIn(component_rule, verify()['accepted'])
        self.assertNotIn(part_rule, verify()['accepted'])
        saved[:] = list(reversed(list(saved)))
        copies = before.find('Library/Components')
        copies.append(deepcopy(copies[0]))
        self.assertNotIn(component_rule, verify()['accepted'])
        self.assertNotIn(part_rule, verify()['accepted'])

    def test_schematic_xml_placed_pin_positions_and_empty_part_strings_keep_edits_visible(self):
        before = ET.fromstring(b'''<Source Type="DipTrace-Schematic" Version="4.3.0.5" Units="mm">
          <Schematic><Components><Part Id="17" Sheet="3" ComponentStyle="R">
            <RefDes>R1</RefDes><PartString/><Pins><Pin NetId="4"/><Pin NetId="5"/></Pins>
          </Part></Components></Schematic></Source>''')
        after = deepcopy(before)
        after.set('Version', '5.3.5.1')
        part = after.find('Schematic/Components/Part')
        part.remove(part.find('PartString'))
        first, second = part.findall('Pins/Pin')
        first.set('Id', '0')
        second.set('Id', '1')
        pins = 'schematic-xml-placed-pin-position-id'
        empty = 'schematic-xml-empty-part-string'

        def verify():
            return compare_serializations(ET.tostring(before), ET.tostring(after), format='dchxml', family='schematic',
                                          tolerance=0, include_differences=True)

        result = verify()
        self.assertEqual(result['accepted'], {pins: 6, empty: 3})
        second.set('NetId', '12')
        first.set('Id', '9')
        result = verify()
        self.assertEqual(result['accepted'], {empty: 3})
        self.assertTrue(any(row['path'].endswith('/NetId[1]/@0') and row['accepted_by'] is None
                            for row in result['differences']))
        legacy_part = before.find('Schematic/Components/Part')
        legacy_part.find('PartString').text = 'Authored data'
        self.assertNotIn(empty, verify()['accepted'])

    def test_schematic_xml_part_string_spelling_requires_the_same_literal_text(self):
        root = '<Source Type="DipTrace-Schematic" Version="5.3.5.1" Units="mm"><Schematic><Components>'
        tail = '</Components></Schematic></Source>'
        common = '<Part Id="17" UpdateId="42" Sheet="3">'
        attribute = '<Part Id="17" UpdateId="42" Sheet="3" PartString="001 &amp; &#10; Ω">'
        fields = '<RefDes>U1</RefDes><Name>Driver</Name>'
        element = root + common + fields + '<PartString>001 &amp; &#10; Ω</PartString></Part>' + tail
        modern = root + attribute + fields + '</Part>' + tail
        rule = 'schematic-xml-part-string-attribute'

        def verify(first, last):
            return compare_serializations(first.encode(), last.encode(), format='dchxml', family='schematic',
                                          tolerance=0, include_differences=True)

        self.assertEqual(verify(element, modern)['accepted'], {rule: 1})
        self.assertEqual(verify(modern, element)['accepted'], {rule: 1})
        for changed in (modern.replace('001', '1'), modern.replace('UpdateId="42"', 'UpdateId="47"'),
                        modern.replace(fields, '<Name>Driver</Name><RefDes>U1</RefDes>')):
            self.assertNotIn(rule, verify(element, changed)['accepted'])
        nested = element.replace('</PartString>', '<Unknown/></PartString>')
        self.assertNotIn(rule, verify(nested, modern)['accepted'])

    def test_schematic_xml_angle_spelling_preserves_placement_and_marking_geometry(self):
        source = b'''<Source Type="DipTrace-Schematic" Version="5.3.5.1" Units="mm">
          <Schematic><Components><Part Id="17" UpdateId="42" Sheet="3" X="1" Y="2" Angle="4.7124">
            <RefDes>U1</RefDes><NameMarking Angle="1.570796" X="3" Y="5"/>
          </Part></Components></Schematic>
        </Source>'''
        exact = source.replace(b'4.7124"', b'4.71238898038469"').replace(b'1.570796"', b'1.5707963267948966"')
        placed = 'schematic-xml-placement-angle-print'
        marking = 'schematic-xml-marking-angle-print'

        def verify(saved):
            return compare_serializations(source, saved, format='dchxml', family='schematic',
                                          tolerance=0, include_differences=True)['accepted']

        self.assertEqual(verify(exact), {placed: 1, marking: 1})
        self.assertEqual(verify(exact.replace(b'4.71238898038469"', b'4.7125"')), {})
        self.assertEqual(verify(exact.replace(b'X="3"', b'X="4"')), {placed: 1})
        self.assertEqual(verify(exact.replace(b'X="1"', b'X="4"')), {})
        self.assertEqual(verify(exact.replace(b'Sheet="3"', b'Sheet="4"')), {})
        self.assertEqual(verify(exact.replace(b'Sheet="3"', b'Sheet="3" HorzFlip="Y"')), {})

    def test_schematic_xml_text_angle_uses_the_same_anchor_with_calculated_extents(self):
        source = b'''<Source Type="DipTrace-Schematic" Version="5.3.5.1" Units="mm">
          <Schematic><Shapes><Shape Id="2" Type="Text" Angle="4.7124" FontMono="N" TextWidth="12" TextHeight="2">
            <Points><Point X="3" Y="54.61"/></Points><TextLines><TextLine>Note</TextLine></TextLines>
          </Shape></Shapes></Schematic>
        </Source>'''
        exact = (source.replace(b' FontMono="N" TextWidth="12" TextHeight="2"', b'')
                 .replace(b'Angle="4.7124"', b'Angle="4.71238898038469"')
                 .replace(b'Y="54.61"', b'Y="54.60999999999999"'))
        rule = 'schematic-xml-text-drawing-angle-print'
        options = dict(format='dchxml', family='schematic', tolerance=0, include_differences=True)
        result = compare_serializations(source, exact, **options)
        self.assertEqual(result['accepted'].get(rule), 1)
        review = [row['path'] for row in result['differences'] if row['accepted_by'] is None]
        self.assertTrue(any('/TextWidth[' in path for path in review))
        self.assertTrue(any('/Y[' in path for path in review))

        for edited in (exact.replace(b'54.60999999999999', b'54.610001'),
                       exact.replace(b'>Note<', b'>Edited<'),
                       exact.replace(b'Type="Text"', b'Type="Picture"'),
                       exact.replace(b'Type="Text"', b'Type="Text" FontMono="Y"')):
            result = compare_serializations(source, edited, **options)
            self.assertNotIn(rule, result['accepted'])
            self.assertTrue(result['needs_review'])

    def test_pcb_xml_pad_style_keys_require_equivalent_bodies_and_complete_uses(self):
        original = ET.fromstring(serialize(pcb_layout(), format='dipxml', version=54, report=ConversionReport()))
        library = original.find('Library/Library')
        styles, patterns = library.find('PadStyles'), library.find('Patterns')
        styles.clear()
        patterns.clear()
        for index, kind, diameter in ((0, 'Surface', None), (1, 'Through', '0.9')):
            key = f'PadT{index}'
            style = ET.SubElement(styles, 'PadStyle', {'Name': key, 'Type': kind})
            if diameter is not None:
                style.set('Hole', diameter)
            ET.SubElement(style, 'MainStack', {'Shape': 'Rectangle', 'Width': '1.6256', 'Height': '1.6256'})
            pattern = ET.SubElement(patterns, 'Pattern', {'PatternStyle': f'PatType{index}'})
            ET.SubElement(pattern, 'Name').text = f'Package {index}'
            ET.SubElement(pattern, 'DefPad', {'Style': key})
            pad = ET.SubElement(ET.SubElement(pattern, 'Pads'), 'Pad', {'Id': '0', 'Style': key})
            ET.SubElement(pad, 'Number').text = '1'
            ET.SubElement(pad, 'Note').text = 'Template note'
        placements = original.find('Board/Components')
        placements.clear()
        placed = ET.SubElement(placements, 'Component', {'Id': '17', 'PatternStyle': 'PatType0'})
        ET.SubElement(placed, 'RefDes').text = 'Q1'
        ET.SubElement(ET.SubElement(placed, 'Pads'), 'Pad', {'Id': '0'})

        saved = deepcopy(original)
        for path in ('.', 'Library', 'Library/Library'):
            saved.find(path).set('Version', '5.3.5.1')
        target_styles = saved.find('Library/Library/PadStyles')
        target_patterns = saved.find('Library/Library/Patterns')
        surface, drilled = list(target_styles)
        for index, (style, pattern) in enumerate(zip(target_styles, target_patterns, strict=True), 7):
            key = f'PadT{index}'
            style.set('Name', key)
            style.set('HoleType', 'Round')
            style.set('Hole', style.get('Hole', '0'))
            style.set('HoleH', style.get('Hole'))
            style.find('MainStack').set('Width', '1.6255999999999997')
            pattern.find('DefPad').set('Style', key)
            pattern.find('Pads/Pad').set('Style', key)
            pattern.find('Pads/Pad').set('DefStyle', 'Y')
        placed_pad = saved.find('Board/Components/Component/Pads/Pad')
        placed_pad.set('DefStyle', 'Y')
        placed_note = ET.SubElement(placed_pad, 'Note')
        placed_note.text = 'Template note'
        target_styles[:] = [drilled, surface]
        target_patterns[:] = list(reversed(list(target_patterns)))

        scope = '/Source[1]/Library[1]/Library[1]'
        style = scope+'/PadStyles[1]/PadStyle[1]'
        selector = scope+'/Patterns[1]/Pattern[1]/Pads[1]/Pad[1]/Style[1]/@0'
        membership = selector.replace('/Style[1]', '/DefStyle[1]')
        placed_scope = '/Source[1]/Board[1]/Components[1]/Component[1]/Pads[1]/Pad[1]'
        placed_flag, note = placed_scope+'/DefStyle[1]/@0', placed_scope+'/Note[1]/@0'
        native = pcb_layout()
        model_placement = native.one('/Board/Components/Component')
        model_placement['RefDes'] = 'Q1'
        pad = model_placement.one('Pattern/Pads').add('Pad', pcb.new_pad('1'))
        pad.update({'Id': 0, 'Standard': True, 'Name': 'Template note'})

        def verify(models=(native, native)):
            result = compare_serializations(ET.tostring(original), ET.tostring(saved), format='dipxml', family='pcb',
                                            tolerance=0, include_differences=True, first_save_models=models)
            return {row['path']: row for row in result['differences']}

        rows = verify()
        self.assertEqual(rows[selector]['accepted_by'], 'pcb-xml-pad-style-selector')
        self.assertEqual(rows[selector]['after_path'], selector.replace('/Pattern[1]', '/Pattern[2]'))
        self.assertEqual(rows[style+'/Name[1]/@0']['accepted_by'], 'pcb-xml-pad-style-keys')
        self.assertEqual(rows[style+'/HoleH[1]/@0']['accepted_by'], 'pcb-xml-pad-style-projection')
        self.assertEqual(rows[membership]['accepted_by'], 'pcb-xml-explicit-pad-membership')
        self.assertEqual(rows[placed_flag]['accepted_by'], 'pcb-xml-explicit-pad-membership')
        self.assertEqual(rows[note]['accepted_by'], 'pcb-xml-inherited-pad-note')
        self.assertEqual(rows[placed_scope+'/@content']['accepted_by'], 'pcb-xml-inherited-pad-note')

        inferred = native.clone()
        inferred.one(pad.path).update({'Standard': False, 'Name': 'Different inherited note'})
        changed = verify((inferred, native))
        self.assertIsNone(changed[placed_flag]['accepted_by'])
        self.assertIsNone(changed[note]['accepted_by'])

        placed_note.text = 'Edited note'
        self.assertIsNone(verify()[note]['accepted_by'])
        placed_note.text = 'Template note'
        extra_field = ET.SubElement(placed_pad, 'Supplier')
        extra_field.text = 'Example'
        self.assertIsNone(verify()[placed_scope+'/@content']['accepted_by'])
        placed_pad.remove(extra_field)

        placed_pad.set('DefStyle', 'N')
        self.assertIsNone(verify()[placed_flag]['accepted_by'])
        placed_pad.set('DefStyle', 'Y')
        template_pad = target_patterns[1].find('Pads/Pad')
        template_pad.set('DefStyle', 'N')
        self.assertIsNone(verify()[membership]['accepted_by'])
        template_pad.set('DefStyle', 'Y')

        surface.find('MainStack').set('Width', '1.7')
        edited = verify()
        self.assertIsNone(edited[selector]['accepted_by'])
        self.assertIsNone(edited[style+'/MainStack[1]/Width[1]/@0']['accepted_by'])
        surface.find('MainStack').set('Width', '1.6255999999999997')

        unmatched = ET.SubElement(target_patterns, 'Pattern', {'PatternStyle': 'Additional'})
        ET.SubElement(unmatched, 'Name').text = 'An additional footprint'
        ET.SubElement(unmatched, 'DefPad', {'Style': 'PadT7'})
        partial = verify()
        self.assertEqual(partial[selector]['accepted_by'], 'pcb-xml-pad-style-selector')
        self.assertIsNone(partial[style+'/Name[1]/@0']['accepted_by'])

    def test_schematic_reference_checks_duplicate_style_targets_without_hiding_rows(self):
        blank = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46))
        cache = blank.find('Schematic/DesignCache')
        cache.set('Count', '1')
        blank.find('Library/Library/PadStyles').append(ET.fromstring(
            '<PadStyle Name="Main" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        blank.find('Library/Library/Patterns').append(ET.fromstring(
            '<Pattern PatternStyle="Original"><Name>Package</Name><DefPad Style="Main"/>'
            '<Shapes><Shape Id="1" Type="Line" Layer="Top Silk" LineWidth="1">'
            '<Points><Item X="0" Y="0"/><Item X="1" Y="0"/></Points></Shape></Shapes></Pattern>'))
        blank.find('Library/Components').append(ET.fromstring(
            '<Component ComponentStyle="Sensor"><Part RefDes="U" Width="1" Height="0"><Name>Sensor</Name><PartName>Part 1</PartName>'
            '<Pattern Style="Original"/>'
            '<Shapes><Shape Type="Line" LineWidth="1"><Points><Item X="0" Y="0"/><Item X="1" Y="0"/>'
            '</Points></Shape></Shapes></Part></Component>'))
        blank.find('Schematic/Components').append(ET.fromstring(
            '<Part Id="0" UpdateId="9" ComponentStyle="Sensor" ComponentPart="0" Sheet="0" X="0" Y="0">'
            '<RefDes>U1</RefDes><Name>Sensor</Name><PartRefDes>1</PartRefDes><PartName>Part 1</PartName></Part>'))
        document = parse(ET.tostring(blank), format='dchxml', report=ConversionReport())
        source = self.root/'source.dch'
        source.write_bytes(serialize(document, format='dch', version=46, report=ConversionReport()))
        document = read(source, report=ConversionReport())
        data = serialize(document, format='dchxml', version=46, report=ConversionReport())
        canonical = ET.fromstring(data)
        components = canonical.find('Library/Components')
        patterns = canonical.find('Library/Library/Patterns')
        placed = canonical.find('Schematic/Components/Part')
        component = deepcopy(next(row for row in components if row.get('ComponentStyle') == placed.get('ComponentStyle')))
        original_pattern = component.find('Part/Pattern').get('Style')
        footprint = deepcopy(next(row for row in patterns if row.get('PatternStyle') == original_pattern))
        component.set('ComponentStyle', 'ExtraSymbol')
        component.find('Part/Pattern').set('Style', 'ExtraPattern')
        footprint.set('PatternStyle', 'ExtraPattern')
        active_style = placed.get('ComponentStyle')
        placed.set('ComponentStyle', 'ExtraSymbol')
        components.append(component)
        patterns.append(footprint)

        rule = 'schematic-xml-duplicate-reference-style'
        reference = self.root/'reference.dchxml'
        reference.write_bytes(ET.tostring(canonical))
        _, paired = self.reference_result(source, reference, cycles=2, include_differences=True)
        serialized = paired['serialized']
        measured = [row for row in serialized['differences'] if row['accepted_by'] == rule]
        self.assertEqual(len(measured), serialized['accepted'][rule])
        self.assertTrue(any('/Patterns[1]/Pattern[' in row['path'] for row in measured))
        self.assertTrue(any(row['path'] == '/Source[1]/Schematic[1]/Components[1]/Part[1]/ComponentStyle[1]/@0'
                            for row in measured))
        self.assertEqual(paired['model']['counts'], {})
        self.assertEqual(serialized['unexplained'], 0)

        partial = ET.fromstring(data)
        different = deepcopy(component)
        different.find('Part/Pattern').set('Style', original_pattern)
        different.find('Part/Shapes/Shape').set('LineWidth', '2')
        partial.find('Library/Components').append(different)
        options = dict(format='dchxml', family='schematic', tolerance=0, include_differences=True,
                       schematic_binary_reference=True)
        comparison = compare_serializations(ET.tostring(canonical), ET.tostring(partial), **options)
        accepted = [row['path'] for row in comparison['differences'] if row['accepted_by'] == rule]
        self.assertEqual(accepted, ['/Source[1]/Schematic[1]/Components[1]/Part[1]/ComponentStyle[1]/@0'])
        self.assertTrue(any('/LineWidth[1]/@0' in row['path'] and row['accepted_by'] is None
                            for row in comparison['differences']))
        different.set('ComponentStyle', 'DifferentTarget')
        partial.find('Schematic/Components/Part').set('ComponentStyle', 'DifferentTarget')
        comparison = compare_serializations(ET.tostring(canonical), ET.tostring(partial), **options)
        self.assertNotIn(rule, comparison['accepted'])

        for path, attribute, value in (
                ("Library/Components/Component[@ComponentStyle='ExtraSymbol']/Part/Shapes/Shape", 'LineWidth', '2'),
                ("Library/Library/Patterns/Pattern[@PatternStyle='ExtraPattern']/Shapes/Shape", 'LineWidth', '2'),
                ('Schematic/Components/Part', 'UpdateId', '700'),
                ('Schematic/Components/Part', 'ComponentStyle', active_style),
                ('Schematic/DesignCache', 'Count', str(len(components)))):
            with self.subTest(path=path, attribute=attribute):
                changed = deepcopy(canonical)
                changed.find(path).set(attribute, value)
                reference.write_bytes(ET.tostring(changed))
                _, different = self.reference_result(source, reference, cycles=2)
                self.assertNotIn(rule, different['serialized']['accepted'])
                self.assertGreater(different['serialized']['unexplained'], 0)

        # A regular serialization comparison still detects expansion.
        growth = compare_serializations(data, ET.tostring(canonical), format='dchxml', family='schematic', tolerance=0)
        self.assertNotIn(rule, growth['accepted'])
        self.assertGreater(growth['unexplained'], 0)

    def test_schematic_reference_matches_an_inherited_variant_by_its_pad_binding(self):
        canonical = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46))
        canonical.find('Schematic/DesignCache').set('Count', '1')
        library = canonical.find('Library')
        library.find('Library/PadStyles').append(ET.fromstring(
            '<PadStyle Name="Main" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        library.find('Library/Patterns').append(ET.fromstring(
            '<Pattern PatternStyle="Physical"><Name>Package</Name><DefPad Style="Main"/><Pads>'
            '<Pad Id="1" Style="Main" X="0" Y="0"><Number>1</Number></Pad>'
            '<Pad Id="2" Style="Main" X="2" Y="0"><Number>2</Number></Pad></Pads></Pattern>'))
        primary = ET.fromstring(
            '<Component ComponentStyle="Active"><Part RefDes="U"><Name>Sensor</Name><PartName>A</PartName>'
            '<Pattern Style="Physical"/></Part><Part><PartName>B</PartName>'
            '<Pins><Pin Id="0" PadId="2" X="0" Y="0"/></Pins></Part></Component>')
        library.find('Components').append(primary)
        duplicate = deepcopy(primary)
        duplicate.set('ComponentStyle', 'Supplemental')
        library.find('Components').append(duplicate)
        canonical.find('Schematic/Components').append(ET.fromstring(
            '<Part Id="0" UpdateId="9" Sheet="0" ComponentStyle="Supplemental" ComponentPart="1" X="0" Y="0">'
            '<RefDes>U1</RefDes><Name>Sensor</Name><PartName>B</PartName><PartRefDes>2</PartRefDes>'
            '<Pins><Pin NetId="-1"/></Pins></Part>'))

        written = deepcopy(canonical)
        styles = written.find('Library/Components')
        styles.remove(styles[1])
        secondary = styles[0][1]
        secondary.set('RefDes', 'U')
        ET.SubElement(secondary, 'Name').text = 'Sensor'
        ET.SubElement(secondary, 'Pattern', {'Style': 'Physical'})
        written.find('Schematic/Components/Part').set('ComponentStyle', 'Active')
        expected = ET.tostring(canonical)
        actual = ET.tostring(written)
        for data in (expected, actual):
            doc = parse(data, format='dchxml', report=ConversionReport())
            pin = doc.one('/Schematic/Components/Part/Pins/Pin')
            self.assertEqual(pin['Pad']['StringNumber'], '2')

        def comparison(data):
            return compare_serializations(expected, data, format='dchxml', family='schematic', tolerance=0,
                                          include_differences=True, schematic_binary_reference=True)

        rule = 'schematic-xml-duplicate-reference-style'
        inherited = deepcopy(written)
        inherited_part = inherited.find('Library/Components/Component/Part[2]')
        inherited_part.remove(inherited_part.find('Pattern'))
        for data in (actual, ET.tostring(inherited)):
            projection = comparison(data)
            accepted = [row for row in projection['differences'] if row['accepted_by'] == rule]
            self.assertTrue(any('/Schematic[1]/Components[1]/Part[1]/ComponentStyle[1]/@0' ==
                                row['path'].removeprefix('/Source[1]') for row in accepted))
            self.assertTrue(any('/Component[2]/' in row['path'] for row in accepted))

            # A pin moved to another pad or net is a different target even when
            # the unit still selects the nominally equivalent active style.
            for path, key, value in (('Library/Components/Component/Part[2]/Pins/Pin', 'PadId', '1'),
                                     ('Schematic/Components/Part/Pins/Pin', 'NetId', '0')):
                with self.subTest(key=key):
                    modified = ET.fromstring(data)
                    modified.find(path).set(key, value)
                    changed = comparison(ET.tostring(modified))
                    self.assertNotIn(rule, changed['accepted'])
                    self.assertGreater(changed['unexplained'], 0)

    def test_pcb_asc_clearance_padding_does_not_cover_named_clearances(self):
        baseline = b'''(Source "DipTrace-PCBN" 53)
        (Board (Layers (Name Top (Number 0)))
          (Settings (DRC_AllLayers "N")
            (DRC_LayClearances (DRC_LayClearance
              (pt 1 1 1 1 1 1 1) (pt 0 0 2 2 2 2 2) (pt 0 0 3 3 3 3 3)
              (pt 0 0 0 4 4 4 4) (pt 0 0 0 0 5 5 5) (pt 0 0 0 0 0 6 6)))))'''
        output = baseline.replace(b'(pt 0 0 2 2 2 2 2)', b'(pt -1 -1 2 2 2 2 2)')
        output = output.replace(b'(pt 0 0 3 3 3 3 3)', b'(pt -1 9 3 3 3 3 3)')
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        padding = 'pcb-asc-unused-clearance-matrix-cells'
        result = compare_serializations(baseline, output, **options)
        self.assertEqual(result['accepted'], {padding: 2})
        actual = {row['path'].split('/DRC_LayClearance[1]/')[1]: row['accepted_by'] for row in result['differences']}
        self.assertEqual(actual, {'pt[2]/@0': padding, 'pt[2]/@1': None, 'pt[3]/@0': padding, 'pt[3]/@1': None})
        for field, altered in ((b'(Number 0)', b'(Number 1)'), (b'(DRC_AllLayers "N")', b'(DRC_AllLayers "Y")')):
            with self.subTest(field=field):
                result = compare_serializations(baseline, output.replace(field, altered), **options)
                self.assertNotIn(padding, result['accepted'])

    def test_pcb_asc_reference_mounting_hole_precision_requires_the_saved_diameter(self):
        source, reference = (self.root / name for name in ('mount.dip', 'mount.asc'))
        board = pcb.new_document()
        placement = board.one('/Board/Components').add('Component', pcb.new_component('Mounting hole', 'H1'))
        placement.one('Pattern/Holes').add('Hole', RecordInit('Hole', fields={
            'Enabled': True, 'Locked': False, 'X': 0., 'Y': 0., 'Diam': 2.5603, 'HoleDiam': 2.1336, 'Group': -1,
        }))
        source.write_bytes(serialize(board, format='dip', version=54, report=ConversionReport()))
        written = serialize(read(source), format='asc', version=53, report=ConversionReport())
        own_hole = next(line for line in written.splitlines()
                        if line.lstrip().startswith(b'(Hole ') and b'2.5603' in line)
        self.assertEqual(own_hole.strip(), b'(Hole "Y" "N" 0 0 2.5603 2.1336 -1)')
        canonical = written.replace(own_hole, own_hole.replace(b'2.5603 2.1336', b'2.56 2.134'))
        canonical = canonical.replace(b'(Width 2.5603)', b'(Width 2.56)').replace(b'(Height 2.5603)', b'(Height 2.56)')
        rule = 'pcb-asc-mounting-hole-diameter-precision'

        def accepted(data):
            reference.write_bytes(data)
            _, report = self.reference_result(source, reference, reference_applications={reference: '4.3.0.5'},
                                              include_differences=True)
            return {view: {row['path'].rsplit('/', 1)[-1] for row in report[view]['differences']
                           if row['accepted_by'] == rule} for view in ('model', 'serialized')}

        self.assertEqual(accepted(canonical), {
            'model': {'Width', 'Height', 'Diam', 'HoleDiam'}, 'serialized': {'@0', '@4', '@5'},
        })
        self.assertEqual(accepted(canonical.replace(b'2.56 2.134', b'2.559 2.135')),
                         {'model': set(), 'serialized': set()})
        self.assertEqual(accepted(canonical.replace(b'(Width 2.56)', b'(Width 2.559)'))['model'],
                         {'Height', 'Diam', 'HoleDiam'})
        self.assertEqual(accepted(canonical.replace(b'"Mounting hole" H1', b'"Mounting hole" H2')),
                         {'model': set(), 'serialized': set()})

    def test_pcb_asc_legacy_placement_zero_requires_an_absent_original_override(self):
        header = b'(Source "DipTrace-PCBN" 53)\n(Units "mm")\n'

        def board(component, refdes=b' J1'):
            data = header + b'(Board (Components (Component "Connector"' + refdes + b' ' + component + b')))'
            return source_document(data, format='asc', family='pcb')

        canonical = board(b'(Number 0) (PlacementClearance 0) (X 1)')
        generated = board(b'(Number 0) (X 1)')
        owner = '/Board[1]/Components[1]/Component[1]'
        path = owner+'/PlacementClearance'
        zero = ('number', 'shared length', 0.)
        rule = 'pcb-asc-legacy-placement-clearance'
        modeled, serialized = pcb_asc_legacy_placement_clearance(canonical, generated, {path: zero}, {}, ({}, {}), source_version=45)
        self.assertEqual(modeled, {path: rule})
        self.assertEqual(serialized, {owner+'/@content': rule, **{
            path+'[1]'+suffix: rule for suffix in ('', '/@0', '/@content')}})

        for controls in (
            {'source_version': 46},
            {'input_delta': ({path: zero}, {})},
            {'before': board(b'(Number 0) (PlacementClearance 0.1) (X 1)'),
             'left': {path: ('number', 'shared length', 0.1)}},
            {'after': board(b'(Number 1) (X 1)')},
        ):
            request = dict(before=canonical, after=generated, left={path: zero}, right={}, input_delta=({}, {}), source_version=45)
            request.update(controls)
            self.assertEqual(pcb_asc_legacy_placement_clearance(**request), ({}, {}))

        reordered = board(b'(X 1) (Number 0)')
        modeled, serialized = pcb_asc_legacy_placement_clearance(canonical, reordered, {path: zero}, {}, ({}, {}), source_version=45)
        self.assertEqual(modeled, {path: rule})
        self.assertNotIn(owner+'/@content', serialized)

        no_refdes = board(b'(Number 0) (HiddenId 3) (PlacementClearance 0)', refdes=b'')
        same_id = board(b'(Number 0) (HiddenId 3)', refdes=b'')
        different_id = board(b'(Number 0) (HiddenId 4)', refdes=b'')
        modeled, _ = pcb_asc_legacy_placement_clearance(no_refdes, same_id, {path: zero}, {}, ({}, {}), source_version=37)
        self.assertEqual(modeled, {path: rule})
        self.assertEqual(pcb_asc_legacy_placement_clearance(no_refdes, different_id, {path: zero}, {}, ({}, {}), source_version=37), ({}, {}))

    def test_xml_reference_reads_only_the_document_header_to_choose_units(self):
        _, reference = self.pair(units='inch')
        document = ET.fromstring(reference.read_bytes())
        document.find('Schematic').set('Units', 'mm')
        reference.write_bytes(('<!--' + 'x' * 65536 + '-->' + ET.tostring(document, encoding='unicode')).encode('utf-16'))
        with patch('apps.diptrace_check.reference.source_document', side_effect=AssertionError('reference body parsed')):
            self.assertEqual(Reference.load(reference, family='schematic').units, 'inch')

        del document.attrib['Units']
        reference.write_bytes(ET.tostring(document, encoding='utf-8'))
        with self.assertRaisesRegex(ValueError, 'reference must declare its display units'):
            Reference.load(reference, family='schematic')

        document.set('Units', 'inch')
        reference.write_bytes(b'<!DOCTYPE Source>' + ET.tostring(document, encoding='utf-8'))
        with self.assertRaises(ValueError):
            Reference.load(reference, family='schematic')

    def test_asc_reference_looks_up_root_units_without_a_tree(self):
        for family, version, units in (('schematic', 46, 'in'), ('pcb', 53, 'inch')):
            with self.subTest(family=family):
                _, reference = self.pair(family=family, format='asc', version=version, units='inch')
                data = reference.read_bytes()
                declaration = f'(Units "{units}")'.encode('ascii')
                self.assertIn(declaration, data)
                nested = b'(Other (Units "mm") "(Units mil)")'
                with patch('apps.diptrace_check.reference.source_document',
                           side_effect=AssertionError('reference body tree constructed')):
                    reference.write_bytes(b'\xef\xbb\xbf'+data.replace(declaration, nested, 1)+b'\n'+declaration)
                    self.assertEqual(Reference.load(reference, family=family).units, units)

                    reference.write_bytes(data+b'\n(Units "mm")')
                    with self.assertRaisesRegex(LookupError, 'found 2'):
                        Reference.load(reference, family=family)

                    reference.write_bytes(data.replace(declaration, nested, 1))
                    with self.assertRaisesRegex(LookupError, 'found 0'):
                        Reference.load(reference, family=family)

                    reference.write_bytes(data+b'\n(Unclosed')
                    with self.assertRaisesRegex(ValueError, 'unclosed ASC element'):
                        Reference.load(reference, family=family)

    def test_pcb_asc_net_rule_precision_requires_retained_lengths_on_the_same_net(self):
        document = pcb_layout()
        board = document.one('/Board')
        route_class = board.one('NetClasses').add('NetClass', pcb.new_net_class('Default'))
        route_class['AllLayers'] = True
        properties = route_class.add('LayProperties', RecordInit('PcbClassLayerProperties'))
        properties.add('LayProperty', RecordInit('PcbClassLayerProperty', fields={'Width': 0.4987, 'Clearance': 0.4124}))
        board['DefaultClass'] = route_class
        board.one('Nets').add('Net', pcb.new_net('Clock'))
        source, reference = self.root/'board.dip', self.root/'board.asc'
        report = ConversionReport()
        source.write_bytes(serialize(document, format='dip', version=62, report=report))
        original = read(source, report=report)
        generated = serialize(original, format='asc', version=53, report=report)
        prior, net, body = generated.partition(b'(Net "Clock"')
        self.assertTrue(net)
        printed = prior + net + body.replace(b'(Width 0.4987)', b'(Width 0.499)', 1).replace(
            b'(Clearance 0.4124)', b'(Clearance 0.412)', 1)
        self.assertNotEqual(printed, generated)
        rule = 'pcb-asc-net-rule-precision'

        def compare(data):
            reference.write_bytes(data)
            _, result = self.reference_result(source, reference, formats=['asc'], include_differences=True)
            return result

        matched = compare(printed)
        self.assertEqual(matched['model']['counts'], {})
        self.assertEqual(matched['serialized']['accepted'], {rule: 2})

        changed = compare(printed.replace(b'(Width 0.499)', b'(Width 0.500)').replace(b'(Clearance 0.412)', b'(Clearance -1)'))
        self.assertNotIn(rule, changed['model']['accepted'])
        self.assertNotIn(rule, changed['serialized']['accepted'])
        self.assertEqual(changed['status'], 'review')

        renamed = compare(printed.replace(b'(Net "Clock"', b'(Net "Other"'))
        self.assertNotIn(rule, renamed['model']['accepted'])
        self.assertNotIn(rule, renamed['serialized']['accepted'])

    def test_pcb_legacy_xml_group_defaults_require_the_same_membership(self):
        source, reference = self.pair(family='pcb', format='dipxml', version=54)
        report = ConversionReport()
        board = read(source, report=report)
        layout = board.one('/Board')
        groups = layout.child('Groups')
        if groups is None:
            groups = layout.add('Groups', RecordInit('PcbGroups'))
        first, _ = [groups.add('Group', RecordInit('PcbGroup', fields={'Enabled': True, 'Selected': False}))
                    for _ in range(2)]
        layout.one('Components/Component[1]')['Group'] = first
        source.write_bytes(serialize(board, format='dip', version=62, report=report))
        original = read(source, report=report)
        tree = ET.fromstring(serialize(original, format='dipxml', version=54, report=report))
        first, second = tree.findall('Board/Groups/Group')
        for row in (first, second):
            del row.attrib['Enabled']
            del row.attrib['Selected']
        rule = 'pcb-xml-reference-group-defaults'

        def compare():
            reference.write_bytes(ET.tostring(tree))
            _, lane = self.reference_result(source, reference, formats=['dipxml'], include_differences=True)
            return lane

        agreed = compare()
        self.assertIn(rule, agreed['serialized']['accepted'])
        self.assertEqual(agreed['serialized']['unexplained'], 0)
        first.set('Selected', 'Y')
        selected = compare()
        self.assertLess(selected['serialized']['accepted'][rule], agreed['serialized']['accepted'][rule])
        self.assertTrue(any(row['path'].endswith('/Group[1]/Selected') and row['accepted_by'] is None
                            for row in selected['model']['differences']))
        del first.attrib['Selected']

        tree.find('Board/Components/Component').set('Group', second.get('Id'))
        retargeted = compare()
        self.assertNotIn(rule, retargeted['serialized']['accepted'])
        self.assertTrue(any(row['path'].endswith('/Component[1]/Group') and row['accepted_by'] is None
                            for row in retargeted['model']['differences']))

    def test_pcb_legacy_xml_setting_print_requires_the_original_values_and_selectors(self):
        source, reference = self.pair(family='pcb', format='dipxml', version=54)
        report = ConversionReport()
        seed = ET.fromstring(reference.read_bytes())
        drc = seed.find('Board/DRC')
        drc.set('AllLayers', 'Y')
        matrix = drc.find('LayClearances')
        for row in list(matrix):
            matrix.remove(row)
        row = ET.SubElement(matrix, 'LayClearance', Lay='0')
        ET.SubElement(row, 'ClearanceDetails', DrillToDrill='.10004')
        board = parse(ET.tostring(seed), report=report)
        settings = board.one('/Board/Settings')
        settings.update({'YGridIdentical': False, 'YGridSize': .305, 'BoardOutlineWidth': .42,
                         'PasteMaskShrink': -.15, 'SolderMaskSwell': .15})
        settings.one('Routing')['FanoutLength'] = 1.017
        board.one('/Board/Layers/Layer[1]')['HoleRing'] = .6
        board.root.update({'Scale': 347.92, 'Ypos': -88.993})
        source.write_bytes(serialize(board, format='dip', version=62, report=report))
        original = read(source, report=report)

        data = serialize(original, format='dipxml', version=54, report=report)
        tree = ET.fromstring(data)
        elements = {
            'Board/Settings/Grid/YSize': '.1017',
            'Board/Settings/LineWidth/BoardOutline': '.14',
            'Board/Settings/PasteMaskShrink': '-.05',
            'Board/Settings/SolderMaskSwell': '.05',
            'Board/Settings/Routing/FanoutLength': '.339',
            'Board/SheetSettings/Ypos': '29.6643',
        }
        for path, value in elements.items():
            tree.find(path).text = value
        layer = tree.find('Board/CopperLayers/Lay')
        layer.set('PlaneRing', '.2')
        details = tree.find('Board/DRC/LayClearances/LayClearance/ClearanceDetails')
        details.set('DrillToDrill', '.1')
        lengths, ring, clearance = ('pcb-xml-reference-board-setting-print',
                                    'pcb-xml-reference-copper-ring-print',
                                    'pcb-xml-reference-drc-clearance-print')

        def compare():
            reference.write_bytes(ET.tostring(tree))
            _, lane = self.reference_result(source, reference, formats=['dipxml'], include_differences=True)
            return lane

        verified = compare()
        for view in ('model', 'serialized'):
            self.assertEqual(verified[view]['accepted'][lengths], 6)
            self.assertEqual(verified[view]['accepted'][ring], 1)
            self.assertEqual(verified[view]['accepted'][clearance], 1)

        tree.find('Board/Settings/Grid/YSize').text = '.1018'
        tree.find('Board/SheetSettings/Scale').text = '348'
        layer.find('Name').text = 'Other copper layer'
        profile = tree.find('Board/DRC')
        profile.set('CheckClearance', 'N' if profile.get('CheckClearance') == 'Y' else 'Y')
        changed = compare()
        for view in ('model', 'serialized'):
            self.assertEqual(changed[view]['accepted'][lengths], 4)
            self.assertNotIn(ring, changed[view]['accepted'])
            self.assertNotIn(clearance, changed[view]['accepted'])

    def test_pcb_drc_size_limit_print_requires_the_original_positive_size(self):
        source, reference = self.pair(family='pcb', format='dipxml', version=54)
        seed = ET.fromstring(reference.read_bytes())
        drc = seed.find('Board/DRC')
        drc.set('AllLayers', 'Y')
        ET.SubElement(drc.find('LaySizes'), 'LaySize', Lay='0', MinTrace='0.1524', MinDrill='0.3048',
                      MinRing='0.1778', MaxRing='50.833333333333336', MaxPlatedHole='5.08', MaxNonPlatedHole='5.08')
        report = ConversionReport()
        source.write_bytes(serialize(parse(ET.tostring(seed), report=report), format='dip', version=62, report=report))
        original = read(source, report=report)
        rule = 'pcb-drc-size-limit-print'

        def compare(format, data, **options):
            reference.write_bytes(data)
            _, result = self.reference_result(source, reference, formats=[format], include_differences=True, **options)
            return result

        asc_data = serialize(original, format='asc', version=53, report=report)
        original_row = b'(DRC_LaySize 0.4572 0.9144 0.5334 152.5 15.24 15.24)'
        self.assertIn(original_row, asc_data)
        asc_options = {'reference_applications': {reference: '4.3.0.5'}}
        rounded = b'(DRC_LaySize 0.457 0.914 0.533 152.5 15.24 15.24)'
        result = compare('asc', asc_data.replace(original_row, rounded), **asc_options)
        self.assertEqual(result['model']['accepted'][rule], 3)
        self.assertEqual(result['serialized']['accepted'][rule], 3)

        changed = rounded.replace(b'0.457 0.914 0.533 ', b'0.458 0 -1 ')
        result = compare('asc', asc_data.replace(original_row, changed), **asc_options)
        self.assertNotIn(rule, result['model']['accepted'])
        self.assertNotIn(rule, result['serialized']['accepted'])
        self.assertEqual(result['status'], 'review')

        for version in (54, 62):
            tree = ET.fromstring(serialize(original, format='dipxml', version=version, report=report))
            limits = tree.find('Board/DRC/LaySizes/LaySize')
            limits.set('MinRing', '0.1778')
            limits.set('MaxRing', '50.8333')
            result = compare('dipxml', ET.tostring(tree))
            self.assertEqual(result['model']['accepted'].get(rule, 0), 2 if version == 54 else 0)
            self.assertEqual(result['serialized']['accepted'].get(rule, 0), 2 if version == 54 else 0)

            if version == 54:
                tree.find('Board/DRC').set('CheckSize', 'Y')
                result = compare('dipxml', ET.tostring(tree))
                self.assertNotIn(rule, result['model']['accepted'])
                self.assertNotIn(rule, result['serialized']['accepted'])
                tree.find('Board/DRC').set('CheckSize', 'N')

            limits.set('MinRing', '0')
            limits.set('MaxRing', '50.8334')
            result = compare('dipxml', ET.tostring(tree))
            self.assertNotIn(rule, result['model']['accepted'])
            self.assertNotIn(rule, result['serialized']['accepted'])
            self.assertEqual(result['status'], 'review')

    def test_pcb_legacy_xml_profile_name_omission_keeps_its_warning(self):
        source, reference = self.pair(family='pcb', format='dipxml', version=54)
        report = ConversionReport()
        original = read(source, report=report)
        original.one('/Board/DRC')['Name'] = 'Manufacturing rules'
        source.write_bytes(serialize(original, format='dip', version=54, report=report))

        report = ConversionReport()
        result, _ = check_file(source, formats=['dipxml'], references=[reference], version=54, report=report)
        lane, = result['results']
        rule = 'drc-profile-name'
        current = lane['cycles'][0]['initial']
        self.assertEqual(current['accepted'].get(rule), 1)
        self.assertTrue(any(note.rule == rule and note.severity == 'warning' for note in report.notices))
        self.assertEqual(read(source, report=ConversionReport()).one('/Board/DRC')['Name'], 'Manufacturing rules')

    def test_legacy_schematic_xml_default_membership_follows_a_shared_footprint(self):
        native = self.root / 'device.dch'
        reference = self.root / 'device.dchxml'
        rule = 'dchxml-legacy-default-membership'
        document = new_schematic()
        part = add_schematic_part(document, 'Connector', 'J1')
        part.child('Pins').add('Pin', schematic.new_pin()).update({'Number': 1, 'StringNumber': '1'})
        tree = ET.fromstring(serialize(document, format='dchxml', version=52))
        library = tree.find('./Library/Library')
        styles = library.find('PadStyles')
        default = ET.SubElement(styles, 'PadStyle', Name='Default', Type='Surface')
        ET.SubElement(default, 'MainStack', Shape='Rectangle', Width='1', Height='1')
        retained = ET.SubElement(styles, 'PadStyle', Name='With vertices', Type='Surface')
        stack = ET.SubElement(retained, 'MainStack', Shape='Rectangle', Width='1', Height='1')
        points = ET.SubElement(stack, 'Points')
        for x, y in (('-1', '-1'), ('1', '-1'), ('0', '1')):
            ET.SubElement(points, 'Point', X=x, Y=y)
        pattern = ET.SubElement(library.find('Patterns'), 'Pattern', PatternStyle='Device footprint')
        ET.SubElement(pattern, 'Name').text = 'Package'
        ET.SubElement(pattern, 'DefPad', Style='Default')
        pad = ET.SubElement(ET.SubElement(pattern, 'Pads'), 'Pad', Id='1', Style='With vertices', DefStyle='Y', X='0', Y='0')
        ET.SubElement(pad, 'Number').text = '1'

        symbol = tree.find('./Library/Components/Component/Part')
        symbol.find('PartName').text = 'A'
        symbol.find('Pins/Pin').set('PadId', '1')
        ET.SubElement(symbol, 'Pattern', Style='Device footprint')
        second = ET.fromstring(ET.tostring(symbol))
        second.find('PartName').text = 'B'
        second.remove(second.find('Pattern'))
        tree.find('./Library/Components/Component').append(second)
        placements = tree.find('./Schematic/Components')
        placements[0].find('PartName').text = 'A'
        placement = ET.fromstring(ET.tostring(placements[0]))
        placement.set('Id', '2')
        placement.set('ComponentPart', '1')
        placement.find('PartName').text = 'B'
        placements.append(placement)

        def replay():
            native.write_bytes(serialize(parse(ET.tostring(tree)), format='dch', version=52))
            report = ConversionReport()
            saved = ET.fromstring(serialize(read(native), format='dchxml', version=46, report=report))
            pad = saved.find('./Library/Library/Patterns/Pattern/Pads/Pad')
            pad.set('Style', saved.find('./Library/Library/Patterns/Pattern/DefPad').get('Style'))
            declared = saved.findall('./Library/Components/Component/Part')
            self.assertEqual(len(declared), 2)
            self.assertIsNone(declared[1].find('Pattern'))
            reference.write_bytes(ET.tostring(saved, encoding='utf-8'))
            result, _ = check_file(native, formats=['dchxml'], references=[reference], include_differences=True)
            lane, = result['results']
            return lane['cycles'][0]['initial'], lane['references'][0]['model'], report

        initial, canonical, report = replay()
        self.assertEqual(initial['accepted'][rule], 2)
        self.assertEqual(canonical['accepted'][rule], 2)
        self.assertTrue(any(note.rule == 'pad-standard-style' for note in report.warnings))

        stack.set('Width', '1.1')
        initial, canonical, _ = replay()
        self.assertNotIn(rule, initial['accepted'])
        self.assertNotIn(rule, canonical['accepted'])
        self.assertTrue(any(row['path'].endswith('/Standard') and row['accepted_by'] is None
                            for row in canonical['differences']))

    def test_schematic_xml_reference_reports_input_from_the_retained_pad(self):
        source = self.root / 'compacted.dch'
        reference = self.root / 'reference.dchxml'
        draft = ET.fromstring(serialize(new_schematic(), format='dchxml', version=52))
        draft.find('Schematic/DesignCache').set('Count', '1')
        library = draft.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        library.find('Patterns').append(ET.fromstring('''
            <Pattern PatternStyle="Package" Type="Free"><Name>Pin header</Name><DefPad Style="Signal"/>
                <Pads><Pad Id="1" Style="Signal" X="-2" Y="0"><Number>Spare</Number></Pad>
                      <Pad Id="2" Style="Signal" X="0" Y="0"><Number>1</Number></Pad>
                      <Pad Id="3" Style="Signal" X="2" Y="0"><Number>2</Number></Pad></Pads>
            </Pattern>'''))
        draft.find('Library/Components').append(ET.fromstring('''
            <Component ComponentStyle="Header"><Part PartType="Normal"><Name>Header</Name>
                <Pins><Pin X="0" Y="0" PadId="2"><Name>Signal</Name><PadNumber>1</PadNumber></Pin></Pins>
                <Pattern Style="Package"/></Part></Component>'''))
        document = parse(ET.tostring(draft))
        table = '/Schematic/CacheLib/Slots/Slot/Definition/Pattern/Pads'
        document.one(table+'/Pad[2]').update({'Number_New': -1, 'PadWidth_New': 10.5, 'Standard': False})
        source.write_bytes(serialize(document, format='dch', version=52))
        original = read(source)
        inactive, retained = (original.one(table+f'/Pad[{ordinal}]') for ordinal in (2, 3))
        self.assertEqual(inactive['PadWidth_New'], 10.5)
        self.assertEqual(retained['StringNumber'], '1')
        canonical = ET.fromstring(serialize(original, format='dchxml', version=46, report=ConversionReport()))
        wire = canonical.find('.//Patterns/Pattern/Pads/Pad')
        self.assertEqual(wire.findtext('Number'), '1')
        stack = next(row.find('MainStack') for row in canonical.findall('.//PadStyle') if row.get('Name') == wire.get('Style'))
        stack.set('Width', '1.1')
        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, match = self.reference_result(source, reference, tolerance=0, include_differences=True)
        fact, = (row for row in match['model']['differences'] if row['path'] == inactive.path+'/PadWidth_New')
        self.assertIsNone(fact['accepted_by'])
        self.assertEqual(fact['input_match'], 'generated')
        self.assertEqual(fact['input'], retained['PadWidth_New'])
        self.assertEqual(fact['input_path'], retained.path+'/PadWidth_New')

    def test_legacy_footprint_frames_require_independent_ordered_positions(self):
        source = self.root / 'frame.dch'
        reference = self.root / 'frame.dchxml'
        rule = 'schematic-xml-legacy-footprint-display-frame'
        document = new_schematic()
        add_schematic_part(document, 'Header', 'J1')
        draft = ET.fromstring(serialize(document, format='dchxml', version=52))
        library = draft.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        library.find('Patterns').append(ET.fromstring('''
            <Pattern PatternStyle="Package" Type="Free"><Name>Pin header</Name><DefPad Style="Signal"/>
                <Pads><Pad Id="1" Style="Signal" X="-2.5" Y="0"><Number>1</Number></Pad>
                      <Pad Id="2" Style="Signal" X="3.5" Y="0"><Number>2</Number></Pad></Pads>
                <Shapes><Shape Id="1" Type="Line"><Points><Point X="-4" Y="-1"/><Point X="0" Y="1"/></Points></Shape>
                        <Shape Id="2" Type="Line"><Points><Point X="4" Y="1"/><Point X="5" Y="-1"/></Points></Shape></Shapes>
            </Pattern>'''))
        ET.SubElement(draft.find('Library/Components/Component/Part'), 'Pattern', Style='Package')
        source.write_bytes(serialize(parse(ET.tostring(draft)), format='dch', version=52))
        original = read(source)
        owner = original.one('/Schematic/Components/Part/Pattern')
        self.assertEqual(len(owner.select('Shapes/Shape/Points_New/pt')), 4)
        for unit, places in (('mm', 4), ('mil', 4), ('inch', 6)):
            with self.subTest(units=unit):
                settings = export_context('dchxml', family='schematic', units=unit)
                legacy = ET.fromstring(serialize(original, format='dchxml', version=46, context=settings))
                footprint = legacy.find('.//Patterns/Pattern')
                origin = footprint.find('Origin')
                points = [origin, *footprint.findall('Pads/Pad'), *footprint.findall('Shapes/Shape/Points/Item')]
                tick = Decimal(1).scaleb(-places)
                for point in points:
                    point.set('X', str(round(Decimal(point.get('X')) + 13*tick, places)))
                    point.set('Y', str(round(Decimal(point.get('Y')) - 17*tick, places)))

                def check():
                    ET.ElementTree(legacy).write(reference, encoding='utf-8')
                    _, result = self.reference_result(source, reference, tolerance=0, include_differences=True)
                    return {row['path']: row['accepted_by'] for row in result['model']['differences']}, result['serialized']

                fields, syntax = check()
                path = owner.one('Shapes/Shape[2]/Points_New/pt[2]').path
                self.assertEqual(fields[path+'/X'], rule)
                self.assertEqual(fields[owner.path+'/OriginY'], rule)
                self.assertGreater(syntax['accepted'][rule], 0)

                vertex = footprint.find('Shapes/Shape/Points')[1]
                shifted = vertex.get('X')
                vertex.set('X', str(Decimal(shifted)+tick))
                fields, _ = check()
                self.assertIsNone(fields[path+'/X'])
                self.assertEqual(fields[owner.path+'/OriginY'], rule)

                vertex.set('X', shifted)
                origin_x = origin.get('X')
                origin.set('X', str(Decimal(origin_x)+tick))
                fields, _ = check()
                self.assertIsNone(fields[owner.path+'/OriginX'])
                origin.set('X', origin_x)

                footprint.find('Pads/Pad/Number').text = 'Changed'
                fields, _ = check()
                self.assertIsNone(fields[path+'/X'])
                self.assertIsNone(fields[owner.path+'/OriginY'])

    def test_schematic_xml_keeps_the_complete_inactive_contour_at_its_pad(self):
        source = self.root / 'contours.dch'
        reference = self.root / 'reference.dchxml'
        rule = 'dchxml-preserved-inactive-contour'
        doc = new_schematic()
        part = add_schematic_part(doc, 'Connector', 'J1')
        for number in (1, 2):
            part.child('Pins').add('Pin', schematic.new_pin()).update({'Number': number, 'StringNumber': str(number)})

        tree = ET.fromstring(serialize(doc, format='dchxml', version=52))
        library = tree.find('./Library/Library')
        pattern = ET.SubElement(library.find('Patterns'), 'Pattern', PatternStyle='Connector footprint')
        ET.SubElement(pattern, 'Name').text = 'Connector footprint'
        ET.SubElement(pattern, 'DefPad', Style='Default')
        style = ET.SubElement(library.find('PadStyles'), 'PadStyle', Name='Default', Type='Surface')
        ET.SubElement(style, 'MainStack', Shape='Rectangle', Width='1', Height='1')
        pads = ET.SubElement(pattern, 'Pads')
        owner = tree.find('./Library/Components/Component/Part')
        ET.SubElement(owner, 'Pattern', Style='Connector footprint')
        for number, (pin, shape) in enumerate(zip(owner.findall('./Pins/Pin'), ('Rectangle', 'Polygon')), 1):
            pin.set('PadId', str(number))
            pad = ET.SubElement(pads, 'Pad', Id=str(number), Style=shape, X=str(3*number), Y='0')
            ET.SubElement(pad, 'Number').text = str(number)
            style = ET.SubElement(library.find('PadStyles'), 'PadStyle', Name=shape, Type='Surface')
            points = ET.SubElement(ET.SubElement(style, 'MainStack', Shape=shape, Width='2', Height='2'), 'Points')
            for x, y in (('-1', '-1'), ('1', '-1'), ('0', '1')):
                ET.SubElement(points, 'Point', X=x, Y=y)
        source.write_bytes(serialize(parse(ET.tostring(tree)), format='dch', version=52))
        generated = serialize(read(source), format='dchxml', version=52)
        canonical = ET.fromstring(generated)
        stacks = {stack.get('Shape'): stack for stack in canonical.findall('.//PadStyle/MainStack')
                  if stack.find('Points') is not None}
        stacks['Rectangle'].remove(stacks['Rectangle'].find('Points'))
        stacks['Polygon'].remove(stacks['Polygon'].find('Points'))
        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, match = self.reference_result(source, reference, tolerance=0, include_differences=True)
        model = match['model']
        self.assertEqual(model['accepted'][rule], 10)
        self.assertTrue(all('/Pad[2]/PadPoints_New[1]/' in row['path']
                            for row in model['differences'] if row['accepted_by'] == rule))
        self.assertTrue(any('/Pad[3]/PadPoints_New[1]/' in row['path'] and row['accepted_by'] is None
                            for row in model['differences']))
        self.assertTrue(any(row['path'].endswith('/MainStack[1]/Points[1]/Point[2]/X[1]/@0')
                            and row['accepted_by'] == rule for row in match['serialized']['differences']))

        # A partial contour or a moved pad still requires an independent review.
        original = ET.fromstring(generated)
        rectangle = next(row for row in original.findall('.//PadStyle/MainStack')
                         if row.get('Shape') == 'Rectangle' and row.find('Points') is not None)
        points = rectangle.find('Points')
        points.remove(points[2])
        ET.ElementTree(original).write(reference, encoding='utf-8')
        _, partial = self.reference_result(source, reference, tolerance=0)
        self.assertNotIn(rule, partial['model']['accepted'])
        self.assertTrue(partial['model']['needs_review'])

        canonical.find('.//Patterns/Pattern/Pads/Pad').set('X', '40')
        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, moved = self.reference_result(source, reference, tolerance=0)
        self.assertNotIn(rule, moved['model']['accepted'])
        self.assertTrue(moved['model']['needs_review'])

        precision = 'dchxml-placed-pad-position-precision'
        for unit, places in (('mil', 4), ('inch', 6)):
            with self.subTest(unit=unit):
                context = export_context('dchxml', family='schematic', units=unit)
                canonical = ET.fromstring(serialize(read(source), format='dchxml', version=52, context=context))
                rectangle = next(row for row in canonical.findall('.//PadStyle/MainStack')
                                 if row.get('Shape') == 'Rectangle' and row.find('Points') is not None)
                rectangle.remove(rectangle.find('Points'))
                pad = canonical.find('.//Patterns/Pattern/Pads/Pad')
                for axis in ('X', 'Y'):
                    pad.set(axis, str(round(Decimal(pad.get(axis)), places)))
                ET.ElementTree(canonical).write(reference, encoding='utf-8')
                _, rounded = self.reference_result(source, reference, tolerance=0, include_differences=True)
                self.assertEqual(rounded['model']['accepted'][rule], 10)
                self.assertGreater(rounded['model']['accepted'][precision], 0)
                self.assertGreater(rounded['serialized']['accepted'][precision], 0)

                origin = canonical.find('.//Patterns/Pattern/Origin')
                origin_x = origin.get('X')
                origin.set('X', str(Decimal(origin_x) + Decimal('0.01')))
                ET.ElementTree(canonical).write(reference, encoding='utf-8')
                _, different_origin = self.reference_result(source, reference, tolerance=0)
                self.assertNotIn(precision, different_origin['model']['accepted'])
                origin.set('X', origin_x)

                pad.set('X', str(Decimal(pad.get('X')) + Decimal('0.01')))
                ET.ElementTree(canonical).write(reference, encoding='utf-8')
                _, displaced = self.reference_result(source, reference, tolerance=0, include_differences=True)
                self.assertNotIn(rule, displaced['model']['accepted'])
                self.assertNotIn(precision, displaced['model']['accepted'])
                self.assertTrue(any(row['path'].endswith('/Pads[1]/Pad[2]/X') and row['accepted_by'] is None
                                    for row in displaced['model']['differences']))

                pad.set('X', str(Decimal(pad.get('X')) - Decimal('0.01')))
                pad.set('Y', '0.01')
                ET.ElementTree(canonical).write(reference, encoding='utf-8')
                _, moved_on_y = self.reference_result(source, reference, tolerance=0, include_differences=True)
                self.assertNotIn(rule, moved_on_y['model']['accepted'])
                facts = {row['path'].rsplit('/', 1)[-1]: row['accepted_by']
                         for row in moved_on_y['model']['differences'] if '/Pads[1]/Pad[2]/' in row['path']}
                self.assertEqual(facts['X'], precision)
                self.assertIsNone(facts['Y'])

        # A saved DCH coordinate of 7.35 shared units prints as 2.45 mm in
        # the editor and as 2.4499999999999997 mm through binary64 division.
        first, second = tree.findall('.//Patterns/Pattern/Pads/Pad')
        first.set('X', '2.45')
        second.set('X', '-2.45')
        source.write_bytes(serialize(parse(ET.tostring(tree)), format='dch', version=52))
        canonical = ET.fromstring(serialize(read(source), format='dchxml', version=46))
        rectangle = next(row for row in canonical.findall('.//PadStyle/MainStack')
                         if row.get('Shape') == 'Rectangle' and row.find('Points') is not None)
        rectangle.remove(rectangle.find('Points'))
        pad = canonical.find('.//Patterns/Pattern/Pads/Pad')
        self.assertEqual(pad.get('X'), '2.4499999999999997')
        coordinate_scale = 'dchxml-placed-pad-position-scale'
        for coordinate, projected in (('2.45', True), ('2.450000000000001', False)):
            with self.subTest(coordinate=coordinate):
                pad.set('X', coordinate)
                ET.ElementTree(canonical).write(reference, encoding='utf-8')
                _, checked = self.reference_result(source, reference, tolerance=0, include_differences=True)
                self.assertEqual(checked['model']['accepted'].get(rule, 0), 10 if projected else 0)
                self.assertEqual(checked['model']['accepted'].get(coordinate_scale, 0), int(projected))
                self.assertEqual(checked['serialized']['accepted'].get(coordinate_scale, 0), int(projected))

        first.set('Angle', '2.6179938779914944')  # 150 degrees, independent of schematic symbol rotation.
        source.write_bytes(serialize(parse(ET.tostring(tree)), format='dch', version=52))
        angle_precision = 'dchxml-placed-pad-angle-precision'
        for unit, places in (('mm', 4), ('mil', 4), ('inch', 6)):
            with self.subTest(angle_units=unit):
                context = export_context('dchxml', family='schematic', units=unit)
                canonical = ET.fromstring(serialize(read(source), format='dchxml', version=46, context=context))
                rectangle = next(row for row in canonical.findall('.//PadStyle/MainStack')
                                 if row.get('Shape') == 'Rectangle' and row.find('Points') is not None)
                rectangle.remove(rectangle.find('Points'))
                pad = canonical.find('.//Patterns/Pattern/Pads/Pad')
                rounded = round(Decimal(pad.get('Angle')), places)
                pad.set('Angle', str(rounded))
                ET.ElementTree(canonical).write(reference, encoding='utf-8')
                _, projected = self.reference_result(source, reference, tolerance=0, include_differences=True)
                self.assertEqual(projected['model']['accepted'][angle_precision], 1)
                self.assertEqual(projected['serialized']['accepted'][angle_precision], 1)
                self.assertEqual(projected['model']['accepted'][rule], 10)

                pad.set('Angle', str(rounded + Decimal(1).scaleb(-places)))
                ET.ElementTree(canonical).write(reference, encoding='utf-8')
                _, edited = self.reference_result(source, reference, tolerance=0)
                self.assertNotIn(angle_precision, edited['model']['accepted'])
                self.assertNotIn(rule, edited['model']['accepted'])

                pad.set('Angle', str(rounded))
                origin = canonical.find('.//Patterns/Pattern/Origin')
                origin.set('X', str(Decimal(origin.get('X')) + Decimal('0.01')))
                ET.ElementTree(canonical).write(reference, encoding='utf-8')
                _, shifted = self.reference_result(source, reference, tolerance=0)
                self.assertNotIn(angle_precision, shifted['model']['accepted'])

    def test_legacy_schematic_xml_compares_preserved_data_on_the_active_cached_pad(self):
        tree = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46))
        tree.find('Schematic/DesignCache').set('Count', '1')
        table = tree.find('Library/Components')
        component = ET.SubElement(table, 'Component', Id='0', ComponentStyle='Cached')
        part = ET.SubElement(component, 'Part', Id='0', RefDes='U', PartType='Normal')
        ET.SubElement(part, 'Name').text = 'Cached device'
        ET.SubElement(part, 'Pattern', Style='Footprint')
        library = tree.find('Library/Library')
        pattern = ET.SubElement(library.find('Patterns'), 'Pattern', PatternStyle='Footprint')
        ET.SubElement(pattern, 'Name').text = 'Footprint'
        ET.SubElement(pattern, 'DefPad', Style='Default')
        styles = library.find('PadStyles')
        default = ET.SubElement(styles, 'PadStyle', Name='Default', Type='Surface')
        ET.SubElement(default, 'MainStack', Shape='Rectangle', Width='1', Height='1')
        variant = ET.SubElement(styles, 'PadStyle', Name='Variant', Type='Surface', Hole='0.5', HoleH='0.2')
        stack = ET.SubElement(variant, 'MainStack', Shape='Rectangle', Width='2', Height='2')
        vertices = ET.SubElement(stack, 'Points')
        for x, y in (('-1', '-1'), ('1', '-1'), ('0', '1')):
            ET.SubElement(vertices, 'Point', X=x, Y=y)
        pad = ET.SubElement(ET.SubElement(pattern, 'Pads'), 'Pad', Id='1', Style='Variant', X='2.2', Y='0',
                            Angle='1.5707963267948966')
        ET.SubElement(pad, 'Number').text = '1'
        opposite = ET.SubElement(pattern.find('Pads'), 'Pad', Id='2', Style='Default', X='-2.2', Y='0',
                                 Angle='1.5707963267948966')
        ET.SubElement(opposite, 'Number').text = '2'
        source = self.root / 'cached-contour.dch'
        reference = self.root / 'reference.dchxml'
        original = parse(ET.tostring(tree))
        owner = '/Schematic/CacheLib/Slots/Slot/Definition/Pattern/Pads/Pad[2]'
        original.one(owner).update({'X': 6.6, 'PadWidth_New': 6.9})
        original.one(owner.replace('Pad[2]', 'Pad[3]')).update({
            'X': -6.6, 'PadWidth_New': 6.9, 'PadHeight_New': 6., 'Standard': False,
        })
        source.write_bytes(serialize(original, format='dch', version=52))
        canonical = ET.fromstring(serialize(read(source), format='dchxml', version=46))
        style = next(row for row in canonical.findall('.//PadStyle') if row.find('MainStack/Points') is not None)
        main_stack = style.find('MainStack')
        main_stack.remove(main_stack.find('Points'))
        main_stack.set('Width', '2.3')
        for name in ('Hole', 'HoleH', 'HoleType'):
            style.attrib.pop(name, None)
        cached_pad = canonical.find('.//Patterns/Pattern/Pads/Pad')
        cached_pad.attrib.update({'X': '2.2', 'Angle': '1.5708'})

        contour, drill = 'dchxml-preserved-inactive-contour', 'dchxml-preserved-inactive-drill'
        precision = {'X': 'dchxml-cached-pad-position-scale', 'PadAngle': 'dchxml-cached-pad-angle-precision',
                     'PadWidth_New': 'dchxml-pad-copper-size-scale'}
        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, match = self.reference_result(source, reference, tolerance=0, include_differences=True)
        self.assertEqual(match['model']['accepted'][contour], 10)
        self.assertEqual(match['model']['accepted'][drill], 2)
        self.assertTrue(all('/CacheLib[1]/Slots[1]/Slot[1]/' in row['path']
                            for row in match['model']['differences'] if row['accepted_by'] in (contour, drill)))
        path = original.one(owner).path
        facts = {row['path']: row['accepted_by'] for row in match['model']['differences']}
        for field, rule in precision.items():
            self.assertEqual(facts[path+'/'+field], rule)
            self.assertGreater(match['serialized']['accepted'][rule], 0)

        cached_pad.set('X', '40')
        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, moved = self.reference_result(source, reference, tolerance=0, include_differences=True)
        self.assertNotIn(contour, moved['model']['accepted'])
        self.assertNotIn(drill, moved['model']['accepted'])
        facts = {row['path']: row['accepted_by'] for row in moved['model']['differences']}
        self.assertIsNone(facts[path+'/X'])

        cached_pad.set('X', '2.2')
        main_stack.set('Width', '2.31')
        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, resized = self.reference_result(source, reference, tolerance=0, include_differences=True)
        facts = {row['path']: row['accepted_by'] for row in resized['model']['differences']}
        self.assertIsNone(facts[path+'/PadWidth_New'])
        self.assertEqual(facts[path+'/PadAngle'], precision['PadAngle'])

        main_stack.set('Width', '2.3')
        canonical.find('.//Patterns/Pattern/Origin').set('Y', '1')
        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, different_origin = self.reference_result(source, reference, tolerance=0)
        self.assertNotIn(contour, different_origin['model']['accepted'])
        self.assertNotIn(drill, different_origin['model']['accepted'])

    def test_legacy_schematic_xml_matches_repeated_pad_numbers_for_the_inactive_round_height(self):
        tree = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46))
        tree.find('Schematic/DesignCache').set('Count', '1')
        tree.find('Library/Components').append(ET.fromstring('''
            <Component ComponentStyle="Connector">
              <Part RefDes="J"><Name>Connector</Name><Pattern Style="Connector footprint"/></Part>
            </Component>'''))
        library = tree.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring('''
            <PadStyle Name="Round drill" Type="Through" HoleType="Round" Hole="0.3" HoleH="0.6">
              <MainStack Shape="Ellipse" Width="1" Height="1"/>
            </PadStyle>'''))
        library.find('Patterns').append(ET.fromstring('''
            <Pattern PatternStyle="Connector footprint" Type="Free">
              <Name>Connector footprint</Name><DefPad Style="Round drill"/>
              <Pads>
                <Pad Id="1" Style="Round drill" X="2" Y="0"><Number>A</Number></Pad>
                <Pad Id="2" Style="Round drill" X="-2" Y="0"><Number>A</Number></Pad>
              </Pads>
            </Pattern>'''))
        source = self.root / 'repeated-numbers.dch'
        reference = self.root / 'reference.dchxml'
        source.write_bytes(serialize(parse(ET.tostring(tree)), format='dch', version=46))
        canonical = ET.fromstring(serialize(read(source), format='dchxml', version=46))
        first, second = canonical.findall('.//Patterns/Pattern/Pads/Pad')
        self.assertEqual(first.get('Style'), second.get('Style'))
        style, = [row for row in canonical.findall('.//PadStyle') if row.get('Name') == first.get('Style')]
        del style.attrib['HoleH']
        positions = '/Schematic[1]/CacheLib[1]/Slots[1]/Slot[1]/Definition[1]/Pattern[1]/Pads[1]'
        first_height, second_height = (f'{positions}/Pad[{index}]/PadHoleH' for index in (2, 3))
        rule = 'dchxml-preserved-inactive-drill'

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, comparison = self.reference_result(source, reference, tolerance=0, include_differences=True)
            return {row['path']: row['accepted_by'] for row in comparison['model']['differences']}

        accepted = verify()
        self.assertEqual((accepted[first_height], accepted[second_height]), (rule, rule))
        original_x = first.get('X')
        first.set('X', '20')
        moved = verify()
        self.assertIsNone(moved[first_height])
        self.assertEqual(moved[second_height], rule)
        first.set('X', original_x)
        first.set('Id', '9')
        rekeyed = verify()
        self.assertIsNone(rekeyed[first_height])
        self.assertIsNone(rekeyed[second_height])
        first.set('Id', '1')
        style.set('Hole', '0.5')
        resized = verify()
        self.assertIsNone(resized[first_height])
        self.assertIsNone(resized[second_height])

    def test_legacy_schematic_xml_follows_an_outline_through_cache_and_pad_compaction(self):
        from diptracelib import input_identity

        tree = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46))
        tree.find('Schematic/DesignCache').set('Count', '2')
        library = tree.find('Library')
        library.find('Components').extend(ET.fromstring('''
            <Components>
              <Component ComponentStyle="Spare"><Part RefDes="U"><Name>Spare</Name></Part></Component>
              <Component ComponentStyle="Connector"><Part RefDes="J"><Name>Connector</Name>
                <Pattern Style="Physical"/></Part></Component>
            </Components>'''))
        library.find('Library/PadStyles').extend(ET.fromstring('''
            <PadStyles>
              <PadStyle Name="Main" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>
              <PadStyle Name="Outline" Type="Surface"><MainStack Shape="Obround" Width="2" Height="2">
                <Points><Item X="-1" Y="-1"/><Item X="1" Y="-1"/><Item X="0" Y="1"/></Points>
              </MainStack></PadStyle>
            </PadStyles>'''))
        library.find('Library/Patterns').append(ET.fromstring('''
            <Pattern PatternStyle="Physical" Type="Free"><Name>Connector footprint</Name><DefPad Style="Main"/>
              <Pads>
                <Pad Id="1" Style="Main" X="-2" Y="0"><Number>1</Number></Pad>
                <Pad Id="2" Style="Outline" X="2" Y="0"><Number>2</Number></Pad>
              </Pads>
            </Pattern>'''))
        document = parse(ET.tostring(tree))
        links = document.one('/Schematic/DesignCache_Links')
        links.child('Link', 1).move_to(links, 'Link', ordinal=0)
        pads = '/Schematic/CacheLib/Slots/Slot[2]/Definition/Pattern/Pads'
        document.one(pads+'/Pad[2]')['Number_New'] = -1
        native = serialize(document, format='dch', version=52, report=ConversionReport())
        original = parse(native)
        source_pad = original.one(pads+'/Pad[3]')
        source, reference = self.root/'cached-pads.dch', self.root/'cached-pads.dchxml'
        source.write_bytes(native)
        rule = 'dchxml-preserved-inactive-contour'

        for unit in ('mil', 'inch'):
            with self.subTest(unit=unit):
                generated = serialize(original, format='dchxml', version=46,
                                      context=export_context('dchxml', units=unit), report=ConversionReport())
                canonical = ET.fromstring(generated)
                stack = canonical.find('.//PadStyle/MainStack[@Shape="Obround"]')
                stack.remove(stack.find('Points'))
                stack.text = None

                def check():
                    reference.write_bytes(ET.tostring(canonical))
                    return self.reference_result(source, reference, tolerance=0, include_differences=True)[1]

                matched = check()
                self.assertEqual(matched['model']['accepted'][rule], 10)
                self.assertGreater(matched['serialized']['accepted'][rule], 0)
                vertex, = (row for row in matched['model']['differences'] if row['accepted_by'] == rule
                           and row['path'].endswith('/pt[2]/X'))
                self.assertIn('/Slot[1]/Definition[1]/Pattern[1]/Pads[1]/Pad[2]/', vertex['path'])
                self.assertEqual(vertex['input_path'], source_pad.one('PadPoints_New/pt[2]').path+'/X')
                self.assertEqual(vertex['input'], source_pad.one('PadPoints_New/pt[2]')['X'])
                self.assertEqual(vertex['input_match'], 'generated' if vertex['input'] == vertex['after'] else 'neither')

                pad = canonical.find('.//Patterns/Pattern/Pads/Pad')
                patterns = canonical.find('Library/Library/Patterns')
                other = deepcopy(patterns[0])
                other.set('PatternStyle', 'Unmatched')
                patterns.append(other)
                shared = check()
                self.assertEqual(shared['model']['accepted'][rule], 10)
                self.assertNotIn(rule, shared['serialized']['accepted'])
                patterns.remove(other)

                pad.set('Id', '2')
                self.assertEqual(check()['model']['accepted'][rule], 10)
                pad.set('Id', '1')
                x = pad.get('X')
                pad.set('X', str(Decimal(x)+Decimal('.01')))
                self.assertNotIn(rule, check()['model']['accepted'])
                pad.set('X', x)

                altered = ET.fromstring(generated)
                point = altered.find('.//PadStyle/MainStack[@Shape="Obround"]/Points')[0]
                point.set('X', str(Decimal(point.get('X'))+Decimal('.01')))
                data = ET.tostring(altered)
                reopened = parse(data)
                reference.write_bytes(ET.tostring(canonical))
                changed = Reference.load(reference, family='schematic').check(
                    data, actual=reopened, family='schematic', tolerance=0, source_tolerance=0,
                    report=ConversionReport(), include_differences=True, source_model=original,
                    input_delta=model_changes(original, reopened), input_identity=input_identity(native))
                self.assertNotIn(rule, changed['model']['accepted'])
                self.assertNotIn(rule, changed['serialized']['accepted'])

    def test_legacy_footprint_drawing_scaling_preserves_the_authored_vertices(self):
        source = self.root / 'drawing.dch'
        reference = self.root / 'reference.dchxml'
        model = new_schematic()
        add_schematic_part(model, 'Drawing owner', 'J1')
        tree = ET.fromstring(serialize(model, format='dchxml', version=46))
        tree.find('Schematic/DesignCache').set('Count', '1')
        library = tree.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Main" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        pattern = ET.SubElement(library.find('Patterns'), 'Pattern', PatternStyle='Physical')
        ET.SubElement(pattern, 'Name').text = 'Physical'
        ET.SubElement(pattern, 'DefPad', Style='Main')
        ET.SubElement(tree.find('Library/Components/Component/Part'), 'Pattern', Style='Physical')
        drawing = ET.SubElement(ET.SubElement(pattern, 'Shapes'), 'Shape', Id='1', Type='Rectangle', LineWidth='0.05')
        points = ET.SubElement(drawing, 'Points')
        ET.SubElement(points, 'Item', X='-1.1', Y='0.4')
        ET.SubElement(points, 'Item', X='1.1', Y='-0.4')
        mirror = deepcopy(drawing)
        mirror.set('Id', '2')
        pattern.find('Shapes').append(mirror)

        original = parse(ET.tostring(tree, encoding='utf-8'))
        patterns = ('/Schematic/Components/Part/Pattern', '/Schematic/CacheLib/Slots/Slot/Definition/Pattern')
        for owner in patterns:
            original.one(owner)['OriginY'] = -.1793
            drawing = original.one(owner+'/Shapes/Shape[2]')
            drawing['Width'] = .15
            drawing.one('Points_New/pt[1]').update({'X': -3.3, 'Y': -1.2})
            drawing.one('Points_New/pt[2]').update({'X': 16.591, 'Y': 14.341})
            mirror = original.one(owner+'/Shapes/Shape[3]')
            mirror['Width'] = .15
            mirror.one('Points_New/pt[1]').update({'X': -16.591, 'Y': -14.341})
            mirror.one('Points_New/pt[2]').update({'X': 3.3, 'Y': 1.2})
        source.write_bytes(serialize(original, format='dch', version=52))
        canonical = ET.fromstring(serialize(read(source), format='dchxml', version=46))
        origins = canonical.findall('Library/Library/Patterns/Pattern/Origin')
        for origin in origins:
            origin.set('Y', '0.0598')
        drawings = [shapes.find('Shape') for shapes in canonical.findall('Library/Library/Patterns/Pattern/Shapes')]
        self.assertTrue(drawings)
        for drawing in drawings:
            drawing.set('LineWidth', '0.05')
            a, b = drawing.findall('Points/Item')
            a.attrib.update({'X': '-1.1', 'Y': '0.4'})
            b.attrib.update({'X': '5.5303', 'Y': '-4.7803'})
        rule = 'dchxml-footprint-drawing-scale'
        rounded = 'dchxml-footprint-vertex-precision'

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(source, reference, tolerance=0, include_differences=True)
            model = {row['path']: row['accepted_by'] for row in result['model']['differences']}
            return model, result['serialized']['accepted']

        matched, serialized = verify()
        self.assertIn(rule, serialized)
        self.assertIn(rounded, serialized)
        for owner in patterns:
            path = original.one(owner+'/Shapes/Shape[2]').path
            self.assertEqual(matched[path+'/Width'], rule)
            self.assertEqual(matched[path+'/Points_New[1]/pt[1]/X'], rule)
            self.assertEqual(matched[path+'/Points_New[1]/pt[1]/Y'], rule)
            self.assertEqual(matched[path+'/Points_New[1]/pt[2]/X'], rounded)
            self.assertEqual(matched[path+'/Points_New[1]/pt[2]/Y'], rounded)

        for drawing in drawings:
            first, second = drawing.findall('Points/Item')
            first.set('X', '-1.11')
            second.set('Y', '-4.7804')
        changed, _ = verify()
        for owner in patterns:
            path = original.one(owner+'/Shapes/Shape[2]').path
            self.assertIsNone(changed[path+'/Points_New[1]/pt[1]/X'])
            self.assertEqual(changed[path+'/Points_New[1]/pt[1]/Y'], rule)
            self.assertIsNone(changed[path+'/Points_New[1]/pt[2]/Y'])

        for origin in origins:
            origin.set('Y', '0.06')
        moved_frame, _ = verify()
        for owner in patterns:
            path = original.one(owner+'/Shapes/Shape[2]').path
            self.assertIsNone(moved_frame[path+'/Points_New[1]/pt[1]/Y'])

    def test_legacy_footprint_text_print_checks_the_angle_and_authored_anchor(self):
        document = new_schematic()
        add_schematic_part(document, 'Contact', 'J1')
        draft = ET.fromstring(serialize(document, format='dchxml', version=46, report=ConversionReport()))
        draft.find('Schematic/DesignCache').set('Count', '1')
        library = draft.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Contact" Type="Free"><Name>Contact footprint</Name>
            <DefPad Style="Signal"/><Origin X="0" Y="0"/>
            <Pads><Pad Id="1" X="0" Y="0" Style="Signal"><Number>1</Number></Pad></Pads><Shapes>
              <Shape Id="1" Type="Text" Angle="1.5707963267948966">
                <Lines><Item>Pin 1</Item></Lines><Points><Item X="5.530333333333333" Y="-4.780333333333333"/></Points>
              </Shape>
            </Shapes>
          </Pattern>'''))
        ET.SubElement(draft.find('Library/Components/Component/Part'), 'Pattern', Style='Contact')
        original = parse(ET.tostring(draft))
        native = self.root / 'footprint-text.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(original, format='dch', version=52, report=ConversionReport()))
        generated = serialize(read(native), format='dchxml', version=46, report=ConversionReport())
        canonical = ET.fromstring(generated)
        drawings = canonical.findall('Library/Library/Patterns/Pattern/Shapes/Shape')
        self.assertTrue(drawings)
        for drawing in drawings:
            drawing.set('Angle', '1.5708')
            drawing.find('Points/Item').attrib.update({'X': '5.5303', 'Y': '-4.7803'})
        angle_rule = 'dchxml-footprint-text-angle-precision'
        position_rule = 'dchxml-footprint-vertex-precision'

        def verify():
            reference.write_bytes(ET.tostring(canonical))
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return {row['path']: row['accepted_by'] for row in result['model']['differences']}, result['serialized']['accepted']

        matched, serialized = verify()
        paths = [original.one(owner+'/Shapes/Shape[2]').path for owner in (
            '/Schematic/Components/Part/Pattern', '/Schematic/CacheLib/Slots/Slot/Definition/Pattern')]
        for path in paths:
            self.assertEqual(matched[path+'/TextAngle'], angle_rule)
            self.assertEqual(matched[path+'/Points_New[1]/pt[1]/X'], position_rule)
            self.assertEqual(matched[path+'/Points_New[1]/pt[1]/Y'], position_rule)
        self.assertIn(angle_rule, serialized)
        self.assertIn(position_rule, serialized)

        for drawing in drawings:
            drawing.find('Points/Item').set('X', '5.531')
        moved, _ = verify()
        for path in paths:
            self.assertIsNone(moved[path+'/Points_New[1]/pt[1]/X'])
            self.assertEqual(moved[path+'/Points_New[1]/pt[1]/Y'], position_rule)

        for drawing in drawings:
            drawing.set('Angle', '3.1416')
        turned, serialized = verify()
        for path in paths:
            self.assertIsNone(turned[path+'/TextAngle'])
            self.assertIsNone(turned[path+'/Points_New[1]/pt[1]/Y'])
        self.assertNotIn(angle_rule, serialized)

        for drawing in drawings:
            drawing.set('Angle', '1.5708')
            drawing.find('Lines/Item').text = 'Changed pin label'
        edited, _ = verify()
        for path in paths:
            self.assertIsNone(edited[path+'/TextAngle'])
            self.assertIsNone(edited[path+'/Points_New[1]/pt[1]/Y'])

    def test_legacy_placed_symbol_drawing_precision_follows_rotated_vertices(self):
        document = new_schematic()
        placement = add_schematic_part(document, 'Rotated symbol', 'J1')
        placement['ShowRefDes'] = (1, 2, 8, 0, 0, 1., 2., 0.)
        tree = ET.fromstring(serialize(document, format='dchxml', version=46))
        tree.find('Schematic/Components/Part').set('Angle', '1.5707963267948966')
        definition = tree.find('Library/Components/Component/Part')
        definition.attrib.update({'Height': '3.4925333333333333', 'Width': '2.032'})
        origin = definition.find('Origin')
        if origin is None:
            origin = ET.SubElement(definition, 'Origin')
        origin.attrib.update({'X': '0', 'Y': '-0.47623333333333334'})
        definition.find('Shapes')[:] = ET.fromstring('''
          <Shapes>
            <Shape Type="Rectangle" LineWidth="0.05"><Points>
              <Item X="-1.1" Y="0.4"/><Item X="1.1" Y="-0.4"/>
            </Points></Shape>
            <Shape Type="Line" LineWidth="0.05"><Points>
              <Item X="1.1" Y="-0.4"/><Item X="-1.1" Y="0.4"/>
            </Points></Shape>
          </Shapes>''')
        authored = parse(ET.tostring(tree))
        part = authored.one('/Schematic/Components/Part')
        rectangle, line = part.select('Shapes/Shape')
        rectangle['PenWidth'] = .15
        rectangle.one('Points_New/pt[1]').update({'X': 14.341, 'Y': -3.3})
        rectangle.one('Points_New/pt[2]').update({'X': -1.2, 'Y': 16.591})
        line.one('Points_New/pt[1]').update({'X': 1.2, 'Y': -3.3})
        line.one('Points_New/pt[2]').update({'X': -1.2, 'Y': 3.3})

        native = self.root / 'symbol.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(authored, format='dch', version=52, report=ConversionReport()))
        original = read(native)
        self.assertTrue(any(row['MarkingGenerated'] for row in original.one(part.path).select('Shapes/Shape')))
        canonical = ET.fromstring(serialize(original, format='dchxml', version=46, report=ConversionReport()))
        placed = canonical.find('Schematic/Components/Part')
        placed.set('Angle', '1.5708')
        definition = canonical.find('Library/Components/Component/Part')
        definition.set('Height', '3.4925')
        origin = definition.find('Origin')
        origin.set('Y', '-0.4762')
        rect, segment = definition.findall('Shapes/Shape')
        rect.set('LineWidth', '0.05')
        first, second = rect.findall('Points/Item')
        first.attrib.update({'X': '-5.5303', 'Y': '0.4'})
        second.attrib.update({'X': '1.1', 'Y': '-4.7803'})
        start, end = segment.findall('Points/Item')
        start.attrib.update({'X': '1.1', 'Y': '-0.4'})
        end.attrib.update({'X': '-1.1', 'Y': '0.4'})
        rule = 'dchxml-placed-symbol-drawing-precision'
        frame = 'dchxml-placed-symbol-frame-precision'

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, report = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return ({row['path']: row['accepted_by'] for row in report['model']['differences']},
                    report['serialized']['accepted'])

        matched, serialized = verify()
        self.assertEqual(matched[rectangle.path+'/PenWidth'], rule)
        for drawing in (rectangle, line):
            for point in (1, 2):
                for axis in ('X', 'Y'):
                    self.assertEqual(matched[f'{drawing.path}/Points_New[1]/pt[{point}]/{axis}'], rule)
        self.assertEqual(serialized[rule], 9)
        self.assertEqual(matched[part.path+'/Width'], frame)
        self.assertEqual(matched[part.path+'/Origin_X'], frame)
        self.assertEqual(serialized[frame], 2)

        for node, field, model_field, moved in ((definition, 'Height', 'Width', '3.4926'),
                                              (origin, 'Y', 'Origin_X', '-0.4763')):
            previous = node.get(field)
            node.set(field, moved)
            changed, syntax = verify()
            self.assertIsNone(changed[part.path+'/'+model_field])
            self.assertEqual(syntax[frame], 1)
            node.set(field, previous)

        first.set('Y', '0.41')
        resized, _ = verify()
        self.assertIsNone(resized[rectangle.path+'/Points_New[1]/pt[1]/X'])
        self.assertEqual(resized[rectangle.path+'/Points_New[1]/pt[1]/Y'], rule)
        first.set('Y', '0.4')

        segment.find('Points')[:] = [end, start]
        reordered, _ = verify()
        self.assertIsNone(reordered[line.path+'/Points_New[1]/pt[1]/X'])
        segment.find('Points')[:] = [start, end]

        placed.set('Angle', '3.1416')
        rotated, serialized = verify()
        self.assertNotIn(rule, rotated.values())
        self.assertNotIn(rule, serialized)

        for version, display, places in ((46, 'mil', 4), (46, 'inch', 6), (48, 'mil', 4), (48, 'mm', 4)):
            with self.subTest(version=version, units=display):
                context = export_context('dchxml', family='schematic', units=display)
                canonical = ET.fromstring(serialize(original, format='dchxml', version=version,
                                                    context=context, report=ConversionReport()))
                rect, segment = canonical.findall('Library/Components/Component/Part/Shapes/Shape')
                point_path = 'Points/Item' if version == 46 else 'Points/Point'
                tick = Decimal(1).scaleb(-places)
                for drawing in (rect, segment):
                    drawing.set('LineWidth', str(Decimal(drawing.attrib['LineWidth']).quantize(tick)))
                    for vertex in drawing.findall(point_path):
                        for axis in ('X', 'Y'):
                            vertex.set(axis, str(Decimal(vertex.attrib[axis]).quantize(tick)))
                matched, serialized = verify()
                stroke = rectangle.path+'/PenWidth'
                self.assertEqual(matched[stroke], rule)
                self.assertGreaterEqual(serialized[rule], 2)
                width = Decimal(rect.attrib['LineWidth'])
                rect.set('LineWidth', str(width+tick))
                self.assertIsNone(verify()[0][stroke])
                rect.set('LineWidth', str(width))

                style = canonical.find('Library/Components/Component/Part')
                style.find('Name').text = 'Catalogue label'
                style.find('Origin').set('Y', '25')
                shifted_origin, _ = verify()
                self.assertEqual(shifted_origin[stroke], rule)
                self.assertTrue(any(path.startswith(part.path+'/Origin_') and accepted is None
                                    for path, accepted in shifted_origin.items()))

                vertex = rect.find(point_path)
                vertex.set('X', str(Decimal(vertex.attrib['X'])+tick))
                self.assertIsNone(verify()[0][stroke])

        original.one(part.path)['Name'] = ''
        native.write_bytes(serialize(original, format='dch', version=52, report=ConversionReport()))
        context = export_context('dchxml', family='schematic', units='mil')
        canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, context=context,
                                            report=ConversionReport()))
        self.assertFalse(canonical.findtext('Schematic/Components/Part/Name'))
        self.assertFalse(canonical.findtext('Library/Components/Component/Part/Name'))
        rect = canonical.find('Library/Components/Component/Part/Shapes/Shape')
        width = Decimal(rect.get('LineWidth')).quantize(Decimal('.0001'))
        rect.set('LineWidth', str(width))
        stroke = rectangle.path+'/PenWidth'
        self.assertEqual(verify()[0][stroke], rule)

        placed = canonical.find('Schematic/Components/Part/RefDes')
        placed.text = 'J2'
        self.assertIsNone(verify()[0][stroke])
        placed.text = 'J1'
        rect.set('LineWidth', str(width+Decimal('.0001')))
        self.assertIsNone(verify()[0][stroke])

    def test_legacy_net_port_selector_preserves_placed_geometry_and_the_pin_target(self):
        source = self.root / 'port.dch'
        reference = self.root / 'port.dchxml'
        rule = 'schematic-xml-legacy-net-port-style-selector'
        document = new_schematic()
        port = add_schematic_part(document, 'Enable', 'N1')
        port.update({'PartType': 2, 'Origin_Y': 1.905, 'ShowOrigin': False})
        other = add_schematic_part(document, 'Return', 'J1')
        for component in (port, other):
            wire = document.one('/Schematic/Nets').add('Net', schematic.new_net(component['Name']))
            pin = component.one('Pins').add('Pin', schematic.new_pin())
            pin.update({'Name': 'Terminal', 'Number': 1, 'StringNumber': '1', 'Enabled': True, 'Length': 3.81})
            schematic.assign_net(pin, wire)

        draft = ET.fromstring(serialize(document, format='dchxml', version=46, report=ConversionReport()))
        placed = draft.find('Schematic/Components/Part')
        key = placed.get('ComponentStyle')
        symbol = draft.find(f'Library/Components/Component[@ComponentStyle="{key}"]/Part')
        symbol.find('Shapes').append(ET.fromstring(
            '<Shape Type="Line" LineWidth="0.05"><Points><Item X="-1" Y="0"/><Item X="1" Y="0"/></Points></Shape>'))
        source.write_bytes(serialize(parse(ET.tostring(draft)), format='dch', version=52, report=ConversionReport()))
        original = read(source)
        settings = export_context('dchxml', family='schematic', units='mil')
        canonical = ET.fromstring(serialize(original, format='dchxml', version=46, context=settings, report=ConversionReport()))
        placed, other = canonical.findall('Schematic/Components/Part')
        key = placed.get('ComponentStyle')
        symbol = canonical.find(f'Library/Components/Component[@ComponentStyle="{key}"]')
        symbol.set('ComponentStyle', 'EditorPort')
        placed.set('ComponentStyle', 'EditorPort')
        symbol.find('Part/Name').text = 'Editor label'
        symbol.find('Part/Origin').set('Y', '0')
        drawing = symbol.find('Part/Shapes/Shape')
        width = round(Decimal(drawing.get('LineWidth')), 4)
        drawing.set('LineWidth', str(width))

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(source, reference, tolerance=0, include_differences=True)
            selector, = (row for row in result['serialized']['differences']
                         if row['path'].endswith('/Part[1]/ComponentStyle[1]/@0') and row['before'] == 'EditorPort')
            return selector['accepted_by'], result['model']['differences']

        selector, model = verify()
        self.assertEqual(selector, rule)
        origin = original.one('/Schematic/Components/Part[1]').path+'/Origin_Y'
        self.assertTrue(any(row['path'] == origin and row['accepted_by'] is None for row in model))

        drawing.set('LineWidth', str(width+Decimal('.0001')))
        self.assertIsNone(verify()[0])
        drawing.set('LineWidth', str(width))

        placed.set('ShowOrigin', 'Y')
        self.assertIsNone(verify()[0])
        del placed.attrib['ShowOrigin']

        pin = placed.find('Pins/Pin')
        target = pin.get('NetId')
        next_target = other.find('Pins/Pin').get('NetId')
        previous_members = canonical.find(f'Schematic/Nets/Net[@Id="{target}"]/Pins')
        next_members = canonical.find(f'Schematic/Nets/Net[@Id="{next_target}"]/Pins')
        member = previous_members.find(f'Item[@Part="{placed.get("Id")}"]')
        previous_members.remove(member)
        next_members.append(member)
        pin.set('NetId', next_target)
        selector, model = verify()
        self.assertIsNone(selector)
        self.assertTrue(any(row['path'].endswith('/Pins[1]/Pin[1]/Net') and row['accepted_by'] is None for row in model))
        next_members.remove(member)
        previous_members.append(member)
        pin.set('NetId', target)

        placed.find('Name').text = 'Changed placed name'
        self.assertIsNone(verify()[0])

    def test_legacy_placed_pin_print_requires_the_original_pad_and_net(self):
        document = new_schematic()
        part = add_schematic_part(document, 'Header', 'J1')
        part.update({'Angle': 90., 'X': 3., 'Y': -.6})
        for index, (x, y) in enumerate(((9.525, 3.6671), (12., -3.)), 1):
            pin = part.one('Pins').add('Pin', schematic.new_pin())
            pin.update({'Name': f'Pin {index}', 'Number': index, 'StringNumber': str(index),
                        'X': x, 'Y': y, 'Length': 9.525, 'Orientation': 2})
        staged = ET.fromstring(serialize(document, format='dchxml', version=46, report=ConversionReport()))
        library = staged.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Physical"><Name>Header footprint</Name><DefPad Style="Signal"/>
            <Pads><Pad Id="1" X="-2" Y="0" Style="Signal"><Number>1</Number></Pad>
              <Pad Id="2" X="2" Y="0" Style="Signal"><Number>2</Number></Pad></Pads>
          </Pattern>'''))
        symbol = staged.find('Library/Components/Component/Part')
        ET.SubElement(symbol, 'Pattern', Style='Physical')
        for index, pin in enumerate(symbol.findall('Pins/Pin'), 1):
            pin.set('PadId', str(index))
        design = parse(ET.tostring(staged))
        for pin, name in zip(design.select('/Schematic/Components/Part/Pins/Pin'), ('Signal', 'Return'), strict=True):
            net = design.one('/Schematic/Nets').add('Net', schematic.new_net(name))
            schematic.assign_net(pin, net)

        native = self.root / 'pin.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(design, format='dch', version=52, report=ConversionReport()))
        canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, report=ConversionReport()))
        raw_pin = canonical.find('Library/Components/Component/Part/Pins/Pin')
        raw_pin.attrib.update({'X': '-1.2224', 'Y': '-3.175', 'Length': '3.175'})
        canonical.find('Schematic/Components/Part').set('Angle', '1.5708')
        path = design.one('/Schematic/Components/Part/Pins/Pin[1]').path
        rule = 'dchxml-placed-pin-mm-precision'

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return ({row['path']: row['accepted_by'] for row in result['model']['differences']},
                    result['serialized'])

        matched, serialized = verify()
        self.assertEqual({field: matched[path+'/'+field] for field in ('X', 'Y', 'Length')},
                         dict.fromkeys(('X', 'Y', 'Length'), rule))
        self.assertEqual(serialized['accepted'][rule], 3)

        definition = canonical.find('Library/Components/Component/Part')
        prefix = definition.attrib.pop('RefDes')
        matched, serialized = verify()
        self.assertEqual(matched[path+'/X'], rule)
        self.assertTrue(any(row['accepted_by'] is None and '/Library[1]/Components[1]/' in row['path']
                            and row['path'].endswith('/RefDes[1]/@0') for row in serialized['differences']))
        definition.set('RefDes', prefix)

        for node, field, changed in ((raw_pin, 'Y', '-3.2'), (raw_pin, 'Orientation', '180'),
                                     (canonical.find('Schematic/Components/Part'), 'Angle', '0')):
            original = node.get(field)
            node.set(field, changed)
            differences, syntax = verify()
            self.assertIsNone(differences[path+'/Length'])
            self.assertNotIn(rule, syntax['accepted'])
            node.set(field, original)

        label = raw_pin.find('PadNumber')
        raw_pin.set('PadId', '2')
        label.text = '2'
        differences, syntax = verify()
        self.assertIsNone(differences[path+'/Pad'])
        self.assertIsNone(differences[path+'/Length'])
        self.assertNotIn(rule, syntax['accepted'])
        raw_pin.set('PadId', '1')
        label.text = '1'

        for index, (claim, member) in enumerate(zip(canonical.findall('Schematic/Components/Part/Pins/Pin'),
                                                    canonical.findall('Schematic/Nets/Net/Pins/Item'), strict=True)):
            claim.set('NetId', str(1-index))
            member.set('Pin', str(1-index))
        differences, syntax = verify()
        self.assertIsNone(differences[path+'/Length'])
        self.assertNotIn(rule, syntax['accepted'])

        for units, tick in (('mil', Decimal('.0001')), ('inch', Decimal('.000001'))):
            with self.subTest(units=units):
                settings = export_context('dchxml', family='schematic', units=units)
                canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, context=settings,
                                                    report=ConversionReport()))
                raw_pin = canonical.find('Library/Components/Component/Part/Pins/Pin')
                for field in ('X', 'Y', 'Length'):
                    raw_pin.set(field, str(Decimal(raw_pin.get(field)).quantize(tick)))
                rule = 'dchxml-placed-pin-unit-precision'
                matched, syntax = verify()
                self.assertTrue(any(key.startswith(path+'/') and accepted == rule for key, accepted in matched.items()))
                self.assertGreater(syntax['accepted'][rule], 0)

                raw_pin.set('PadId', '2')
                raw_pin.find('PadNumber').text = '2'
                differences, _ = verify()
                self.assertIsNone(differences[path+'/Pad'])
                self.assertFalse(any(key.startswith(path+'/') and accepted == rule
                                     for key, accepted in differences.items()))

    def test_legacy_marking_print_checks_the_angle_and_anchor_on_the_same_placement(self):
        document = new_schematic()
        part = add_schematic_part(document, 'Contact', 'J1')
        part.update({'X': -.1793, 'Y': .3, 'Angle': 90.,
                     'ShowRefDes': (1, 2, 8, 0, 1, -.1088, .0762, 1.5707963267948966)})
        native = self.root / 'marking.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(document, format='dch', version=52, report=ConversionReport()))
        canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, report=ConversionReport()))
        placement = canonical.find('Schematic/Components/Part')
        placement.attrib.update({'X': '-0.0598', 'Y': '-0.1', 'Angle': '1.5708'})
        marking = placement.find('RefDesMarking')
        marking.attrib.update({'X': '-0.0363', 'Y': '-0.0254', 'Angle': '1.5708'})
        anchor = 'dchxml-marking-mm-precision'
        angle = 'schematic-xml-marking-angle-print'
        position = 'dchxml-placement-mm-precision'
        turn = 'schematic-xml-placement-angle-print'

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return ({row['path']: row['accepted_by'] for row in result['model']['differences']},
                    result['serialized']['accepted'])

        matched, serialized = verify()
        self.assertEqual(matched[part.path+'/ShowRefDes.X'], anchor)
        self.assertEqual(matched[part.path+'/ShowRefDes.Y'], anchor)
        self.assertEqual(matched[part.path+'/ShowRefDes.Angle'], angle)
        self.assertEqual(matched[part.path+'/X'], position)
        self.assertEqual(matched[part.path+'/Y'], position)
        self.assertEqual((serialized[anchor], serialized[angle], serialized[position], serialized[turn]), (2, 1, 2, 1))

        for row, field, altered in ((marking, 'X', '-0.04'), (marking, 'ShowPart', 'Show'),
                                    (marking, 'Angle', '3.1416'), (placement, 'X', '-0.06'),
                                    (placement, 'Angle', '1.5709')):
            with self.subTest(field=field, node=row.tag):
                original = row.get(field)
                row.set(field, altered)
                changed, syntax = verify()
                self.assertIsNone(changed[part.path+'/ShowRefDes.Y'])
                self.assertIsNone(changed[part.path+'/ShowRefDes.Angle'])
                self.assertNotIn(anchor, syntax)
                self.assertNotIn(angle, syntax)
                self.assertEqual(turn in syntax, row is marking)
                row.set(field, original)

        for units, tick in (('mil', Decimal('0.0001')), ('inch', Decimal('0.000001'))):
            with self.subTest(units=units):
                context = export_context('dchxml', family='schematic', units=units)
                canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, context=context,
                                                    report=ConversionReport()))
                placement = canonical.find('Schematic/Components/Part')
                marking = placement.find('RefDesMarking')
                for row in (placement, marking):
                    for field in ('X', 'Y'):
                        row.set(field, str(Decimal(row.get(field)).quantize(tick)))
                    row.set('Angle', '1.5708')
                anchor = 'dchxml-marking-display-precision'
                position = 'dchxml-placement-display-precision'
                matched, serialized = verify()
                self.assertEqual(matched[part.path+'/ShowRefDes.X'], anchor)
                self.assertEqual(matched[part.path+'/ShowRefDes.Angle'], angle)
                self.assertEqual(matched[part.path+'/X'], position)
                self.assertEqual(serialized[anchor], 1)

                placement.set('X', str(Decimal(placement.get('X')) - tick))
                moved, syntax = verify()
                self.assertIsNone(moved[part.path+'/X'])
                self.assertIsNone(moved[part.path+'/ShowRefDes.X'])
                self.assertNotIn(anchor, syntax)

    def test_legacy_footprint_length_print_checks_declared_sizes_spacing_and_file_offsets(self):
        document = new_schematic()
        part = add_schematic_part(document, 'Contact', 'J1')
        pattern = part.one('Pattern')
        pattern.update({'Name': 'Contact footprint', 'Width': 5.52, 'Height': 2.76,
                        'Spacing1': 2.85, 'Spacing2': .1793})
        model = pattern.one('Model3D')
        model['Model3DFile'] = 'connector.step'
        model['AutoHeight'] = 3.3
        model.one('Offset').update({'Y': .3, 'Z': -.3})
        staged = ET.fromstring(serialize(document, format='dchxml', version=46, report=ConversionReport()))
        staged.find('Schematic/DesignCache').set('Count', '1')
        library = staged.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring('''
          <PadStyle Name="Contact" Type="Surface"><MainStack Shape="Rectangle" Width="1.84" Height="0.92"/></PadStyle>'''))
        footprint = library.find('Patterns/Pattern')
        footprint.find('DefPad').set('Style', 'Contact')
        ET.SubElement(footprint, 'Pads').append(ET.fromstring(
            '<Pad Id="1" X="0" Y="0" Style="Contact"><Number>1</Number></Pad>'))
        native = self.root / 'spacing.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(parse(ET.tostring(staged)), format='dch', version=52, report=ConversionReport()))
        original = read(native)
        canonical = ET.fromstring(serialize(original, format='dchxml', version=46, report=ConversionReport()))
        definitions = canonical.findall('Library/Library/Patterns/Pattern')
        self.assertTrue(definitions)
        for footprint in definitions:
            footprint.attrib.update({'Float1': '0.95', 'Float2': '0.0598', 'Width': '1.84', 'Height': '0.92'})
            footprint.find('Model3D').set('AutoHeight', '1.1')
            footprint.find('Model3D/Offset').attrib.update({'Y': '-0.1', 'Z': '-0.1'})
            style = footprint.find('Pads/Pad').get('Style')
            canonical.find(f'Library/Library/PadStyles/PadStyle[@Name="{style}"]/MainStack').attrib.update(
                {'Width': '1.84', 'Height': '0.92'})
        rule = 'dchxml-footprint-setting-mm-precision'

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return result['model']['differences'], result['serialized']['differences']

        matched, serialized = verify()
        for path in ('/Spacing1', '/Spacing2', '/Model3D[1]/AutoHeight', '/Model3D[1]/Offset[1]/Y', '/Model3D[1]/Offset[1]/Z'):
            differences = [row for row in matched if row['path'].endswith(path)]
            self.assertTrue(any('/CacheLib[' in row['path'] for row in differences), path)
            self.assertTrue(any('/Schematic[1]/Components[' in row['path'] for row in differences), path)
            self.assertTrue(all(row['accepted_by'] == rule for row in differences), path)
        self.assertTrue(any(row['accepted_by'] == rule and row['path'].endswith('/Float2[1]/@0') for row in serialized))
        for field in ('Width', 'Height'):
            differences = [row for row in matched if row['path'].endswith('/Pattern[1]/'+field)]
            self.assertEqual(len(differences), 2, field)
            self.assertTrue(all(row['accepted_by'] == rule for row in differences), field)

        for footprint in definitions:
            footprint.find('Model3D/Offset').set('Z', '-0.11')
        moved, _ = verify()
        self.assertTrue(any(row['accepted_by'] is None and row['path'].endswith('/Model3D[1]/Offset[1]/Z')
                            for row in moved))
        self.assertTrue(any(row['accepted_by'] == rule and row['path'].endswith('/Model3D[1]/Offset[1]/Y')
                            for row in moved))
        self.assertTrue(any(row['accepted_by'] is None and row['path'].endswith('/Model3D[1]/AutoHeight')
                            for row in moved))

        for footprint in definitions:
            footprint.set('Float2', '0.061')
            footprint.set('Width', '2')
            footprint.find('Model3D/Offset').set('Z', '-0.1')
            footprint.find('Model3D/Filename/Path').text = 'different.step'
        changed, serialized = verify()
        self.assertTrue(any(row['accepted_by'] == rule and row['path'].endswith('/Spacing1') for row in changed))
        for path in ('/Pattern[1]/Width', '/Spacing2', '/Model3D[1]/AutoHeight',
                     '/Model3D[1]/Offset[1]/Y', '/Model3D[1]/Offset[1]/Z'):
            differences = [row for row in changed if row['path'].endswith(path)]
            self.assertTrue(differences, path)
            self.assertTrue(all(row['accepted_by'] is None for row in differences), path)
        self.assertTrue(any(row['accepted_by'] is None and row['path'].endswith('/Float2[1]/@0') for row in serialized))
        self.assertTrue(any(row['accepted_by'] is None and row['path'].endswith('/Width[1]/@0') for row in serialized))

        for path in ('/Schematic/Components/Part/Pattern/Model3D',
                     '/Schematic/CacheLib/Slots/Slot/Definition/Pattern/Model3D'):
            original.one(path).update({'Type': 1, 'Model3DFile': '', 'Model3DFile_Variable': ''})
        native.write_bytes(serialize(original, format='dch', version=52, report=ConversionReport()))
        canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, report=ConversionReport()))
        definitions = canonical.findall('Library/Library/Patterns/Pattern')
        for footprint in definitions:
            fixture = footprint.find('Model3D')
            self.assertEqual(fixture.get('Type'), 'IPC-7351')
            fixture.set('AutoHeight', '1.1')
            fixture.find('Offset').attrib.update({'Y': '-0.1', 'Z': '-0.1'})
        fields = ('/Model3D[1]/AutoHeight', '/Model3D[1]/Offset[1]/Y', '/Model3D[1]/Offset[1]/Z')
        matched, _ = verify()
        for field in fields:
            differences = [row for row in matched if row['path'].endswith(field)]
            self.assertEqual(len(differences), 2)
            self.assertTrue(all(row['accepted_by'] == rule for row in differences))

        for footprint in definitions:
            footprint.find('Model3D/Offset').set('Z', '-0.11')
        changed, _ = verify()
        self.assertTrue(all(row['accepted_by'] is None for row in changed if row['path'].endswith(fields)))

    def test_legacy_sparse_cached_pad_keys_require_the_same_physical_targets(self):
        draft = ET.fromstring(serialize(new_schematic(), format='dchxml', version=46, report=ConversionReport()))
        draft.find('Schematic/DesignCache').set('Count', '1')
        library = draft.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Wide" Type="Surface"><MainStack Shape="Rectangle" Width="2" Height="1"/></PadStyle>'))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Header" Type="Free"><Name>Pin header</Name><DefPad Style="Signal"/>
            <Origin X="0.00009999999999999999" Y="0"/><Pads>
              <Pad Id="1" Style="Signal" X="-3" Y="0"><Number>A</Number></Pad>
              <Pad Id="2" Style="Signal" X="-1" Y="0"><Number>B</Number></Pad>
              <Pad Id="3" Style="Wide" X="1.00123" Y="0"><Number>C</Number></Pad>
              <Pad Id="4" Style="Wide" X="3" Y="0"><Number>C</Number></Pad>
            </Pads>
          </Pattern>'''))
        draft.find('Library/Components').append(ET.fromstring('''
          <Component ComponentStyle="Header"><Part PartType="Normal" RefDes="J"><Name>Header</Name>
            <Pins><Pin X="1" Y="0" PadId="3"><Name>Output</Name><PadNumber>C</PadNumber></Pin></Pins>
            <Pattern Style="Header"/>
            <InternalConnections><IntCon X="1" Y="3"/></InternalConnections>
          </Part></Component>'''))
        original = parse(ET.tostring(draft))
        original.one('/Schematic/CacheLib/Slots/Slot/Definition/Pattern/Pads/Pad[3]')['Number_New'] = -1
        native = self.root / 'sparse-keys.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(original, format='dch', version=52, report=ConversionReport()))
        canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, report=ConversionReport()))
        footprint = canonical.find('Library/Library/Patterns/Pattern')
        first, selected, alternate = footprint.findall('Pads/Pad')
        self.assertEqual([(row.findtext('Number'), row.get('Id')) for row in (first, selected, alternate)],
                         [('A', '1'), ('C', '2'), ('C', '3')])
        selected.set('Id', '3')
        selected.set('X', format(float(selected.get('X')), '.4f'))
        alternate.set('Id', '4')
        wide = selected.get('Style')
        self.assertNotEqual(first.get('Style'), wide)
        canonical.find(f'Library/Library/PadStyles/PadStyle[@Name="{wide}"]').set('Name', 'PadT99')
        for pad in (selected, alternate):
            pad.set('Style', 'PadT99')
        pin = canonical.find('Library/Components/Component/Part/Pins/Pin')
        pin.set('PadId', '3')
        link = canonical.find('Library/Components/Component/Part/InternalConnections/IntCon')
        self.assertEqual(link.get('Y'), '2')
        link.set('Y', '3')
        rule = 'dchxml-positional-pad-key'
        style_rule = 'dchxml-pad-style-keys'

        def verify():
            reference.write_bytes(ET.tostring(canonical))
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            modeled = [row for row in result['model']['differences'] if row['path'].endswith('/Id')]
            return modeled, result['serialized']['differences']

        modeled, serialized = verify()
        self.assertEqual(sum(row['accepted_by'] == rule for row in modeled), 2)
        self.assertEqual(sum(row['accepted_by'] == rule for row in serialized), 4)
        link_key = '/InternalConnections[1]/IntCon[1]/Y[1]/@0'
        self.assertTrue(any(row['path'].endswith(link_key) and row['accepted_by'] == rule for row in serialized))
        styles = [row for row in serialized if row['path'].endswith('/Style[1]/@0') and row['before'] == 'PadT99']
        self.assertEqual(len(styles), 2)
        self.assertTrue(all(row['accepted_by'] == style_rule for row in styles))
        for node, field, altered in ((pin, 'PadId', '4'), (selected, 'X', '1.1')):
            with self.subTest(field=field):
                previous = node.get(field)
                node.set(field, altered)
                modeled, serialized = verify()
                self.assertTrue(any(row['accepted_by'] is None for row in modeled))
                self.assertFalse(any(row['accepted_by'] == rule for row in (*modeled, *serialized)))
                self.assertFalse(any(row['accepted_by'] == style_rule and row['before'] == 'PadT99'
                                     for row in serialized))
                node.set(field, previous)
        link.set('Y', '4')
        _, serialized = verify()
        self.assertTrue(any(row['path'].endswith(link_key) and row['accepted_by'] is None for row in serialized))

        canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, report=ConversionReport(),
                                          context=export_context('dchxml', family='schematic', units='mil')))
        _, selected, alternate = canonical.findall('Library/Library/Patterns/Pattern/Pads/Pad')
        selected.set('Id', '3')
        alternate.set('Id', '4')
        selected.set('X', format(float(selected.get('X')), '.4f'))
        part = canonical.find('Library/Components/Component/Part')
        part.find('Pins/Pin').set('PadId', '3')
        link = part.find('InternalConnections/IntCon')
        link.set('Y', '3')
        _, serialized = verify()
        self.assertTrue(any(row['path'].endswith(link_key) and row['accepted_by'] == 'dchxml-compacted-cache-pad-target'
                            for row in serialized))
        link.set('Y', '4')
        _, serialized = verify()
        self.assertTrue(any(row['path'].endswith(link_key) and row['accepted_by'] is None for row in serialized))

    def test_legacy_footprint_model_length_print_keeps_the_same_model_and_frame(self):
        document = new_schematic()
        add_schematic_part(document, 'Contact', 'J1')
        staged = ET.fromstring(serialize(document, format='dchxml', version=46, report=ConversionReport()))
        staged.find('Schematic/DesignCache').set('Count', '1')
        library = staged.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="1" Height="1"/></PadStyle>'))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Contact" Float1="1.3"><Name>Contact footprint</Name><DefPad Style="Signal"/>
            <Origin X="0" Y="0"/><Pads><Pad Id="1" X="0" Y="0" Style="Signal"><Number>1</Number></Pad></Pads>
            <Shapes><Shape Id="1" Type="Line" LineWidth="0.15"><Points>
              <Item X="-1" Y="0"/><Item X="1" Y="0"/>
            </Points></Shape></Shapes>
            <Model3D Type="IPC-7351" AutoHeight="1.0999999999999999" IPC_XOff="0.95" IPC_YOff="0.05976666666666666"/>
          </Pattern>'''))
        ET.SubElement(staged.find('Library/Components/Component/Part'), 'Pattern', Style='Contact')
        native = self.root / 'model-height.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(parse(ET.tostring(staged)), format='dch', version=52, report=ConversionReport()))
        generated = serialize(read(native), format='dchxml', version=46, report=ConversionReport())
        canonical = ET.fromstring(generated)
        models = canonical.findall('Library/Library/Patterns/Pattern/Model3D')
        self.assertTrue(models)
        for model in models:
            self.assertEqual(model.get('AutoHeight'), '1.0999999999999999')
            model.set('AutoHeight', '1.1')
        rule = 'dchxml-footprint-setting-mm-precision'

        def verify_reference():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return result

        def verify(field='AutoHeight'):
            result = verify_reference()
            return [[row for row in result[view]['differences'] if row['path'].endswith(suffix)]
                    for view, suffix in (('model', '/Model3D[1]/'+field), ('serialized', f'/Model3D[1]/{field}[1]/@0'))]

        modeled, printed = verify()
        self.assertTrue(any('/CacheLib[' in row['path'] for row in modeled))
        self.assertTrue(any('/Schematic[1]/Components[' in row['path'] for row in modeled))
        self.assertTrue(printed)
        self.assertTrue(all(row['accepted_by'] == rule for row in (*modeled, *printed)))
        for field, altered in (('AutoHeight', '1.12'), ('Type', 'Outline'), ('KeepPins', 'Y')):
            with self.subTest(field=field):
                original = models[0].get(field)
                for model in models:
                    model.set(field, altered)
                modeled, printed = verify()
                self.assertTrue(modeled and printed)
                self.assertTrue(all(row['accepted_by'] is None for row in (*modeled, *printed)))
                for model in models:
                    model.set(field, original)

        for model in models:
            model.attrib.update({'AutoHeight': '1.0999999999999999', 'IPC_XOff': '0.95', 'IPC_YOff': '0.0598'})
        for field in ('IPC_XOff', 'IPC_YOff'):
            modeled, printed = verify(field)
            self.assertTrue(any('/CacheLib[' in row['path'] for row in modeled))
            self.assertTrue(any('/Schematic[1]/Components[' in row['path'] for row in modeled))
            self.assertTrue(printed)
            self.assertTrue(all(row['accepted_by'] == rule for row in (*modeled, *printed)))

        for footprint in canonical.findall('Library/Library/Patterns/Pattern'):
            footprint.find('Origin').set('X', '0.02')
        modeled, printed = verify('IPC_YOff')
        self.assertTrue(modeled and printed)
        self.assertTrue(all(row['accepted_by'] is None for row in (*modeled, *printed)))

        display_rule = 'dchxml-footprint-setting-display-precision'
        stroke_rule = 'dchxml-footprint-stroke-precision'
        original = read(native)
        for unit, places in (('mil', 4), ('inch', 6)):
            with self.subTest(units=unit):
                settings = export_context('dchxml', family='schematic', units=unit)
                canonical = ET.fromstring(serialize(original, format='dchxml', version=46, context=settings,
                                                    report=ConversionReport()))
                footprints = canonical.findall('Library/Library/Patterns/Pattern')
                for footprint in footprints:
                    for row, field in ((footprint, 'Float1'), (footprint.find('Model3D'), 'AutoHeight'),
                                       (footprint.find('Shapes/Shape'), 'LineWidth')):
                        row.set(field, str(round(Decimal(row.get(field)), places)))

                def check_footprint_values():
                    model = verify_reference()['model']['differences']
                    proof = {field: set() for field in ('Spacing1', 'AutoHeight', 'Width')}
                    for row in model:
                        if row['path'].endswith(('/Spacing1', '/AutoHeight', '/Shapes[1]/Shape[2]/Width')):
                            proof[row['path'].rsplit('/', 1)[-1]].add(row['accepted_by'])
                    return proof

                self.assertEqual(check_footprint_values(),
                                 {'Spacing1': {display_rule}, 'AutoHeight': {display_rule}, 'Width': {stroke_rule}})
                changes = [(footprint.find('Shapes/Shape'), 'LineWidth') for footprint in footprints]
                tick = Decimal(1).scaleb(-places)
                for row, field in changes:
                    row.set(field, str(Decimal(row.get(field))+tick))
                self.assertEqual(check_footprint_values()['Width'], {None})
                for row, field in changes:
                    row.set(field, str(Decimal(row.get(field))-tick))
                for footprint in footprints:
                    footprint.set('Float1', str(Decimal(footprint.get('Float1'))+tick))
                fields = check_footprint_values()
                self.assertEqual(fields['Spacing1'], {None})
                self.assertEqual(fields['Width'], {stroke_rule})

    def test_legacy_schematic_recomputed_extents_require_verified_body_geometry(self):
        document = new_schematic()
        add_schematic_part(document, 'Contact', 'J1')
        staged = ET.fromstring(serialize(document, format='dchxml', version=46, report=ConversionReport()))
        staged.find('Schematic/DesignCache').set('Count', '1')
        library = staged.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring(
            '<PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="1.84" Height="0.92"/></PadStyle>'))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Contact"><Name>Contact footprint</Name><DefPad Style="Signal"/>
            <Origin X="0" Y="0"/><Pads>
              <Pad Id="1" X="0" Y="0" Style="Signal" Angle="1.5707963267948966"><Number>1</Number></Pad>
            </Pads>
          </Pattern>'''))
        symbol = staged.find('Library/Components/Component/Part')
        ET.SubElement(symbol, 'Pattern', Style='Contact')
        native = self.root / 'extent.dch'
        reference = self.root / 'reference.dchxml'
        native.write_bytes(serialize(parse(ET.tostring(staged)), format='dch', version=52, report=ConversionReport()))
        generated = serialize(read(native), format='dchxml', version=46, report=ConversionReport())
        canonical = ET.fromstring(generated)
        patterns = canonical.findall('Library/Library/Patterns/Pattern')
        for footprint in patterns:
            footprint.attrib.update({'Width': '0.92', 'Height': '1.84'})
            footprint.find('Pads/Pad').set('Angle', '1.5708')
        rule = 'dchxml-measured-footprint-extent'

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, result = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return result['model']['differences'], result['serialized']['differences']

        matched, serialized = verify()
        extents = [row for row in matched if row['path'].endswith(('/Pattern[1]/Width', '/Pattern[1]/Height'))]
        self.assertEqual(len(extents), 4, extents)
        self.assertTrue(all(row['accepted_by'] == rule for row in extents), extents)
        self.assertTrue(any(row['accepted_by'] == rule and row['path'].endswith('/Height[1]/@0') for row in serialized))

        for footprint in patterns:
            footprint.find('Pads/Pad').set('X', '0.01')
        changed, _ = verify()
        self.assertTrue(any(row['accepted_by'] is None and row['path'].endswith('/Pattern[1]/Width') for row in changed))
        self.assertNotIn(rule, {row['accepted_by'] for row in changed})

        for footprint in patterns:
            footprint.find('Pads/Pad').set('X', '0')
            footprint.set('Width', '1.2')
        changed, serialized = verify()
        self.assertTrue(any(row['accepted_by'] is None and row['path'].endswith('/Width[1]/@0') for row in serialized))
        self.assertNotIn(rule, {row['accepted_by'] for row in changed if row['path'].endswith('/Pattern[1]/Width')})

        for units, tick in (('mil', Decimal('0.0001')), ('inch', Decimal('0.000001'))):
            with self.subTest(units=units):
                context = export_context('dchxml', family='schematic', units=units)
                canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, context=context,
                                                    report=ConversionReport()))
                patterns = canonical.findall('Library/Library/Patterns/Pattern')
                for footprint in patterns:
                    for field in ('Width', 'Height'):
                        footprint.set(field, str(Decimal(footprint.get(field)).quantize(tick)))
                    pad = footprint.find('Pads/Pad')
                    pad.set('Angle', str(Decimal(pad.get('Angle')).quantize(tick)))
                _, bytes_compared = verify()
                height, = (row for row in bytes_compared if row['path'].endswith('/Pattern[1]/Height[1]/@0'))
                self.assertEqual(height['accepted_by'], rule)

                for footprint in patterns:
                    footprint.find('Pads/Pad').set('X', '0.1')
                changed, syntax = verify()
                self.assertNotIn(rule, {row['accepted_by'] for row in changed})
                self.assertNotIn(rule, {row['accepted_by'] for row in syntax})

    def test_legacy_schematic_terminal_units_preserve_the_ordered_pad_geometry(self):
        document = new_schematic()
        part = add_schematic_part(document, 'Contact', 'J1')
        part.child('Pins').add('Pin', schematic.new_pin()).update({'Number': 1, 'StringNumber': '1'})
        tree = ET.fromstring(serialize(document, format='dchxml', version=46))
        library = tree.find('Library/Library')
        library.find('PadStyles').append(ET.fromstring('''
          <PadStyle Name="Signal" Type="Surface"><MainStack Shape="Rectangle" Width="4" Height="4"/>
            <Terminals>
              <Terminal Shape="Rectangle" X="0.1" Y="0.068" Width="0.2" Height="0.8"/>
              <Terminal Shape="Rectangle" X="0.09" Y="-0.2" Width="0.2" Height="0.8"/>
            </Terminals>
          </PadStyle>'''))
        library.find('Patterns').append(ET.fromstring('''
          <Pattern PatternStyle="Physical"><Name>Contact footprint</Name><DefPad Style="Signal"/>
            <Pads>
              <Pad Id="1" Style="Signal" X="0" Y="0.05976666666666666"><Number>1</Number></Pad>
              <Pad Id="2" Style="Signal" X="0" Y="-0.05976666666666666"><Number>2</Number></Pad>
            </Pads>
          </Pattern>'''))
        symbol = tree.find('Library/Components/Component/Part')
        ET.SubElement(symbol, 'Pattern', Style='Physical')
        symbol.find('Pins/Pin').set('PadId', '1')

        native = self.root / 'terminals.dch'
        reference = self.root / 'reference.dchxml'
        authored = parse(ET.tostring(tree))
        footprint = authored.one('/Schematic/Components/Part/Pattern')
        footprint['OriginY'] = -.1793
        pad = footprint.one('Pads/Pad[2]')
        pad['Y'] = -.1793
        footprint.one('Pads/Pad[3]')['Y'] = .1793
        first, second = pad.children('PadTerminal')
        default, default_second = footprint.children('PadTerminal')
        for terminal in (first, default):
            terminal.update({'X': .3, 'Y': -.204, 'ShapeWidth': .6, 'ShapeHeight': 2.4})
        for terminal in (second, default_second):
            terminal.update({'X': .27, 'Y': .6, 'ShapeWidth': .6, 'ShapeHeight': 2.4})
        native.write_bytes(serialize(authored, format='dch', version=52, report=ConversionReport()))
        canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, report=ConversionReport()))
        saved_pad = canonical.find('Library/Library/Patterns/Pattern/Pads/Pad')
        key = saved_pad.get('Style')
        terminals = canonical.find(f'Library/Library/PadStyles/PadStyle[@Name="{key}"]/Terminals')
        earlier, latter = terminals
        earlier.attrib.update({'X': '0.1', 'Y': '0.068', 'Width': '0.2', 'Height': '0.8'})
        latter.attrib.update({'X': '0.09', 'Width': '0.2', 'Height': '0.8'})
        rule = 'dchxml-pad-terminal-scale'

        def verify():
            ET.ElementTree(canonical).write(reference, encoding='utf-8')
            _, match = self.reference_result(native, reference, tolerance=0, include_differences=True)
            return ({row['path']: row['accepted_by'] for row in match['model']['differences']},
                    match['serialized']['accepted'])

        unchanged, serialized = verify()
        for field in ('X', 'Y', 'ShapeWidth', 'ShapeHeight'):
            self.assertEqual(unchanged[first.path+'/'+field], rule)
            self.assertEqual(unchanged[default.path+'/'+field], rule)
        for field in ('ShapeWidth', 'ShapeHeight'):
            self.assertEqual(unchanged[second.path+'/'+field], rule)
        self.assertNotIn(second.path+'/X', unchanged)
        self.assertEqual(serialized[rule], 7)

        earlier.set('Width', '0.21')
        resized, _ = verify()
        self.assertIsNone(resized[first.path+'/ShapeWidth'])
        self.assertEqual(resized[first.path+'/ShapeHeight'], rule)
        earlier.set('Width', '0.2')

        terminals[:] = [latter, earlier]
        reordered, _ = verify()
        self.assertIsNone(reordered[first.path+'/X'])
        self.assertIsNone(reordered[second.path+'/ShapeWidth'])
        terminals[:] = [earlier, latter]

        frame = canonical.find('Library/Library/Patterns/Pattern/Origin')
        original_origin_y = frame.get('Y')
        original_pad_y = saved_pad.get('Y')
        frame.set('Y', '0.0598')
        saved_pad.set('Y', '0.0598')
        rounded, serialized = verify()
        origin_rule = 'dchxml-footprint-origin-mm-precision'
        pad_rule = 'dchxml-pad-position-mm-precision'
        self.assertEqual(rounded[footprint.path+'/OriginY'], origin_rule)
        self.assertEqual(rounded[pad.path+'/Y'], pad_rule)
        self.assertEqual(rounded[first.path+'/ShapeWidth'], rule)
        self.assertEqual((serialized[origin_rule], serialized[pad_rule]), (1, 1))

        frame.set('Y', '0.06')
        moved_frame, _ = verify()
        self.assertIsNone(moved_frame[footprint.path+'/OriginY'])
        self.assertIsNone(moved_frame[pad.path+'/Y'])
        self.assertIsNone(moved_frame[first.path+'/ShapeWidth'])
        frame.set('Y', original_origin_y)
        saved_pad.set('Y', original_pad_y)

        saved_pad.set('X', '0.01')
        moved, _ = verify()
        self.assertIsNone(moved[pad.path+'/X'])
        self.assertIsNone(moved[first.path+'/ShapeWidth'])
        self.assertEqual(moved[default.path+'/ShapeWidth'], rule)

        for units, tick in (('mil', Decimal('0.0001')), ('inch', Decimal('0.000001'))):
            with self.subTest(units=units):
                context = export_context('dchxml', family='schematic', units=units)
                canonical = ET.fromstring(serialize(read(native), format='dchxml', version=46, context=context,
                                                    report=ConversionReport()))
                key = canonical.find('Library/Library/Patterns/Pattern/Pads/Pad').get('Style')
                terminals = canonical.find(f'Library/Library/PadStyles/PadStyle[@Name="{key}"]/Terminals')
                for terminal in terminals:
                    for field in ('X', 'Y', 'Width', 'Height'):
                        terminal.set(field, str(Decimal(terminal.get(field)).quantize(tick)))
                verified, wire = verify()
                for field in ('X', 'Y', 'ShapeWidth', 'ShapeHeight'):
                    self.assertEqual(verified[first.path+'/'+field], rule)
                    self.assertEqual(verified[default.path+'/'+field], rule)
                self.assertEqual(wire[rule], 8)

                terminals[0].set('X', str(Decimal(terminals[0].get('X')) + tick))
                moved_terminal, _ = verify()
                self.assertIsNone(moved_terminal[first.path+'/ShapeWidth'])
                self.assertIsNone(moved_terminal[first.path+'/X'])
                self.assertEqual(moved_terminal[second.path+'/ShapeWidth'], rule)

    def test_schematic_xml_keeps_inactive_drills_and_compares_active_dimensions(self):
        source = self.root / 'drills.dch'
        reference = self.root / 'reference.dchxml'
        rule = 'dchxml-preserved-inactive-drill'
        doc = new_schematic()
        part = add_schematic_part(doc, 'Connector', 'J1')
        for number in (1, 2, 3):
            part.child('Pins').add('Pin', schematic.new_pin()).update({'Number': number, 'StringNumber': str(number)})

        tree = ET.fromstring(serialize(doc, format='dchxml', version=52))
        library = tree.find('./Library/Library')
        pattern = ET.SubElement(library.find('Patterns'), 'Pattern', PatternStyle='Connector footprint')
        ET.SubElement(pattern, 'Name').text = 'Connector footprint'
        ET.SubElement(pattern, 'DefPad', Style='Round')
        pads = ET.SubElement(pattern, 'Pads')
        owner = tree.find('./Library/Components/Component/Part')
        ET.SubElement(owner, 'Pattern', Style='Connector footprint')
        modes = (('Round', 'Through', 'Round'), ('Surface', 'Surface', 'Obround'), ('Obround', 'Through', 'Obround'))
        for number, (pin, (style, mode, hole)) in enumerate(zip(owner.findall('./Pins/Pin'), modes), 1):
            pin.set('PadId', str(number))
            pad = ET.SubElement(pads, 'Pad', Id=str(number), Style=style, X=str(3*number), Y='0')
            ET.SubElement(pad, 'Number').text = str(number)
            settings = ET.SubElement(library.find('PadStyles'), 'PadStyle', Name=style, Type=mode,
                                     HoleType=hole, Hole='1.3' if style == 'Round' else '1.5', HoleH='3')
            ET.SubElement(settings, 'MainStack', Shape='Ellipse', Width='4', Height='4')

        native = parse(ET.tostring(tree))
        native_pattern = native.one('/Schematic/Components/Part/Pattern')
        native_pattern.update({'PadHole': 3.9, 'PadWidth': 6.9, 'PadHeight': 6.9})
        native_pattern.one('Pads/Pad[2]').update({'PadHole': 3.9, 'PadWidth_New': 6.9, 'PadHeight_New': 6.9})
        source.write_bytes(serialize(native, format='dch', version=52))
        context = export_context('dchxml', family='schematic', units='mm')
        original = read(source)
        written = serialize(original, format='dchxml', version=52, context=context)
        self.assertEqual(original.one(native_pattern.path)['PadHole'], 3.9)
        self.assertEqual(parse(written).one(native_pattern.path)['PadHole'], 1.3*3)
        canonical = ET.fromstring(written)
        footprint = canonical.find('.//Patterns/Pattern')
        styles = {style.get('Name'): style for style in canonical.findall('.//PadStyles/PadStyle')}
        round_style = styles[footprint.find('DefPad').get('Style')]
        surface, obround = (styles[pad.get('Style')] for pad in footprint.findall('Pads/Pad')[1:])
        del round_style.attrib['HoleH']
        for attr in ('HoleType', 'Hole', 'HoleH'):
            del surface.attrib[attr]
        del obround.attrib['HoleH']

        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, match = self.reference_result(source, reference, tolerance=0, include_differences=True)
        accepted = {row['path'] for row in match['model']['differences'] if row['accepted_by'] == rule}
        owner = '/Schematic[1]/Components[1]/Part[1]/Pattern[1]'
        self.assertEqual(accepted, {
            owner+'/PadHoleH', owner+'/Pads[1]/Pad[2]/PadHoleH', owner+'/Pads[1]/Pad[3]/PadHoleType',
            owner+'/Pads[1]/Pad[3]/PadHole', owner+'/Pads[1]/Pad[3]/PadHoleH',
        })
        self.assertTrue(any(row['path'].endswith('/Pad[4]/PadHoleH') and row['accepted_by'] is None
                            for row in match['model']['differences']))
        self.assertGreater(match['serialized']['accepted'][rule], 0)

        style_table = canonical.find('.//PadStyles')
        old_name = round_style.get('Name')
        renamed = 'PadT99'
        round_style.set('Name', renamed)
        users = [row for row in canonical.findall('.//Patterns/Pattern/DefPad') + canonical.findall('.//Patterns/Pattern/Pads/Pad')
                 if row.get('Style') == old_name]
        for row in users:
            row.set('Style', renamed)
        old_index = list(style_table).index(round_style)
        style_table.remove(round_style)
        style_table.append(round_style)
        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, moved_style = self.reference_result(source, reference, tolerance=0, include_differences=True)
        self.assertTrue(any(row['path'].endswith('/HoleH[1]/@0') and row['accepted_by'] == rule
                            for row in moved_style['serialized']['differences']))
        self.assertTrue(any(row['path'].endswith('/Name[1]/@0') and row['before'] == renamed
                            and row['accepted_by'] == 'dchxml-pad-style-keys' for row in moved_style['serialized']['differences']))
        renamed_pad = next(row for row in users if row.tag == 'Pad')
        renamed_pad.set('Style', surface.get('Name'))
        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, moved_user = self.reference_result(source, reference, tolerance=0, include_differences=True)
        self.assertTrue(any(row['path'].endswith('/Name[1]/@0') and row['before'] == renamed and row['accepted_by'] is None
                            for row in moved_user['serialized']['differences']))
        style_table.remove(round_style)
        style_table.insert(old_index, round_style)
        round_style.set('Name', old_name)
        for row in users:
            row.set('Style', old_name)

        round_pad = footprint.find('Pads/Pad')
        original_x = round_pad.get('X')
        round_pad.set('X', '40')
        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, moved = self.reference_result(source, reference, tolerance=0, include_differences=True)
        facts = {row['path']: row for row in moved['model']['differences']}
        self.assertEqual(facts[owner+'/Pads[1]/Pad[2]/PadHoleH']['accepted_by'], rule)
        self.assertIsNone(facts[owner+'/Pads[1]/Pad[2]/X']['accepted_by'])
        round_pad.set('X', original_x)

        round_style.set('Hole', '2')
        footprint.findall('Pads/Pad')[1].set('X', '40')
        ET.ElementTree(canonical).write(reference, encoding='utf-8')
        _, changed = self.reference_result(source, reference, tolerance=0, include_differences=True)
        self.assertNotIn(rule, changed['model']['accepted'])
        self.assertNotIn(rule, changed['serialized']['accepted'])
        self.assertTrue(changed['model']['needs_review'])

        legacy = ET.fromstring(serialize(original, format='dchxml', version=46, context=context))
        pattern = legacy.find('.//Patterns/Pattern')
        key = pattern.find('Pads/Pad').get('Style')
        stack = next(row.find('MainStack') for row in legacy.findall('.//PadStyle') if row.get('Name') == key)
        stack.set('Width', '2.3')
        stack.set('Height', '2.3')
        ET.ElementTree(legacy).write(reference, encoding='utf-8')
        _, scaled = self.reference_result(source, reference, tolerance=0, include_differences=True)
        width = owner+'/Pads[1]/Pad[2]/PadWidth_New'
        height = owner+'/Pads[1]/Pad[2]/PadHeight_New'
        scale_rule = 'dchxml-pad-copper-size-scale'
        scaled_fields = {row['path']: row['accepted_by'] for row in scaled['model']['differences']}
        self.assertEqual((scaled_fields[width], scaled_fields[height]), (scale_rule, scale_rule))

        stack.set('Width', '2.31')
        ET.ElementTree(legacy).write(reference, encoding='utf-8')
        _, resized = self.reference_result(source, reference, tolerance=0, include_differences=True)
        resized_fields = {row['path']: row['accepted_by'] for row in resized['model']['differences']}
        self.assertEqual((resized_fields[width], resized_fields[height]), (None, scale_rule))

        drill = owner+'/Pads[1]/Pad[2]/PadHole'
        drill_rule = 'dchxml-through-drill-display-units'
        for unit, places in (('mil', 4), ('inch', 6)):
            with self.subTest(pad_units=unit):
                settings = export_context('dchxml', family='schematic', units=unit)
                legacy = ET.fromstring(serialize(original, format='dchxml', version=46, context=settings))
                pad = legacy.find('.//Patterns/Pattern/Pads/Pad')
                style = next(row for row in legacy.findall('.//PadStyle') if row.get('Name') == pad.get('Style'))
                stack = style.find('MainStack')
                for row, fields in ((pad, ('X', 'Y')), (stack, ('Width', 'Height')), (style, ('Hole',))):
                    for field in fields:
                        row.set(field, str(round(Decimal(row.get(field)), places)))

                def check_style():
                    ET.ElementTree(legacy).write(reference, encoding='utf-8')
                    _, result = self.reference_result(source, reference, tolerance=0, include_differences=True)
                    return {row['path']: row['accepted_by'] for row in result['model']['differences']}, result['serialized']

                printed, syntax = check_style()
                self.assertEqual((printed[width], printed[height], printed[drill]), (scale_rule, scale_rule, drill_rule))
                self.assertGreater(syntax['accepted'][scale_rule], 0)
                self.assertGreater(syntax['accepted'][drill_rule], 0)

                width_token = stack.get('Width')
                stack.set('Width', str(Decimal(width_token)+Decimal(1).scaleb(-places)))
                changed, _ = check_style()
                self.assertEqual((changed[width], changed[height], changed[drill]), (None, scale_rule, drill_rule))

                stack.set('Width', width_token)
                hole_token = style.get('Hole')
                style.set('Hole', str(Decimal(hole_token)+Decimal(1).scaleb(-places)))
                changed, _ = check_style()
                self.assertEqual((changed[width], changed[height], changed[drill]), (scale_rule, scale_rule, None))

                style.set('Hole', hole_token)
                pad.set('X', str(Decimal(pad.get('X')) + Decimal('0.01')))
                moved, _ = check_style()
                self.assertEqual((moved[width], moved[height], moved[drill]), (None, None, None))

    def test_older_pcb_xml_omits_disabled_options_without_erasing_the_dip_values(self):
        source = self.root / 'options.dip'
        reference = self.root / 'options.dipxml'
        doc = pcb.new_document()
        component = doc.one('/Board/Components').add('Component', pcb.new_component('Connector', 'J1'))
        component.update({'CustomMarkingFont': False, 'MarkingFontAll': False})
        pads = component.one('Pattern/Pads')
        nets = doc.one('/Board/Nets')
        signal, ground = (nets.add('Net', pcb.new_net(name)) for name in ('Signal', 'Ground'))
        modes = dict.fromkeys(('PadVia', 'Smd', 'Trace', 'TJunc'), 0)
        amounts = dict.fromkeys(('PadViaWidth', 'PadViaLength', 'SmdWidth', 'SmdLength', 'TraceLength', 'TJuncLength'), 0.)
        for i in range(2):
            pad = pads.add('Pad', pcb.new_pad(str(i+1)))
            pad['X'] = 3.*i
            net = signal if i == 0 else ground
            net.one('Pads').add('Item', RecordInit('PcbNetMember', fields={'Pad': pad}))
            settings = {**modes, **amounts}
            if i:
                settings['TraceLength'] = 1.
            pad.add('TeardropParams', RecordInit('TeardropParameters', fields=settings))
        source.write_bytes(serialize(doc, format='dip', version=54, report=ConversionReport()))
        original = read(source, report=ConversionReport())
        marking = 'pcb-xml-reference-disabled-placement-font-options'
        teardrop = 'pcb-xml-reference-zero-pad-teardrop-settings'

        def comparison(version=54, *, changed_owner=False, changed_net=False):
            canonical = ET.fromstring(serialize(original, format='dipxml', version=version,
                                                report=ConversionReport()))
            part = canonical.find('Board/Components/Component')
            for name in ('CustomMarkingFont', 'MarkingFontAll'):
                del part.attrib[name]
            for pad in part.findall('Pads/Pad'):
                pad.remove(pad.find('TeardropParams'))
            if changed_owner:
                part.find('RefDes').text = 'J2'
            if changed_net:
                pad, reference_pad = part.findall('Pads/Pad')
                by_key = {net.get('Id'): net.find('Pads') for net in canonical.findall('Board/Nets/Net')}
                earlier = by_key[pad.get('NetId')]
                member = next(item for item in earlier if item.get('Comp') == part.get('Id')
                              and item.get('Pad') == pad.get('Id'))
                earlier.remove(member)
                by_key[reference_pad.get('NetId')].append(member)
                pad.set('NetId', reference_pad.get('NetId'))
            reference.write_bytes(ET.tostring(canonical, encoding='utf-8'))
            return self.reference_result(source, reference, cycles=2, include_differences=True, tolerance=0)[1]

        older = comparison()
        self.assertEqual(older['model']['accepted'][marking], 2)
        self.assertEqual(older['model']['accepted'][teardrop], 11)
        self.assertEqual(older['serialized']['accepted'][marking], 6)
        self.assertIn(teardrop, older['serialized']['accepted'])
        changes = {fact['path']: fact['accepted_by'] for fact in older['model']['differences']}
        self.assertIsNone(changes[pads.child('Pad', 1).path+'/TeardropParams[1]/TraceLength'])
        for rejected in (comparison(changed_owner=True), comparison(version=62)):
            self.assertNotIn(marking, rejected['model']['accepted'])
            self.assertNotIn(teardrop, rejected['model']['accepted'])
            self.assertTrue(rejected['model']['needs_review'])
        retargeted = comparison(changed_net=True)
        self.assertNotIn(teardrop, retargeted['model']['accepted'])
        self.assertTrue(any(fact['path'] == pads.child('Pad', 0).path+'/Net' and fact['accepted_by'] is None
                            for fact in retargeted['model']['differences']))

    def test_pcb_legacy_xml_accounts_for_zero_teardrops_at_the_same_net(self):
        source = self.root / 'net-settings.dip'
        reference = self.root / 'net-settings.dipxml'
        doc = pcb.new_document()
        nets = doc.one('/Board/Nets')
        components = doc.one('/Board/Components')
        settings = {**dict.fromkeys(('PadVia', 'Smd', 'Trace', 'TJunc'), 0),
                    **dict.fromkeys(('PadViaWidth', 'PadViaLength', 'SmdWidth', 'SmdLength',
                                     'TraceLength', 'TJuncLength'), 0.)}
        for i, (name, length) in enumerate((('Implicit', None), ('Zero', 0.), ('Authored', .375)), 1):
            part = components.add('Component', pcb.new_component('Connector', f'J{i}'))
            pad = part.one('Pattern/Pads').add('Pad', pcb.new_pad('1'))
            net = nets.add('Net', pcb.new_net(name))
            net.one('Pads').add('Item', RecordInit('PcbNetMember', fields={'Pad': pad}))
            if length is not None:
                net.add('TeardropParams', RecordInit('TeardropParameters', fields={**settings, 'TraceLength': length}))
        source.write_bytes(serialize(doc, format='dip', version=54, report=ConversionReport()))
        original = read(source, report=ConversionReport())
        rule = 'pcb-xml-reference-zero-net-teardrop-settings'

        def comparison(version, *, rename=False, linked=False):
            canonical = ET.fromstring(serialize(original, format='dipxml', version=version, report=ConversionReport()))
            _, neutral, authored = canonical.findall('Board/Nets/Net')
            for net in (neutral, authored):
                net.remove(net.find('TeardropParams'))
            if rename:
                neutral.find('Name').text = 'Changed'
            if linked:
                neutral.set('HiddenId', '0')
            reference.write_bytes(ET.tostring(canonical, encoding='utf-8'))
            return self.reference_result(source, reference, cycles=2, include_differences=True, tolerance=0)[1]

        for version in (54, 58):
            with self.subTest(version=version):
                checked = comparison(version)
                self.assertEqual(checked['model']['accepted'][rule], 11)
                self.assertIn(rule, checked['serialized']['accepted'])
                self.assertTrue(any(fact['path'].endswith('/TraceLength') and fact['after'] == .375
                                    and fact['accepted_by'] is None for fact in checked['model']['differences']))
        for rejected in (comparison(54, rename=True), comparison(58, linked=True), comparison(62)):
            self.assertNotIn(rule, rejected['model']['accepted'])
            self.assertNotIn(rule, rejected['serialized']['accepted'])
            self.assertTrue(rejected['model']['needs_review'])

    def test_pcb_legacy_xml_compares_mask_lengths_in_their_declared_units(self):
        source = self.root / 'mask.dip'
        reference = self.root / 'mask.dipxml'
        doc = pcb.new_document()
        part = doc.one('/Board/Components').add('Component', pcb.new_component('Connector', 'J1'))
        footprint = part.one('Pattern')
        defaults = {'PadMask_Percent': 50., 'PadMask_EdgeGap': .9,
                    'PadMask_SegmentGap': .6, 'PadMask_SegmentSide': 3.}
        footprint.update({'Name': 'Connector footprint', **defaults})
        pads = footprint.one('Pads')
        first = pads.add('Pad', pcb.new_pad('1'))
        first.update(defaults)
        second = pads.add('Pad', pcb.new_pad('2'))
        second.update({**defaults, 'X': 3., 'PadMask_EdgeGap': .95})
        segmented = pads.add('Pad', pcb.new_pad('3'))
        segmented.update({**defaults, 'X': 6., 'DisableTopPaste': 3})
        segments = segmented.add('PadMask_TopSegments', RecordInit('PasteSegments'))
        segments.add('pt', RecordInit('PasteSegment', fields={
            'X1': -.6, 'Y1': -.3, 'X2': .6, 'Y2': .3,
        }))
        source.write_bytes(serialize(doc, format='dip', version=54, report=ConversionReport()))
        original = read(source, report=ConversionReport())
        omitted = 'pcb-xml-reference-default-pad-mask'
        precision = 'pcb-xml-reference-pad-mask-length-units'

        def comparison(change, *, units='mm', version=54, changed_label=False, changed_opening=False):
            context = export_context('dipxml', family='pcb', units=units)
            canonical = ET.fromstring(serialize(original, format='dipxml', version=version, context=context,
                                                report=ConversionReport()))
            pattern_key = canonical.find('Board/Components/Component').get('PatternStyle')
            library = canonical.find('Library/Library')
            pattern = library.find(f"Patterns/Pattern[@PatternStyle='{pattern_key}']")
            template = [pattern.find('DefPad'), *pattern.findall('Pads/Pad')]
            for pad in template:
                pad_style = library.find(f"PadStyles/PadStyle[@Name='{pad.get('Style')}']")
                mask = pad_style.find('MaskPaste')
                if change is None:
                    if mask is not None:
                        pad_style.remove(mask)
                elif mask is not None:
                    mask.set('Segment_Gap', change)
                    if changed_opening and (opening := mask.find('TopSegments/Item')) is not None:
                        opening.set('X1', '-0.25')
            if changed_label:
                template[1].find('Number').text = 'Changed'
            reference.write_bytes(ET.tostring(canonical, encoding='utf-8'))
            return self.reference_result(source, reference, cycles=2, include_differences=True, tolerance=0)[1]

        for units in ('mm', 'mil'):
            with self.subTest(units=units):
                result = comparison(None, units=units)
                facts = {row['path']: row['accepted_by'] for row in result['model']['differences']}
                for owner in (footprint, first):
                    self.assertTrue(all(owner.path+'/'+field not in facts for field in defaults))
                self.assertIsNone(facts[second.path+'/PadMask_EdgeGap'])
                self.assertNotIn(omitted, result['serialized']['accepted'])
        changed = comparison(None, changed_label=True)
        self.assertTrue(any(row['path'] == first.path+'/StringNumber' and row['accepted_by'] is None
                            for row in changed['model']['differences']))
        later = comparison(None, version=58)
        self.assertNotIn(omitted, later['model']['accepted'])
        self.assertTrue(any(row['path'] == second.path+'/PadMask_EdgeGap' and row['accepted_by'] is None
                            for row in later['model']['differences']))

        exact = comparison('0.2', changed_opening=True)
        self.assertTrue(any(row['path'] == second.path+'/PadMask_SegmentGap' and row['accepted_by'] == precision
                            for row in exact['model']['differences']))
        self.assertTrue(any(row['path'] == segmented.path+'/PadMask_SegmentGap' and row['accepted_by'] == precision
                            for row in exact['model']['differences']))
        self.assertTrue(any(row['path'] == segmented.path+'/PadMask_TopSegments[1]/pt[1]/X1'
                            and row['accepted_by'] is None for row in exact['model']['differences']))
        self.assertGreater(exact['serialized']['accepted'][precision], 0)
        changed = comparison('0.201')
        self.assertNotIn(precision, changed['model']['accepted'])
        self.assertNotIn(precision, changed['serialized']['accepted'])
        self.assertTrue(any(row['path'] == second.path+'/PadMask_SegmentGap' and row['accepted_by'] is None
                            for row in changed['model']['differences']))

    def test_older_static_via_mask_keeps_explicit_offsets_and_authored_options(self):
        source = self.root / 'via-mask.dip'
        reference = self.root / 'via-mask.dipxml'
        context = export_context('dipxml', family='pcb', units='mm')
        tree = ET.fromstring(serialize(pcb.new_document(), format='dipxml', version=54,
                                       context=context, report=ConversionReport()))
        styles = tree.find('./Board/ViaStyles')
        styles.find('ViaStyle').attrib.update({'Size': '0.6', 'HoleSize': '0.3'})
        alternate = ET.SubElement(styles, 'ViaStyle', Id='1', Size='0.8', HoleSize='0.4')
        ET.SubElement(alternate, 'Name').text = 'Alternate'
        board = tree.find('./Board')
        placements = ET.SubElement(board, 'Components')
        for i in range(3):
            via = ET.SubElement(placements, 'Component', Id=str(i), Type='Via', ViaStyle='0', X=str(i), Y='0')
            ET.SubElement(via, 'RefDes').text = f'V{i+1}'
            pad = ET.SubElement(ET.SubElement(via, 'Pads'), 'Pad', Id='1', NetId='-1')
            if i == 1:
                ET.SubElement(pad, 'MaskPaste', CustomSwell='0', CustomShrink='0')
            if i == 2:
                ET.SubElement(pad, 'MaskPaste', Segment_EdgeGap='0.4')
        doc = parse(ET.tostring(tree, encoding='utf-8'), report=ConversionReport())
        parts = doc.select('/Board/Components/Component')
        for part in parts:
            part.one('Pattern')['Mounting'] = -1
        parts[0].one('Pattern/Pads/Pad').update({'Name': '1', 'StringNumber': ''})
        source.write_bytes(serialize(doc, format='dip', version=54, report=ConversionReport()))
        original = read(source, report=ConversionReport())
        rule = 'pcb-xml-reference-static-via-mask-default'
        nondefault = original.select('/Board/Components/Component')[2].one('Pattern/Pads/Pad')
        self.assertAlmostEqual(nondefault['PadMask_EdgeGap'], 1.2)

        def comparison(*, retarget=False, other_mask=False):
            canonical = ET.fromstring(serialize(original, format='dipxml', version=54,
                                                context=context, report=ConversionReport()))
            for i, via in enumerate(canonical.findall('Board/Components/Component')):
                del via.attrib['PatternStyle']
                pad = via.find('Pads/Pad')
                mask = pad.find('MaskPaste')
                if i == 0:
                    self.assertIsNone(mask)
                elif i == 1:
                    self.assertEqual(mask.attrib, {'CustomSwell': '0', 'CustomShrink': '0'})
                else:
                    self.assertAlmostEqual(float(mask.get('Segment_EdgeGap')), .4)
                    pad.remove(mask)
                if i == 0 and retarget:
                    via.set('ViaStyle', '1')
                if i == 0 and other_mask:
                    ET.SubElement(pad, 'MaskPaste', TopMask='Open')
            reference.write_bytes(ET.tostring(canonical, encoding='utf-8'))
            return self.reference_result(source, reference, cycles=2, include_differences=True, tolerance=0)[1]

        matched = comparison()
        facts = {row['path']: row['accepted_by'] for row in matched['model']['differences']}
        number = '/PadMask_EdgeGap'
        for part in parts[:2]:
            self.assertNotIn(part.one('Pattern').path+number, facts)
            self.assertNotIn(part.one('Pattern/Pads/Pad').path+number, facts)
        self.assertIsNone(facts[nondefault.path+number])
        self.assertNotIn(rule, matched['serialized']['accepted'])
        for result, path in ((comparison(retarget=True), parts[0].path+'/Via'),
                             (comparison(other_mask=True), parts[0].one('Pattern/Pads/Pad').path+'/DisableTopMask')):
            self.assertTrue(any(row['path'] == path
                                and row['accepted_by'] is None for row in result['model']['differences']))

    def test_older_pcb_xml_via_marking_defaults_require_the_same_physical_via(self):
        from diptracelib import input_identity

        source = self.root / 'via-markings.dip'
        reference = self.root / 'via-markings.dipxml'
        context = export_context('dipxml', family='pcb', units='mm')
        report = ConversionReport()
        tree = ET.fromstring(serialize(pcb.new_document(), format='dipxml', version=54, context=context, report=report))
        tree.find('Board/ViaStyles/ViaStyle').attrib.update({'Size': '0.6', 'HoleSize': '0.3'})
        placements = ET.SubElement(tree.find('Board'), 'Components')
        for index in range(2):
            via = ET.SubElement(placements, 'Component', Id=str(index), Type='Via', ViaStyle='0', X=str(3*index), Y='4')
            ET.SubElement(via, 'RefDes').text = f'V{index+1}'
            ET.SubElement(ET.SubElement(via, 'Pads'), 'Pad', Id='1', NetId='-1')
        doc = parse(ET.tostring(tree, encoding='utf-8'), report=report)
        first, second = doc.select('/Board/Components/Component')
        for via in (first, second):
            # Keep the template drill independent of the 0.3 mm physical drill.
            via.one('Pattern').update({'PadHole': .6, 'PadHoleH': .6})
        second['Name_SilkX'] = .25
        second['LibPath'] = 'library/example.eli'
        source.write_bytes(serialize(doc, format='dip', version=54, report=report))
        original = read(source, report=report)
        written = ET.fromstring(serialize(original, format='dipxml', version=54, context=context, report=report))
        first_written = written.find('Board/Components/Component')
        self.assertIsNone(first_written.find('NameMarking'))
        # Compare the explicit form too, as written by older exporters.
        self.assertIsNone(first_written.find('LibPath'))
        self.assertEqual(written.findall('Board/Components/Component')[1].findtext('LibPath/Path'),
                         'library/example.eli')
        library_path = ET.SubElement(first_written, 'LibPath')
        ET.SubElement(library_path, 'Path')
        ET.SubElement(library_path, 'Var')
        marking = ET.SubElement(first_written, 'NameMarking')
        for side in ('Silk', 'Assy'):
            ET.SubElement(marking, side, Show='Hide', Align='Common', Horz='Center', Vert='Center', X='0', Y='0', Angle='0')
        current = ET.tostring(written, encoding='utf-8')
        saved = parse(current, report=report)
        binary_identity = input_identity(source.read_bytes())
        input_delta = model_changes(original, saved)

        def compare(change=None, *, omit_markings=True):
            canonical = ET.fromstring(current)
            via, other = canonical.findall('Board/Components/Component')
            for placed in (via, other):
                del placed.attrib['PatternStyle']
                if omit_markings:
                    placed.remove(placed.find('NameMarking'))
                placed.remove(placed.find('LibPath'))
            if change is not None:
                change(canonical, via)
            reference.write_bytes(ET.tostring(canonical, encoding='utf-8'))
            return Reference.load(reference, family='pcb').check(
                current, actual=saved, family='pcb', tolerance=0, source_tolerance=0,
                report=ConversionReport(), include_differences=True, input_identity=binary_identity,
                source_model=original, input_delta=input_delta)

        rule = 'pcb-xml-reference-static-via-hidden-marking-default'
        empty_rule = 'pcb-xml-reference-static-via-empty-fields'
        result = compare()
        model = {row['path']: row['accepted_by'] for row in result['model']['differences']}
        syntax = {row['path']: row['accepted_by'] for row in result['serialized']['differences']}
        wire = '/Source[1]'+first.path
        self.assertEqual(model[first.path+'/Name_SilkX'], rule)
        self.assertEqual(syntax[wire+'/NameMarking[1]/Silk[1]/X[1]/@0'], rule)
        self.assertEqual(model[first.path+'/Pattern[1]/Shapes[1]/@record'], empty_rule)
        self.assertEqual(model[first.path+'/LibPath'], empty_rule)
        self.assertEqual(syntax[wire+'/LibPath[1]/Path[1]'], empty_rule)
        self.assertIsNone(model[second.path+'/LibPath'])
        self.assertIsNone(syntax['/Source[1]'+second.path+'/LibPath[1]/Path[1]/@0'])
        self.assertIsNone(model[second.path+'/Name_SilkX'])
        self.assertIsNone(model[first.path+'/Pattern[1]/PadHole'])
        self.assertIsNone(syntax[wire+'/PatternStyle[1]/@0'])
        paths_only = compare(omit_markings=False)
        order, = [row for row in paths_only['serialized']['differences'] if row['path'] == wire+'/@content']
        self.assertEqual(order['accepted_by'], empty_rule)

        def move(_, via):
            via.set('X', '0.1')

        def change_drill(tree, _):
            tree.find('Board/ViaStyles/ViaStyle').set('HoleSize', '0.4')

        for change in (move, change_drill):
            with self.subTest(change=change.__name__):
                result = compare(change)
                self.assertNotIn(rule, result['model']['accepted'])
                self.assertNotIn(rule, result['serialized']['accepted'])
                changed_path, = [row for row in result['model']['differences'] if row['path'] == first.path+'/LibPath']
                self.assertIsNone(changed_path['accepted_by'])

    def test_older_pcb_xml_omits_inactive_corners_with_the_saved_pad_shape(self):
        source = self.root / 'corners.dip'
        reference = self.root / 'corners.dipxml'
        doc = pcb.new_document()
        part = doc.one('/Board/Components').add('Component', pcb.new_component('Connector', 'J1'))
        footprint = part.one('Pattern')
        footprint.update({'Name': 'Corner witness', 'PadCorner': 38.2, 'PadShape': 0})
        pads = []
        for i in range(3):
            pad = footprint.one('Pads').add('Pad', pcb.new_pad(str(i+1)))
            pad.update({'X': i*6., 'PadShape_New': i, 'PadWidth_New': 2.4, 'PadHeight_New': 3.6,
                        'PadCorner': 25.})
            pads.append(pad)
        source.write_bytes(serialize(doc, format='dip', version=54, report=ConversionReport()))
        original = read(source, report=ConversionReport())
        rule = 'pcb-xml-reference-inactive-pad-corner'

        def comparison(*, version=54, supplied_corner=None, changed_label=False, changed_width=False):
            context = export_context('dipxml', family='pcb', units='mm')
            canonical = ET.fromstring(serialize(original, format='dipxml', version=version,
                                                context=context, report=ConversionReport()))
            library = canonical.find('Library/Library')
            for stack in library.findall('PadStyles/PadStyle/MainStack'):
                stack.attrib.pop('Corner', None)
            pattern = library.find('Patterns/Pattern')
            ellipse, obround, _ = pattern.findall('Pads/Pad')
            if changed_label:
                ellipse.find('Number').text = 'Changed'
            if supplied_corner is not None:
                style = library.find(f"PadStyles/PadStyle[@Name='{ellipse.get('Style')}']")
                style.find('MainStack').set('Corner', supplied_corner)
            if changed_width:
                style = library.find(f"PadStyles/PadStyle[@Name='{obround.get('Style')}']")
                style.find('MainStack').set('Width', '1.1')
            reference.write_bytes(ET.tostring(canonical, encoding='utf-8'))
            return self.reference_result(source, reference, cycles=2, include_differences=True, tolerance=0)[1]

        def findings(result):
            return {row['path']: row['accepted_by'] for row in result['model']['differences']}

        result = comparison()
        facts = findings(result)
        for record in (footprint, *pads[:2]):
            self.assertEqual(facts[record.path+'/PadCorner'], rule)
        self.assertIsNone(facts[pads[2].path+'/PadCorner'])
        self.assertGreater(result['serialized']['accepted'][rule], 0)
        for result in (comparison(supplied_corner='0'), comparison(supplied_corner='20'),
                       comparison(changed_label=True), comparison(version=58)):
            self.assertIsNone(findings(result)[pads[0].path+'/PadCorner'])
        resized = findings(comparison(changed_width=True))
        self.assertEqual(resized[pads[1].path+'/PadCorner'], rule)
        self.assertIsNone(resized[pads[1].path+'/PadWidth_New'])

    def test_pcb_dipxml_trace_defaults_keep_real_phase_and_via_changes_visible(self):
        prefix = (b'<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">'
                  b'<Board><Nets><Net Id="0"><Traces><Trace Id="0"><Points>')
        suffix = b'</Points></Trace></Traces></Net></Nets></Board></Source>'
        explicit = b'<Point Id="0" X="3" Y="6" Lay="0" ViaStyle="-1" PhaseFwd="0" PhaseBack="0"/>'
        omitted = b'<Point Id="0" X="3" Y="6" Lay="0"/>'
        options = dict(format='dipxml', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-dipxml-trace-defaults'
        for a, b in ((explicit, omitted), (omitted, explicit)):
            same = compare_serializations(prefix+a+suffix, prefix+b+suffix, **options)
            self.assertEqual(same['accepted'], {rule: 9})
            self.assertEqual(same['unexplained'], 0)

        legacy = prefix.replace(b'5.3.5.1', b'4.9.5.0')
        legacy_via = omitted.replace(b'/>', b' ViaStyle="-1"/>')
        older = compare_serializations(legacy+explicit+suffix, legacy+legacy_via+suffix, **options)
        self.assertEqual(older['accepted'], {rule: 6})
        self.assertEqual(older['unexplained'], 0)
        older_via = compare_serializations(legacy+legacy_via+suffix, legacy+omitted+suffix, **options)
        self.assertNotIn(rule, older_via['accepted'])
        self.assertEqual(older_via['unexplained'], 3)

        used = explicit.replace(b'ViaStyle="-1"', b'ViaStyle="1"').replace(b'PhaseBack="0"', b'PhaseBack="-100001"')
        changed = compare_serializations(prefix+used+suffix, prefix+omitted+suffix, **options)
        self.assertEqual(changed['accepted'], {rule: 3})
        self.assertEqual(changed['unexplained'], 6)
        moved = compare_serializations(prefix+explicit+suffix, prefix+omitted.replace(b'X="3"', b'X="4"')+suffix,
                                       **options)
        self.assertNotIn(rule, moved['accepted'])
        self.assertTrue(moved['needs_review'])

        explicit_flags = legacy_via.replace(b'/>', b' Arc="N" Jumper="0" Selected="N"/>')
        inactive = compare_serializations(legacy+explicit_flags+suffix, legacy+legacy_via+suffix, **options)
        self.assertEqual(inactive['accepted'], {rule: 9})
        self.assertEqual(inactive['unexplained'], 0)
        active = explicit_flags.replace(b'="N"', b'="Y"').replace(b'Jumper="0"', b'Jumper="1"')
        distinct = compare_serializations(legacy+active+suffix, legacy+legacy_via+suffix, **options)
        self.assertNotIn(rule, distinct['accepted'])
        self.assertEqual(distinct['unexplained'], 9)

    def test_pcb_asc_route_slots_require_unassigned_point_selectors(self):
        prefix = '(Source "DipTrace-PCBN" 53)(Board (Nets (Net (Lines (Line (Points (pt '
        suffix = ')))))))'

        def wire(span, *, via=-1, center=-1, side=-1, x=3):
            point = f'{x} 6 0 0 .4 0 0 0 "N" "N" {via} 0 {span[0]} {span[1]} "N" {center} 0 0 {side} "N" 0 0'
            return (prefix + point + suffix).encode()

        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-unused-route-selector'
        original = wire((-1, -1))
        for span in ((0, 0), (0, 1)):
            matched = compare_serializations(original, wire(span, side=0), **options)
            self.assertEqual(matched['accepted'], {rule: 3})
            self.assertEqual(matched['unexplained'], 0)
        for before, after in (
                (wire((0, 0), via=1), wire((0, 1), via=1)),
                (wire((0, 0), center=0), wire((0, 0), center=0, side=0)),
                (original, wire((0, 2))), (original, wire((0, 1), x=4))):
            changed = compare_serializations(before, after, **options)
            self.assertNotIn(rule, changed['accepted'])
            self.assertTrue(changed['needs_review'])

    def test_pcb_asc_via_ring_requires_the_same_style_and_routed_vertex(self):
        def wire(ring, *, side=0, via=0, trace_key=0, x=3, blind_layer='Inner2', net_size='3.658',
                 center=-1, paired=False, direction=0):
            through, first, last = ('Y', 0, 3) if via == 0 else ('N', 1, 2)
            point = (f'{x} 6 0 {direction} 0.4 3.658 {ring} 0 {through} N {via} 1.829 '
                     f'{first} {last} N {center} 0 0 {side} N 0 0')
            pair = '(DifferentialPairs (DifferentialPair "Signal" (PosNet 0) (NegNet 1)))' if paired else ''
            return (f'(Source "DipTrace-PCBN" 53)(Board (Layers (Name Top (Number 0)) '
                    f'(Name Inner1 (Number 1)) (Name {blind_layer} (Number 2)) (Name Bottom (Number 3))) '
                    '(ViaStyles (ViaStyle "Through" Y 3.658 1.829 0 3) (ViaStyle "Blind" N 3.658 1.829 1 2)) '
                    f'{pair}(Nets (Net "Signal_P" (Number 0) (ViaSize {net_size}) (ViaRing {ring}) (ThroughVia Y) '
                    f'(Lines (Line (OldNumber {trace_key}) (ConnectMode1 0) (ConnectMode2 0) '
                    '(Connect1 0) (ConnectL1 1) (ConnectP1 0) (Connect2 1) (ConnectL2 0) (ConnectP2 1) '
                    f'(Points (pt {point})))))))').encode()

        def changes(before, after):
            report = compare_serializations(before, after, format='asc', family='pcb', tolerance=0,
                                            include_differences=True)
            return {row['path']: row['accepted_by'] for row in report['differences']}

        rule = 'pcb-asc-via-ring-grid'
        unused = 'pcb-asc-unused-route-selector'
        net = '/Board[1]/Nets[1]/Net[1]'
        point = net+'/Lines[1]/Line[1]/Points[1]/pt[1]'
        ring, side, net_ring = point+'/@6', point+'/@18', net+'/ViaRing[1]/@0'
        for via in (0, 1):
            self.assertEqual(changes(wire('0.914', via=via), wire('0.9145', via=via, side=-1)),
                             {ring: rule, side: unused, net_ring: rule})
        self.assertEqual(changes(wire('0.914', direction=2), wire('0.9145', side=-1)),
                         {point+'/@3': 'pcb-asc-unused-incoming-direction', ring: rule, side: unused, net_ring: rule})
        original = wire('0.914')
        self.assertIsNone(changes(original, wire('0.9144'))[net_ring])
        self.assertIsNone(changes(original, wire('0.9145', net_size='4'))[net_ring])
        for before, after in (
                (original, wire('0.9145', trace_key=1)),
                (original, wire('0.9145', x=4)),
                (original, wire('0.9145', via=1)),
                (wire('0.914', via=1), wire('0.9145', via=1, blind_layer='Shield')),
                (wire('0.914', via=-1), wire('0.9145', via=-1)),
                (wire('0.914', paired=True, center=4), wire('0.9145', paired=True, center=4, side=-1))):
            self.assertIsNone(changes(before, after)[ring])

    def test_pcb_asc_direction_requires_no_incoming_planar_segment(self):
        def point(x, y, code, *, arc='N', layer=0):
            return f'(pt {x} {y} {layer} {code} 0.4 0 0 0 N {arc} -1 0 -1 -1 N -1 0 0 -1 N 0 0)'

        def wire(*points, trace=0):
            return ('(Source "DipTrace-PCBN" 53)(Board (Nets (Net "Signal" (Number 0) '
                    f'(Lines (Line (OldNumber {trace}) (ConnectMode1 0) (ConnectMode2 0) '
                    '(Connect1 0) (ConnectL1 1) (ConnectP1 0) (Connect2 1) (ConnectL2 0) (ConnectP2 1) '
                    f'(Points {" ".join(points)}))))))').encode()

        def directions(before, after):
            report = compare_serializations(before, after, format='asc', family='pcb', tolerance=0,
                                            include_differences=True)
            return {row['path'].rsplit('/', 2)[1]: row['accepted_by'] for row in report['differences']
                    if row['path'].endswith('/@3')}

        rule = 'pcb-asc-unused-incoming-direction'
        self.assertEqual(
            directions(wire(point(1, 2, 1), point(1, 2, 2, layer=1), point(3, 2, 1, layer=1)),
                       wire(point(1, 2, 0), point(1, 2, 0, layer=1), point(3, 2, 0, layer=1))),
            {'pt[1]': rule, 'pt[2]': rule, 'pt[3]': None})
        for before, after in (
                (wire(point(1, 2, 2, arc='Y')), wire(point(1, 2, 0, arc='Y'))),
                (wire(point(1, 2, 7)), wire(point(1, 2, 0))),
                (wire(point(1, 2, 2)), wire(point(1, 2, 0), trace=1)),
                (wire(point(1, 2, 0, arc='Y'), point(1, 2, 2)),
                 wire(point(1, 2, 0, arc='Y'), point(1, 2, 0))),
                (wire(point(1, 2, 0), point(1, 2, 2)), wire(point(1, 3, 0), point(1, 2, 0)))):
            self.assertEqual(list(directions(before, after).values()), [None])

    def test_pcb_asc_through_via_template_size_follows_the_same_physical_pad(self):
        def wire(width, height, *, via=0, pad_width='3.658', net=0, x=10, kind=16):
            return (f'(Source "DipTrace-PCBN" 53)(Board (Layers (Name Top (Number 0)) '
                    '(Name Bottom (Number 1))) '
                    '(ViaStyles (ViaStyle "Default" Y 3.658 1.829 0 1) '
                    '(ViaStyle "Other" Y 3.658 1.829 0 1)) '
                    f'(Components (Component "Static Via" V1 (Type {kind}) (Number 0) (ViaStyle {via}) '
                    f'(Pattern "") (X {x}) (Y 15) (Angle 0) (ConnectedLayer 0) (Group -1) '
                    f'(PadWidth {width}) (PadHeight {height}) (Pads (Pad 0 "" "" 0 0 (Number -1)) '
                    f'(Pad 1 "1" "" 0 0 (Number 1) (NetNumber {net}) (Group -1) '
                    f'(PadWidth {pad_width}) (PadHeight 3.658) (PadHole 1.829) (PadHoleH 1.829) '
                    '(PadShape 0) (SurfacePad N) (Sided N) (BlindLayer)) '
                    '(Pad 2 "" "" 0 0 (Number -1))))))').encode()

        def sizes(before, after):
            report = compare_serializations(before, after, format='asc', family='pcb', tolerance=0,
                                            include_differences=True)
            address = '/Board[1]/Components[1]/Component[1]/'
            return {row['path'].removeprefix(address): row['accepted_by'] for row in report['differences']
                    if row['path'].startswith(address+'PadWidth[') or row['path'].startswith(address+'PadHeight[')}

        rule = 'pcb-asc-static-via-template-size'
        original = wire(0, 0)
        populated = wire('3.658', '3.658')
        self.assertEqual(sizes(original, populated), {'PadWidth[1]/@0': rule, 'PadHeight[1]/@0': rule})
        self.assertEqual(sizes(populated, original), {'PadWidth[1]/@0': rule, 'PadHeight[1]/@0': rule})
        for after in (wire('3.658', '3.657'), wire('3.658', 0), wire('3.658', '3.658', via=1),
                      wire('3.658', '3.658', pad_width='3.657'), wire('3.658', '3.658', net=1),
                      wire('3.658', '3.658', x=11), wire('3.658', '3.658', kind=20)):
            self.assertTrue(all(rule is None for rule in sizes(original, after).values()))

    def test_pcb_asc_unused_pad_endpoint_point_preserves_active_selectors(self):
        def wire(first, last, *, last_mode=0, last_placement=0, last_pad=2, number=0, old_number=0):
            return (f'(Source "DipTrace-PCBN" 53)(Board (Nets (Net "Route" (Number {number})'
                    f'(Lines (Line (OldNumber {old_number})'
                    f'(ConnectMode1 0) (Connect1 0) (ConnectL1 1) (ConnectP1 {first})'
                    f'(ConnectMode2 {last_mode}) (Connect2 {last_placement})'
                    f'(ConnectP2 {last_pad}) (ConnectL2 {last}))))))').encode()

        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-unused-pad-endpoint-point'
        same = compare_serializations(wire(0, 0), wire(-1, -1), **options)
        self.assertEqual(same['accepted'], {rule: 2})
        self.assertEqual(same['unexplained'], 0)
        self.assertEqual({row['path'].rsplit('/', 2)[1] for row in same['differences']},
                         {'ConnectP1[1]', 'ConnectL2[1]'})
        for before, after in (
                (wire(-1, 0), wire(-1, -1, last_pad=3)),
                (wire(-1, 0), wire(-1, -1, last_placement=1)),
                (wire(-1, 0, last_mode=1), wire(-1, -1, last_mode=1)),
                (wire(-1, 0), wire(-1, 1)),
                (wire(-1, 0), wire(-1, -1, old_number=1)),
                (wire(-1, 0), wire(-1, -1, number=1))):
            changed = compare_serializations(before, after, **options)
            self.assertNotIn(rule, changed['accepted'])
            self.assertTrue(changed['needs_review'])

    def test_pcb_asc_redundant_placed_width_keeps_different_values_and_slots_visible(self):
        def drawing(width, named=None):
            suffix = '' if named is None else f'(Width {named})'
            return (f'(Shape 8 N 0 0 0 0 0 0 0 "" "" N 0 0 0 0 {width} 0)'
                    f'{suffix}(Points (pt 1 2) (pt 3 4))')

        def wire(*drawings, refdes='U1'):
            return (f'(Source "DipTrace-PCBN" 53)(Board (Components (Component "Part" "{refdes}" '
                    f'(Shapes {"".join(drawings)}))))').encode()

        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-redundant-placed-drawing-width'
        for before, after in ((wire(drawing(.75)), wire(drawing(.75, .75))),
                              (wire(drawing(-1, -1)), wire(drawing(-1))),
                              (wire(drawing(.75), drawing(.5, .5)),
                               wire(drawing(.75, .75), drawing(.5, .5)))):
            equivalent = compare_serializations(before, after, **options)
            self.assertEqual(equivalent['accepted'], {rule: 4})
            self.assertEqual(equivalent['unexplained'], 0)
        for before, after in (
                (wire(drawing(.75)), wire(drawing(.75, .5))),
                (wire(drawing(.75)), wire(drawing(.5, .5))),
                (wire(drawing(.75)), wire(drawing(.75, .75), refdes='U2')),
                (wire(drawing(.75)), wire(drawing(.75, .75), drawing(.5, .5)))):
            changed = compare_serializations(before, after, **options)
            self.assertNotIn(rule, changed['accepted'])
            self.assertTrue(changed['needs_review'])

    def test_pcb_asc_placed_drawing_fields_belong_to_the_preceding_header(self):
        def drawing(fields):
            return f'(Shape 7 N 0 0 0 0 0 0 0 "" "" N 0 0 0 0 1 0){fields}'

        def wire(first, second):
            return (f'(Source "DipTrace-PCBN" 53)(Board (Components (Component "Part" "U1" (Number 1)'
                    f'(Shapes {drawing(first)} {drawing(second)}))))').encode()

        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        first = '(Group 1)(Points (pt 1 2))'
        second = '(Group 2)(Points (pt 3 4))(TextLines (TextLine "one") (TextLine "two"))'
        before = wire(first, second)
        removed = compare_serializations(before, wire('(Points (pt 1 2))', second), **options)
        self.assertEqual(removed['unexplained'], 4)
        self.assertFalse(any('/Shape[2]/' in row['path'] for row in removed['differences']))

        after = wire('(Points (pt 1 2))', second.replace('(Group 2)', '(Group 3)')
                     .replace('(TextLine "one") (TextLine "two")', '(TextLine "two") (TextLine "one")'))
        differences = compare_serializations(before, after, **options)['differences']
        group, = (row for row in differences if row['path'].endswith('/Shape[2]/Group[1]/@0'))
        self.assertEqual((group['before'], group['after'], group['accepted_by']), (2, 3, None))
        self.assertTrue(group['before_path'].endswith('/Shapes[1]/Group[2]/@0'))
        self.assertTrue(group['after_path'].endswith('/Shapes[1]/Group[1]/@0'))
        self.assertEqual(sum('/Shape[2]/TextLines[1]/TextLine[' in row['path'] for row in differences), 2)

        reordered = compare_serializations(before, wire(second, first), **options)
        self.assertTrue(any('/Shape[1]/Points[1]/' in row['path'] for row in reordered['differences']))
        self.assertFalse(reordered['accepted'])

    def test_pcb_asc_inactive_placement_slots_keep_active_pads_and_holes_visible(self):
        def wire(first, last, hole, *, live_width=3, component=12):
            return (f'(Source "DipTrace-PCBN" 53)(Board (Components (Component "Part" "U1" (Number {component})'
                    f'(Pads {first} (Pad 1 "1" "" 1 2 (Number 1) (PadWidth {live_width})) {last})'
                    f'(Holes {hole} (Hole Y N 1 2 3 2 -1)))))').encode()

        start = '(Pad 0 "" "" 0 0 (Number -1) (NetNumber -1))'
        end = '(Pad 2 "" "" 0 0 (Number -1) (NetNumber -1))'
        extra_start = '(Pad 0 "Reserved" "" 2 3 (Number 0) (PadWidth 2) (NetNumber 0))'
        extra_end = '(Pad 2 "" "" 0 0 (Number 0) (PadWidth 3))'
        hole = '(Hole N N 0 0 0 0 -1)'
        extra_hole = '(Hole N Y 2 3 2 1 0)'
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        pad_rule, hole_rule = 'pcb-asc-reserved-placed-pad', 'pcb-asc-disabled-placed-hole'
        empty = wire(start, end, hole)
        equivalent = compare_serializations(empty, wire(extra_start, extra_end, extra_hole), **options)
        self.assertEqual(set(equivalent['accepted']), {pad_rule, hole_rule})
        self.assertEqual(equivalent['unexplained'], 0)
        active = wire(extra_start, extra_end, extra_hole.replace('Hole N', 'Hole Y'), live_width=4)
        changed = compare_serializations(empty, active, **options)
        self.assertNotIn(hole_rule, changed['accepted'])
        self.assertEqual(changed['accepted'][pad_rule], equivalent['accepted'][pad_rule])
        active_width, = [row for row in changed['differences'] if row['path'].endswith('/Pad[2]/PadWidth[1]/@0')]
        self.assertIsNone(active_width['accepted_by'])
        for variant in (wire(extra_start.replace('(Number 0)', '(Number 2)'), end, hole),
                        wire(extra_start, extra_end, extra_hole, component=13)):
            changed = compare_serializations(empty, variant, **options)
            self.assertNotIn(pad_rule, changed['accepted'])
            self.assertTrue(changed['needs_review'])

    def test_pcb_asc_reserved_drawings_keep_geometry_and_dimension_selectors_visible(self):
        blank = '(Shape 0 "N" 0 0 0 0 0 0 0 "" "" "Y" 0 0 0 0 0 0)'
        saved = ('(Shape 0 "N" 0 0 0 0 0 0 0 "" "Default" "N" 4 1 -2 0 -1 0)'
                 '(TextHorz -1)(LineSpacing 1.2)(TextLines)(AllLayers "N")'
                 '(Group 0)(Marking_Generated "N")')
        final = saved.replace('(TextLines)', '(TextLines (TextLine ""))') + '(Points (pt 0 0) (pt 0 0))'
        live = '(Shape 8 "N" 0 0 0 0 0 0 0 "" "" "N" 0 0 0 0 1 0)(Points (pt 1 2) (pt 3 4))'

        def wire(first, last=blank, *, active=live, placement=12, selector=1):
            return (f'(Source "DipTrace-PCBN" 53)(Board (Components (Component "Part" "U1" (Number {placement})'
                    f'(Shapes {first} {active} {last})))'
                    f'(Dimensions (Dimension (Connected1 1)(Object1 12)(SubObject1 {selector})(Point1 0))))').encode()

        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-reserved-placed-shape'
        original = wire(blank)
        equivalent = compare_serializations(original, wire(saved, final), **options)
        self.assertEqual(equivalent['unexplained'], 0)
        self.assertTrue(any('/Shape[3]/TextLines[1]/TextLine[1]/' in row['path'] for row in equivalent['differences']))
        self.assertEqual(set(equivalent['accepted']), {rule})

        changed = compare_serializations(original, wire(saved, active=live.replace('(pt 1 2)', '(pt 2 2)'),
                                                       selector=0), **options)
        pending = [row['path'] for row in changed['differences'] if row['accepted_by'] is None]
        self.assertEqual(len(pending), 2)
        self.assertTrue(any(path.endswith('/Shape[2]/Points[1]/pt[1]/@0') for path in pending))
        self.assertTrue(any(path.endswith('/SubObject1[1]/@0') for path in pending))

        for variant in (wire(blank, final.replace('(pt 0 0)', '(pt 1 0)', 1)),
                        wire(blank, final.replace('(TextLine "")', '(TextLine "Authored")')),
                        wire(saved + '(Unrecognized 1)'), wire(saved, placement=13),
                        wire(live, active=saved)):
            comparison = compare_serializations(original, variant, **options)
            self.assertNotIn(rule, comparison['accepted'])
            self.assertTrue(comparison['needs_review'])

        def expand(row):
            return (row.replace('(TextLines (TextLine ""))', '(TextLines\n (TextLine "")\n)')
                    .replace('(Points (pt 0 0) (pt 0 0))', '(Points\n (pt 0 0)\n (pt 0 0)\n)'))

        expanded = expand(final)
        canonical = compare_serializations(original, wire(expanded), **options)
        self.assertEqual(canonical['unexplained'], 0)
        self.assertEqual(set(canonical['accepted']), {rule})
        inline = compare_serializations(wire(expanded), wire(final), **options)
        self.assertEqual(inline['byte_difference_accepted_by'], 'equivalent-text-presentation')
        for variant, name in (
                (expanded.replace('(TextLines\n (TextLine "")\n)', '(TextLines (TextLine ""))'), 'TextLines'),
                (expanded.replace('(Points\n (pt 0 0)\n (pt 0 0)\n)', '(Points (pt 0 0) (pt 0 0))'), 'Points'),
                (expanded.replace('(pt 0 0)\n)', '(pt 0 0))'), 'Points')):
            result = compare_serializations(wire(expanded), wire(variant), **options)
            self.assertEqual(result['unexplained'], 1)
            event, = result['differences']
            self.assertTrue(event['path'].endswith(f'/Shape[1]/{name}[1]/@line-layout'))
            self.assertTrue(event['after_path'].endswith(f'/Shapes[1]/{name}[1]'))
            self.assertNotIn('byte_difference_accepted_by', result)

    def test_pcb_asc_preserves_selectors_on_standalone_reserved_drawing_pairs(self):
        blank = '(Shape 0 N 0 0 0 0 0 0 0 "" "" Y 0 0 0 0 0 0)'
        legacy = ('(Shape 0 N 0 0 0 0 0 0 0 "" "" N 0 0 0 0 0 0)'
                  '(TextHorz 0)(TextVert 0)(TextAlign 0)(LineSpacing 0)'
                  '(TextLines (TextLine ""))(AllLayers N)(Group 0)(Marking_Generated N)')
        dimension = '(Dimensions (Dimension (Enabled N)(Connected1 1)(Object1 12)(SubObject1 0)(Point1 0)))'

        def wire(first, last, *, kind=15, board_dimensions='', local_dimensions='', pattern='Hole'):
            return (f'(Source "DipTrace-PCBN" 53)(Board (Components (Component "Mounting hole" H1'
                    f'(Number 12)(Type {kind})(Pattern "{pattern}")(Shapes {first} {last}){local_dimensions}))'
                    f'{board_dimensions})').encode('ascii')

        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-reserved-placed-shape'
        clean = wire(blank, blank)
        expanded = wire(legacy, legacy)
        checked = compare_serializations(expanded, clean, **options)
        self.assertEqual(checked['unexplained'], 0)
        self.assertEqual(set(checked['accepted']), {rule})
        self.assertTrue(any('/Shape[2]/Group[1]/@0' in row['path'] for row in checked['differences']))

        for controls in ({'board_dimensions': dimension}, {'local_dimensions': dimension}):
            checked = compare_serializations(wire(legacy, legacy, **controls), wire(blank, blank, **controls), **options)
            self.assertNotIn(rule, checked['accepted'])
            self.assertTrue(checked['needs_review'])

        changed = wire(legacy, legacy.replace('(TextLine "")', '(TextLine "Authored")'))
        for supplied, generated in ((changed, clean), (expanded, wire(blank, blank, pattern='Other'))):
            checked = compare_serializations(supplied, generated, **options)
            self.assertNotIn(rule, checked['accepted'])
            self.assertTrue(checked['needs_review'])

    def test_pcb_asc_cached_drawing_slots_preserve_physical_owners_and_targets(self):
        boundary = '(cl_Shape 0 "N" 0 0 0 0 0 0 0 "" "" "N" 0 0 0 0 0 0)'
        blanks = '(cl_Point (cl_pt 0 0) (cl_pt 0 0))'
        deleted = ('(cl_Shape -1 "N" 0 0 0 0 0 0 0 "" "" "N" 0 0 0 0 -1 0)'
                   '(cl_Group -1)(cl_TextLines (cl_TextLine "Unused"))(cl_Point (cl_pt 3 2) (cl_pt 4 2))')
        live = '(cl_Shape 1 "N" 0 0 0 0 0 0 0 "" "" "N" 0 0 0 0 0.3 0)'
        line = live+'(cl_Point (cl_pt 10 2) (cl_pt 20 2))'
        other = live+'(cl_Point (cl_pt 30 2) (cl_pt 40 2))'

        def wire(shapes, target, *, pattern='Footprint'):
            return (f'(Source "DipTrace-PCBN" 53)(Board (CacheLib (cl_Components '
                    f'(cl_Component (cl_Part "Symbol" "U") (cl_Pattern "{pattern}" (cl_Type 0) '
                    f'(cl_Shapes {shapes}) (cl_Dimensions (cl_Dimension (cl_Enabled "Y") (cl_Type 0) '
                    f'(cl_Connected1 1) (cl_Object1 0) (cl_SubObject1 {target}) (cl_Point1 0))))))))').encode()

        def compare(before, after):
            return compare_serializations(before, after, format='asc', family='pcb', tolerance=0, include_differences=True)

        earlier = boundary+blanks+line+deleted+other+boundary
        written = boundary+line+other+boundary
        rule = 'pcb-asc-deleted-cached-drawing-slot'
        equivalent = compare(wire(earlier, 3), wire(written, 2))
        self.assertEqual(equivalent['unexplained'], 0)
        self.assertEqual(set(equivalent['accepted']), {rule, 'pcb-asc-reserved-cached-drawing',
                                                       'pcb-asc-cached-drawing-slot-position'})
        changed = compare(wire(earlier, 3), wire(written.replace('(cl_pt 30 2)', '(cl_pt 35 2)'), 2))
        detail, = [diff for diff in changed['differences'] if not diff['accepted_by']]
        self.assertIn('/cl_Shape[2]/cl_Point[1]/cl_pt[1]/@0', detail['path'])
        self.assertTrue(detail['before_path'].endswith('/cl_Shapes[1]/cl_Point[4]/cl_pt[1]/@0'))
        self.assertTrue(detail['after_path'].endswith('/cl_Shapes[1]/cl_Point[2]/cl_pt[1]/@0'))
        for before, after in (
                (wire(earlier, 2), wire(written, 2)),
                (wire(earlier, 3), wire(written, 1)),
                (wire(earlier.replace('(cl_Group -1)', '(cl_Group 2)'), 3), wire(written, 2)),
                (wire(earlier.replace(deleted, deleted+'(cl_Unknown 0)'), 3), wire(written, 2)),
                (wire(earlier, 3), wire(written, 2, pattern='Other'))):
            result = compare(before, after)
            self.assertNotIn(rule, result['accepted'])
            self.assertTrue(result['needs_review'])

        legacy = boundary.replace('"" "" "N" 0 0 0 0 0 0', '"" "Tahoma" "Y" 4 1 -2 0 -1 0')
        legacy += '(cl_TextAlign 0)(cl_Group 0)(cl_TextLines)'
        neutral = boundary+'(cl_TextAlign -1)(cl_Group -1)(cl_TextLines (cl_TextLine ""))'
        unchanged_slots = compare(wire(legacy+line+legacy, 1), wire(neutral+line+neutral, 1))
        reserved = 'pcb-asc-reserved-cached-drawing'
        self.assertEqual(unchanged_slots['unexplained'], 0)
        self.assertEqual(set(unchanged_slots['accepted']), {reserved})
        shifted = compare(wire(legacy+line+legacy, 1), wire(neutral+other+neutral, 1))
        self.assertEqual(shifted['unexplained'], 2)
        self.assertEqual(set(shifted['accepted']), {reserved})
        selected = compare(wire(legacy+line+legacy, 0), wire(neutral+line+neutral, 0))
        self.assertNotIn(reserved, selected['accepted'])
        self.assertTrue(selected['needs_review'])
        authored = neutral.replace('(cl_TextLine "")', '(cl_TextLine "Authored")')
        changed_text = compare(wire(legacy+line+legacy, 1), wire(neutral+line+authored, 1))
        self.assertTrue(any('/cl_TextLine[1]/@0' in row['path'] and row['accepted_by'] is None
                            for row in changed_text['differences']))

    def test_pcb_asc_cached_pad_defaults_require_blank_boundary_rows(self):
        def pad(index, number, width, standard, label=''):
            return (f'(cl_Pad {index} "{label}" "" 0 0 (cl_Number {number}) (cl_Group -1)'
                    f'(cl_PadWidth {width})(cl_PadHeight {width})(cl_PadHole {width})(cl_PadHoleH {width})'
                    f'(cl_Standard "{standard}")(cl_Point))')

        def wire(first, live, last):
            return ('(Source "DipTrace-PCBN" 53)(Board (CacheLib (cl_Components '
                    '(cl_Component (cl_Part "Symbol" "U") (cl_Pattern "Footprint" (cl_Type 0) '
                    f'(cl_Pads {first}{live}{last}))))))').encode()

        live = pad(1, 1, 2, 'N', '1')
        opening = pad(0, -1, 0, 'N')
        closing = pad(2, -1, 0, 'N')
        earlier = wire(pad(0, -1, -1, 'Y'), live, pad(2, 0, 0, 'N'))
        written = wire(opening, live, closing)
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-reserved-cached-pad-defaults'
        equivalent = compare_serializations(earlier, written, **options)
        self.assertEqual(equivalent['unexplained'], 0)
        self.assertEqual(equivalent['accepted'], {rule: 6})

        for variant in (wire(pad(0, -1, .2, 'N'), live, closing),
                        wire(opening.replace('(cl_Point)', '(cl_Point (cl_pt 2 3))'), live, closing),
                        wire(opening.replace('(cl_Group -1)', '(cl_Group 2)'), live, closing),
                        wire(opening, pad(1, 1, 2, 'N', '2'), closing)):
            result = compare_serializations(earlier, variant, **options)
            self.assertTrue(result['needs_review'])
            self.assertFalse(any(row['accepted_by'] == rule and '/cl_Pad[1]/' in row['path']
                                 for row in result['differences']))
        active = compare_serializations(written, wire(opening, pad(1, 1, 3, 'N', '1'), closing), **options)
        self.assertNotIn(rule, active['accepted'])

    def test_pcb_asc_reports_live_and_inactive_cached_pads_at_their_actual_addresses(self):
        def pad(index, number, width, label='', x=0):
            return f'(cl_Pad {index} "{label}" "" {x} 0 (cl_Number {number}) (cl_PadWidth {width}))'

        def wire(pads, selection):
            return ('(Source "DipTrace-PCBN" 53)(Board (CacheLib (cl_Components '
                    f'(cl_Component (cl_Part "Symbol" "U" (cl_Pins (cl_Pin 0 0 0 (cl_Number {selection})))) '
                    f'(cl_Pattern "Footprint" (cl_Type 0) (cl_Pads {pads}))))))').encode()

        opening = pad(0, -1, 0)
        first = pad(1, 1, 2, '1')
        earlier = wire(opening+first+pad(2, -1, 8, 'Stored', 4)+pad(3, 3, 3, '2', 6)+pad(4, -1, 0), 3)
        saved = opening+first+pad(2, 2, 4, '2', 6)+pad(3, -1, 0)
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        result = compare_serializations(earlier, wire(saved, 2), **options)
        differences = result['differences']
        missing, = (row for row in differences if row['path'].endswith('/cl_Pad[3]/@1'))
        self.assertEqual((missing['kind'], missing['before'], missing['accepted_by']), ('removed', 'Stored', None))
        edited, = (row for row in differences if row['path'].endswith('/cl_Pad[4]/cl_PadWidth[1]/@0'))
        self.assertEqual((edited['before'], edited['after'], edited['accepted_by']), (3, 4, None))
        self.assertTrue(edited['after_path'].endswith('/cl_Pad[3]/cl_PadWidth[1]/@0'))
        binding, = (row for row in differences if '/cl_Pin[1]/cl_Number[1]/@0' in row['path'])
        self.assertEqual((binding['before'], binding['after'], binding['accepted_by']), (3, 2, None))
        retargeted = compare_serializations(earlier, wire(saved, 1), **options)
        binding, = (row for row in retargeted['differences'] if '/cl_Pin[1]/cl_Number[1]/@0' in row['path'])
        self.assertEqual((binding['before'], binding['after'], binding['accepted_by']), (3, 1, None))

    def test_pcb_asc_editor_retired_cache_pads_require_a_verified_roster_and_selectors(self):
        def pad(index, number, width, label='', x=0, payload=''):
            return (f'(cl_Pad {index} "{label}" "" {x} 0 (cl_Number {number}) (cl_Group -1)'
                    f'(cl_PadWidth {width})(cl_PadHeight {width})(cl_PadHole 0)(cl_PadHoleH 0)'
                    f'(cl_Standard "N")(cl_Point){payload})')

        def wire(pads, selection, connection, dimensions=''):
            return ('(Source "DipTrace-PCBN" 53)(Units "mm")(Board (CacheLib (cl_Components '
                    f'(cl_Component (cl_Part "Symbol" "U" (cl_Pins (cl_Pin 0 0 0 (cl_Number {selection})))) '
                    f'(cl_Pattern "Footprint" (cl_Type 0) (cl_Pads {pads}) (cl_Dimensions {dimensions}) '
                    f'(cl_InternalConnections (cl_IntCon 1 {connection})))))))').encode()

        opening = pad(0, -1, 0)
        first = pad(1, 1, 2, '1')
        payload = ('(cl_Locked "N")(cl_Sided "N")(cl_SurfacePad "Y")(cl_PadTerminals)'
                   '(cl_TopMask_State 0)(cl_BotMask_State 0)(cl_TopPaste_State 0)(cl_BotPaste_State 0)'
                   '(cl_CustomSwell -1000)(cl_CustomShrink -1000)(cl_CustomSwell_New -1000)(cl_CustomShrink_New -1000)'
                   '(cl_PadMask_Percent 50)(cl_PadMask_EdgeGap 0.9)(cl_PadMask_SegmentGap 0.6)(cl_PadMask_SegmentSide 3)'
                   '(cl_PadMask_TopSegments)(cl_PadMask_BotSegments)(cl_PadHoleType 0)(cl_PadCorner 0)'
                   '(cl_PadShape_X 0)(cl_PadShape_Y 0)(cl_PadAngle 0)(cl_PadShape 2)')
        deleted = pad(2, -1, 8, x=4, payload=payload)
        before = opening+first+deleted+pad(3, 3, 3, '2', '6.123')+pad(4, -1, 0)
        after = opening+first+pad(2, 2, 4, '2', '6.1232')+pad(3, -1, 0)
        earlier, saved = wire(before, 3, 3), wire(after, 2, 2)
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True, pcb_editor_reference=True)
        removed = 'pcb-asc-retired-cached-pad'
        renumbered = 'pcb-asc-retired-cached-pad-position'
        compared = compare_serializations(earlier, saved, **options)
        self.assertIn(removed, compared['accepted'])
        self.assertIn(renumbered, compared['accepted'])
        retired = [row for row in compared['differences']
                   if row['path'].endswith('/cl_Pad[3]') or '/cl_Pad[3]/' in row['path']]
        self.assertTrue(retired)
        self.assertEqual({row['accepted_by'] for row in retired}, {removed})
        live, = [row for row in compared['differences'] if row['path'].endswith('/cl_Pad[4]/cl_PadWidth[1]/@0')]
        self.assertEqual((live['before'], live['after'], live['accepted_by']), (3, 4, None))
        self.assertTrue(live['after_path'].endswith('/cl_Pad[3]/cl_PadWidth[1]/@0'))
        for original, output in (
            (earlier, wire(after, 1, 2)),
            (earlier, wire(after, 2, 1)),
            (wire(before, 2, 3), saved),
            (wire(before, 3, 3, '(cl_Dimension (cl_Connected1 1))'), saved),
            (wire(before.replace(deleted, pad(2, 2, 8, x=4, payload=payload)), 3, 3), saved),
            (wire(before.replace(deleted, pad(2, -1, 8, 'Stored', 4, payload)), 3, 3), saved),
            (earlier, wire(after.replace('6.1232', '6.1236'), 2, 2)),
        ):
            result = compare_serializations(original, output, **options)
            self.assertNotIn(removed, result['accepted'])
            self.assertNotIn(renumbered, result['accepted'])
        unverified = compare_serializations(earlier, saved, **dict(options, pcb_editor_reference=False))
        self.assertNotIn(removed, unverified['accepted'])

    def test_pcb_asc_cache_link_capacity_requires_the_same_active_prefix(self):
        def wire(last, links, *, capacity=None):
            count = len(links) if capacity is None else capacity
            rows = ''.join(f'(Link {slot})' for slot in links)
            return (f'(Source "DipTrace-PCBN" 53)(Board (DesignCache_Count {last})'
                    f'(DesignCache_Links {count} {rows})(CacheLib))').encode()

        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-inactive-cache-link-capacity'
        original = wire(1, (4, 2, 0, 0))
        for variant in (wire(1, (4, 2)), wire(1, (4, 2, 37, -1, 21))):
            equivalent = compare_serializations(original, variant, **options)
            self.assertEqual(set(equivalent['accepted']), {rule})
            self.assertEqual(equivalent['unexplained'], 0)
        for variant in (wire(1, (2, 4)), wire(0, (4, 2)), wire(1, (4, 2), capacity=3),
                        wire(1, (4, 2, '(unrecognized 1)'))):
            changed = compare_serializations(original, variant, **options)
            self.assertNotIn(rule, changed['accepted'])
            self.assertTrue(changed['needs_review'])

    def test_pcb_asc_empty_standalone_shape_tables_require_inactive_rows(self):
        empty_row = '(Shape 0 N 0 0 0 0 0 0 0 "" "" Y 0 0 0 0 0 0)'

        def wire(shapes, *, kind=16, target=1, mode=7, local=''):
            return (f'(Source "DipTrace-PCBN" 53)(Board (Components (Component "Part" "V1" '
                    f'(Number 12) (Type {kind}) (Shapes {shapes}) {local}))'
                    f'(Dimensions (Dimension (Connected1 {mode}) (Object1 {target}) (SubObject1 0))))').encode()

        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-empty-standalone-shape-table'
        for kind in (14, 15, 16):
            equivalent = compare_serializations(wire('', kind=kind), wire(2*empty_row, kind=kind), **options)
            self.assertEqual(equivalent['accepted'], {rule: 41})
            self.assertEqual(equivalent['unexplained'], 0)
        for variant in (wire(empty_row), wire(empty_row+empty_row.replace('Shape 0', 'Shape 8')),
                        wire(2*empty_row, kind=5), wire(2*empty_row.replace('0 N', '0% N'))):
            changed = compare_serializations(wire(''), variant, **options)
            self.assertNotIn(rule, changed['accepted'])
        changed = compare_serializations(wire(''), wire(2*empty_row, target=2), **options)
        target, = [row for row in changed['differences'] if row['path'].endswith('/Object1[1]/@0')]
        self.assertIsNone(target['accepted_by'])
        for attached in ({'mode': 1, 'target': 12}, {'local': '(Dimensions (Dimension (Connected1 1) (SubObject1 0)))'}):
            comparison = compare_serializations(wire('', kind=14, **attached),
                                                wire(2*empty_row, kind=14, **attached), **options)
            self.assertNotIn(rule, comparison['accepted'])
            self.assertTrue(comparison['needs_review'])

    def test_pcb_asc_empty_standalone_hole_tables_require_blank_unselected_slots(self):
        blank = '(Hole N N 0 0 0 0 -1)'
        blank_group = '(Hole N N 0 0 0 0 0)'

        def wire(holes, *, kind=14, number=12, board_dimension='', placement_dimension=''):
            return (f'(Source "DipTrace-PCBN" 53)(Board (Components (Component "Part" "V1" '
                    f'(Number {number}) (Type {kind}) (Holes {holes}) (Dimensions {placement_dimension})))'
                    f'(Dimensions {board_dimension}))').encode()

        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-empty-standalone-hole-table'
        for kind in (14, 16):
            for left, right in (('', 2*blank), (2*blank_group, '')):
                result = compare_serializations(wire(left, kind=kind), wire(right, kind=kind), **options)
                self.assertEqual(result['accepted'], {rule: 19})
                self.assertEqual(result['unexplained'], 0)
        for changed in (wire(blank), wire(blank+blank.replace('Hole N', 'Hole Y')),
                        wire(blank+blank.replace('0 0 -1', '0 1 -1')),
                        wire(2*blank, kind=15), wire(2*blank, number=13),
                        wire(2*blank, board_dimension='(Dimension (Connected1 2)(Object1 12)(SubObject1 0))'),
                        wire(2*blank, placement_dimension='(Dimension (Connected2 2)(SubObject2 1))')):
            result = compare_serializations(wire(''), changed, **options)
            self.assertNotIn(rule, result['accepted'])
            self.assertTrue(result['needs_review'])

    def test_pcb_asc_uniform_clearance_copy_requires_the_active_matrix(self):
        table = '(ClearDetails (pt 1 2 3 4 5)(pt 6 7 8 9 10)(pt 11 12 13 14 15)(pt 16 17 18 19 20))'
        other = table.replace('16 17 18', '16 17 19')

        def wire(tables, all_layers='Y', layers=('Top', 'Inner', 'Bottom')):
            stack = ''.join(f'(Name "{name}" (Number {index}))' for index, name in enumerate(layers))
            properties = ''.join(f'(LayProperty (Width 1) {matrix})' for matrix in tables)
            return (f'(Source "DipTrace-PCBN" 53)(Units "mm")(Board (Layers {stack})'
                    f'(NetClasses (NetClass "Default" (AllLayers "{all_layers}")'
                    f'(LayProperties {properties}))))').encode()

        original = wire((table, table, other))
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-repeated-uniform-clearance-table'
        result = compare_serializations(original, wire((table,)), **options)
        for index, expected in ((2, rule), (3, None)):
            path = f'/LayProperty[{index}]/ClearDetails[1]'
            fields = [row['accepted_by'] for row in result['differences'] if path in row['path']]
            self.assertTrue(fields)
            self.assertEqual(set(fields), {expected})
        self.assertTrue(result['needs_review'])

        for altered in (wire((other,)), wire((table,), all_layers='N'),
                        wire((table,), layers=('Top', 'Inner2', 'Bottom'))):
            rejected = compare_serializations(original, altered, **options)
            self.assertNotIn(rule, rejected['accepted'])
            self.assertTrue(rejected['needs_review'])

    def test_pcb_asc_route_and_check_field_order_requires_identical_named_values(self):
        def wire(centre, check):
            return (f'(Source "DipTrace-PCBN" 53)(Board (DifferentialPairs (DifferentialPair '
                    f'(Segments (Segment (CenterPoints (CenterPoint {centre})))))) '
                    f'(DesignErrors (DesignError {check})))').encode()

        centre = '(X 1) (Y 2) (PosPoints 2 (pt 1 2 N) (pt 3 4 N))'
        check = '(Type 1) (Value 3) (Point2 4)'
        alternate_centre = '(Y 2) (PosPoints 2 (pt 1 2 N) (pt 3 4 N)) (X 1)'
        alternate_check = '(Point2 4) (Type 1) (Value 3)'
        original = wire(centre, check)
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        route_rule = 'pcb-asc-differential-centre-field-order'
        check_rule = 'pcb-asc-design-check-field-order'
        reordered = compare_serializations(original, wire(alternate_centre, alternate_check), **options)
        self.assertEqual(reordered['accepted'], {route_rule: 1, check_rule: 1})
        self.assertEqual(reordered['unexplained'], 0)
        changed_target = compare_serializations(
            original, wire(alternate_centre, alternate_check.replace('Point2 4', 'Point2 5')), **options)
        self.assertEqual(changed_target['accepted'], {route_rule: 1})
        self.assertTrue(changed_target['needs_review'])

        for changed_centre in (alternate_centre.replace('(pt 1 2 N) (pt 3 4 N)', '(pt 3 4 N) (pt 1 2 N)'),
                               alternate_centre+' (X 1)'):
            changed = compare_serializations(original, wire(changed_centre, alternate_check), **options)
            self.assertEqual(changed['accepted'], {check_rule: 1})
            self.assertTrue(changed['needs_review'])

    def test_pcb_asc_live_pad_field_order_keeps_values_and_child_order_visible(self):
        def wire(fields):
            return (f'(Source "DipTrace-PCBN" 53)(Board (Components (Component "Part" "U1" (Number 0)'
                    f'(Pads (Pad 0 "" "" 0 0 (Number -1)) (Pad 1 "1" "" 0 0 {fields})'
                    '(Pad 2 "" "" 0 0 (Number -1))))))').encode()

        original = wire('(Number 1) (PadWidth 2) (PadHeight 3) (PadPoints)')
        reordered = wire('(PadHeight 3) (PadWidth 2) (Number 1)')
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-placed-pad-field-order'
        equivalent = compare_serializations(original, reordered, **options)
        self.assertEqual(equivalent['accepted'][rule], 1)
        self.assertEqual(equivalent['unexplained'], 0)
        altered = compare_serializations(original, wire('(PadHeight 3) (PadWidth 4) (Number 1)'), **options)
        self.assertEqual(altered['accepted'][rule], 1)
        width, = [row for row in altered['differences'] if row['path'].endswith('/PadWidth[1]/@0')]
        self.assertIsNone(width['accepted_by'])

        old_fields = '(Number 1) (PadPoints (pt 1 2) (pt 3 4))'
        new_fields = '(PadPoints (pt 3 4) (pt 1 2)) (Number 1)'
        altered = compare_serializations(wire(old_fields), wire(new_fields), **options)
        self.assertEqual(altered['accepted'][rule], 1)
        self.assertEqual(altered['unexplained'], 4)
        for ambiguous in ('(PadWidth 2) (PadHeight 3) (PadWidth 2) (Number 1)',
                          '(PadHeight 3) (PadWidth 2) (Number 2)'):
            changed = compare_serializations(original, wire(ambiguous), **options)
            self.assertNotIn(rule, changed['accepted'])

    def test_pcb_asc_placed_model_declarations_keep_active_model_values_visible(self):
        def wire(units, *, kind=16, reorder=False, height=0, filename='', duplicate=False):
            fields = [f'(Model3DFile "{filename}")', '(Model3DFile_Variable "")', f'(AutoHeight {height})',
                      '(ModelType 0)', f'(pt 0 0 0 0 0 0 1 1 1 N N {units})']
            placement = ['(Number 0)', f'(Type {kind})', '(Model3D '+''.join(reversed(fields) if reorder else fields)+')']
            if duplicate:
                placement.append('(Type 16)')
            return ('(Source "DipTrace-PCBN" 53)(Board (Components (Component "Part" "V1" '
                    + ''.join(reversed(placement) if reorder else placement)+')))').encode()

        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        order, model, units = ('pcb-asc-placement-field-order', 'pcb-asc-model3d-field-order',
                               'pcb-asc-static-via-model-units')
        equivalent = compare_serializations(wire(-1), wire(0, reorder=True), **options)
        self.assertEqual(equivalent['accepted'], {order: 1, model: 1, units: 1})
        self.assertEqual(equivalent['unexplained'], 0)
        edited = compare_serializations(wire(-1, kind=5, height=3), wire(0, kind=5, height=4, reorder=True), **options)
        self.assertEqual(edited['accepted'], {order: 1, model: 1})
        self.assertEqual(edited['unexplained'], 2)
        for variant in (wire(-1, filename='body.step'), wire(-1, height=2.5)):
            edited = compare_serializations(variant, wire(0), **options)
            self.assertNotIn(units, edited['accepted'])
        ambiguous = compare_serializations(wire(-1), wire(0, reorder=True, duplicate=True), **options)
        self.assertNotIn(order, ambiguous['accepted'])

    def test_pcb_unpaired_route_indices_keep_claimed_memberships_visible(self):
        def asc(center, side, *, table='', x=3, span=(-1, -1)):
            point = f'{x} 6 0 0 .4 0 0 0 "N" "N" -1 0 {span[0]} {span[1]} "N" {center} 0 0 {side} "N" 0 0'
            pairs = f'({table}s ({table} "Pair" (PosNet 7) (NegNet 8)))' if table else ''
            return (f'(Source "DipTrace-PCBN" 53)(Board {pairs}'
                    f'(Nets (Net "Signal" (Number 7) (Lines (Line (Points (pt {point})))))))').encode()

        def dipxml(center, side, *, table='', x=3, version='5.3.5.1'):
            pairs = f'<{table}s><{table} PosNet="7" NegNet="8"/></{table}s>' if table else ''
            return (f'<Source Type="DipTrace-PCB" Version="{version}" Units="mm"><Board>{pairs}'
                    '<Nets><Net Id="7"><Name>Signal</Name><Traces><Trace Id="0"><Points>'
                    f'<Point Id="0" X="{x}" Y="6" Lay="0" PairPoint="{center}" PairSubPoint="{side}"/>'
                    '</Points></Trace></Traces></Net></Nets></Board></Source>').encode()

        rule = 'pcb-unpaired-route-index'
        for format, wire in (('asc', asc), ('dipxml', dipxml)):
            with self.subTest(format=format):
                options = dict(format=format, family='pcb', tolerance=0, include_differences=True)
                same = compare_serializations(wire(4, 0), wire(-1, -1), **options)
                self.assertEqual(same['accepted'], {rule: 2})
                self.assertEqual(same['unexplained'], 0)
                replaced = compare_serializations(wire(4, 0), wire(36, 0), **options)
                self.assertEqual(replaced['accepted'], {rule: 1})
                self.assertEqual(replaced['unexplained'], 0)
                for table in ('DifferentialPair', 'RemovedDifferentialPair'):
                    claimed = compare_serializations(wire(4, 0, table=table), wire(-1, -1, table=table), **options)
                    self.assertNotIn(rule, claimed['accepted'])
                    self.assertEqual(claimed['unexplained'], 2)
                for before, after in ((wire(4, 2), wire(-1, -1)), (wire(4, 0), wire(-1, -1, x=4))):
                    changed = compare_serializations(before, after, **options)
                    self.assertNotIn(rule, changed['accepted'])
                    self.assertTrue(changed['needs_review'])
        older = compare_serializations(dipxml(4, 0, version='4.9.5.0'), dipxml(-1, -1, version='4.9.5.0'),
                                       format='dipxml', family='pcb', tolerance=0)
        self.assertNotIn(rule, older['accepted'])
        legacy = dipxml(-1, 0, version='4.3.0.5')
        modern = dipxml(-1, -1)
        opts = dict(format='dipxml', family='pcb', tolerance=0)
        self.assertEqual(compare_serializations(legacy, modern, **opts)['accepted'], {rule: 1})
        legacy_detached = dipxml(1, 0, version='4.3.0.5')
        self.assertEqual(compare_serializations(legacy_detached, modern, **opts)['accepted'], {rule: 2})
        legacy_cleared = dipxml(-1, -1, version='4.3.0.5')
        self.assertEqual(compare_serializations(legacy_detached, legacy_cleared, **opts)['accepted'], {rule: 2})
        for before, after in (
            (legacy_cleared, legacy_detached),
            (legacy_detached, dipxml(-1, -1, x=4, version='4.3.0.5')),
            (dipxml(1, 1, version='4.3.0.5'), legacy_cleared),
            (dipxml(1, 0, table='RemovedDifferentialPair', version='4.3.0.5'), modern),
            (dipxml(1, 0, table='DifferentialPair', version='4.3.0.5'),
             dipxml(-1, -1, table='DifferentialPair', version='4.3.0.5')),
            (legacy_detached, dipxml(2, 0)),
            (legacy_detached, dipxml(-1, -1, x=4)),
            (legacy_detached, modern.replace(b'Trace Id="0"', b'Trace Id="1"')),
        ):
            self.assertNotIn(rule, compare_serializations(before, after, **opts)['accepted'])
        combined = compare_serializations(asc(4, 0, span=(0, 0)), asc(-1, -1),
                                          format='asc', family='pcb', tolerance=0)
        self.assertEqual(combined['accepted'], {'pcb-asc-unused-route-selector': 2, rule: 2})
        self.assertEqual(combined['unexplained'], 0)

    def test_pcb_asc_only_accepts_unused_pair_backlinks_on_matching_unpaired_traces(self):
        def asc(link, *, pair='', mode=0, ordinal=0):
            declarations = f'({pair}s ({pair} "Pair" (PosNet 7) (NegNet 8)))' if pair else ''
            point = '3 6 0 0 .4 0 0 0 "N" "N" -1 0 -1 -1 "N" -1 0 0 -1 "N" 0 0'
            return (f'(Source "DipTrace-PCBN" 53)(Board {declarations}(Nets (Net "Signal" (Number 7)'
                    f'(Lines (Line (OldNumber {ordinal}) (ConnectMode1 {mode})(ConnectMode2 0)'
                    f'(Connect1 -1)(ConnectL1 -1)(ConnectP1 -1)(Connect2 -1)(ConnectL2 -1)(ConnectP2 -1)'
                    f'(PairLine_Link {link})(Points (pt {point})))))))').encode()

        def rule(before, after):
            result = compare_serializations(before, after, format='asc', family='pcb', tolerance=0,
                                            include_differences=True)
            backlink, = (row for row in result['differences'] if row['path'].endswith('/PairLine_Link[1]/@0'))
            return backlink['accepted_by']

        self.assertEqual(rule(asc(0), asc(-1)), 'pcb-unpaired-route-index')
        for before, after in (
            (asc(0, pair='DifferentialPair'), asc(-1, pair='DifferentialPair')),
            (asc(0, pair='RemovedDifferentialPair'), asc(-1, pair='RemovedDifferentialPair')),
            (asc(0), asc(-1, mode=1)),
            (asc(0), asc(-1, ordinal=1)),
            (asc(1), asc(-1)),
        ):
            self.assertIsNone(rule(before, after))

    def test_project_xml_cached_pin_defaults_keep_edits_and_reassigned_pins_visible(self):
        def board(version, *, part='Operational amplifier', name='In', pad=3, width=1,
                  size=5, mono='N', delay=0, pin_id=0, duplicate=False):
            font_fields = '' if version == '4.3.0.5' else f' FontSizeFloat="{size}" FontMono="{mono}"'
            fields = '' if version == '4.3.0.5' else f' Id="{pin_id}" SignalDelay="{delay}"'
            component = (f'<Component><Part Type="0"><Name>{part}</Name><PartName>A</PartName>'
                         f'<Pins><Pin X="0" Y="0" PadId="{pad}"{fields}><Name>{name}</Name>'
                         f'<NameFont Size="5" Width="{width}" Scale="1"{font_fields}/>'
                         '</Pin></Pins></Part></Component>')
            return (f'<Source Type="DipTrace-PCB" Version="{version}" Units="mm">'
                    f'<Library Type="DipTrace-ComponentLibrary" Version="{version}" Units="mm">'
                    f'<Components>{component * (2 if duplicate else 1)}</Components></Library>'
                    '<Board/></Source>').encode()

        options = dict(format='dipxml', family='pcb', tolerance=0, include_differences=True)
        font = 'project-xml-cached-pin-font-defaults'
        zero = 'project-xml-cached-pin-zero-delay'
        key = 'project-xml-cached-pin-positional-id'
        legacy = board('4.3.0.5')
        modern = board('5.3.5.1')
        for before, after in ((legacy, modern), (modern, legacy)):
            result = compare_serializations(before, after, **options)
            self.assertEqual(result['accepted'], {font: 6, zero: 3, key: 3})
        legacy_schematic = legacy.replace(b'PadId="3"', b'PadId="3" SignalDelay="0"')
        schematic = [data.replace(b'DipTrace-PCB', b'DipTrace-Schematic').replace(b'<Board/>', b'<Schematic/>')
                     for data in (legacy_schematic, modern)]
        result = compare_serializations(*schematic, format='dchxml', family='schematic', tolerance=0)
        self.assertEqual(result['accepted'], {font: 6, key: 3})
        for changes in (dict(mono='Y'), dict(size=5.5), dict(width=2)):
            result = compare_serializations(legacy, board('5.3.5.1', **changes), **options)
            self.assertEqual(result['accepted'], {zero: 3, key: 3})
            self.assertTrue(result['needs_review'])
        for changes in (dict(delay=2), dict(pin_id=9), dict(name='Out'), dict(pad=4), dict(part='Diode')):
            result = compare_serializations(legacy, board('5.3.5.1', **changes), **options)
            self.assertEqual(result['accepted'], {})
            self.assertTrue(result['needs_review'])
        ambiguous = compare_serializations(board('4.3.0.5', duplicate=True),
                                           board('5.3.5.1', duplicate=True), **options)
        self.assertEqual(ambiguous['accepted'], {})

    def test_pcb_xml_cached_pin_length_units_keep_real_movement_and_targets_visible(self):
        legacy = b'''<Source Type="DipTrace-PCB" Version="4.3.0.5" Units="mm">
          <Library Type="DipTrace-ComponentLibrary" Version="4.3.0.5" Units="mm">
            <Library Type="DipTrace-PatternLibrary" Version="4.3.0.5" Units="mm">
              <PadStyles><PadStyle Name="Standard" Type="Surface">
                <MainStack Shape="Rectangle" Width="1" Height="1"/>
              </PadStyle></PadStyles>
              <Patterns><Pattern PatternStyle="Package" Type="Free"><Name>Package</Name><DefPad Style="Standard"/>
                <Pads><Pad Id="1" Style="Standard" X="0" Y="0"><Number>1</Number></Pad>
                  <Pad Id="2" Style="Standard" X="0" Y="2"><Number>2</Number></Pad></Pads>
              </Pattern></Patterns>
            </Library>
            <Components><Component ComponentStyle="Sensor"><Part PartType="Normal" RefDes="U">
              <Name>Sensor</Name><Pins>
                <Pin X="0.0235" Y="6.35" Length="0.1" PadId="1">
                  <Name>Input</Name><PadNumber>1</PadNumber><NameFont Size="5" Width="1" Scale="1"/>
                </Pin>
              </Pins><Pattern Style="Package"/>
            </Part></Component></Components>
          </Library><Board/></Source>'''
        report = ConversionReport()
        legacy_tree = ET.fromstring(serialize(parse(legacy, report=report), format='dipxml', version=54, report=report))
        legacy_pin = legacy_tree.find('Library/Components/Component/Part/Pins/Pin')
        legacy_pin.attrib.update({'X': '0.0235', 'Y': '6.35', 'Length': '0.1'})
        legacy = ET.tostring(legacy_tree)
        authored = parse(legacy, report=report)
        modern = ET.fromstring(serialize(authored, format='dipxml', version=62, report=report))
        pin = modern.find('Library/Components/Component/Part/Pins/Pin')
        owner = '/Source[1]/Library[1]/Components[1]/Component[1]/Part[1]/Pins[1]/Pin[1]'
        axis = owner+'/X[1]/@0'
        length = owner+'/Length[1]/@0'
        key = owner+'/Id[1]/@0'

        def verify():
            data = ET.tostring(modern)
            compared = compare_serializations(legacy, data, format='dipxml', family='pcb', tolerance=0,
                                               first_save_models=(authored, parse(data, report=ConversionReport())),
                                               include_differences=True)
            return {row['path']: row['accepted_by'] for row in compared['differences']}

        verified = verify()
        self.assertEqual(verified[axis], 'pcb-xml-cached-pin-length-units')
        self.assertEqual(verified[length], 'pcb-xml-cached-pin-length-units')
        self.assertEqual(verified[key], 'project-xml-cached-pin-positional-id')

        before_move = pin.get('X')
        pin.set('X', '0.0236')
        moved = verify()
        self.assertIsNone(moved[axis])
        self.assertIsNone(moved[key])
        pin.set('X', before_move)

        table = modern.find('Library/Library/Patterns/Pattern/Pads')
        table[:] = list(reversed(table))
        changed_target = verify()
        self.assertIsNone(changed_target[axis])
        self.assertIsNone(changed_target[key])

    def test_pcb_xml_inactive_indices_keep_live_pad_and_trace_targets_visible(self):
        source = (b'<Source Type="DipTrace-PCB" Version="4.3.0.5" Units="mm"><Board>'
                  b'<Nets><Net Id="7"><Name>Signal</Name><Traces><Trace Id="2" '
                  b'Connected1="Pad" Object1="1" SubObject1="3" Point1="0" '
                  b'Connected2="Free" Object2="-1" SubObject2="-1" Point2="0"><Points>'
                  b'<Point Id="0" X="3" Y="6" PairPoint="-1" PairSubPoint="0"/>'
                  b'</Points></Trace></Traces></Net></Nets></Board></Source>')
        saved = source.replace(b'Point1="0"', b'Point1="-1"').replace(b'Point2="0"', b'Point2="-1"')
        saved = saved.replace(b'PairSubPoint="0"', b'PairSubPoint="-1"')
        opts = dict(format='dipxml', family='pcb', tolerance=0, include_differences=True)
        rules = {'pcb-unpaired-route-index': 1, 'pcb-xml-unused-endpoint-index': 2}
        checked = compare_serializations(source, saved, **opts)
        self.assertEqual(checked['accepted'], rules)
        self.assertEqual(checked['unexplained'], 0)
        moved = compare_serializations(source, saved.replace(b'X="3"', b'X="4"'), **opts)
        self.assertEqual(moved['accepted'], rules)
        self.assertEqual(moved['unexplained'], 1)
        target = compare_serializations(source, saved.replace(b'SubObject1="3"', b'SubObject1="4"'), **opts)
        self.assertEqual(target['accepted']['pcb-xml-unused-endpoint-index'], 1)
        self.assertEqual(target['unexplained'], 2)
        active = compare_serializations(source.replace(b'PairPoint="-1"', b'PairPoint="1"'),
                                        saved.replace(b'PairPoint="-1"', b'PairPoint="1"'), **opts)
        self.assertNotIn('pcb-unpaired-route-index', active['accepted'])
        self.assertEqual(active['unexplained'], 1)

    def test_pcb_xml_rekeyed_footprints_require_unchanged_targets_and_pad_styles(self):
        design = pcb.new_document()
        placements = design.one('/Board/Components')
        for i in (1, 2):
            placed = placements.add('Component', pcb.new_component('Connector', f'J{i}'))
            pattern = placed.one('Pattern')
            pattern['Name'] = f'Footprint {i}'
            pad = pattern.one('Pads').add('Pad', pcb.new_pad('1'))
            pad.update({'PadWidth_New': float(i), 'PadHeight_New': .5, 'SurfacePad': True})
        source = serialize(design, format='dipxml', version=54, report=ConversionReport())
        changed = ET.fromstring(source)
        table = changed.find('Library/Library/Patterns')
        components = changed.findall('Board/Components/Component')
        for i, pattern in enumerate(table, 1):
            component, = [row for row in components if row.get('PatternStyle') == pattern.get('PatternStyle')]
            pattern.set('PatternStyle', f'Template {i}')
            component.set('PatternStyle', f'Template {i}')
        table[:] = reversed(table)
        saved = ET.tostring(changed, encoding='utf-8')
        self.assertEqual(model_changes(parse(source), parse(saved)), ({}, {}))

        rule = 'pcb-xml-footprint-style-keys'
        selector = '/Source[1]/Board[1]/Components[1]/Component[1]/PatternStyle[1]/@0'

        def verify(output):
            return compare_serializations(source, output, format='dipxml', family='pcb', tolerance=0, include_differences=True)

        comparison = verify(saved)
        self.assertEqual(comparison['accepted'][rule], 6)
        self.assertEqual(comparison['unexplained'], 0)
        self.assertEqual(next(row['accepted_by'] for row in comparison['differences'] if row['path'] == selector), rule)

        target = deepcopy(changed)
        a, b = target.findall('Board/Components/Component')
        a.set('PatternStyle', b.get('PatternStyle'))
        comparison = verify(ET.tostring(target, encoding='utf-8'))
        self.assertIsNone(next(row['accepted_by'] for row in comparison['differences'] if row['path'] == selector))

        style = table.find(f'Pattern[@PatternStyle="{components[0].get("PatternStyle")}"]/Pads/Pad').get('Style')
        stack = changed.find(f'Library/Library/PadStyles/PadStyle[@Name="{style}"]/MainStack')
        stack.set('Width', '1.25')
        comparison = verify(ET.tostring(changed, encoding='utf-8'))
        self.assertIsNone(next(row['accepted_by'] for row in comparison['differences'] if row['path'] == selector))

    def test_pcb_xml_last_bits_on_a_placed_extent_require_an_equal_model_and_same_template(self):
        def board(width, *, x='1', label='U1', cached=False, library_units='mm'):
            part = '<Components><Component><Part><Pattern Style="Package"/></Part></Component></Components>' if cached else ''
            return f'''<Source Type="DipTrace-PCB" Version="4.3.0.5" Units="mm">
            <Library Type="DipTrace-ComponentLibrary" Version="4.3.0.5" Units="mm">{part}
              <Library Type="DipTrace-PatternLibrary" Version="4.3.0.5" Units="{library_units}">
                <Patterns><Pattern PatternStyle="Package" Width="{width}" Height="1">
                  <Pads><Pad Id="1" X="{x}" Y="0"/></Pads>
                </Pattern></Patterns>
              </Library>
            </Library><Board><Components><Component Id="1" PatternStyle="Package">
              <RefDes>{label}</RefDes></Component></Components></Board></Source>'''.encode()

        rule = 'pcb-xml-redundant-placement-extent'
        lower, upper = '3.3944672635600504', '3.394467263560051'
        options = dict(format='dipxml', family='pcb', tolerance=0, include_differences=True, model_equal=True)
        expected = compare_serializations(board(lower), board(upper), **options)
        self.assertEqual(expected['accepted'], {rule: 1})
        self.assertFalse(expected['needs_review'])
        self.assertFalse(expected['bytes_equal'])

        alternatives = (
            (board(lower), board(upper, x='2')),
            (board(lower), board(upper, label='U2')),
            (board(lower, cached=True), board(upper, cached=True)),
            (board(lower, library_units='mil'), board(upper, library_units='mil')),
            (board(lower), board('3.3944672635601')),
            (board('3.3944499999999995'), board('3.3944500000000005')),
        )
        for before, after in alternatives:
            result = compare_serializations(before, after, **options)
            self.assertNotIn(rule, result['accepted'])
            self.assertTrue(result['needs_review'])
        options['model_equal'] = False
        self.assertTrue(compare_serializations(board(lower), board(upper), **options)['needs_review'])

    def test_pcb_xml_omitted_zero_pad_delay_keeps_existing_bindings_visible(self):
        source = (b'<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board><Components>'
                  b'<Component Id="1"><RefDes>J1</RefDes><Pads><Pad Id="2" NetId="7" '
                  b'InternalConnection="0" SignalDelay="0.0"/></Pads></Component></Components></Board></Source>')
        saved = source.replace(b' SignalDelay="0.0"', b'')
        opts = dict(format='dipxml', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-xml-zero-pad-delay'
        matched = compare_serializations(source, saved, **opts)
        self.assertEqual(matched['accepted'], {rule: 3})
        self.assertEqual(matched['unexplained'], 0)
        for before, after in ((source.replace(b'0.0', b'-1.75'), saved),
                              (source.replace(b'0.0', b'2.5'), saved),
                              (source, saved.replace(b'NetId="7"', b'NetId="6"')),
                              (source, saved.replace(b'<RefDes>J1', b'<RefDes>J2'))):
            changed = compare_serializations(before, after, **opts)
            self.assertNotIn(rule, changed['accepted'])
            self.assertTrue(changed['needs_review'])

    def test_pcb_asc_pad_angle_model_comparison_resolves_sparse_cache_positions(self):
        def syntax(pads):
            wire = ('(Source "DipTrace-PCBN" 53)(Board (CacheLib (cl_Components '
                    '(cl_Component (cl_Pattern "Footprint" (cl_Pads '+pads+'))))))')
            return source_document(wire.encode(), format='asc', family='pcb')

        before = syntax('(cl_Pad 0 "" "" (cl_Number -1)) (cl_Pad 1 "" "" (cl_Number -1)) '
                        '(cl_Pad 2 "1" "" (cl_Number 2) (cl_PadAngle 1.571)) (cl_Pad 3 "" "" (cl_Number -1))')
        after = syntax('(cl_Pad 0 "" "" (cl_Number -1)) (cl_Pad 1 "1" "" (cl_Number 1) (cl_PadAngle 1.5708)) '
                       '(cl_Pad 2 "" "" (cl_Number -1))')
        path = '/Board[1]/CacheLib[1]/Slots[1]/Slot[1]/Definition[1]/Pattern[1]/Pads[1]/Pad[1]/PadAngle'
        earlier, actual, source = ({path: ('number', 'radians', angle)} for angle in (1.571, 1.5708, 1.5707963267948966))
        model, lexical = pcb_asc_pad_angle_precision(before, after, earlier, actual, (source, actual))
        self.assertEqual(model, {path: 'pcb-asc-pad-angle-precision'})
        self.assertFalse(lexical)

    def test_pcb_asc_empty_cached_pad_contours_keep_vertex_and_selector_changes_visible(self):
        canonical = (b'(Source "DipTrace-PCBN" 53)(Board (CacheLib (cl_Components '
                     b'(cl_Component (cl_Pattern "Footprint" (cl_Pads '
                     b'(cl_Pad 1 "1" "" 0 0 (cl_Number 1) (cl_Point)) '
                     b'(cl_Pad 2 "2" "" 0 0 (cl_Number 2) (cl_Point (cl_pt 1 2) (cl_pt 3 4)))))))))')
        generated = canonical.replace(b' (cl_Point)', b'', 1)
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-empty-cached-pad-contour'
        match = compare_serializations(canonical, generated, **options)
        self.assertEqual(match['accepted'], {rule: 3})
        self.assertEqual(match['unexplained'], 0)
        self.assertTrue(any(row['path'].endswith('/cl_Point[1]') and row['accepted_by'] == rule
                            for row in match['differences']))

        moved = compare_serializations(canonical, generated.replace(b'(cl_pt 3 4)', b'(cl_pt 3 5)'), **options)
        self.assertEqual(moved['accepted'], {rule: 3})
        self.assertTrue(any(row['path'].endswith('/cl_pt[2]/@1') and row['accepted_by'] is None
                            for row in moved['differences']))

        lost = compare_serializations(canonical, generated.replace(b' (cl_Point (cl_pt 1 2) (cl_pt 3 4))', b''),
                                      **options)
        self.assertEqual(lost['accepted'], {rule: 3})
        self.assertGreater(lost['unexplained'], 0)

        reassigned = compare_serializations(canonical, generated.replace(b'(cl_Number 1)', b'(cl_Number 7)'),
                                            **options)
        self.assertNotIn(rule, reassigned['accepted'])

    def test_pcb_asc_empty_placed_pad_contours_keep_geometry_and_pad_identity_visible(self):
        canonical = (b'(Source "DipTrace-PCBN" 53)(Board (Components (Component "Connector" J1 '
                     b'(Number 7) (Pads (Pad 1 "1" "" 0 0 (Number 1) (PadShape 0) (NetNumber 2) (PadPoints)) '
                     b'(Pad 2 "2" "" 0 0 (Number 2) (PadShape 3) (PadPoints (pt 1 2) (pt 3 4)))))))')
        generated = canonical.replace(b' (PadPoints)', b'', 1)
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True)
        rule = 'pcb-asc-empty-placed-pad-contour'
        match = compare_serializations(canonical, generated, **options)
        self.assertEqual(match['accepted'], {rule: 3})
        self.assertEqual(match['unexplained'], 0)
        moved = compare_serializations(canonical, generated.replace(b'(pt 3 4)', b'(pt 3 5)'), **options)
        self.assertEqual(moved['accepted'], {rule: 3})
        self.assertTrue(any(row['path'].endswith('/pt[2]/@1') and row['accepted_by'] is None
                            for row in moved['differences']))
        for field, changed in ((b'(Number 1)', b'(Number 4)'), (b'(NetNumber 2)', b'(NetNumber 4)'),
                               (b'(PadShape 0)', b'(PadShape 3)')):
            difference = compare_serializations(canonical, generated.replace(field, changed), **options)
            self.assertNotIn(rule, difference['accepted'])
            self.assertGreater(difference['unexplained'], 0)

    def test_lean_syntax_keeps_all_comparison_facts_including_unknown_fields(self):
        for family, format, version in (('schematic', 'asc', 46), ('schematic', 'dchxml', 52),
                                       ('pcb', 'asc', 53), ('pcb', 'dipxml', 54)):
            with self.subTest(family=family, format=format):
                _, reference = self.pair(family, format, version)
                data = reference.read_bytes()
                if format == 'asc':
                    data += b'\n(Extra_Field "unknown text" 1.2500 (Nested_Scalar "%"))\n'
                else:
                    extension = b'<Extra_Field Flag="unknown"><Nested>1.2500</Nested>tail</Extra_Field>'
                    data = data.rsplit(b'</Source>', 1)[0] + extension + b'</Source>'
                detailed = source_document(data, format=format, family=family, retain_source=True)
                lean = source_document(data, format=format, family=family)
                self.assertEqual(source_snapshot(lean), source_snapshot(detailed))
                self.assertEqual(list(source_rows(lean)), sorted(source_snapshot(lean).items()))
                if format == 'asc':
                    self.assertTrue(any(node.source is not None for node in detailed.root.walk()))
                else:
                    self.assertTrue(any('xml_line' in node.annotations for node in detailed.root.walk()))
                    self.assertFalse(any('xml_line' in node.annotations for node in lean.root.walk()))
                    element = lean.one('/Source')
                    notes = element.annotations
                    notes['xml_role'] = 'edited copy'
                    self.assertEqual(element.annotations, {'xml_role': 'element'})
                    flag = lean.one('/Source/Extra_Field/Flag')
                    self.assertEqual(flag.annotations, {'xml_role': 'attribute'})
                self.assertTrue(all(node.source is None for node in lean.root.walk()))
                self.assertTrue(any('Extra_Field' in path for path in source_snapshot(lean)))

    def test_matching_asc_and_xml_exports_use_their_version_and_units_for_both_families(self):
        for family, format, version in (('schematic', 'asc', 46), ('schematic', 'dchxml', 52),
                                       ('pcb', 'asc', 53), ('pcb', 'dipxml', 54)):
            with self.subTest(family=family, format=format):
                source, reference = self.pair(family, format, version, 'mil')
                before = [(p.read_bytes(), p.stat().st_mtime_ns) for p in (source, reference)]
                result, comparison = self.reference_result(source, reference, formats=[format])
                self.assertEqual(comparison['status'], 'clean')
                self.assertEqual(comparison['version'], version)
                self.assertFalse(comparison['model']['counts'])
                self.assertFalse(comparison['serialized']['counts'])
                self.assertEqual(result['results'][0]['version'], version)
                self.assertEqual([(p.read_bytes(), p.stat().st_mtime_ns) for p in (source, reference)], before)

    def test_schematic_placement_angle_grid_is_reported_at_the_format_boundary(self):
        rule = 'schematic-placement-angle-grid'
        document = new_schematic()
        part = add_schematic_part(document, 'Resistor', 'R1')
        part['Angle'] = 90.
        source = self.root / 'right-angle.dch'
        source.write_bytes(serialize(document, format='dch', version=46))
        clean = serialize(read(source), format='asc', version=46)
        grid = clean.replace(b'(Angle 90)', b'(Angle 90.0002)')
        self.assertNotEqual(clean, grid)
        reference = self.root / 'reference.asc'
        reference.write_bytes(grid)

        result, comparison = self.reference_result(source, reference, formats=['asc'],
                                                   sequences=['asc@46,dch@46'], cycles=3)
        self.assertEqual(comparison['model']['accepted'].get(rule), 1)
        self.assertEqual(comparison['serialized']['accepted'].get(rule), 1)
        lane = next(lane for lane in result['results'] if lane['format'] == 'asc')
        self.assertEqual(lane['cycles'][0]['initial']['accepted'].get(rule), 1)
        for cycle in lane['cycles'][1:]:
            self.assertFalse(cycle['stability']['counts'])
            self.assertFalse(cycle['serialized']['counts'])
        mixed, = result['mixed_cycles']
        first, *repeated = mixed['cycles']
        self.assertEqual([step['model']['accepted'].get(rule) for step in first['steps']], [1, 1])
        for cycle in repeated:
            for step in cycle['steps']:
                self.assertFalse(step['model']['counts'])
                self.assertFalse(step['serialized']['counts'])

        options = dict(format='asc', family='schematic', tolerance=0)
        repeated_difference = compare_serializations(grid, clean, **options)
        self.assertTrue(repeated_difference['needs_review'])
        self.assertNotIn(rule, repeated_difference['accepted'])
        for changed in (grid.replace(b'(Angle 90.0002)', b'(Angle 90.0003)'),
                        grid.replace(b'(Orientation 1)', b'(Orientation 2)')):
            self.assertNotEqual(changed, grid)
            difference = compare_serializations(changed, clean, projection=schematic_asc_placement_angle_grid, **options)
            self.assertTrue(difference['needs_review'])
            self.assertNotIn(rule, difference['accepted'])

    def test_schematic_xml_marking_angle_print_requires_the_same_placement_and_marking(self):
        rule = 'schematic-xml-marking-angle-print'
        document = new_schematic()
        add_schematic_part(document, 'Resistor', 'R1')
        root = ET.fromstring(serialize(document, format='dchxml', version=52, report=ConversionReport()))
        marking = root.find('Schematic/Components/Part/NameMarking')
        marking.set('Angle', '1.570796')
        source = self.root / 'printed.dchxml'
        source.write_bytes(ET.tostring(root, encoding='utf-8'))
        reference = self.root / 'editor.dchxml'
        reference.write_bytes(source.read_bytes())
        result, comparison = self.reference_result(source, reference, formats=['dchxml'], cycles=3)
        self.assertEqual(comparison['model']['accepted'].get(rule), 1)
        self.assertEqual(comparison['serialized']['accepted'].get(rule), 1)
        first, *repeat = result['results'][0]['cycles']
        self.assertEqual(first['initial']['accepted'].get(rule), 1)
        for cycle in repeat:
            self.assertFalse(cycle['stability']['counts'])
        exact = deepcopy(root)
        exact.find('Schematic/Components/Part/NameMarking').set('Angle', '1.5707963267948966')
        for path, field, value in (
            ('Schematic/Components/Part/NameMarking', 'Angle', '1.570797'),
            ('Schematic/Components/Part/NameMarking', 'X', '1'),
            ('Schematic/Components/Part', 'Id', '200'),
        ):
            changed = deepcopy(root)
            changed.find(path).set(field, value)
            difference = compare_serializations(ET.tostring(changed), ET.tostring(exact),
                                                format='dchxml', family='schematic', tolerance=0)
            self.assertNotIn(rule, difference['accepted'])
            self.assertTrue(difference['needs_review'])

    def test_schematic_asc_accounts_for_the_calculated_width_of_an_inherited_pen(self):
        def asc(pen, fields):
            return (f'(Schematic (CacheLib (cl_Components (cl_Component (cl_Pattern (cl_Shapes '
                    f'(cl_Shape 2 "N" 0 -0.5 -0.5 0.5 0.5 0 0 "" "" "N" 0 0 0 0 {pen} 0) '
                    f'{fields}))))))').encode()

        rule = 'schematic-asc-inherited-pen-width'
        options = dict(format='asc', family='schematic', tolerance=0, include_differences=True)
        before = asc(0.36, '(cl_Width -1) (cl_Layer 0)')
        after = asc(0.1, '(cl_Width -1) (cl_Layer 0)')
        result = compare_serializations(before, after, **options)
        row, = result['differences']
        self.assertEqual(result['accepted'], {rule: 1})
        self.assertTrue(row['path'].endswith('/cl_Shape[1]/@16'))
        self.assertFalse(result['needs_review'])

        for fields in ('(cl_Layer 0)', '(cl_Width 0.1) (cl_Layer 0)',
                       '(cl_Width -1) (cl_Layer 1)', '(cl_Width -1) (cl_Width -1) (cl_Layer 0)'):
            with self.subTest(fields=fields):
                result = compare_serializations(before, asc(0.1, fields), **options)
                self.assertNotIn(rule, result['accepted'])
                self.assertTrue(result['needs_review'])
        explicit = '(cl_Width 0.36) (cl_Layer 0)'
        result = compare_serializations(asc(0.36, explicit), asc(0.1, explicit), **options)
        self.assertNotIn(rule, result['accepted'])
        self.assertTrue(result['needs_review'])

    def test_schematic_asc_accounts_for_inherited_pen_width_on_a_placed_footprint(self):
        def asc(pen, *, width=-1, layer=0, refdes='T1', hidden_id=8):
            return (f'(Schematic (Components (Part "FET" "{refdes}" (HiddenId {hidden_id}) '
                    f'(Pattern "TO220" (Shapes '
                    f'(Shape 2 "N" 0 -0.5 -0.5 0.5 0.5 0 0 "" "" "N" 0 0 0 0 {pen} 0) '
                    f'(Width {width}) (Layer {layer}))))))').encode()

        rule = 'schematic-asc-inherited-pen-width'
        options = dict(format='asc', family='schematic', tolerance=0, include_differences=True)
        before = asc(0)
        result = compare_serializations(before, asc(0.1), **options)
        row, = result['differences']
        self.assertEqual(result['accepted'], {rule: 1})
        self.assertTrue(row['path'].endswith('/Pattern[1]/Shapes[1]/Shape[1]/@16'))
        self.assertFalse(result['needs_review'])

        for edit in (dict(width=0.1), dict(layer=1), dict(refdes='T2'), dict(hidden_id=9)):
            with self.subTest(edit=edit):
                result = compare_serializations(before, asc(0.1, **edit), **options)
                self.assertNotIn(rule, result['accepted'])
                self.assertTrue(result['needs_review'])

    def test_schematic_asc_legacy_drawing_tie_requires_a_saved_midpoint_and_stability(self):
        source = new_schematic()
        part = add_schematic_part(source, 'Connector', 'J1')
        footprint = part.one('Pattern')
        footprint['Name'] = 'Outline'
        footprint['Width'] = 2.0001
        for kind, vertices in ((0, ()), (2, ((-1.00005, -1.), (1.00005, 1.))),
                               (1, ((.04725, 0.), (.5125, .25))), (0, ())):
            fields = {'Type': kind, 'Locked': False, 'Layer': 0, 'FontName': '', 'VectorFont': True, 'FontSize': 6,
                      'FontScale': 1, 'FontWidth': -1, 'TextShow': 0, 'Width': -1, 'TextAngle': 0, 'TextHorz': 0,
                      'TextVert': 0, 'TextAlign': -1, 'LineSpacing': 1.2, 'AllLayers': False}
            points = RecordInit('Points', children=[('pt', RecordInit('Point', fields={'X': x, 'Y': y}))
                                                   for x, y in vertices])
            footprint.one('Shapes').add('Shape', RecordInit('PatternDrawing', fields=fields,
                                                            children=[('Points_New', points)]))

        data = serialize(source, format='asc', version=46)
        actual = parse(data)
        root = source_document(data, format='asc', family='schematic', retain_source=True)
        tables = root.select(footprint.path+'/Shapes/Points_New')
        first, second = (row.arguments[0] for row in tables[1].children('pt'))
        lower, upper = tables[0].children('pt')
        declaration = root.one(footprint.path+'/Width').arguments[0]
        origin = root.one(footprint.path+'/OriginX').arguments[0]
        self.assertEqual(first.value, Decimal('.0472'))
        path = self.root/'canonical.asc'
        rule = 'schematic-asc-legacy-drawing-grid-tie'

        def compare_reference(*edits, stable=True, revision=31, authored=source):
            text = data.decode('cp1252')
            for value, replacement in sorted(edits, key=lambda edit: edit[0].source.start, reverse=True):
                span = value.source
                text = text[:span.start]+replacement+text[span.end:]
            path.write_bytes(text.encode('cp1252'))
            return Reference.load(path, family='schematic').check(
                data, actual=actual, family='schematic', tolerance=0, source_tolerance=0,
                report=ConversionReport(), include_differences=True, source_model=authored,
                input_delta=model_changes(authored, actual), stable_legacy_schematic=stable,
                input_identity=SimpleNamespace(family='schematic', format='dch', version=revision))

        midpoint = (first, '0.0473')
        result = compare_reference(midpoint)
        for view in ('model', 'serialized'):
            self.assertEqual(result[view]['accepted'], {rule: 1})
            self.assertFalse(result[view]['needs_review'])

        extent_rule = 'schematic-asc-measured-footprint-extent'
        bounds = ((lower.arguments[0], '-1.0001'), (upper.arguments[0], '1.0001'))
        extent = (declaration, '2.0001')
        result = compare_reference(*bounds, extent)
        for view in ('model', 'serialized'):
            self.assertEqual(result[view]['accepted'], {rule: 2, extent_rule: 1})
            self.assertFalse(result[view]['needs_review'])

        wrong_size = source.clone()
        wrong_size.one(footprint.path)['Width'] = 2.0002
        for changed in (compare_reference(*bounds, extent, authored=wrong_size),
                        compare_reference(*bounds, (declaration, '2.0002')),
                        compare_reference(*bounds, extent, (upper.arguments[1], '1.0001'))):
            for view in ('model', 'serialized'):
                self.assertNotIn(extent_rule, changed[view]['accepted'])
                self.assertTrue(changed[view]['needs_review'])

        altered = source.clone()
        altered.one(footprint.path+'/Shapes/Shape[3]/Points_New/pt[1]')['X'] = .04724
        for changed in (compare_reference(midpoint, stable=False), compare_reference(midpoint, revision=40),
                        compare_reference(midpoint, (second, '0.5126')), compare_reference((first, '0.0474')),
                        compare_reference(midpoint, (origin, '0.0001')), compare_reference(midpoint, authored=altered)):
            for view in ('model', 'serialized'):
                self.assertNotIn(rule, changed[view]['accepted'])
                self.assertTrue(changed[view]['needs_review'])

    def test_schematic_asc_accounts_for_unused_vector_caption_font(self):
        source, reference = self.pair(format='asc', version=46)
        clean = reference.read_bytes()
        empty = b'(FontName "")\n          (Name "R1")'
        named = b'(FontName "Tahoma")\n          (Name "R1")'
        self.assertEqual(clean.count(empty), 1)
        changed = clean.replace(empty, named)
        reference.write_bytes(changed)
        rule = 'schematic-asc-vector-caption-font'
        _, match = self.reference_result(source, reference, formats=['asc'], include_differences=True)
        for view in ('model', 'serialized'):
            self.assertEqual(match[view]['accepted'], {rule: 1})
            row, = match[view]['differences']
            self.assertIn('FontName', row['path'])
            self.assertFalse(match[view]['needs_review'])

        for field, replacement in ((b'(MarkingGenerated "Y")', b'(MarkingGenerated "N")'),
                                   (b'(VectorFont "Y")', b'(VectorFont "N")'),
                                   (b'(Name "R1")', b'(Name "R2")')):
            with self.subTest(field=field):
                self.assertIn(field, changed)
                reference.write_bytes(changed.replace(field, replacement))
                _, match = self.reference_result(source, reference, formats=['asc'])
                self.assertEqual(match['status'], 'review')
                for view in ('model', 'serialized'):
                    self.assertNotIn(rule, match[view]['accepted'])

    def test_reference_project_directory_reproduces_exports_and_keeps_default_cycles(self):
        stored_directory = 'D:/Owned project'
        export_directory = 'C:/Export workspace'
        for family, format, version in (('schematic', 'asc', 46), ('pcb', 'dipxml', 54)):
            with self.subTest(family=family):
                source, reference = self.pair(family, format, version, units='mil')
                report = ConversionReport()
                design = read(source, report=report)
                root = design.one('/Schematic' if family == 'schematic' else '/Board')
                root['ProjectDir'] = stored_directory
                native, native_version = ('dch', 46) if family == 'schematic' else ('dip', 54)
                source.write_bytes(serialize(design, format=native, version=native_version, report=report))
                context = export_context(format, family=family, units='mil', project_dir=export_directory)
                reference.write_bytes(serialize(read(source, report=report), format=format, version=version,
                                                context=context, report=report))
                before = [path.read_bytes() for path in (source, reference)]

                default, unmatched = self.reference_result(source, reference, formats=[format], include_differences=True)
                self.assertEqual(unmatched['status'], 'review')
                path, = [change for change in unmatched['model']['differences'] if change['path'].endswith('/ProjectDir')]
                self.assertEqual((path['before'], path['after'], path['accepted_by']),
                                 (export_directory, stored_directory, None))

                configured, matched = self.reference_result(source, reference, formats=[format],
                    reference_project_dirs={reference: export_directory}, include_differences=True)
                self.assertEqual(matched['status'], 'clean')
                self.assertEqual(matched['export_context'], {'project_dir': export_directory})
                self.assertEqual(matched['reference_units'], 'mil')
                self.assertEqual(configured['results'][0]['cycles'], default['results'][0]['cycles'])

                _, different = self.reference_result(source, reference, formats=[format],
                    reference_project_dirs={reference: 'C:/Different workspace'}, include_differences=True)
                self.assertEqual(different['status'], 'review')
                self.assertTrue(any(change['path'].endswith('/ProjectDir') and change['accepted_by'] is None
                                    for change in different['model']['differences']))
                self.assertTrue(different['serialized']['needs_review'])
                self.assertEqual([path.read_bytes() for path in (source, reference)], before)

    def test_reference_project_directory_is_recorded_by_cli(self):
        source, reference = self.pair()
        directory = 'C:/Comparison export'
        context = export_context('dchxml', family='schematic', units='mm', project_dir=directory)
        reference.write_bytes(serialize(read(source), format='dchxml', version=52, context=context))
        output = self.root/'check.json'
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            main([str(source), '--reference', str(reference), '--reference-project-dir', directory,
                  '--format', 'dchxml', '--json', str(output)])
            with self.assertRaises(SystemExit) as missing:
                main([str(source), '--reference-project-dir', directory])
        self.assertEqual(missing.exception.code, 2)
        reference_result, = json.loads(output.read_text())['results'][0]['references']
        self.assertEqual(reference_result['export_context'], {'project_dir': directory})
        self.assertEqual(reference_result['status'], 'clean')

    def test_reference_data_change_is_reported_even_when_our_round_trips_are_stable(self):
        source, reference = self.pair()
        document = read(reference, report=ConversionReport())
        document.one('/Schematic/Components/Part')['Value'] = '22k'
        reference.write_bytes(serialize(document, format='dchxml', version=52, report=ConversionReport()))
        result, comparison = self.reference_result(source, reference, formats=['dchxml'])
        self.assertTrue(result['needs_review'])
        self.assertEqual(comparison['status'], 'review')
        self.assertTrue(comparison['model']['needs_review'])
        self.assertTrue(comparison['serialized']['needs_review'])
        value_change, = [change for change in comparison['model']['examples'] if change['path'].endswith('/Value')]
        self.assertEqual(value_change['input'], '10k')
        self.assertEqual(value_change['input_match'], 'generated')
        self.assertIsNone(value_change['accepted_by'])
        self.assertTrue(all(not step['stability']['needs_review']
                            for step in result['results'][0]['cycles']))

        output = self.root/'review.json'
        with redirect_stdout(io.StringIO()) as messages, redirect_stderr(io.StringIO()):
            status = main([str(source), '--format', 'dchxml', '--reference', str(reference), '--json', str(output)])
        self.assertEqual(status, 1)
        report = json.loads(output.read_text())
        model = report['results'][0]['references'][0]['model']
        self.assertEqual(model['unexplained_input_matches'], {'generated': 1})
        self.assertIn('Input matches among unexplained changes (library output 1).', messages.getvalue())

    def test_reference_input_matches_distinguish_changed_and_missing_facts(self):
        reference = {'/restored': ('text', '', 'original'), '/both_changed': ('text', '', 'tip'),
                     '/removed': ('text', '', 'original'), '/added': ('text', '', 'new')}
        generated = {'/restored': ('text', '', 'edited'), '/both_changed': ('text', '', 'head'),
                     '/removed_from_reference': ('text', '', 'original')}
        original_changes = {'/restored': ('text', '', 'original'), '/both_changed': ('text', '', 'base'),
                            '/removed': ('text', '', 'original')}
        generated_changes = {path: generated[path] for path in ('/restored', '/both_changed')}
        result = compare(reference, generated, tolerance=0, input_delta=(original_changes, generated_changes),
                         include_differences=True)
        self.assertEqual(result['input_matches'], {'generated': 2, 'reference': 2, 'neither': 1})
        self.assertEqual(result['unexplained'], 5)
        rows = {change['path']: change for change in result['differences']}
        self.assertEqual(rows['/both_changed']['input'], 'base')
        self.assertEqual(rows['/added']['input_match'], 'generated')
        self.assertIsNone(rows['/added']['input_type'])
        self.assertEqual(rows['/removed']['input_match'], 'reference')
        compact = compare(reference, generated, tolerance=0, input_delta=(original_changes, generated_changes),
                          projection_rules={'/added': 'example-rule'})
        self.assertEqual(compact['input_matches'], result['input_matches'])
        self.assertEqual(compact['unexplained_input_matches'], {'generated': 1, 'reference': 2, 'neither': 1})
        self.assertEqual(sum(compact['unexplained_input_matches'].values()), compact['unexplained'])

    def test_reference_input_locations_keep_original_reference_targets(self):
        path, target = '/saved/Pad', '/saved/Target'
        result = compare({path: ('reference', '', '/saved/Other')}, {path: ('reference', '', target)},
                         tolerance=0, input_delta=({}, {}), include_differences=True,
                         input_path=lambda path: path.replace('/saved/', '/authored/'))
        row, = result['differences']
        self.assertEqual(row['input_match'], 'generated')
        self.assertEqual(row['input_path'], '/authored/Pad')
        self.assertEqual(row['input_target_path'], '/authored/Target')

    def test_raw_comparison_exposes_data_a_semantic_reader_ignores(self):
        source, reference = self.pair()
        original = reference.read_bytes()
        reference.write_bytes(original.replace(b'<Source ', b'<Source ProbeUnknown="authored" ', 1))

        def blind_reader(data, **options):
            return parse(data.replace(b' ProbeUnknown="authored"', b''), **options)

        with patch('diptracelib.parse', side_effect=blind_reader):
            _, comparison = self.reference_result(source, reference, formats=['dchxml'])
        self.assertEqual(comparison['model']['counts'], {})
        self.assertTrue(comparison['serialized']['needs_review'])
        self.assertEqual(comparison['status'], 'review')
        self.assertTrue(any('ProbeUnknown' in item['path'] for item in comparison['serialized']['examples']))

    def test_pcb_asc_supplier_projection_records_added_blanks_and_keeps_other_changes(self):
        prefix = (b'(Source "DipTrace-PCBN" 53)(Units "mm")'
                  b'(Board (CacheLib (cl_Components (cl_Component (cl_Part "Diode" "D"')
        suffix = b')))))'
        fields = b'(PartNumber "") (Manufacturer "") (Pattern "") (Supplier "") (Currency "")'
        block = b'(Suppliers '+fields+b')'
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True,
                       projection=pcb_asc_serialized_supplier_defaults)
        before = prefix+b'(cl_Enabled "Y")'+suffix
        after = prefix+b'(cl_Enabled "Y")'+block+suffix
        rule = 'pcb-asc-cache-supplier-defaults'

        same = compare_serializations(before, after, **options)
        self.assertEqual(same['accepted'], {rule: 18})
        self.assertFalse(same['needs_review'])
        different = compare_serializations(before, after.replace(b'PartNumber ""', b'PartNumber "X"'), **options)
        self.assertTrue(different['needs_review'])
        self.assertTrue(any(row['path'].endswith('/PartNumber[1]/@0') and row['accepted_by'] is None
                            for row in different['differences']))
        unrelated = compare_serializations(before, after.replace(b'cl_Enabled "Y"', b'ProbeUnknown "Y"'), **options)
        self.assertTrue(unrelated['needs_review'])

    def test_pcb_project_directory_projection_keeps_sibling_reorderings_visible(self):
        prefix = b'<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm"><Board><Settings>'
        suffix = b'</Settings></Board></Source>'
        before = prefix+b'<Markings/><Grid/>'+suffix
        after = prefix+b'<Markings/><Grid/><ProjectDir/>'+suffix
        rule = 'pcb-dip-empty-project-directory'
        proof = {'/Board[1]/ProjectDir': rule}
        options = dict(format='dipxml', family='pcb', tolerance=0, include_differences=True,
                       projection=lambda a, b: pcb_serialized_projection(a, b, proof, {}))
        accepted = compare_serializations(before, after, **options)
        self.assertEqual(accepted['accepted'], {rule: 2, 'pcb-dip-reproduced-default-order': 1})
        self.assertFalse(accepted['needs_review'])
        reordered = compare_serializations(before, after.replace(b'<Markings/><Grid/>', b'<Grid/><Markings/>'), **options)
        change, = [row for row in reordered['differences'] if row['path'].endswith('/Settings[1]/@content')]
        self.assertIsNone(change['accepted_by'])

    def test_pcb_mixed_asc_requires_the_exact_empty_cache_directory(self):
        before = b'(Source "DipTrace-PCBN" 53)(Units "mm")(Board (Enabled Y)(Locked N))'
        directory = b'(CacheLib (cl_Categories 0)(cl_Subfolders 0)(cl_Components\n)(Design_Cache_Specific\n))'
        rule = 'pcb-dip-empty-cache-directory'
        proof = {'/Board[1]/CacheLib[1]/@record': rule}
        options = dict(format='asc', family='pcb', tolerance=0, include_differences=True,
                       projection=lambda a, b: pcb_serialized_projection(a, b, proof, {}))
        saved = before[:-1]+directory+b')'
        accepted = compare_serializations(before, saved, **options)
        self.assertEqual(accepted['accepted'], {rule: 12, 'pcb-dip-reproduced-default-order': 1})
        self.assertFalse(accepted['needs_review'])
        for altered in (saved.replace(b'cl_Categories 0', b'cl_Categories 1'),
                        saved.replace(b'cl_Components\n', b'cl_Components (cl_Component "Authored")\n'),
                        saved.replace(b'(cl_Subfolders 0)', b'(cl_Subfolders 0)(Extension 0)')):
            with self.subTest(altered=altered):
                result = compare_serializations(before, altered, **options)
                self.assertNotIn(rule, result['accepted'])
                self.assertTrue(result['needs_review'])

    def test_unimportable_reference_still_has_a_direct_comparison_and_json_report(self):
        source, reference = self.pair()
        reference.write_bytes(reference.read_bytes().replace(b'<Source ', b'<Source ProbeUnknown="authored" ', 1))
        output = self.root/'check.json'
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            status = main([str(source), '--format', 'dchxml', '--reference', str(reference), '--json', str(output)])
        self.assertEqual(status, 1)
        result = json.loads(output.read_text())
        comparison = result['results'][0]['references'][0]
        self.assertIsNone(comparison['model'])
        self.assertTrue(comparison['model_error'])
        self.assertTrue(comparison['serialized']['needs_review'])
        failure, = [notice for notice in result['notices'] if notice['rule'] == 'import-failed']
        self.assertEqual((failure['file'], failure['format']), (str(reference), 'dchxml'))
        self.assertEqual(failure['recoverability'], '')
        coverage, = result['reference_coverage']
        self.assertEqual((coverage['supplied'], coverage['model_checked'], coverage['serialized_checked'],
                          coverage['model_import_errors']), (1, 0, 1, 1))

    def test_truncated_reference_keeps_healthy_comparisons_and_reports_changed_bytes(self):
        source, complete = self.pair()
        truncated = self.root/'truncated.dchxml'
        truncated.write_bytes(complete.read_bytes().replace(b'</Source>', b'<Truncated', 1))
        output = self.root/'check.json'
        with redirect_stdout(io.StringIO()) as messages, redirect_stderr(io.StringIO()) as errors:
            code = main([str(source), '--reference', str(truncated), '--reference', str(complete),
                         '--cycle', 'dchxml@52,dch@46', '--json', str(output), '--all-differences'])
        self.assertEqual(code, 1)
        self.assertIn('invalid DCHXML', errors.getvalue())
        self.assertIn('Completed 1 model and 1 serialized comparisons.', messages.getvalue())
        result = json.loads(output.read_text())
        lane, = result['results']
        damaged, healthy = lane['references']
        self.assertEqual((damaged['path'], damaged['status']), (str(truncated), 'review'))
        self.assertTrue(damaged['model_error'])
        self.assertIn('invalid DCHXML', damaged['serialized_error'])
        self.assertIsNone(damaged['model'])
        self.assertIsNone(damaged['serialized'])
        fallback = damaged['byte_fallback']
        self.assertGreater(fallback['unexplained'], 0)
        self.assertEqual(fallback['unexplained'], len(fallback['differences']))
        self.assertTrue(all(row['before_range'] and row['after_range'] and row['accepted_by'] is None
                            for row in fallback['differences']))
        self.assertEqual((healthy['path'], healthy['status']), (str(complete), 'clean'))
        self.assertFalse(healthy['serialized']['counts'])
        coverage = result['reference_coverage'][0]
        self.assertEqual({name: coverage[name] for name in ('supplied', 'model_checked', 'serialized_checked',
                                                            'model_import_errors', 'serialized_errors', 'byte_fallbacks')},
                         dict(supplied=2, model_checked=1, serialized_checked=1, model_import_errors=1,
                              serialized_errors=1, byte_fallbacks=1))
        self.assertEqual(len(result['mixed_cycles'][0]['cycles']), 3)

    def test_multiple_references_infer_formats_and_keep_version_profiles_separate(self):
        source, older = self.pair(version=46)
        older = older.rename(self.root/'older.xml')
        _, newer = self.pair(version=52)
        result, _ = check_file(source, formats=['dch'], references=[older, newer], sequences=['dch@46,dchxml@51'],
                               report=ConversionReport())
        self.assertEqual([(lane['format'], lane['version']) for lane in result['results']],
                         [('dch', 46), ('dchxml', 46), ('dchxml', 52)])
        self.assertTrue(all(item['status'] == 'clean' for lane in result['results'] for item in lane['references']))
        self.assertEqual([(row['format'], row['version'], row['supplied']) for row in result['reference_coverage']],
                         [('dch', 46, 0), ('dchxml', 46, 1), ('dchxml', 52, 1), ('dchxml', 51, 0)])

    def test_unavailable_reference_headers_keep_the_other_checks(self):
        source, complete = self.pair()
        missing = self.root/'missing.dchxml'
        unknown = self.root/'unknown.dchxml'
        unknown.write_text('Some text', encoding='utf-8')
        no_units = self.root/'no-units.dchxml'
        no_units.write_bytes(complete.read_bytes().replace(b' Units="mm"', b'', 1))
        no_asc_units = self.root/'no-units.asc'
        written = serialize(read(source), format='asc', version=46, report=ConversionReport())
        no_asc_units.write_bytes(written.replace(b'(Units "mm")', b'', 1))
        output = self.root/'check.json'
        with redirect_stdout(io.StringIO()) as messages, redirect_stderr(io.StringIO()) as errors:
            code = main([str(source), '--reference', str(missing), '--reference', str(unknown),
                         '--reference', str(no_units), '--reference', str(no_asc_units), '--reference', str(complete),
                         '--cycle', 'dchxml@52,dch@46', '--json', str(output), '--all-differences'])
        self.assertEqual(code, 1)
        self.assertIn('Completed 1 model and 1 serialized comparisons.', messages.getvalue())
        self.assertTrue(all(str(path) in errors.getvalue() for path in (missing, unknown, no_units, no_asc_units)))
        result = json.loads(output.read_text())
        self.assertTrue(result['needs_review'])
        self.assertEqual(len(result['mixed_cycles'][0]['cycles']), 3)
        lane, = result['results']
        healthy, = lane['references']
        self.assertEqual((healthy['path'], healthy['status']), (str(complete), 'clean'))
        absent, unidentifiable, invalid, invalid_asc = result['unavailable_references']
        self.assertEqual((absent['path'], absent['error']['type']), (str(missing), 'FileNotFoundError'))
        self.assertEqual(unidentifiable['path'], str(unknown))
        self.assertNotIn('format', unidentifiable)
        self.assertEqual((invalid['path'], invalid['format'], invalid['version']),
                         (str(no_units), 'dchxml', '5.3.5.1'))
        self.assertIn('display units', invalid['error']['message'])
        self.assertEqual((invalid_asc['path'], invalid_asc['format'], invalid_asc['version']),
                         (str(no_asc_units), 'asc', 46))
        self.assertIn('Units', invalid_asc['error']['message'])

    def test_report_cannot_replace_a_reference_including_a_hard_link_alias(self):
        source, reference = self.pair()
        alias = self.root/'alias.json'
        alias.hardlink_to(reference)
        before = reference.read_bytes()
        for output in (reference, alias):
            with self.subTest(output=output), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as stopped:
                main([str(source), '--reference', str(reference), '--json', str(output)])
            self.assertEqual(stopped.exception.code, 2)
            self.assertEqual(reference.read_bytes(), before)

    def test_wrong_family_and_unsupported_reference_version_are_explicit_failures(self):
        source, reference = self.pair('pcb', 'dipxml', 54)
        schematic = self.root/'source.dch'
        schematic.write_bytes(serialize(new_schematic(), format='dch', report=ConversionReport()))
        with self.assertRaisesRegex(ValueError, 'reference family'):
            check_file(schematic, references=[reference], report=ConversionReport())
        reference.write_bytes(reference.read_bytes().replace(b'4.3.0.5', b'4.3.0.3'))
        with self.assertRaisesRegex(ValueError, 'no output schema'):
            check_file(source, references=[reference], report=ConversionReport())

    def test_explicit_version_must_match_the_reference(self):
        source, reference = self.pair(version=52)
        with self.assertRaisesRegex(ValueError, 'does not match reference'):
            check_file(source, formats=['dchxml'], version=46, references=[reference], report=ConversionReport())

    def test_native_reference_uses_its_recorded_schema_for_model_comparison(self):
        source = self.root/'design.dchxml'
        reference = self.root/'saved.dch'
        source.write_bytes(serialize(new_schematic(), format='dchxml', version=46, report=ConversionReport()))
        original = read(source, report=ConversionReport())
        reference.write_bytes(serialize(original, format='dch', version=47, report=ConversionReport()))
        result, _ = check_file(source, formats=['dch'], references=[reference], report=ConversionReport())
        lane, = result['results']
        saved, = lane['references']
        self.assertEqual((lane['format'], lane['version'], saved['reference_version']), ('dch', 47, 47))
        self.assertEqual(saved['status'], 'clean')
        self.assertTrue(saved['bytes_equal'])
        self.assertEqual(saved['serialized']['counts'], {})

    def test_native_reference_reports_bytes_that_the_model_reader_discards(self):
        source, _ = self.pair()
        reference = self.root/'saved.dch'
        original = read(source, report=ConversionReport())
        data = serialize(original, format='dch', version=46, report=ConversionReport())
        extension = b'\xff\x01\x02'
        reference.write_bytes(data+extension)

        def blind_reader(data, **options):
            return parse(data.removesuffix(extension), **options)

        with patch('diptracelib.parse', side_effect=blind_reader):
            _, saved = self.reference_result(source, reference, formats=['dch'], include_differences=True)
        self.assertEqual(saved['model']['counts'], {})
        self.assertEqual(saved['status'], 'review')
        difference, = saved['serialized']['differences']
        self.assertEqual(difference['before_range'], (len(data), len(data)+len(extension)))
        self.assertEqual(difference['after_range'], (len(data), len(data)))
        self.assertIsNone(difference['accepted_by'])

    def test_binary_spans_cover_disjoint_changes_and_preserve_common_suffixes(self):
        before, after = b'0123456789', b'01XX45Y789'
        brief = compare_binary(before, after, examples=1)
        self.assertEqual(brief['counts'], {'binary-content': 2})
        self.assertEqual(len(brief['examples']), 1)
        complete = compare_binary(before, after, include_differences=True)
        self.assertEqual([item['before_range'] for item in complete['differences']], [(2, 4), (6, 7)])
        self.assertEqual([item['after_range'] for item in complete['differences']], [(2, 4), (6, 7)])
        added = compare_binary(b'abc', b'aXYbc', include_differences=True)
        span, = added['differences']
        self.assertEqual((span['before_range'], span['after_range']), ((1, 1), (1, 3)))

    def test_format_aliases_do_not_repeat_the_same_conversion(self):
        source, reference = self.pair()
        result, _ = check_file(source, formats=['.DCHXML', 'dchxml'], references=[reference], report=ConversionReport())
        self.assertEqual(len(result['results']), 1)
        self.assertEqual(len(result['results'][0]['references']), 1)
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            status = main([str(source), '--format', '.DCHXML', '--format', 'dchxml',
                           '--version', '52', '--reference', str(reference)])
        self.assertIn(status, (0, 1))


class SourceComparisonTests(unittest.TestCase):
    def facts(self, text):
        return source_snapshot(source_document(text.encode(), format='dchxml', family='schematic'))

    def test_streamed_paths_keep_lexical_ordinals_attributes_arguments_and_unknown_content(self):
        bodies = (
            ('asc', (b'(Repeated '+b' '.join(str(i).encode() for i in range(12))+b') ')*12),
            ('dchxml', b'<Source Type="DipTrace-Schematic" Version="5.3.5.1" Units="mm">'
             b'<!-- note --><Comment>authored</Comment><?probe preserved?>'
             + b'<Repeated unknown="yes">before<unknown>child</unknown>after</Repeated>'*12 + b'</Source>'))
        for format, data in bodies:
            with self.subTest(format=format):
                document = source_document(data, format=format, family='schematic')
                expected = source_snapshot(document)
                rows = list(source_rows(document))
                self.assertEqual(rows, sorted(expected.items()))
                self.assertEqual(len(rows), len(dict(rows)))
                self.assertEqual(compare_ordered(iter(rows), iter(rows), tolerance=0)['counts'], {})
                self.assertTrue(any('[12]' in key for key, value in rows))
                if format == 'asc':
                    self.assertTrue(any(key.endswith('/@10') for key, value in rows))
                else:
                    parent = '/Source[1]/Repeated[12]'
                    self.assertEqual(expected[parent+'/unknown[1]/@0'][2], 'yes')
                    self.assertEqual(expected[parent+'/unknown[2]/@0'][2], 'child')
                    self.assertEqual(expected[parent+'/@content'][2],
                                     (('value', 0), ('element', 'unknown'), ('value', 1)))
                    self.assertEqual(expected['/Source[1]/Comment[1]/@0'][2], 'authored')
                    self.assertEqual(expected['/Source[1]/@xml-processing-instruction[1]'][2][0], 2)

    def test_indexed_asc_preserves_order_values_and_lexical_addresses(self):
        records = '(Extra -0.003% (pt 1 2) Symbol.Name (pt 3 4)) '*12
        samples = (
            ('utf-8', ('(Library "Ω" '+records+') ()\n').encode('utf-8-sig'), 'Ω'),
            ('cp1252', b'(Library\xa0"\x80\x81"\x1c'+records.encode('ascii')+b') (\xa0)\x1f', '€\x81'),
        )
        for encoding, data, text in samples:
            with self.subTest(encoding=encoding):
                eager = asc.load_source(data, library=True, retain_source=False)
                indexed = asc.load_indexed_source(data, library=True)
                self.assertEqual(list(source_rows(indexed)), list(source_rows(eager)))
                self.assertEqual(indexed.root.child('Library').values, (text,))
                path = '/Library[1]/Extra[12]/pt[2]'
                point = indexed.one(path)
                self.assertIs(point.parent.children('pt')[1], point)
                self.assertEqual(point.path, path)
                self.assertEqual(point.parent.arguments, eager.one(path).parent.arguments)

        invalid_cases = (
            ('(Library (Extra 1)', 'unclosed ASC element'),
            ('(Library "unfinished)', 'invalid ASC token at character 9'),
            ('(Library "', 'unterminated string at character 9'),
            ('(Library) _)', 'value outside an ASC element at character 10'),
        )
        for invalid, message in invalid_cases:
            with self.subTest(invalid=invalid):
                for data in (invalid, invalid.encode('ascii')):
                    for load in (asc.load_source, asc.load_indexed_source):
                        with self.assertRaisesRegex(ValueError, message):
                            load(data, library=True)

    def test_indexed_asc_wide_words_preserve_scalar_and_record_dispatch(self):
        data = b'(Library "before" (Item -0.5%) "between" (Item 2) "after")'
        normal = asc.load_indexed_source(data, library=True)
        with patch.object(asc, '_syntax_end', return_value=2**31):
            wide = asc.load_indexed_source(data, library=True)
        self.assertEqual(list(source_rows(wide)), list(source_rows(normal)))
        self.assertEqual(wide.root.child('Library').children('Item')[1].path, '/Library[1]/Item[2]')

    def test_indexed_asc_preserves_extended_record_names_and_ordinals(self):
        data = (b'(Library "before" (Alpha 0) (Beta 1) (Gamma 2) (Delta 3) (Epsilon 4) '
                b'(Item (pt -1.25%) (pt 2) (pt 3) (pt 4) (Extra Symbol)) "after")')
        expected = list(source_rows(asc.load_source(data, library=True)))
        for kind_bits in (3, 29):
            with self.subTest(kind_bits=kind_bits):
                with patch.object(asc, '_INDEX_KIND_BITS', kind_bits):
                    indexed = asc.load_indexed_source(data, library=True)
                self.assertEqual(list(source_rows(indexed)), expected)
                fourth = indexed.one('/Library[1]/Item[1]/pt[4]')
                self.assertEqual(fourth.values, (4,))
                self.assertIs(fourth.parent.children('pt')[3], fourth)

    def test_xml_attribute_order_indentation_and_numeric_spelling_are_ignored(self):
        a = '<Source Type="DipTrace-Schematic" Version="5.3.5.1" Units="mm"><Point X="1.00" Y="2"/></Source>'
        b = '<Source Units="mm" Version="5.3.5.1" Type="DipTrace-Schematic">\n<Point Y="2.0" X="1"/>\n</Source>'
        self.assertEqual(self.facts(a), self.facts(b))

    def test_xml_metadata_changes_are_visible_without_renumbering_design_elements(self):
        prefix = '<Source Type="DipTrace-Schematic" Version="5.3.5.1" Units="mm">'
        a = self.facts(prefix+'<!-- note --><Comment>authored</Comment><?probe original?></Source>')
        b = self.facts(prefix+'<Comment>authored</Comment><!-- note --><?probe changed?></Source>')
        result = compare(a, b, tolerance=0, include_differences=True)
        comment, instruction = result['differences']
        self.assertEqual(comment['path'], '/Source[1]/@xml-comment[1]')
        self.assertEqual((comment['before'], comment['after']), ((0, ' note '), (1, ' note ')))
        self.assertEqual(comment['accepted_by'], 'xml-comment-presentation')
        self.assertEqual(instruction['path'], '/Source[1]/@xml-processing-instruction[1]')
        self.assertIsNone(instruction['accepted_by'])
        self.assertEqual(result['unexplained'], 1)

    def test_xml_comment_addition_and_removal_are_both_reported(self):
        prefix = b'<Source Type="DipTrace-Schematic" Version="5.3.5.1" Units="mm">'
        plain = prefix+b'<Comment>authored</Comment></Source>'
        annotated = prefix+b'<!-- note --><Comment>authored</Comment></Source>'
        for before, after, direction in ((plain, annotated, 'added'), (annotated, plain, 'removed')):
            with self.subTest(direction=direction):
                result = compare_serializations(before, after, format='dchxml', family='schematic',
                                                tolerance=0, include_differences=True)
                self.assertEqual(result['counts'], {direction: 1})
                self.assertEqual(result['accepted'], {'xml-comment-presentation': 1})
                self.assertFalse(result['bytes_equal'])

    def test_empty_records_and_child_order_remain_visible(self):
        prefix = '<Source Type="DipTrace-Schematic" Version="5.3.5.1" Units="mm">'
        a = self.facts(prefix+'<First/><Second/></Source>')
        for body in ('<First/>', '<Second/><First/>'):
            with self.subTest(body=body):
                self.assertTrue(compare(a, self.facts(prefix+body+'</Source>'), tolerance=0)['needs_review'])

    def test_optional_footprint_collections_are_detected_and_accounted_for(self):
        options = dict(format='libxml', family='pattern', tolerance=0, include_differences=True)
        opening = b'<Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mm"><Patterns><Pattern>'
        closing = b'</Pattern></Patterns></Library>'
        without = opening+b'<Name>Package</Name><Origin X="0" Y="0"/>'+closing
        for kind in (b'Pads', b'Shapes', b'Holes', b'Dimensions'):
            with self.subTest(kind=kind):
                empty = b'<'+kind+b'/>'
                optional = without.replace(b'<Origin', empty+b'<Origin')
                for before, after in ((optional, without), (without, optional)):
                    result = compare_serializations(before, after, **options)
                    self.assertFalse(result['bytes_equal'])
                    self.assertEqual(len(result['differences']), 3)
                    self.assertEqual(result['accepted'], {'xml-empty-footprint-collection': 3})
                    self.assertFalse(result['needs_review'])
        populated = without.replace(b'<Origin', b'<Holes><Hole Id="3" X="0" Y="0"/></Holes><Origin')
        result = compare_serializations(populated, without, **options)
        self.assertTrue(result['needs_review'])
        self.assertEqual(result['accepted'], {})
        marked = without.replace(b'<Origin', b'<Holes Unknown="authored"/><Origin')
        result = compare_serializations(marked, without, **options)
        self.assertTrue(result['needs_review'])
        self.assertEqual(result['accepted'], {})
        reordered = opening+b'<Origin X="0" Y="0"/><Holes/><Name>Package</Name>'+closing
        result = compare_serializations(reordered, without, **options)
        self.assertTrue(result['needs_review'])
        self.assertEqual(result['accepted'], {'xml-empty-footprint-collection': 2})

    def test_reference_tolerance_does_not_hide_integer_changes(self):
        before = {'id': ('serialized-number', '', 1), 'x': ('serialized-number', '', Decimal('1.0'))}
        after = {'id': ('serialized-number', '', 2), 'x': ('serialized-number', '', Decimal('1.001'))}
        result = compare(before, after, tolerance=Decimal('.01'))
        self.assertEqual(result['counts'], {'data': 1, 'rounding': 1})

    def test_top_level_asc_record_order_remains_visible(self):
        before = source_snapshot(source_document(b'(First) (Second)', format='asc', family='schematic'))
        after = source_snapshot(source_document(b'(Second) (First)', format='asc', family='schematic'))
        self.assertTrue(compare(before, after, tolerance=0)['needs_review'])


if __name__ == '__main__':
    unittest.main()
