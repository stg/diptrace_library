"""Exercise the same read/edit/write model from a regular CPython process."""
from contextlib import nullcontext
import os
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(sys.argv[1])))
runtime = (os.add_dll_directory(Path(sys.argv[2]).parent)
           if sys.platform == 'win32' else nullcontext())
with runtime:
    import _diptrace_native as native


board = native.parse(b'''<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">
  <Board>
    <CopperLayers>
      <Lay Id="30"><Name>Top</Name></Lay>
      <Lay Id="91" Type="Plane" NetId="16"><Name>Bottom</Name></Lay>
    </CopperLayers>
    <Components/>
    <Nets><Net Id="16"><Name>Signal</Name><Pads/><Traces/></Net></Nets>
  </Board>
</Source>''')
plane = board.root.child('Board').child('Layers').child('Layer', 1)
net = plane['Net']
net.set('Name', 'Sensor')
assert plane.target('Net') == net and plane['Net'].get('Name') == 'Sensor'
assert board.one('/Board/Nets/Net[Name="Sensor"]') == net
assert plane.one('//Net', where={'Name': 'Sensor'}) == net
assert board.find_all('Layer') == board.select('//Layer')
assert board.find_all('Net', where=[native.Criterion('Name', native.Comparison.not_equal, 'Signal')]) == [net]
walk = board.root.walk(include_self=True)
assert iter(walk) is walk and next(walk) == board.root
net['Name'] = 'Input'
assert list(walk) == board.find_all()
net['Name'] = 'Sensor'
units_root = next(board.root.in_units('mil').walk(include_self=True))
assert units_root.units == 'mil' and units_root.model == board.root
snapshot = board._comparison_snapshot()
assert snapshot == board.clone()._comparison_snapshot()
assert snapshot[plane.path+'/Net'] == ('reference', '', net.path)
assert snapshot[net.path+'/Name'] == ('text', '', 'Sensor')
assert snapshot[net.path+'/@record'] == ('record', '', net.type)
assert board.select('//Net', where=lambda item: item['Name'].startswith('S')) == [net]
held = []
assert board.select('//Net', where=held.append) == []
assert held[0] == net and held[0]['Name'] == 'Sensor'
assert plane.select('Net') == []
try:
    board.one('//Layer')
except LookupError:
    pass
else:
    raise AssertionError('one must reject an ambiguous lookup')
try:
    net.update({'Name': 'Partial update', 'Enabled': 'invalid'})
except ValueError:
    pass
else:
    raise AssertionError('a wrong field type must fail')
assert net['Name'] == 'Sensor'
independent = board.clone()
separate_net = independent.root.child('Board').child('Nets').child('Net')
separate_net['Name'] = 'Copied'
assert net['Name'] == 'Sensor' and separate_net != net
interrupted = independent.root.walk()
next(interrupted)
independent.one('/Board/Nets').add('Net', native.pcb.new_net('New net'))
try:
    next(interrupted)
except RuntimeError:
    pass
else:
    raise AssertionError('structural edits must invalidate an unfinished walk')
assert net.get('Unavailable') is None
try:
    net['Unavailable']
except KeyError:
    pass
else:
    raise AssertionError('missing bracket access must raise KeyError')

for fmt in (native.Format.dip, native.Format.asc, native.Format.dipxml):
    payload = native.serialize(board, format=fmt)
    identity = native.input_identity(payload)
    assert (identity.family, identity.format) == (native.Family.pcb, fmt)
    assert native.format_capabilities(fmt, family=identity.family).supports_read(identity.version)
    board = native.parse(payload)
    assert board.family == native.Family.pcb
    root = board.root.child('Board')
    plane = root.child('Layers').child('Layer', 1)
    assert plane['Net'] == root.child('Nets').child('Net')
    assert plane['Net']['Name'] == 'Sensor'
    board.validate()
assert native.input_identity(b'unknown').format is None
assert any(use.source == plane and use.name == 'Net' for use in plane['Net'].incoming())

report = native.ConversionReport()
try:
    native.serialize(board, format=native.Format.dip, version=100, report=report, label='inspection')
except native.UnsupportedFileError as error:
    assert (error.family, error.format, error.version, error.reason) == ('pcb', 'dip', 100, 'version')
    assert len(report.notices) == 1 and report.notices[0].label == 'inspection'
else:
    raise AssertionError('unsupported output versions must fail')
report.clear()
assert not report.notices and native.format_capabilities(native.Format.dip).supports_write(62)

placed_xml = b'''<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">
  <Library Type="DipTrace-ComponentLibrary" Version="5.3.5.1" Units="mm">
    <Library Type="DipTrace-PatternLibrary" Version="5.3.5.1" Units="mm">
      <PadStyles><PadStyle Name="S" Type="Surface" Side="Top">
        <MainStack Shape="Rectangle" Width="1" Height="2"/>
      </PadStyle></PadStyles>
      <Patterns><Pattern PatternStyle="P" Type="Free" Width="3" Height="2">
        <Name>Example</Name><DefPad Style="S"/>
        <Pads><Pad Id="1" Style="S"><Number>1</Number></Pad></Pads>
      </Pattern></Patterns>
    </Library>
  </Library>
  <Board>
    <Components>
      <Component Id="1" PatternStyle="P" RefDes="R003"/>
      <Component Id="2" PatternStyle="P" RefDes="R5"/>
    </Components>
  </Board>
</Source>'''
placed = native.parse(placed_xml)
resistors = placed.refdes('R')
assert (resistors.first(), resistors.last(), resistors.first_free()) == ('R003', 'R5', 'R1')
assert native.split_refdes('R1-X003') == ('R1-X', 3)
assert 'R3' in resistors and 'R 3' not in resistors and None not in resistors
assert resistors.next('R3', mode='existing') == 'R5'
assert resistors.previous('R3', mode='number') == 'R2'
assert resistors.first_free(10**70) == f'R{10**70}'
part, = resistors.matches('R3')
assert part == placed.one('//Component[RefDes="R003"]')
try:
    part['RefDes'] = 'R005'
except ValueError:
    pass
else:
    raise AssertionError('a rename must reject equivalent occupied RefDes')
assert part['RefDes'] == 'R003'
part['RefDes'] = 'R2'
assert resistors.designators() == ['R2', 'R5']
del part['RefDes']
assert 'RefDes' not in part and resistors.designators() == ['R5']
part['RefDes'] = 'R2'
assert resistors.designators() == ['R2', 'R5']
imported_collision = native.parse(placed_xml.replace(b'RefDes="R5"', b'RefDes="R3"'))
assert len(imported_collision.refdes('R').matches('R3')) == 2
imported_collision.validate()

millimetres = placed.in_units()
assert millimetres.units == 'mm' and millimetres.model is placed
scaled = millimetres.one('//Component[RefDes="R2"]')
scaled.update({'X': 5.25, 'Y': -2.5})
assert scaled.model == part and (part['X'], part['Y']) == (15.75, -7.5)
assert millimetres.one('//Component[X=5.25]', where={'Y': -2.5}) == scaled
assert placed.select('//Component[X=5.25]') == []
assert part.in_units('in').units == 'inch'
assert abs(scaled.in_units('mil')['X'] - 5.25 / 0.0254) < 1e-10
assert millimetres.find_all('Component', where=lambda item: item['Y'] < 0) == [scaled]
unit_plane = plane.in_units()
assert unit_plane['Net'] == unit_plane.target('Net')
assert unit_plane['Net'].model == plane['Net']
unit_plane['Net'] = unit_plane['Net']  # Reference edits retain the same target identity.

schematic = native.schematic.new_schematic('Control')
sheet = schematic.one('/Schematic/Pages/Page')
parts = schematic.one('/Schematic/Components')
j1 = parts.add('Part', native.schematic.new_part(sheet, 'Signal connector', 'J1'))
pin = j1.child('Pins').add('Pin', native.schematic.new_pin())
clock = schematic.create(native.schematic.new_net('Clock'))
assert clock.parent is None
schematic.one('/Schematic/Nets').append('Net', clock)
native.schematic.assign_net(pin, clock)
assert pin.target('Net') == clock
for fmt in (native.Format.dch, native.Format.asc, native.Format.dchxml):
    saved = native.parse(native.serialize(schematic, format=fmt))
    saved_pin = saved.one('//Part[RefDes="J1"]/Pins/Pin')
    assert saved_pin.target('Net') == saved.one('//Net[Name="Clock"]')
    saved.validate()
unit_fields = ('UnitsMM', 'UnitsMIL', 'UnitsINCH')
schematic_settings = schematic.one('/Schematic/Settings')
original_unit_flags = tuple(schematic_settings.get(name, False) for name in unit_fields)
configured = native.serialize(schematic, format=native.Format.asc, adapter_options={
    'units': 'mil', 'project_dir': 'Designs', 'marking_style': {'font_size': 3, 'mono': False},
    'path_variables': {'custom': [['Resources', 'Resources', True]]},
    'line_widths': {'1': .3}, 'default_line_width': .3,
})
projected = native.parse(configured)
settings = projected.one('/Schematic/Settings')
assert tuple(settings.get(name, False) for name in unit_fields) == (False, True, False)
assert tuple(schematic_settings.get(name, False) for name in unit_fields) == original_unit_flags
assert projected.one('//Part[RefDes="J1"]/Pins/Pin').target('Net').get('Name') == 'Clock'
native.parse(native.serialize(schematic, format=native.Format.dch),
             adapter_options={'font_size': 4, 'font_name': 'Arial'}).validate()
native.parse(native.serialize(board, format=native.Format.dip),
             adapter_options={'fallback_units': 'mil'}).validate()
for invalid in ({'font_family': 'Unknown'}, {'line_widths': {'not_a_layer': .3}}, {'marking_style': {'wrong': 2}}):
    try:
        native.serialize(schematic, format=native.Format.asc, adapter_options=invalid)
    except ValueError:
        pass
    else:
        raise AssertionError('unsupported or invalid adapter settings must raise')
clock['Class'] = native.unresolved({'Index': 999})
failed_export = native.ConversionReport()
try:
    native.serialize(schematic, format=native.Format.dchxml, report=failed_export)
except native.ReferenceError:
    assert len(failed_export.errors) == 1 and failed_export.errors[0].destination == 'dchxml'
else:
    raise AssertionError('an unavailable class key must not be exported as the default')

patterns = native.pattern.new_library()
footprint = patterns.one('/Library/Patterns').add('Pattern', native.pattern.new_pattern('Footprint'))
line = footprint.child('Shapes').add('Shape', native.pattern.new_drawing())
line.child('Points_New').add('pt', native.RecordInit('Point', fields={'X': 1.0, 'Y': 2.0}))
assert line.one('Points_New/pt')['Y'] == 2.0
assert native.component.new_library().family == native.Family.component
library_xml = native.serialize(patterns, format=native.Format.libxml, adapter_options={'units': 'inch'})
assert b'Units="inch"' in library_xml and native.parse(library_xml).family == native.Family.pattern

ascii_library = native.serialize(patterns, format=native.Format.asc)
unfinished_asc = ascii_library[:ascii_library.index(b'(Patterns')] + b'(Patterns'
for malformed in (native.serialize(patterns, format=native.Format.lib)[:-1], unfinished_asc, library_xml[:-3]):
    try:
        native.parse(malformed)
    except native.UnsupportedFileError as error:
        raise AssertionError('a truncated design still declares its supported format') from error
    except ValueError:
        pass
    else:
        raise AssertionError('a malformed input must raise a design error')

with TemporaryDirectory(dir=Path.cwd()) as folder:
    folder = Path(folder)
    missing = folder / 'missing' / 'café.asc'
    existing = folder / 'café.asc'
    existing.mkdir()
    existing_marker = existing / 'retained'
    existing_marker.write_bytes(b'keep this directory')
    file_report = native.ConversionReport()
    for path, expected in ((missing, FileNotFoundError), (existing, IsADirectoryError)):
        for writing in (False, True):
            file_report.clear()
            try:
                if writing:
                    native.write_file(path, patterns, format=native.Format.asc, report=file_report, label='design')
                else:
                    native.read_file(path, report=file_report, label='design')
            except expected as error:
                assert error.filename == str(path)
                notice, = file_report.errors
                assert notice.rule == ('export-failed' if writing else 'import-failed')
                assert notice.file == str(path) and notice.label == 'design'
            else:
                raise AssertionError('invalid input or output path must raise a filesystem exception')
    assert list(folder.iterdir()) == [existing] and existing_marker.read_bytes() == b'keep this directory'

native.FontLayout(font_scale=1.25)
try:
    native.FontLayout(font_scale=0)
except ValueError:
    pass
else:
    raise AssertionError('native layout requires a positive font scale')

if not native.system_fonts_available:
    try:
        native.FontLayout({})
    except RuntimeError:
        pass
    else:
        raise AssertionError('this build should report its unavailable font provider')
print('Native Python authoring, editing and file conversion passed')
