"""Run outside the checkout with a wheel installed under the supplied path."""

from pathlib import Path
import pickle
import sys
import tempfile

sys.path.insert(0, sys.argv[1])
from diptracelib import ConversionNotice, ConversionReport, native_api as api
from diptracelib import _diptrace_native


assert Path(_diptrace_native.__file__).resolve().parent == Path(sys.argv[1]).resolve() / 'diptracelib'
assert api.split_refdes('R0') == api.split_refdes('R') == ('R', 0)
assert api.split_refdes('R1-X003') == ('R1-X', 3)
document = api.schematic.new_schematic('Clock')
assert api.system_fonts_available
sheet = document.one('/Schematic/Pages/Page')
parts = document.one('/Schematic/Components')
part = parts.add('Part', api.schematic.new_part(sheet, 'Oscillator', 'U1'))
pin = part.child('Pins').add('Pin', api.schematic.new_pin())
net = document.one('/Schematic/Nets').add('Net', api.schematic.new_net('Clock'))
api.schematic.assign_net(pin, net)
field = part.field_definition('RefDes')
assert isinstance(field, api.FieldDefinition) and field.name == 'RefDes' and field.kind == api.FieldKind.text
assert pin.field_definition('Net') is None  # Reference roles have no scalar declaration.
assert pin.field_definition('X').kind == api.FieldKind.number
assert pin.field_definition('X').unit
assert part.field_definition('UnknownField') is None

layout = api.pcb.new_document()
connector = layout.one('/Board/Components').add('Component', api.pcb.new_component('Connector', 'J1'))
terminal = connector.one('Pattern/Pads').add('Pad', api.pcb.new_pad('1', 'Signal', x=3, y=6))
terminal.update({'PadWidth_New': 3, 'PadHeight_New': 3, 'SurfacePad': True})
signal = layout.one('/Board/Nets').add('Net', api.pcb.new_net('Clock'))
terminal['DirectNet'] = signal
signal['Name'] = 'Clock output'
assert terminal['Net'] == signal
for format in ('dip', 'asc', 'dipxml'):
    saved = api.parse(api.serialize(layout, format=format))
    saved.validate()
    assert saved.one('//Component[RefDes="J1"]/Pattern/Pads/Pad')['Net']['Name'] == 'Clock output'

with tempfile.TemporaryDirectory(dir=sys.argv[2]) as folder:
    folder = Path(folder)
    source = folder / 'content.data'
    report = api.ConversionReport()
    assert isinstance(report, ConversionReport)
    capabilities = api.format_capabilities('dch')
    assert (capabilities.format, capabilities.family) == ('dch', 'schematic')
    assert isinstance(capabilities.read_versions, tuple) and isinstance(capabilities.write_versions, tuple)
    latest = max(capabilities.write_versions)
    assert capabilities.output_version(latest + 1, fallback=True) == latest
    assert not capabilities.supports_read(True) and not capabilities.supports_write(True)
    assert capabilities.output_versions_for(capabilities.output_version()) == (capabilities.output_version(),)
    xml_capabilities = api.format_capabilities('dipxml')
    assert xml_capabilities.supports_read('5.3.5.1')
    for version, declaration in xml_capabilities.write_declarations:
        assert version in xml_capabilities.output_versions_for(declaration)
    api.ExportContext(adapter_options={'units': 'mil', 'line_widths': {'1': 0.3}}).validate(
        format='asc', family='schematic')
    try:
        api.ExportContext(adapter_options={'line_widths': {'1': 0.3}}).validate(format='dipxml')
    except ValueError as error:
        assert 'line_widths' in str(error)
    else:
        raise AssertionError('adapter settings must be validated against the chosen destination')
    api.write(document.in_units(), source, format='.DCH',
              context=api.ExportContext(version=capabilities.default_write_version))
    assert api.input_identity(source.read_bytes()).format == 'dch'
    reopened = api.read(source, report=report)
    assert api.document_family(reopened) == 'schematic'
    assert reopened.one('//Part[RefDes="U1"]/Pins/Pin').target('Net') == reopened.one('//Net[Name="Clock"]')
    destination = folder / 'design.dchxml'
    api.write(reopened, destination)
    assert api.input_identity(destination.read_bytes()).format == 'dchxml'
    assert api.read(destination).one('//Net[Name="Clock"]')['Name'] == 'Clock'
    asc_file = folder / 'source-as-text.data'
    api.write(reopened, asc_file, format='asc', context=api.ExportContext(
        asc_encoding=api.AscEncoding.unicode, adapter_options={'units': 'mil'}))
    saved_text = asc_file.read_bytes()
    assert saved_text.startswith(b'\xef\xbb\xbf')
    saved = api.read(asc_file)
    assert saved.one('/Schematic/Settings')['UnitsMIL'] is True
    assert saved.one('//Part[RefDes="U1"]/Pins/Pin').target('Net')['Name'] == 'Clock'

    fallback = api.ExportContext(version=latest + 1, allow_earlier_version=True)
    report.clear()
    api.serialize(reopened, format='dch', context=fallback, report=report, label='first')
    notice = next(n for n in report.warnings if n.rule == 'output-version-fallback')
    assert isinstance(notice, ConversionNotice)
    assert (notice.format, notice.operation, notice.severity, notice.label) == ('dch', 'export', 'warning', 'first')
    try:
        api.write(reopened, asc_file, format='asc', version=999, report=report, label='second')
    except api.UnsupportedFileError:
        assert asc_file.read_bytes() == saved_text
        failure, = report.errors
        assert failure.operation == 'export' and failure.file == str(asc_file) and failure.label == 'second'
        assert report.notices.index(notice) < report.notices.index(failure)
        assert pickle.loads(pickle.dumps(report)) == report
    else:
        raise AssertionError('an unsupported save version must fail explicitly')

    report.clear()
    try:
        api.write(reopened, asc_file, format='asc', family='pcb', report=report, label='selector')
    except api.UnsupportedFileError as error:
        assert (error.reason, error.family, error.format) == ('family', 'schematic', 'asc')
        failure, = report.errors
        assert (failure.rule, failure.format, failure.file, failure.label) == (
            'export-failed', 'asc', str(asc_file), 'selector')
        assert asc_file.read_bytes() == saved_text
    else:
        raise AssertionError('an incompatible family must fail explicitly')

    report.clear()
    try:
        api.parse(saved_text, format='.CUSTOM', source=asc_file, report=report, label='selector')
    except api.UnsupportedFileError as error:
        assert error.reason == 'format'
        failure, = report.errors
        assert (failure.rule, failure.format, failure.file, failure.label) == (
            'import-failed', 'custom', str(asc_file), 'selector')
    else:
        raise AssertionError('an explicit unsupported format must fail before guessing from its contents')

    invalid = folder / 'invalid.bin'
    invalid.write_bytes(b'unknown')
    report.clear()
    try:
        api.read(invalid, label='smoke', report=report)
    except api.UnsupportedFileError as error:
        assert error.reason == 'format'
        assert any(notice.file == str(invalid) and notice.label == 'smoke' for notice in report.notices)
    else:
        raise AssertionError('an unknown file must fail explicitly')

    missing = folder / 'missing.asc'
    report.clear()
    try:
        api.read(missing, label='smoke', report=report)
    except FileNotFoundError as error:
        assert error.filename == str(missing)
        error_notice, = report.errors
        assert error_notice.operation == 'import' and error_notice.file == str(missing) and error_notice.label == 'smoke'
    else:
        raise AssertionError('a missing file must produce the ordinary Python filesystem exception')
