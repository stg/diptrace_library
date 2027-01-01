"""Portable editing and conversion checks over the native Python API."""

from decimal import Decimal
from importlib.util import find_spec
from itertools import product
from pathlib import Path
import re
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch
import warnings
from xml.etree import ElementTree


def component_with_symbol_groups(api):
    library = api.component
    design = library.new_library()
    entry = design.one('/Library/Components').add('Component', library.new_component('Three groups', 'U'))
    part = entry.one('Parts/Part')
    for index in range(3):
        x = index * 7.62
        group = part.child('Groups').add('pt', api.RecordInit('PatternLocalGroup', fields={'Enabled': True}))
        pin = part.child('Pins').add('Pin', library.new_pin())
        pin.update({'X': x, 'Name': str(index + 1), 'Group': group})
        drawing = part.child('Shapes').add('Shape', library.new_drawing(1))
        drawing['Group'] = group
        for y in (0., 3.81):
            drawing.child('Points_New').add('pt', api.RecordInit('Point', fields={'X': x, 'Y': y}))
    return design, part


@unittest.skipUnless(find_spec('diptracelib._diptrace_native') is not None, 'native extension is not built')
class NativeApiTests(unittest.TestCase):
    def test_component_editor_unallocated_footprints_keep_independent_settings(self):
        from diptracelib import native_api as api

        def fixed(ticks):
            return (1_000_000_000 + ticks).to_bytes(4, 'big')

        def encoded_placeholder(library, format, initialized, extents):
            saved = api.serialize(library, format=format)
            if format == 'eli':
                # The two extents precede the unset pad dimensions.
                pad_size = fixed(-10_000 if initialized else 0) * 2
                dims = fixed(1) * 2 + pad_size
                self.assertEqual(saved.count(dims), 1)
                return saved.replace(dims, b''.join(fixed(ticks) for ticks in extents) + pad_size)
            head, pattern = saved.split(b'(Pattern ""', 1)
            for name, ticks in zip((b'Width', b'Height'), extents, strict=True):
                extent = b'(' + name + b' 0.0001)'
                self.assertEqual(pattern.count(extent), 1)
                value = str(Decimal(ticks).scaleb(-4)).encode('ascii')
                pattern = pattern.replace(extent, b'(' + name + b' ' + value + b')')
            return head + b'(Pattern ""' + pattern

        values = {('Pattern', 'LockProperties'): True, ('Pattern', 'Name_Description'): 'Saved footprint description',
                  ('Pattern/Model3D', 'NoSearch'): True}
        unallocated = ((-199_950_000, -199_950_000), (1, 1))
        extent_pairs = (*unallocated, (-199_950_000, 1), (1, 2))
        for field, format, initialized, extents in product(
                (None, *values, 'Disabled hole'), ('eli', 'asc'), (False, True), extent_pairs):
            with self.subTest(field=field, format=format, initialized=initialized, extents=extents):
                library = api.component.new_library()
                owner = library.one('/Library/Components').add('Component', api.component.new_component('Device', 'U'))
                owner.one('Parts/Part').update({'LockProperties': True, 'Origin_X': 4.25})
                footprint = owner.add('Pattern', api.component.new_pattern())
                footprint.update({'OriginCross': False, 'OriginCircle': False, 'OriginCommon': 0,
                                  'Mounting': 0, 'Pattern_CategoryIndex': 0})
                if initialized:
                    footprint.update({'PadWidth': -1., 'PadHeight': -1., 'PadHole': -1., 'PadHoleH': -1.})
                else:
                    footprint.update({'CustomSwell_New': 0., 'CustomShrink_New': 0., 'PadMask_Percent': 0.,
                                      'PadMask_EdgeGap': 0., 'PadMask_SegmentGap': 0., 'PadMask_SegmentSide': 0.})
                model = footprint.one('Model3D')
                model['AutoColor'] = 0
                model.one('Zoom').update({'X': 0., 'Y': 0., 'Z': 0.})
                if field in values:
                    path, name = field
                    owner.one(path)[name] = values[field]
                elif field == 'Disabled hole':
                    footprint.one('Holes').add('Hole', api.RecordInit('LibraryHole', fields={
                        'Enabled': False, 'Locked': False, 'X': 1., 'Y': 2., 'Diam': 3., 'HoleDiam': 2.}))

                imported = api.parse(encoded_placeholder(library, format, initialized, extents))
                for target in ('eli', 'asc', None) if extents in unallocated else (None,):
                    entry = imported.one('/Library/Components/Component')
                    self.assertTrue(entry.one('Parts/Part')['LockProperties'])
                    self.assertEqual(entry.one('Parts/Part')['Origin_X'], 4.25)
                    self.assertEqual(bool(entry.select('Pattern')), field is not None or extents not in unallocated)
                    if field in values:
                        path, name = field
                        self.assertEqual(entry.one(path)[name], values[field])
                    elif field == 'Disabled hole':
                        self.assertEqual(entry.one('Pattern/Holes/Hole')['Diam'], 3.)
                    if target is not None:
                        imported = api.parse(api.serialize(imported, format=target))

    def test_inch_xml_arc_footprints_keep_their_frame_on_repeat_saves(self):
        from diptracelib import native_api as api

        patterns = api.pattern.new_library('Arc footprints')
        standalone = patterns.one('/Library/Patterns').add('Pattern', api.pattern.new_pattern('Two arcs'))
        components = api.component.new_library('Arc components')
        entry = components.one('/Library/Components').add('Component', api.component.new_component('Arc device', 'U'))
        attached = entry.add('Pattern', api.component.new_pattern('Two arcs'))
        arcs = (
            ((-8.97, -2.83), (8.97 - .065, -2.83 - 34 / 240), (8.97, -2.83)),
            ((-8.97, 11.67), (8.97 - .155, 11.7825), (8.97, 11.67)),
        )
        for document, footprint, fmt in ((patterns, standalone, 'libxml'), (components, attached, 'elixml')):
            with self.subTest(format=fmt):
                for arc in arcs:
                    drawing = footprint.one('Shapes').add('Shape', api.pattern.new_drawing(6))
                    for x, y in arc:
                        drawing.one('Points_New').add('pt', api.RecordInit('Point', fields={'X': x, 'Y': y}))
                context = api.export_context(fmt, units='inch')
                options = dict(format=fmt, version='4.3.0.5', context=context)
                data = api.serialize(document, **options)
                reopened = api.parse(data)
                saved = reopened.one(footprint.path)
                bounds = api.pattern_bounds(saved)
                self.assertAlmostEqual(bounds.top + bounds.bottom, 0., places=10)
                for (x, y), point in zip((p for arc in arcs for p in arc), saved.select('Shapes/Shape/Points_New/pt'), strict=True):
                    self.assertAlmostEqual(point['X'] - saved['OriginX'], x, places=11)
                    self.assertAlmostEqual(point['Y'] - saved['OriginY'], y, places=11)
                data = api.serialize(reopened, **options)
                for _ in range(3):
                    next_data = api.serialize(api.parse(data), **options)
                    self.assertEqual(next_data, data)
                    data = next_data

    def test_standalone_asc_reads_normalized_polygon_points(self):
        from diptracelib import native_api as api

        patterns = api.pattern.new_library('Patterns')
        standalone = patterns.one('/Library/Patterns').add('Pattern', api.pattern.new_pattern('Physical'))
        components = api.component.new_library('Components')
        entry = components.one('/Library/Components').add('Component', api.component.new_component('Device', 'U'))
        attached = entry.add('Pattern', api.component.new_pattern('Physical'))
        for family, document, footprint, old_name in (
            ('pattern', patterns, standalone, 'Points'), ('component', components, attached, 'Point'),
        ):
            with self.subTest(family=family):
                drawing = footprint.one('Shapes').add('Shape', api.pattern.new_drawing(8))
                for x, y in ((0., 0.), (8., 0.), (0., 4.)):
                    drawing.one('Points_New').add('pt', api.RecordInit('Point', fields={'X': x, 'Y': y}))
                dimension = footprint.one('Dimensions').add('Dimension', api.pattern.new_dimension())
                dimension['Attachment1'] = drawing.one('Points_New/pt[3]')
                wire = api.serialize(document, format='asc')
                source = api.parse_source(wire).one(footprint.path).one('Shapes')
                old = source.one(old_name).source
                current = source.one('Points_New').source
                data = wire.decode('utf-8-sig')

                def verify(raw, expected):
                    reopened = api.parse(raw.encode(), format='asc', report=api.ConversionReport())
                    pattern = reopened.one(footprint.path)
                    physical = pattern.one('Shapes/Shape')
                    self.assertEqual([(point['X'] - pattern['OriginX'], point['Y'] - pattern['OriginY'])
                                      for point in physical.select('Points_New/pt')], expected)
                    self.assertEqual(pattern.one('Dimensions/Dimension').target('Attachment1'), physical.one('Points_New/pt[3]'))
                    first = api.serialize(reopened, format='asc')
                    self.assertEqual(api.serialize(api.parse(first), format='asc'), first)

                original = [(0., 0.), (8., 0.), (0., 4.)]
                verify(data[:current.start] + data[current.end:], original)
                changed = f'({old_name} (pt -0.25 -0.5) (pt 0.5 -0.5) (pt -0.5 0.5))'
                verify(data[:old.start] + changed + data[old.end:], original)
                verify(data[:old.start] + data[old.end:current.end] + '\n' + changed + data[current.end:],
                       [(2., 0.), (8., 0.), (0., 4.)])

    def test_xml_pad_styles_reopen_exact_mask_defaults_and_preserve_explicit_settings(self):
        from diptracelib import native_api as api

        patterns = api.pattern.new_library('Patterns')
        standalone = patterns.one('/Library/Patterns').add('Pattern', api.pattern.new_pattern('Physical'))
        components = api.component.new_library('Components')
        entry = components.one('/Library/Components').add('Component', api.component.new_component('Device', 'U'))
        attached = entry.add('Pattern', api.component.new_pattern('Physical'))
        board = api.pcb.new_document()
        placed = board.one('/Board/Components').add('Component', api.pcb.new_component('Connector', 'J1')).one('Pattern')
        placed['Name'] = 'Physical'

        defaults = {'PadMask_Percent': 50., 'PadMask_EdgeGap': .9, 'PadMask_SegmentGap': .6,
                    'PadMask_SegmentSide': 3., 'CustomSwell_New': -1000., 'CustomShrink_New': -1000.}
        for format, document, footprint, factory in (
            ('libxml', patterns, standalone, api.pattern.new_pad),
            ('elixml', components, attached, api.component.new_pad),
            ('dipxml', board, placed, api.pcb.new_pad),
        ):
            footprint.update(defaults)
            pads = footprint.one('Pads')
            regular = pads.add('Pad', factory('1'))
            regular.update(defaults)
            custom = pads.add('Pad', factory('2', x=9.))
            custom.update({**defaults, 'PadMask_EdgeGap': 1.5, 'CustomSwell_New': 0., 'DisableTopPaste': 3})
            tables = custom.select('PadMask_TopSegments')
            segments = tables[0] if tables else custom.add('PadMask_TopSegments', api.RecordInit('PasteSegments'))
            segments.add('pt', api.RecordInit('PasteSegment', fields={'X1': -1.5, 'Y1': -.75, 'X2': 1.5, 'Y2': .75}))

            for version in api.format_capabilities(format).write_versions:
                for units in ('mm', 'mil', 'inch'):
                    with self.subTest(format=format, version=version, units=units):
                        report = api.ConversionReport()
                        context = api.export_context(format, units=units)
                        current = document
                        for _ in range(2):
                            wire = api.serialize(current, format=format, version=version, context=context, report=report)
                            masks = ElementTree.fromstring(wire).findall('.//PadStyle/MaskPaste')
                            self.assertEqual(len(masks), 1)
                            self.assertEqual(masks[0].get('TopPaste'), 'Segments')
                            self.assertEqual(float(masks[0].get('CustomSwell')), 0.)
                            current = api.parse(wire, report=report)
                            saved = current.one(footprint.path)
                            first, second = saved.select('Pads/Pad')
                            for owner in (saved, first):
                                self.assertEqual({name: owner[name] for name in defaults}, defaults)
                            self.assertAlmostEqual(second['PadMask_EdgeGap'], 1.5)
                            self.assertEqual((second['CustomSwell_New'], second['DisableTopPaste']), (0., 3))
                            rectangle = second.one('PadMask_TopSegments/pt')
                            for field, value in {'X1': -1.5, 'Y1': -.75, 'X2': 1.5, 'Y2': .75}.items():
                                self.assertAlmostEqual(rectangle[field], value)

    def test_standalone_positional_formats_preserve_disabled_hole_data(self):
        from diptracelib import native_api as api

        patterns = api.pattern.new_library('Patterns')
        standalone = patterns.one('/Library/Patterns').add('Pattern', api.pattern.new_pattern('Physical'))
        components = api.component.new_library('Components')
        entries = components.one('/Library/Components')
        entry = entries.add('Component', api.component.new_component('Device', 'U'))
        attached = entry.add('Pattern', api.component.new_pattern('Physical'))
        unnamed = entries.add('Component', api.component.new_component('Only a disabled hole', 'H')).add(
            'Pattern', api.component.new_pattern(''))
        unnamed.child('Holes').add('Hole', api.RecordInit('LibraryHole', fields={
            'Enabled': False, 'Locked': False, 'X': 20., 'Y': 30., 'Diam': 6., 'HoleDiam': 3.}))
        for binary, document, footprint in (('lib', patterns, standalone), ('eli', components, attached)):
            holes = footprint.child('Holes')
            group = footprint.child('Pattern_Groups').add('pt', api.pattern.new_group())
            disabled = holes.add('Hole', api.RecordInit('LibraryHole', fields={
                'Enabled': False, 'Locked': True, 'X': 30., 'Y': 50., 'Diam': 9., 'HoleDiam': 4.}))
            disabled['Group'] = group
            live = holes.add('Hole', api.RecordInit('LibraryHole', fields={
                'Enabled': True, 'Locked': False, 'X': 12., 'Y': 18., 'Diam': 6., 'HoleDiam': 3.}))
            dimension = footprint.child('Dimensions').add('Dimension', api.pattern.new_dimension())
            dimension.update({'Attachment1': live, 'Anchor1': 0})

            outputs = [('asc', None)] + [(binary, version) for version in api.format_capabilities(binary).write_versions]
            for format, version in outputs:
                with self.subTest(format=format, binary=binary, version=version):
                    data = api.serialize(document, format=format, version=version)
                    if format == 'asc':
                        saved = api.parse_source(data).one(footprint.path)
                        self.assertEqual(len(saved.select('Holes/Hole')), 4)
                        self.assertEqual([row.values for row in saved.select('Layers/Layer[3]/Holes/pt')], [(2,)])
                    reopened = api.parse(data)
                    physical = reopened.one(footprint.path)
                    saved_disabled, saved_live = physical.select('Holes/Hole')
                    self.assertFalse(saved_disabled['Enabled'])
                    self.assertTrue(saved_disabled['Locked'])
                    self.assertEqual((saved_disabled['Diam'], saved_disabled['HoleDiam']), (9., 4.))
                    self.assertEqual((saved_disabled['X'] - saved_live['X'], saved_disabled['Y'] - saved_live['Y']), (18., 32.))
                    self.assertEqual(saved_disabled.target('Group'), physical.one('Pattern_Groups/pt'))
                    self.assertEqual(reopened.one(dimension.path).target('Attachment1'), saved_live)
                    if binary == 'eli':
                        only_hole, = reopened.one(unnamed.path).select('Holes/Hole')
                        self.assertFalse(only_hole['Enabled'])
                        self.assertEqual((only_hole['X'], only_hole['Y']), (20., 30.))

    def test_standalone_xml_projects_disabled_holes_without_rebinding_dimensions(self):
        from diptracelib import native_api as api

        patterns = api.pattern.new_library('Patterns')
        standalone = patterns.one('/Library/Patterns').add('Pattern', api.pattern.new_pattern('Physical'))
        components = api.component.new_library('Components')
        entry = components.one('/Library/Components').add('Component', api.component.new_component('Device', 'U'))
        attached = entry.add('Pattern', api.component.new_pattern('Physical'))
        for format, document, footprint in (('libxml', patterns, standalone), ('elixml', components, attached)):
            holes = footprint.child('Holes')
            disabled = holes.add('Hole', api.RecordInit('LibraryHole', fields={
                'Enabled': False, 'Locked': False, 'X': 100., 'Y': 150., 'Diam': 9., 'HoleDiam': 4.}))
            live = holes.add('Hole', api.RecordInit('LibraryHole', fields={
                'Enabled': True, 'Locked': True, 'X': 2., 'Y': 3., 'Diam': 6., 'HoleDiam': 3.}))
            dimension = footprint.child('Dimensions').add('Dimension', api.pattern.new_dimension())
            dimension.update({'Attachment1': live, 'Anchor1': 0, 'Attachment2': api.unresolved({
                'Connected': 2, 'SubObject': 1, 'Point': 0})})

            for version in api.format_capabilities(format).write_versions:
                with self.subTest(format=format, version=version):
                    report = api.ConversionReport()
                    data = api.serialize(document, format=format, version=version, report=report)
                    root = ElementTree.fromstring(data)
                    selected, = root.findall('.//Pattern/Holes/Hole')
                    self.assertEqual(selected.get('Id'), '2')
                    reopened = api.parse(data, report=api.ConversionReport())
                    current = reopened.one(footprint.path)
                    current_hole, = current.select('Holes/Hole')
                    saved_dimension = reopened.one(dimension.path)
                    self.assertEqual(saved_dimension.target('Attachment1'), current_hole)
                    self.assertIsInstance(saved_dimension.get('Attachment2'), api.UnresolvedReference)
                    self.assertEqual(saved_dimension['SubObject2'], 1)
                    self.assertAlmostEqual(current_hole['HoleDiam'], 3.)
                    self.assertFalse(disabled['Enabled'])
                    self.assertEqual(disabled['HoleDiam'], 4.)
                    notices = [notice for notice in report.notices if notice.rule == 'inactive-footprint-hole']
                    self.assertEqual([(notice.severity, list(notice.paths)) for notice in notices],
                                     [('warning', [disabled.path])])

    def test_asc_polygon_default_uses_saved_contour_for_legacy_dimensions(self):
        from diptracelib import native_api as api

        patterns = api.pattern.new_library('Patterns')
        standalone = patterns.one('/Library/Patterns').add('Pattern', api.pattern.new_pattern('Physical'))
        components = api.component.new_library('Components')
        entry = components.one('/Library/Components').add('Component', api.component.new_component('Device', 'U'))
        attached = entry.add('Pattern', api.component.new_pattern('Physical'))
        expected = [(-3, -4), (Decimal('2.1234'), -4), (1, Decimal('3.4568'))]
        for family, document, footprint in (('pattern', patterns, standalone), ('component', components, attached)):
            footprint.child('Pads').add('Pad', api.pattern.new_pad('1'))
            footprint.update({'PadShape': 3, 'PadWidth': 7., 'PadHeight': 9.})
            for x, y in ((-3., -4.), (2.12344, -4.), (1., 3.45676)):
                footprint.child('PadPoints').add('pt', api.RecordInit('Point', fields={'X': x, 'Y': y}))
            for profile in api.format_capabilities('asc', family=family).asc_application_versions:
                with self.subTest(family=family, profile=profile):
                    context = api.export_context('asc', family=family, target_application=profile)
                    data = api.serialize(document, format='asc', context=context)
                    saved = api.parse_source(data).one(footprint.path)
                    self.assertEqual((saved.scalar('PadWidth'), saved.scalar('PadHeight')),
                                     (Decimal('4.2468'), Decimal('6.9136')))
                    self.assertEqual([point.values for point in saved.select('PadPoints/pt')], expected)
                    self.assertFalse(saved.select('PadPoints_New'))
                    reopened = api.parse(data)
                    current = reopened.one(footprint.path)
                    self.assertEqual((current['PadShape'], current['PadWidth'], current['PadHeight']), (3, 7., 9.))
                    self.assertEqual(api.serialize(reopened, format='asc', context=context), data)

    def test_pcb_dipxml_route_defaults_preserve_absent_phase_and_live_via(self):
        from diptracelib import native_api as api

        board = api.pcb.new_document()
        layout = board.one('/Board')
        via = layout.child('ViaStyles').add('ViaStyle', api.pcb.new_via_style('Via', size=1.8, hole_size=.9))
        layer = layout.one('Layers/Layer[1]')
        other_layer = layout.one('Layers/Layer[2]')
        net = layout.child('Nets').add('Net', api.pcb.new_net('Signal'))
        trace = net.child('Traces').add('Trace', api.pcb.new_trace())
        first = trace.child('Points').add('Point', api.pcb.new_point(x=3., y=6.))
        transition = trace.child('Points').add('Point', api.pcb.new_point(x=6., y=6.))
        last = trace.child('Points').add('Point', api.pcb.new_point(x=9., y=6.))
        first.update({'Layer': layer, 'PhaseFwd': 0., 'PhaseBack': None})
        transition['Layer'] = other_layer
        last.update({'Layer': other_layer, 'Via': via, 'PhaseFwd': 1.625, 'PhaseBack': -2.375})

        for version in (54, 58, 60, 62):
            with self.subTest(version=version):
                wire = api.serialize(board, format='dipxml', version=version, report=api.ConversionReport())
                nodes = ElementTree.fromstring(wire).findall('Board/Nets/Net/Traces/Trace/Points/Point')
                no_via = None if version == 62 else '-1'
                self.assertEqual([node.get('ViaStyle') for node in nodes], [no_via, no_via, '0'])
                self.assertIsNone(nodes[0].get('PhaseFwd'))
                self.assertLess(float(nodes[0].get('PhaseBack')), 0.)
                saved_first, saved_transition, saved_last = api.parse(wire, report=api.ConversionReport()).select(
                    '/Board/Nets/Net/Traces/Trace/Points/Point')
                self.assertEqual(saved_first['PhaseFwd'], 0.)
                self.assertIsNone(saved_first.get('PhaseBack'))
                self.assertIsNone(saved_first.target('Via'))
                self.assertIsNone(saved_transition.target('Via'))
                self.assertNotEqual(saved_first.target('Layer'), saved_transition.target('Layer'))
                self.assertAlmostEqual(saved_last['PhaseFwd'], 1.625)
                self.assertAlmostEqual(saved_last['PhaseBack'], -2.375)
                self.assertEqual(saved_last.target('Via')['Name'], 'Via')

    def test_component_secondary_symbol_headers_survive_all_formats(self):
        from diptracelib import native_api as api

        library = api.component.new_library('Fixture')
        entry = library.one('/Library/Components').add('Component', api.component.new_component('Device', 'K'))
        part = entry.one('Parts').add('Part', api.component.new_part('Second part'))
        part.update({'SymbolName': 'Gate symbol', 'SymbolRefDes': ''})
        inherited = entry.one('Parts').add('Part', api.component.new_part('Shared header'))
        entry['Name'] = 'Renamed entry'
        self.assertEqual(part['Name'], 'Renamed entry')
        versions = (('eli', 31), ('eli', 32), ('eli', 33), ('asc', 31),
                    ('elixml', '4.3.0.5'), ('elixml', '4.9.5.0'), ('elixml', '5.3.5.1'))
        for format, version in versions:
            with self.subTest(format=format, version=version):
                current = library
                for _ in range(3):
                    report = api.ConversionReport()
                    data = api.serialize(current, format=format, version=version, report=report)
                    self.assertFalse(any(notice.rule == 'component-symbol-header' for notice in report.warnings))
                    current = api.parse(data, report=api.ConversionReport())
                    saved = current.one(part.path)
                    self.assertEqual(saved['Name'], 'Renamed entry')
                    self.assertEqual(saved['SymbolName'], 'Gate symbol')
                    self.assertEqual(saved['SymbolRefDes'], '')
                    self.assertIsNone(current.one(inherited.path).get('SymbolName'))
                    self.assertIsNone(current.one(inherited.path).get('SymbolRefDes'))

        primary = entry.one('Parts/Part[1]')
        primary.update({'SymbolName': 'Cannot replace entry name', 'SymbolRefDes': 'P'})
        for format in ('eli', 'asc', 'elixml'):
            report = api.ConversionReport()
            payload = api.serialize(library, format=format, report=report)
            self.assertEqual([(notice.severity, list(notice.paths)) for notice in report.notices
                              if notice.rule == 'component-symbol-header'], [('warning', [primary.path])])
            saved = api.parse(payload, report=api.ConversionReport())
            self.assertEqual(saved.one(entry.path)['Name'], 'Renamed entry')
            self.assertEqual(saved.one(entry.path)['RefDes'], 'K')
            self.assertIsNone(saved.one(primary.path).get('SymbolName'))
            self.assertIsNone(saved.one(primary.path).get('SymbolRefDes'))
        self.assertEqual(part['SymbolName'], 'Gate symbol')

    def test_multipart_asc_and_eli_follow_the_symbol_header_for_entry_text(self):
        from diptracelib import native_api as api

        metadata = {'Datasheet': 'https://example.test/entry', 'Manufacturer': 'Example Vendor'}
        settings = api.format_capabilities('asc', family='component').asc_application_versions

        def encoded_text(value):
            data = value.encode('utf-16be')
            return (len(data)//2).to_bytes(2, 'big') + data

        binary_fields = b''.join(map(encoded_text, metadata.values()))
        for header in ({}, {'SymbolName': 'Gate'}, {'SymbolRefDes': ''}, {'SymbolName': 'Gate', 'SymbolRefDes': 'U'}):
            with self.subTest(header=header):
                library = api.component.new_library('Fixture')
                entry = library.one('/Library/Components').add('Component', api.component.new_component('Device', 'K'))
                entry.update(metadata)
                entry.one('Parts').add('Part', api.component.new_part('Second part')).update(header)
                for profile in settings:
                    context = api.export_context('asc', family='component', target_application=profile)
                    saved = api.serialize(library, format='asc', context=context)
                    first, second = api.parse_source(saved).select('/Library/Components/Component/Part')
                    for field, value in metadata.items():
                        self.assertEqual(first.scalar(field), value)
                        self.assertEqual(second.scalar(field), '' if header else value)
                for version in api.format_capabilities('eli', family='component').write_versions:
                    saved = api.serialize(library, format='eli', version=version)
                    self.assertEqual(saved.count(binary_fields), 1 if header else 2)
                    reopened = api.parse(saved).one(entry.path)
                    for field, value in metadata.items():
                        self.assertEqual(reopened[field], value)

    def test_component_secondary_descriptions_preserve_independent_and_empty_values(self):
        from diptracelib import native_api as api

        library = api.component.new_library()
        entry = library.one('/Library/Components').add('Component', api.component.new_component('Device', 'U'))
        entry.update({'Manufacturer': 'Component maker', 'Datasheet': 'https://example.test/component'})
        parts = entry.one('Parts')
        secondary = parts.add('Part', api.component.new_part('Independent'))
        secondary.update({'SymbolName': 'Gate symbol', 'SymbolManufacturer': 'Symbol maker',
                          'SymbolDatasheet': 'https://example.test/symbol'})
        blank = parts.add('Part', api.component.new_part('Explicitly blank'))
        blank['SymbolDatasheet'] = ''
        inherited = parts.add('Part', api.component.new_part('Inherited'))
        for format in ('asc', 'eli', 'elixml'):
            for version in api.format_capabilities(format, family='component').write_versions:
                with self.subTest(format=format, version=version):
                    current = library
                    for _ in range(3):
                        data = api.serialize(current, format=format, version=version, report=api.ConversionReport())
                        current = api.parse(data, report=api.ConversionReport())
                        self.assertEqual(current.one(entry.path)['Manufacturer'], 'Component maker')
                        self.assertEqual(current.one(entry.path)['Datasheet'], 'https://example.test/component')
                        self.assertEqual(current.one(secondary.path)['SymbolManufacturer'], 'Symbol maker')
                        self.assertEqual(current.one(secondary.path)['SymbolDatasheet'], 'https://example.test/symbol')
                        self.assertEqual(current.one(blank.path)['SymbolDatasheet'], '')
                        self.assertIsNone(current.one(inherited.path).get('SymbolDatasheet'))
                        self.assertIsNone(current.one(inherited.path).get('SymbolManufacturer'))

        primary = parts.one('Part[1]')
        primary['SymbolManufacturer'] = 'Separate first part maker'
        for format in ('asc', 'eli', 'elixml'):
            report = api.ConversionReport()
            payload = api.serialize(library, format=format, report=report)
            self.assertTrue(any(row.rule == 'primary-symbol-description' and primary.path in row.paths
                                for row in report.warnings))
            self.assertEqual(api.parse(payload).one(entry.path)['Manufacturer'], 'Component maker')
        self.assertEqual(primary['SymbolManufacturer'], 'Separate first part maker')

    def test_component_category_and_folder_are_saved_once_in_multipart_exports(self):
        from diptracelib import native_api as api

        library = api.component.new_library('Fixture')
        entry = library.one('/Library/Components').add('Component', api.component.new_component('Device', 'K'))
        entry.one('Parts').add('Part', api.component.new_part('Second part'))
        category = library.one('/Library/Categories').add(
            'Category', api.RecordInit('CatalogCategory', fields={'Name': 'Logic', 'Index': 7}))
        folder = library.one('/Library/Subfolders').add(
            'Folder', api.RecordInit('LibrarySubfolder', fields={'Name': 'Devices'}))
        entry.update({'Category': category, 'Folder': folder})
        profiles = api.format_capabilities('asc', family='component').asc_application_versions
        for profile in profiles:
            with self.subTest(profile=profile):
                settings = api.export_context('asc', family='component', target_application=profile)
                wire = api.serialize(library, format='asc', context=settings, report=api.ConversionReport())
                first, second = api.parse_source(wire).select('/Library/Components/Component/Part')
                self.assertEqual(first.scalar('CategoryName'), 'Logic')
                self.assertGreaterEqual(first.scalar('CategoryIndex'), 0)
                self.assertEqual(first.scalar('SubfolderIndex'), 0)
                self.assertEqual(second.scalar('CategoryName'), '')
                self.assertEqual(second.scalar('CategoryIndex'), -1)
                self.assertEqual(second.scalar('SubfolderIndex'), -1)
                saved = api.parse(wire, report=api.ConversionReport()).one(entry.path)
                self.assertEqual(saved.target('Category')['Name'], 'Logic')
                self.assertEqual(saved.target('Folder')['Name'], 'Devices')

        for version in api.format_capabilities('eli', family='component').write_versions:
            wire = api.serialize(library, format='eli', version=version, report=api.ConversionReport())
            saved = api.parse(wire, report=api.ConversionReport()).one(entry.path)
            self.assertEqual(saved.target('Category')['Name'], 'Logic')
            self.assertEqual(saved.target('Folder')['Name'], 'Devices')

    def test_component_secondary_folder_is_independent_through_each_adapter(self):
        from diptracelib import native_api as api

        library = api.component.new_library('Fixture')
        entry = library.one('/Library/Components').add('Component', api.component.new_component('Device', 'K'))
        parts = entry.one('Parts')
        second = parts.add('Part', api.component.new_part('Second part'))
        third = parts.add('Part', api.component.new_part('Third part'))
        folders = library.one('/Library/Subfolders')
        main, separate = (folders.add('Folder', api.RecordInit('LibrarySubfolder', fields={'Name': name}))
                          for name in ('Devices', 'Separately catalogued'))
        entry['Folder'] = main
        second['SymbolFolder'] = separate
        third['SymbolFolder'] = api.unresolved({'Index': 8})
        separate.move_to(folders, 'Folder', 0)
        self.assertEqual(second['SubfolderIndex'], 1)
        self.assertEqual(second['SymbolSubfolderIndex'], 0)

        round_trip = library
        for format in ('eli', 'asc', 'elixml'):
            capabilities = api.format_capabilities(format, family='component')
            for version in capabilities.write_versions:
                with self.subTest(format=format, version=version):
                    report = api.ConversionReport()
                    written = api.serialize(round_trip, format=format, version=version, report=report)
                    self.assertNotIn('primary-symbol-folder', {note.rule for note in report.warnings})
                    round_trip = api.parse(written, report=report)
                    self.assertEqual(round_trip.one(entry.path).target('Folder')['Name'], 'Devices')
                    reopened = round_trip.one(second.path)
                    self.assertEqual(reopened.target('SymbolFolder')['Name'], 'Separately catalogued')
                    self.assertEqual(reopened['SymbolSubfolderIndex'], 0)
                    self.assertEqual(round_trip.one(third.path)['SymbolFolder'].selectors, {'Index': 8})

        second.move_to(parts, 'Part', 0)
        for format in ('eli', 'asc', 'elixml'):
            with self.subTest(primary=True, format=format):
                report = api.ConversionReport()
                written = api.serialize(library, format=format, report=report)
                self.assertIn('primary-symbol-folder', {note.rule for note in report.warnings})
                opened = api.parse(written, report=api.ConversionReport())
                self.assertEqual(opened.one(entry.path).target('Folder')['Name'], 'Devices')
                self.assertEqual(second.target('SymbolFolder')['Name'], 'Separately catalogued')

    def test_component_text_exports_report_first_symbol_group_loss_without_removing_groups(self):
        from diptracelib import native_api as api

        design, part = component_with_symbol_groups(api)
        pins = part.select('Pins/Pin')
        pins[0]['Group'] = None
        pins[1]['Group'] = None
        part.select('Shapes/Shape')[1]['Group'] = None
        first, empty, _ = part.select('Groups/pt')
        later = part.parent.add('Part', api.component.new_part('Second part'))
        another = design.one('/Library/Components').add('Component', api.component.new_component('Later', 'U'))
        for symbol in (later, another.one('Parts/Part')):
            group = symbol.child('Groups').add('pt', api.RecordInit('PatternLocalGroup', fields={'Enabled': True}))
            symbol.child('Pins').add('Pin', api.component.new_pin())['Group'] = group

        rule = 'receiver-first-symbol-group'
        for format in ('eli', 'asc', 'elixml'):
            with self.subTest(format=format):
                report = api.ConversionReport()
                data = api.serialize(design, format=format, report=report)
                expected = [] if format == 'eli' else [('warning', [first.path]), ('info', [empty.path])]
                self.assertEqual([(note.severity, list(note.paths)) for note in report.notices if note.rule == rule],
                                 expected)
                reopened = api.parse(data, report=api.ConversionReport())
                restored = reopened.one(part.path)
                self.assertEqual(len(restored.select('Groups/pt')), 3)
                self.assertEqual(restored.one('Shapes/Shape[1]').target('Group').ordinal, 0)
                for symbol in (later, another.one('Parts/Part')):
                    self.assertEqual(reopened.one(symbol.path).one('Pins/Pin').target('Group').ordinal, 0)

    def test_component_xml_omits_disabled_symbol_members_without_activating_them(self):
        from diptracelib import native_api as api

        design, part = component_with_symbol_groups(api)
        pin = part.one('Pins/Pin[2]')
        drawing = part.one('Shapes/Shape[2]')
        pin['Enabled'] = drawing['Enabled'] = False
        disabled = {pin.path, drawing.path}

        for version in ('4.3.0.5', '4.9.5.0', '5.3.5.1'):
            with self.subTest(version=version):
                report = api.ConversionReport()
                data = api.serialize(design, format='elixml', version=version, report=report)
                self.assertEqual({path for note in report.notices if note.rule == 'inactive-symbol-record'
                                  and note.severity == 'warning' for path in note.paths}, disabled)
                root = ElementTree.fromstring(data)
                saved = root.find('Components/Component/Part')
                expected_keys = [None, None] if version == '4.3.0.5' else ['0', '1']
                for role in ('Pins/Pin', 'Shapes/Shape'):
                    self.assertEqual([row.get('Id') for row in saved.findall(role)], expected_keys)
                reopened = api.parse(data, report=api.ConversionReport()).one(part.path)
                self.assertEqual([row['Name'] for row in reopened.select('Pins/Pin')], ['1', '3'])
                self.assertEqual([row.target('Group').ordinal for row in reopened.select('Shapes/Shape')], [0, 2])
                self.assertFalse(pin['Enabled'])
                self.assertFalse(drawing['Enabled'])

    def test_component_dormant_symbol_data_survives_legacy_binary_and_asc(self):
        from diptracelib import native_api as api

        design, part = component_with_symbol_groups(api)
        entry = part.parent.parent
        pattern = entry.add('Pattern', api.component.new_pattern('Physical footprints'))
        pad = pattern.one('Pads').add('Pad', api.component.new_pad('2'))
        pin = part.one('Pins/Pin[2]')
        shape = part.one('Shapes/Shape[2]')
        pin.update({'Enabled': False, 'Name': 'Retired signal', 'X': 999., 'Pad': pad})
        shape['Enabled'] = False
        shape.one('Points_New/pt[1]')['X'] = 999.
        original_size = [part[name] for name in ('Width', 'Height')]
        original_pin_offset = pin['X'] - part['Origin_X']
        original_shape_offset = shape.one('Points_New/pt[1]')['X'] - part['Origin_X']
        report = api.ConversionReport()
        for format, version in (('eli', 31), ('eli', 32), ('asc', 31)):
            with self.subTest(format=format, version=version):
                current = design
                for _ in range(3):
                    data = api.serialize(current, format=format, version=version, report=report)
                    current = api.parse(data, report=report)
                    reopened = current.one(part.path)
                    self.assertEqual([reopened[name] for name in ('Width', 'Height')], original_size)
                    saved_pin = reopened.one('Pins/Pin[2]')
                    self.assertFalse(saved_pin['Enabled'])
                    self.assertEqual(saved_pin['Name'], 'Retired signal')
                    self.assertEqual(saved_pin['X'] - reopened['Origin_X'], original_pin_offset)
                    self.assertEqual(saved_pin.target('Pad')['StringNumber'], '2')
                    self.assertEqual(saved_pin.target('Group').ordinal, 1)
                    saved_shape = reopened.one('Shapes/Shape[2]')
                    self.assertFalse(saved_shape['Enabled'])
                    self.assertEqual(saved_shape.one('Points_New/pt[1]')['X'] - reopened['Origin_X'], original_shape_offset)
                    self.assertEqual(saved_shape.target('Group').ordinal, 1)

        current_report = api.ConversionReport()
        current = api.serialize(design, format='eli', version=33, report=current_report)
        reopened = api.parse(current).one(part.path)
        self.assertEqual([member['Name'] for member in reopened.select('Pins/Pin')], ['1', '3'])
        self.assertEqual(len(reopened.select('Shapes/Shape')), 2)
        self.assertEqual({path for note in current_report.notices if note.rule == 'inactive-symbol-record'
                          and note.severity == 'warning' for path in note.paths}, {pin.path, shape.path})
        self.assertFalse(pin['Enabled'])
        self.assertFalse(shape['Enabled'])

    def test_component_symbol_group_selectors_use_explicit_eli_and_asc_keys(self):
        from diptracelib import native_api as api

        def encoded_integer(number):
            return (1_000_000 + number).to_bytes(3, 'big')

        cases = (
            ((2, 0, 1), (True, True, True), (1, 2, 0)),
            ((1, 0, 8), (True, False, True), ('inactive', 0, 'unresolved')),
            ((1, 1, 2), (True, True, True), ('unresolved', 'unresolved', 2)),
        )
        design, part = component_with_symbol_groups(api)
        for format in ('eli', 'asc'):
            data = api.serialize(design, format=format, report=api.ConversionReport())
            if format == 'asc':
                start = data.index(b'(Groups')
                end = data.index(b'(Layers', start)
                rows = [(start + match.start(1), start + match.end(2))
                        for match in re.finditer(rb'\(pt ("Y") (\d+)', data[start:end])]
                self.assertEqual([data[a:b] for a, b in rows], [b'"Y" 0', b'"Y" 1', b'"Y" 2'])
            else:
                # Each enabled group row has a flag, a key, and two coordinates.
                tables = [offset + 3 for offset in range(len(data) - 38)
                          if data[offset:offset + 3] == encoded_integer(3)
                          and all(data[offset + 3 + 12 * i:offset + 7 + 12 * i]
                                  == b'\x01' + encoded_integer(i) for i in range(3))]
                self.assertEqual(len(tables), 1)
                rows = [(tables[0] + 12 * i, tables[0] + 4 + 12 * i) for i in range(3)]
            for keys, enabled, expected in cases:
                with self.subTest(format=format, keys=keys, enabled=enabled):
                    changed = bytearray(data)
                    for (start, end), key, active in zip(rows, keys, enabled):
                        if format == 'asc':
                            row = f'"{"Y" if active else "N"}" {key}'.encode('ascii')
                        else:
                            row = bytes([active]) + encoded_integer(key)
                        changed[start:end] = row
                    report = api.ConversionReport()
                    reopened = api.parse(bytes(changed), report=report).one(part.path)
                    self.assertEqual(len(reopened.select('Groups/pt')), sum(enabled))
                    for collection in ('Pins/Pin', 'Shapes/Shape'):
                        for index, (member, target) in enumerate(zip(reopened.select(collection), expected)):
                            if target == 'inactive':
                                self.assertIsNone(member['Group'])
                            elif target == 'unresolved':
                                self.assertEqual(member['Group'].selectors, {'Index': index})
                            else:
                                self.assertEqual(member.target('Group').ordinal, target)
                    self.assertEqual([note.rule for note in report.warnings],
                                     ['unresolved-local-reference'] if 'unresolved' in expected else [])

    def test_component_xml_dense_symbol_groups_keep_memberships(self):
        from diptracelib import native_api as api

        design, part = component_with_symbol_groups(api)
        path = part.path
        extra_pin = part.child('Pins').add('Pin', api.component.new_pin())
        extra_pin.update({'Name': 'Unavailable group', 'X': 22.86})
        xml = ElementTree.fromstring(api.serialize(design, format='elixml'))
        symbol = xml.find('Components/Component/Part')
        symbol.findall('Groups/Group')[1].set('Id', '5')
        symbol.findall('Pins/Pin')[3].set('Group', '1')
        symbol.findall('Pins/Pin')[1].set('Group', '5')
        symbol.findall('Shapes/Shape')[1].set('Group', '5')
        design = api.parse(ElementTree.tostring(xml), report=api.ConversionReport())
        part = design.one(path)
        pins = part.select('Pins/Pin')
        pins[1]['Group'] = None
        part.select('Shapes/Shape')[1]['Group'] = None
        part.select('Groups/pt')[1]['Enabled'] = False
        for version in ('4.3.0.5', '4.9.5.0', '5.3.5.1'):
            with self.subTest(version=version):
                current = version == '5.3.5.1'
                report = api.ConversionReport()
                data = api.serialize(design, format='elixml', version=version, report=report)
                symbol = ElementTree.fromstring(data).find('Components/Component/Part')
                last = '2' if current else '1'
                self.assertEqual([row.get('Id') for row in symbol.findall('Groups/Group')], ['0', last])
                self.assertEqual([row.get('Group') for row in symbol.findall('Pins/Pin')],
                                 ['0', None, last, '1' if current else None])
                self.assertEqual([row.get('Group') for row in symbol.findall('Shapes/Shape')], ['0', None, last])
                self.assertEqual([note.rule for note in report.warnings], ['unresolved-local-reference'])
                reopened = api.parse(data, report=api.ConversionReport()).one(part.path)
                self.assertEqual(reopened.select('Pins/Pin')[2].target('Group').ordinal, 1)
                saved = reopened.select('Pins/Pin')[3]['Group']
                if current:
                    self.assertEqual(saved.selectors, {'Index': 1})
                else:
                    self.assertIsNone(saved)
                self.assertEqual(pins[3]['Group'].selectors, {'Index': 1})

    def test_standalone_group_keys_survive_permutation_and_missing_targets(self):
        from diptracelib import native_api as api

        def encoded_integer(number):
            return (1_000_000 + number).to_bytes(3, 'big')

        for binary in ('eli', 'lib'):
            if binary == 'eli':
                library = api.component
                document = library.new_library()
                owner = document.one('/Library/Components').add('Component', library.new_component('Example', 'U'))
            else:
                library = api.pattern
                document = library.new_library()
                owner = document.one('/Library/Patterns')
            pattern = owner.add('Pattern', library.new_pattern('Physical'))
            for index in range(3):
                group = pattern.child('Pattern_Groups').add('pt', api.RecordInit('PatternLocalGroup',
                    fields={'Enabled': True}))
                pad = pattern.child('Pads').add('Pad', library.new_pad(str(index + 1), x=7.62 * index))
                pad['Group'] = group

            for format in (binary, 'asc'):
                data = api.serialize(document, format=format)
                if format == 'asc':
                    table = data.index(b'(Pattern_Groups')
                    end = data.index(b'(Layers', table)
                    fields = [match.span(1) for match in re.finditer(rb'\(pt "Y" (\d+)', data[table:end])]
                    fields = [(first + table, last + table) for first, last in fields]
                    self.assertEqual([data[first:last] for first, last in fields], [b'0', b'1', b'2'])
                else:
                    # Three enabled group rows with an integer key and two coordinates each.
                    tables = [offset + 3 for offset in range(len(data) - 38)
                              if data[offset:offset + 3] == encoded_integer(3)
                              and all(data[offset + 3 + 12 * i:offset + 7 + 12 * i]
                                      == b'\x01' + encoded_integer(i) for i in range(3))]
                    self.assertEqual(len(tables), 1)
                    fields = [(tables[0] + 1 + 12 * i, tables[0] + 4 + 12 * i) for i in range(3)]

                for keys, expected in (((1, 0, 8), (1, 0, None)), ((1, 1, 2), (None, None, 2))):
                    with self.subTest(format=format, binary=binary, keys=keys):
                        changed = bytearray(data)
                        for (first, last), key in zip(fields, keys):
                            changed[first:last] = str(key).encode('ascii') if format == 'asc' else encoded_integer(key)
                        report = api.ConversionReport()
                        reopened = api.parse(bytes(changed), report=report)
                        current = reopened.one(pattern.path)
                        self.assertEqual(len(current.select('Pattern_Groups/pt')), 3)
                        for index, (pad, ordinal) in enumerate(zip(current.select('Pads/Pad'), expected)):
                            if ordinal is None:
                                self.assertEqual(pad['Group'].selectors, {'Index': index})
                            else:
                                self.assertEqual(pad.target('Group').ordinal, ordinal)
                        self.assertEqual([notice.rule for notice in report.warnings], ['unresolved-local-reference'])

    def test_component_footprint_group_position_survives_member_edits_and_conversions(self):
        from diptracelib import native_api as api

        library = api.component
        document = library.new_library()
        owner = document.one('/Library/Components').add('Component', library.new_component('Example', 'U'))
        footprint = owner.add('Pattern', library.new_pattern('Physical'))
        footprint.update({'OriginX': 1.2345, 'OriginY': -2.3456})
        pad = footprint.one('Pads').add('Pad', library.new_pad('1', x=9.8765, y=4.5678))
        groups = footprint.one('Pattern_Groups')
        group = groups.add('pt', api.RecordInit('PatternLocalGroup', fields={'Enabled': True}))
        pad['Group'] = group
        self.assertIsNone(group.get('Position'))
        self.assertAlmostEqual(group['X'], pad['X'])
        group['Position'] = (17.4567, -4.3212)
        pad['X'] += 3
        self.assertEqual((group['X'], group['Y']), (17.4567, -4.3212))
        self.assertAlmostEqual(group.in_units('mm')['Position'][0], 17.4567 / 3)

        symbol = owner.one('Parts/Part/Groups').add('pt', api.RecordInit('PatternLocalGroup',
            fields={'Enabled': True}))
        with self.assertRaisesRegex(ValueError, 'attached footprint'):
            symbol['Position'] = (1, 2)
        self.assertIsNone(symbol.get('Position'))

        relation = tuple(group['Position'][i] - footprint[field] for i, field in enumerate(('OriginX', 'OriginY')))
        sequence = (('eli', 31), ('asc', 31), ('elixml', '4.9.5.0'), ('elixml', '5.3.5.1'))
        for iteration in range(3):
            for format, version in sequence:
                with self.subTest(format=format, version=version, cycle=iteration):
                    options = {'context': api.export_context(format, units='inch')} if format == 'elixml' else {}
                    document = api.parse(api.serialize(document, format=format, version=version, **options))
                    footprint = document.one(footprint.path)
                    group = footprint.one('Pattern_Groups/pt')
                    self.assertEqual(group, footprint.one('Pads/Pad').target('Group'))
                    self.assertEqual(group['Position'], (group['X'], group['Y']))
                    for actual, expected, field in zip(group['Position'], relation, ('OriginX', 'OriginY')):
                        self.assertAlmostEqual(actual - footprint[field], expected, places=10)

        del group['Position']
        self.assertAlmostEqual(group['X'], footprint.one('Pads/Pad')['X'])

    def test_component_xml_defaults_each_missing_group_axis_for_its_profile(self):
        from diptracelib import native_api as api

        library = api.component
        document = library.new_library()
        owner = document.one('/Library/Components').add('Component', library.new_component('Example', 'U'))
        footprint = owner.add('Pattern', library.new_pattern('Physical'))
        group = footprint.one('Pattern_Groups').add('pt', api.RecordInit('PatternLocalGroup',
            fields={'Enabled': True, 'Position': (13., -9.)}))
        pads = footprint.one('Pads')
        pads.add('Pad', library.new_pad('1', x=4))['Group'] = group
        pads.add('Pad', library.new_pad('2', x=-4))

        for version in ('4.9.5.0', '5.3.5.1'):
            with self.subTest(version=version):
                xml = ElementTree.fromstring(api.serialize(document, format='elixml', version=version))
                saved = xml.find('Library/Patterns/Pattern/Groups/Group')
                del saved.attrib['X']
                reopened = api.parse(ElementTree.tostring(xml)).one(footprint.path)
                pad = reopened.one('Pads/Pad[1]')
                current = pad.target('Group')
                expected_x = pad['X'] if version == '4.9.5.0' else 0
                self.assertEqual(current['Position'], (expected_x, -9.))
                pad['X'] += 2
                self.assertEqual(current['X'], expected_x)

                saved.set('X', str(13. / 3))
                wire_pad = xml.find('Library/Patterns/Pattern/Pads/Pad')
                wire_pad.set('X', str(float(wire_pad.get('X')) + 2.))
                translated = api.parse(ElementTree.tostring(xml)).one(footprint.path)
                self.assertAlmostEqual(translated['OriginX'], -3.)
                expected_x = 13. if version == '4.9.5.0' else 10.
                self.assertAlmostEqual(translated.one('Pattern_Groups/pt')['X'], expected_x)

    def test_component_group_only_attachment_survives_each_format(self):
        from diptracelib import native_api as api

        library = api.component
        document = library.new_library()
        owner = document.one('/Library/Components').add('Component', library.new_component('Example', 'U'))
        footprint = owner.add('Pattern', library.new_pattern())
        footprint.one('Pattern_Groups').add('pt', api.RecordInit('PatternLocalGroup',
            fields={'Enabled': True, 'Position': (13., -9.)}))
        for format, version in (('eli', 31), ('asc', 31), ('elixml', '4.9.5.0'), ('elixml', '5.3.5.1')):
            with self.subTest(format=format, version=version):
                reopened = api.parse(api.serialize(document, format=format, version=version))
                group = reopened.one(footprint.path+'/Pattern_Groups/pt')
                self.assertEqual(group['Position'], (13., -9.))

    def test_component_fields_on_secondary_symbols_survive_all_formats(self):
        from diptracelib import native_api as api

        document = api.component.new_library()
        entry = document.one('/Library/Components').add('Component', api.component.new_component('Example', 'U'))
        parts = entry.one('Parts')
        second = parts.add('Part', api.component.new_part('Second'))
        parts.add('Part', api.component.new_part('Third'))
        fields = second.add('UserFields', api.RecordInit('UserFields'))
        fields.add('UserField', api.RecordInit('UserField',
            fields={'Name': 'Supplier', 'Value': 'Independent', 'Type': 0}))
        fields.add('UserField', api.RecordInit('UserField',
            fields={'Name': 'Datasheet', 'Value': 'https://example.com/symbol', 'Type': 1}))
        formats = ('asc', 'eli', 'elixml')
        for format in formats:
            for version in api.format_capabilities(format, family='component').write_versions:
                with self.subTest(format=format, version=version):
                    saved = api.serialize(document, format=format, version=version)
                    for _ in range(2):
                        reopened = api.parse(saved)
                        owner = reopened.one(entry.path)
                        self.assertFalse(owner.select('UserFields/UserField'))
                        actual = [(row['Name'], row['Value'], row['Type'])
                                  for row in reopened.one(second.path).select('UserFields/UserField')]
                        self.assertEqual(actual, [('Supplier', 'Independent', 0),
                                                  ('Datasheet', 'https://example.com/symbol', 1)])
                        self.assertFalse(owner.select('Parts/Part[3]/UserFields'))
                        saved = api.serialize(reopened, format=format, version=version)

        primary = parts.one('Part[1]')
        fields.copy_to(primary, 'UserFields')
        for format in formats:
            report = api.ConversionReport()
            api.serialize(document, format=format, report=report)
            self.assertTrue(any(row.rule == 'primary-symbol-user-fields' and primary.path in row.paths
                                for row in report.warnings))
        self.assertEqual(len(primary.select('UserFields/UserField')), 2)

    def test_component_xml_entry_ids_follow_export_profile(self):
        from diptracelib import native_api as api

        library = api.component
        document = library.new_library()
        entries = document.one('/Library/Components')
        for name in ('First', 'Second'):
            entries.add('Component', library.new_component(name, 'U'))

        for version in ('4.3.0.5', '4.9.5.0', '5.3.5.1'):
            with self.subTest(version=version):
                data = api.serialize(document, format='elixml', version=version)
                xml = ElementTree.fromstring(data)
                expected = [None, None] if version == '4.3.0.5' else ['0', '1']
                self.assertEqual([entry.get('Id') for entry in xml.findall('Components/Component')], expected)
                self.assertEqual([entry['Name'] for entry in api.parse(data).select('/Library/Components/Component')],
                                 ['First', 'Second'])

    def test_catalogue_lists_calculated_and_assignable_views(self):
        from diptracelib import native_api as api

        schema = api.schematic.schematic_schema()
        net = {field.name: field.writable for field in schema.computed_fields('Net')}
        cache_link = {field.name: field.writable for field in schema.computed_fields('DesignCacheLink')}
        self.assertFalse(net['Number'])
        self.assertTrue(cache_link['SlotIndex'])
        self.assertEqual(schema.reference_targets('DesignCacheLink', 'Slot'), ['LibrarySlot'])

    def test_export_warnings_follow_python_filters_before_publication(self):
        from diptracelib import native_api as api

        design = api.new_schematic()
        settings = api.ExportContext(version=999, allow_earlier_version=True)
        with warnings.catch_warnings(record=True) as captured:
            warnings.simplefilter('always', api.ConversionWarning)
            data = api.serialize(design, format='dch', context=settings)
        warning, = (item.message for item in captured if item.category is api.ConversionWarning)
        self.assertEqual((warning.notice.rule, warning.notice.operation), ('output-version-fallback', 'export'))
        expected = api.format_capabilities('dch').output_version(settings.version, fallback=True)
        self.assertEqual(api.input_identity(data).version, expected)

        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory) / 'design.dch'
            original = b'previous contents'
            path.write_bytes(original)
            with warnings.catch_warnings():
                warnings.simplefilter('error', api.ConversionWarning)
                with self.assertRaises(api.ConversionWarning) as stopped:
                    api.write(design, path, context=settings, label='preserve output')
                self.assertEqual(path.read_bytes(), original)
                self.assertEqual(list(path.parent.iterdir()), [path])
                self.assertEqual(Path(stopped.exception.notice.file), path)
                self.assertEqual(stopped.exception.notice.label, 'preserve output')

                report = api.ConversionReport()
                api.write(design, path, context=settings, report=report)
                self.assertEqual([notice.rule for notice in report.warnings], ['output-version-fallback'])
                self.assertEqual(path.read_bytes(), data)

    def test_registered_file_adapters_extend_the_native_api(self):
        from diptracelib import native_api as api

        design = api.new_schematic()
        reader = Mock(return_value=design)
        writer = Mock(return_value='saved')
        report = api.ConversionReport()
        path = 'missing.native-test'
        with patch.dict(api._FILE_READERS), patch.dict(api._FILE_WRITERS):
            api.register_reader('.Native-Test', reader)
            api.register_writer('native-test', writer)
            for register in (api.register_reader, api.register_writer):
                for name in ('native-test', '.ASC', 'dipxml'):
                    with self.assertRaisesRegex(ValueError, 'already registered'):
                        register(name, Mock())
            self.assertIs(api.read(path, extra=1), design)
            reader.assert_called_once_with(path, extra=1)
            reader.reset_mock()
            self.assertIs(api.read_source('filename.dch', format='native-test'), design)
            reader.assert_called_once_with('filename.dch')
            self.assertEqual(api.write(design.in_units('mm'), path, report=report, extra=2), 'saved')
            writer.assert_called_once()
            written, destination = writer.call_args.args
            self.assertIsInstance(written, api.Document)
            self.assertEqual((written.root, destination), (design.root, path))
            self.assertEqual(writer.call_args.kwargs, {'report': report, 'extra': 2})
            self.assertFalse(report.errors)
            with self.assertRaises(api.UnsupportedFileError):
                api.parse(b'', format='native-test')
            with self.assertRaises(TypeError):
                api.read('standard.dch', extra=3)
            reader.side_effect = OSError('missing extension source')
            with self.assertRaises(OSError):
                api.read(path, report=report, label='extension test')
            self.assertEqual([(notice.format, notice.label) for notice in report.errors],
                             [('native-test', 'extension test')])

    def test_unresolved_selector_can_be_inspected_and_retargeted(self):
        from diptracelib import native_api as api

        design = api.schematic.new_document()
        net = design.one('/Schematic/Nets').add('Net', api.schematic.new_net('Clock'))
        net_class = design.one('/Schematic/NetClasses').child('NetClass')
        net['Class'] = api.unresolved({'Index': 999})
        missing = net['Class']
        self.assertIsInstance(missing, api.UnresolvedReference)
        self.assertEqual(missing.selectors, {'Index': 999})
        self.assertEqual(net['NetClass'], 999)
        with self.assertRaises(api.ReferenceError):
            net.target('Class')
        report = api.ConversionReport()
        with self.assertRaises(api.ReferenceError):
            api.serialize(design, format='dchxml', report=report)
        self.assertTrue(report.errors)
        self.assertEqual(net['Class'].selectors, {'Index': 999})

        net['Class'] = net_class
        self.assertEqual(net.target('Class'), net_class)
        self.assertTrue(any(use.source == net and use.name == 'Class' for use in net_class.incoming()))
        design.validate()

    def test_unit_view_authoring_and_references_use_the_current_model(self):
        from diptracelib import native_api as api

        design = api.schematic.new_document().in_units('mm')
        sheet = design.one('/Schematic/Pages/Page')
        net = design.one('/Schematic/Nets').add('Net', api.schematic.new_net())
        wire = net.child('Lines').add('Line', api.schematic.new_wire(sheet))
        uses = [use for use in sheet.incoming() if use.name == 'Sheet']
        self.assertEqual(len(uses), 1)
        self.assertIsInstance(uses[0], api.UnitReferenceUse)
        self.assertEqual((uses[0].source, uses[0].source.units), (wire, 'mm'))
        points = wire.child('Points')
        point = design.create(api.RecordInit('WirePoint', fields={'X': 6, 'Y': 9, 'Dir': 0}))
        self.assertIsNone(point.parent)
        points.append('pt', point.model)
        self.assertEqual(point['X'], 2)
        self.assertEqual(point.field_definition('X').unit, 'shared length')
        copy = point.copy_to(points.model, 'pt')
        self.assertEqual((copy.units, copy['Y']), ('mm', 3))
        self.assertNotEqual(copy, point)
        copy.move_to(points, 'pt', ordinal=0)
        self.assertEqual(points.child('pt'), copy)
        copy.detach()
        self.assertIsNone(copy.parent)
        points.append('pt', copy)
        copy.erase()
        self.assertEqual(points.child_count('pt'), 1)
        self.assertEqual(points.model.child_count('pt'), 1)
        self.assertEqual(point.parent, points)
        design.validate()

    def test_compiled_schema_describes_uninstantiated_route_points(self):
        from diptracelib import native_api as api

        design = api.schematic.new_document()
        schema = design.in_units('mm').schema
        self.assertIsInstance(schema, api.Schema)
        self.assertIn('WirePoint', schema.record_types())
        fields = {field.name: field for field in schema.field_definitions('WirePoint')}
        self.assertEqual(fields['X'].unit, 'shared length')
        self.assertEqual(fields['Dir'].kind, api.FieldKind.integer)
        points, = schema.child_definitions('WirePoints')
        self.assertIsInstance(points, api.ChildDefinition)
        self.assertEqual((points.name, points.types, points.minimum, points.maximum),
                         ('pt', ['WirePoint'], 0, None))
        self.assertEqual(schema.reference_targets('Wire', 'Endpoint1'), ['Pin', 'WirePoint', 'PageConnector'])
        self.assertEqual(schema.reference_targets('WirePoint', 'X'), [])
        self.assertEqual(design.schema.record_types(), schema.record_types())
        self.assertEqual(api.schematic_schema().record_types(), schema.record_types())

    def test_family_schema_queries_and_shared_footprint_factories(self):
        from diptracelib import native_api as api

        for name in ('schematic', 'pcb', 'component', 'pattern'):
            with self.subTest(family=name):
                family = getattr(api, name)
                schema = getattr(family, name + '_schema')()
                self.assertIsInstance(schema, api.Schema)
                self.assertEqual(schema.record_types(), family.new_document().schema.record_types())

        design = api.component.new_library()
        component = design.one('/Library/Components').add('Component', api.component.new_component())
        footprint = component.add('Pattern', api.component.new_pattern())
        first = footprint.child('Pads').add('Pad', api.component.new_pad('1'))
        second = footprint.child('Pads').add('Pad', api.component.new_pad('2'))
        connection = footprint.child('InternalConnections').add('IntCon', api.component.new_internal_connection())
        connection.update({'Pad1': first, 'Pad2': second})
        self.assertEqual(connection.target('Pad2'), second)
        self.assertIs(api.component.new_group, api.pattern.new_group)
        self.assertIs(api.component.new_pattern_drawing, api.pattern.new_drawing)
        design.validate()

    def test_geometry_helpers_use_the_current_native_records(self):
        from diptracelib import native_api as api

        bounds = api.Bounds.from_points(point for point in ((2, -1), (-2, 1)))
        self.assertEqual(bounds, api.Bounds(-2, -1, 2, 1))
        self.assertEqual((bounds.width, bounds.height, bounds.center), (4, 2, (0, 0)))
        self.assertEqual(bounds.union(api.Bounds(4, 0, 5, 2)), api.Bounds(-2, -1, 5, 2))
        self.assertEqual(api.circular_arc_bounds((1, 0), (0, 1), (-1, 0)), api.Bounds(-1, 0, 1, 1))
        self.assertEqual(api.ellipse_points((-2, -1), (2, 1), segments=4, closed=True),
                         ((2, 0), (0, 1), (-2, 0), (0, -1), (2, 0)))
        with self.assertRaises(ValueError):
            api.ellipse_points((0, 0), (1, 1), segments=-1)

        document = api.pattern.new_library()
        footprint = document.one('/Library/Patterns').add('Pattern', api.pattern.new_pattern())
        pad = footprint.child('Pads').add('Pad', api.pattern.new_pad('1', x=6))
        pad.update({'PadWidth_New': 6, 'PadHeight_New': 3})
        self.assertEqual(api.pattern_bounds(footprint.in_units('mm')), api.Bounds(1, -.5, 3, .5))
        pad['X'] = 0
        self.assertEqual(api.pattern_bounds(footprint), api.Bounds(-3, -1.5, 3, 1.5))

        design = api.schematic.new_document()
        sheet = design.one('/Schematic/Pages/Page')
        symbol = design.one('/Schematic/Components').add('Part', api.schematic.new_part(sheet, 'Test', 'J1'))
        self.assertIsNone(api.symbol_bounds(symbol))
        pin = symbol.child('Pins').add('Pin', api.schematic.new_pin())
        pin.update({'X': 3, 'Y': -6})
        self.assertEqual(api.symbol_bounds(symbol.in_units('mm')), api.Bounds(1, -2, 1, -2))

    def test_standalone_library_keeps_populated_inactive_footprint_drawings(self):
        from diptracelib import native_api as api
        from diptracelib.source_syntax import load_text_source

        for binary, xml in (('eli', 'elixml'), ('lib', 'libxml')):
            attached = binary == 'eli'
            document = api.component.new_library() if attached else api.pattern.new_library()
            if attached:
                entry = document.one('/Library/Components').add('Component', api.component.new_component('Example', 'U'))
                footprint = entry.add('Pattern', api.component.new_pattern())
            else:
                footprint = document.one('/Library/Patterns').add('Pattern', api.pattern.new_pattern())
            drawings = footprint.one('Shapes')
            for kind, points in ((1, ((-2., -3.), (-1., 2.))), (0, ((-100., -50.), (150., 25.))),
                                 (1, ((1., -2.), (2., 3.)))):
                drawing = drawings.add('Shape', api.pattern.new_drawing(kind))
                for x, y in points:
                    drawing.one('Points_New').add('pt', api.RecordInit('Point', fields={'X': x, 'Y': y}))
            dimension = footprint.one('Dimensions').add('Dimension', api.pattern.new_dimension())
            dimension.update({'Attachment1': drawing, 'Anchor1': 0})
            bounds = api.pattern_bounds(footprint)
            self.assertEqual(bounds, api.Bounds(-2., -3., 2., 3.))

            formats = [('asc', None), *((format, version) for format in (binary, xml)
                                        for version in api.format_capabilities(format).write_versions)]
            for format, version in formats:
                with self.subTest(format=format, version=version):
                    data = api.serialize(document, format=format, version=version, report=api.ConversionReport())
                    saved = api.parse(data).one(footprint.path)
                    self.assertEqual(api.pattern_bounds(saved), bounds)
                    self.assertEqual([row['Type'] for row in saved.select('Shapes/Shape')], [1, 0, 1])
                    self.assertEqual([(point['X'], point['Y']) for point in saved.select('Shapes/Shape[2]/Points_New/pt')],
                                     [(-100., -50.), (150., 25.)])
                    self.assertEqual(saved.one('Dimensions/Dimension').target('Attachment1').path, drawing.path)
                    if format == 'asc':
                        wire = load_text_source(data, format='asc', family='component' if attached else 'pattern')
                        self.assertEqual([row.values for row in wire.one(footprint.path).select('Layers/Layer/Shapes/pt')],
                                         [(1,), (3,)])

    def test_coalesce_routes_with_and_without_a_unit_view(self):
        from diptracelib import native_api as api

        for unit in (None, 'mm'):
            with self.subTest(unit=unit):
                document = api.schematic.new_document()
                sheet = document.one('/Schematic/Pages/Page')
                net = document.one('/Schematic/Nets').add('Net', api.schematic.new_net())
                wire = net.child('Lines').add('Line', api.schematic.new_wire(sheet))
                points = wire.child('Points')
                for x in (6, 6, 6, 9):
                    points.add('pt', api.RecordInit('WirePoint', fields={'X': x, 'Y': 0, 'Dir': 0}))
                original = points.children('pt')
                view = document.in_units(unit) if unit else document
                removed, = api.coalesce_routes(view)
                self.assertIsInstance(removed, api.RemovedRoutePoint)
                self.assertEqual(removed.position, 2)
                self.assertEqual(removed.line, wire.in_units(unit) if unit else wire)
                self.assertEqual(removed.point, original[2].in_units(unit) if unit else original[2])
                self.assertIsNone(removed.point.parent)
                self.assertEqual(removed.point['X'], 2 if unit else 6)
                self.assertEqual(tuple(points.children('pt')), (original[0], original[1], original[3]))
                self.assertEqual(api.coalesce_routes(view), ())
                document.validate()

    def test_document_and_family_io_share_the_native_model(self):
        from diptracelib import native_api as api

        def text_records(document):
            return tuple((node.path, node.values) for node in document.root.walk() if node.kind != 'UID32')

        families = (
            (api.schematic, 'dch', 'dchxml'), (api.pcb, 'dip', 'dipxml'),
            (api.component, 'eli', 'elixml'), (api.pattern, 'lib', 'libxml'),
        )
        with TemporaryDirectory(dir=Path(__file__).parent) as directory:
            path = Path(directory) / 'unknown.extension'
            for family, binary, xml in families:
                document = family.new_document()
                for format in (binary, 'asc', xml):
                    with self.subTest(binary=binary, format=format):
                        report = api.ConversionReport()
                        getattr(document, 'save_' + format)(path, report=report)
                        data = path.read_bytes()
                        self.assertIsInstance(family.read(path, report=report), api.Document)
                        encoded = getattr(document, 'to_' + format + '_bytes')()
                        self.assertIsInstance(family.parse(encoded), api.Document)
                        self.assertEqual(api.input_identity(data).format, format)
                        source = family.read_source(path, retain_source=False)
                        if format == binary:
                            self.assertIsInstance(source, api.Document)
                        else:
                            self.assertEqual(source.representation, 'asc' if format == 'asc' else 'xml')
                            projected = family.project(document, format=format, report=report)
                            self.assertIsInstance(projected, api.SourceDocument)
                            self.assertEqual(projected.representation, source.representation)
                            self.assertEqual(api.document_family(projected), api.document_family(document))
                            self.assertEqual(text_records(projected), text_records(source))
                            with self.assertRaisesRegex(TypeError, 'editable native Document'):
                                family.serialize(source, format=format)
                        self.assertFalse(any(notice.severity == 'error' for notice in report.notices))

    def test_project_is_detached_and_takes_the_native_export_context(self):
        from diptracelib import native_api as api

        design = api.pattern.new_library()
        footprint = design.one('/Library/Patterns').add('Pattern', api.pattern.new_pattern('\u03a9 footprint'))
        context = api.ExportContext(asc_encoding=api.AscEncoding.unicode)
        source = api.pattern.project(design, format='asc', context=context)

        footprint['Name'] = 'New name'
        self.assertIn('\u03a9 footprint', [item for node in source.root.walk() for item in node.values])
        self.assertNotIn('New name', [item for node in source.root.walk() for item in node.values])
        report = api.ConversionReport()
        with self.assertRaisesRegex(ValueError, 'binary output has no text tree'):
            api.pattern.project(design, format='lib', report=report, label='footprint')
        notice, = report.notices
        self.assertEqual((notice.severity, notice.operation, notice.label), ('error', 'export', 'footprint'))

    def test_pcb_import_completes_missing_placed_field_markings(self):
        from diptracelib import native_api as api

        design = api.pcb.new_document()
        board = design.one('/Board')
        part = board.one('Components').add('Component', api.pcb.new_component('Connector', 'J1'))
        fields = part.one('UserFields')
        names = ('ProbeA', 'ProbeB', '\t', 'order code')
        for i, name in enumerate(names):
            fields.add('UserField', api.RecordInit('PcbUserField', fields={'Name': name, 'Value': f'field text {i}', 'Type': 0}))
        markings = board.one('Userfields_Global') if board.child_count('Userfields_Global') else board.add(
            'Userfields_Global', api.RecordInit('PcbGlobalUserFields'))
        markings.add('UserField', api.RecordInit('PcbGlobalUserField', fields={
            'Name': 'Order Code', 'SilkShow': 1, 'SilkAlign': 5, 'AssyShow': 2, 'AssyAlign': 7,
        }))

        for format in ('dip', 'asc', 'dipxml'):
            with self.subTest(format=format):
                def encoded_name(value):
                    if format == 'dip':
                        return len(value).to_bytes(2, 'big') + value.encode('utf-16-be')
                    if format == 'dipxml':
                        return f'<Name>{value}</Name>'.encode()
                    return f'"{value}"'.encode()

                data = api.serialize(design, format=format, report=api.ConversionReport())
                # The DIP writer already supplies names, so edit the serialized
                # placement text to exercise a reader faced with blank names.
                for name, blank in zip(names, ('', '   ')):
                    before, after = encoded_name(name), encoded_name(blank)
                    self.assertTrue(before in data, f'{name!r} missing from the {format} fixture')
                    data = data.replace(before, after, 1)
                report = api.ConversionReport()
                loaded = api.parse(data, format=format, report=report)
                loaded_fields = loaded.select('/Board/Components/Component/UserFields/UserField')
                self.assertEqual([(field['Name'], field['Value']) for field in loaded_fields],
                                 [(name, f'field text {i}') for i, name in
                                  enumerate(('Untitled', 'Untitled', '\t', 'order code'))])
                rows = loaded.select('/Board/Userfields_Global/UserField')
                original, = (row for row in rows if row['Value'] == 'ordercode')
                self.assertEqual((original['Name'], original['SilkShow'], original['SilkAlign']), ('Order Code', 1, 5))
                added, = (row for row in rows if row['Value'] == 'untitled')
                self.assertEqual(tuple(added[key] for key in ('Name', 'SilkShow', 'SilkAlign', 'AssyShow', 'AssyAlign')),
                                 ('Untitled', 2, 7, 2, 7))
                self.assertEqual({notice.rule for notice in report.infos}
                                 & {'empty-user-field-name', 'user-field-marking-defaults'},
                                 {'empty-user-field-name', 'user-field-marking-defaults'})
                reopened = api.parse(api.serialize(loaded, format=format, report=api.ConversionReport()),
                                     format=format, report=api.ConversionReport())
                self.assertEqual([row['Name'] for row in reopened.select('/Board/Userfields_Global/UserField')],
                                 [row['Name'] for row in rows])

    def test_decoded_text_keeps_unicode_in_the_native_model(self):
        from diptracelib import native_api as api

        name = 'Control \u03a9'
        design = api.schematic.new_document(name)
        text = design.to_asc(context=api.ExportContext(asc_encoding=api.AscEncoding.unicode))
        xml_text = design.to_dchxml().replace('encoding="UTF-8"', 'encoding="UTF-16"')
        for content in (text, xml_text):
            with self.subTest(format=api.input_identity(content).format):
                imported = api.parse(content)
                self.assertEqual(imported.one('/Schematic/Pages/Page')['Name'], name)
                self.assertEqual(api.parse_source(content).metadata['source_format'], api.input_identity(content).format)

    def test_unit_defaults_and_clone_apply_to_new_views_only(self):
        from diptracelib import native_api as api

        design = api.schematic.new_document()
        with api.using_units('inch'):
            inches = design.in_units()
            self.assertEqual(design.root.in_units().units, 'inch')
            self.assertEqual(inches.in_units('mm').units, 'mm')
        self.assertEqual(design.in_units().units, api.get_default_units())
        copy = inches.clone()
        self.assertEqual(copy.units, 'inch')
        copy.one('/Schematic/Pages/Page')['Name'] = 'Edited copy'
        self.assertEqual(design.one('/Schematic/Pages/Page')['Name'], 'Sheet 1')
        self.assertEqual(api.parse(copy.to_dch_bytes()).one('/Schematic/Pages/Page')['Name'], 'Edited copy')

    def test_source_scope_errors_include_family_and_format(self):
        from diptracelib import native_api as api

        report = api.ConversionReport()
        raw = api.pcb.new_document().to_dipxml_bytes()
        with self.assertRaises(api.UnsupportedFileError) as raised:
            api.schematic.parse_source(raw, label='scope', report=report)
        self.assertEqual((raised.exception.family, raised.exception.format), ('pcb', 'dipxml'))
        self.assertEqual(report.notices[0].label, 'scope')
        self.assertEqual(report.notices[0].severity, 'error')
