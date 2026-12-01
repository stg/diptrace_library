"""Portable editing and conversion checks over the native Python API."""

from importlib.util import find_spec
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch
import warnings


@unittest.skipUnless(find_spec('diptracelib._diptrace_native') is not None, 'native extension is not built')
class NativeApiTests(unittest.TestCase):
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
