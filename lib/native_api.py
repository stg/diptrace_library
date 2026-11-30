"""File and byte I/O over the native model."""

from __future__ import annotations

from collections.abc import Mapping
from contextlib import contextmanager
from dataclasses import dataclass
from functools import wraps
from importlib import import_module
from pathlib import Path
import re
from threading import Lock
import warnings

from .common.conversion import ConversionNotice, ConversionReport, ConversionWarning, ExportReport, ImportReport
from .common.document_families import DocumentIdentity, model_identity
from .common.measurements import LengthUnits, get_default_units, set_default_units, using_units
from .common.source_tree import SourceDocument, SourceElement
from .common.syntax_values import SourceSpan, Value

try:
    _native = import_module('._diptrace_native', __package__)
except ModuleNotFoundError as error:
    if error.name != f'{__package__}._diptrace_native':
        raise
    raise ImportError('Build and install the DipTrace native extension before importing lib. See doc/NATIVE_DEVELOPMENT.md.') from error


AscEncoding = _native.AscEncoding
Bounds = _native.Bounds
ChildDefinition = _native.ChildDefinition
Comparison = _native.Comparison
ComputedFieldDefinition = _native.ComputedFieldDefinition
Criterion = _native.Criterion
Document = _native.Document
Family = _native.Family
FieldDefinition = _native.FieldDefinition
FieldKind = _native.FieldKind
FontLayout = _native.FontLayout
FontHinting = _native.FontHinting
Format = _native.Format
Record = _native.Record
RecordInit = _native.RecordInit
ReferenceError = _native.ReferenceError
ReferenceUse = _native.ReferenceUse
RefDesFamily = _native.RefDesFamily
RemovedRoutePoint = _native.RemovedRoutePoint
Schema = _native.Schema
UnitDocument = _native.UnitDocument
UnitRecord = _native.UnitRecord
UnitReferenceUse = _native.UnitReferenceUse
UnresolvedReference = _native.UnresolvedReference
UnsupportedFileError = _native.UnsupportedFileError
component = _native.component
circular_arc_bounds = _native.circular_arc_bounds
coalesce_routes = _native.coalesce_routes
ellipse_points = _native.ellipse_points
pattern = _native.pattern
pattern_bounds = _native.pattern_bounds
pcb = _native.pcb
schematic = _native.schematic
schematic_schema = schematic.schematic_schema
split_refdes = _native.split_refdes
symbol_bounds = _native.symbol_bounds
system_fonts_available = _native.system_fonts_available
unresolved = _native.unresolved

__all__ = [
    'AscEncoding', 'Bounds', 'ChildDefinition', 'Comparison', 'ComputedFieldDefinition', 'ConversionNotice', 'ConversionReport', 'ConversionWarning', 'Criterion',
    'Document', 'DocumentIdentity', 'ExportContext', 'ExportReport', 'Family',
    'FieldDefinition', 'FieldKind', 'FontHinting', 'FontLayout', 'Format',
    'FormatCapabilities', 'ImportContext', 'ImportReport', 'LengthUnits', 'Record',
    'RecordInit', 'RefDesFamily', 'ReferenceError', 'ReferenceUse', 'RemovedRoutePoint', 'Schema',
    'SourceDocument', 'SourceElement', 'SourceSpan', 'UnitDocument', 'UnitRecord', 'UnitReferenceUse', 'Value',
    'UnresolvedReference', 'UnsupportedFileError', 'circular_arc_bounds', 'coalesce_routes',
    'document_family', 'ellipse_points', 'export_context', 'font_layout',
    'format_capabilities', 'get_default_units', 'input_identity', 'new_schematic',
    'parse', 'parse_source', 'pattern_bounds', 'project', 'read', 'read_source', 'register_reader', 'register_writer',
    'schematic_schema', 'serialize', 'set_default_units',
    'split_refdes', 'symbol_bounds', 'system_fonts_available', 'unresolved', 'using_units', 'write',
]

_XML_ENCODING = re.compile(r'''^(\ufeff?<\?xml\s+[^?]*?\bencoding\s*=\s*)(['"])[^'"]*\2''')
_BINARY_FORMATS = frozenset((Format.dch, Format.dip, Format.eli, Format.lib))
_FILE_READERS = {}
_FILE_WRITERS = {}
_FILE_ADAPTER_LOCK = Lock()

@dataclass(frozen=True, slots=True)
class ImportContext:
    """Optional settings for one native import."""

    font_layout: FontLayout | None = None
    asc_encoding: AscEncoding | None = None
    adapter_options: Mapping[str, object] | None = None


@dataclass(frozen=True, slots=True)
class ExportContext:
    """Optional output revision, fallback policy, text measurement and ASC encoding."""

    version: int | str | None = None
    allow_earlier_version: bool = False
    font_layout: FontLayout | None = None
    asc_encoding: AscEncoding | None = None
    adapter_options: Mapping[str, object] | None = None

    def validate(self, *, format, family=None):
        """Validate the revision and adapter settings without writing a file."""
        capabilities = format_capabilities(format, family=family)
        capabilities.output_version(self.version, fallback=self.allow_earlier_version)
        _native._validate_export_options(capabilities._adapter.format, capabilities._adapter.family,
                                         _adapter_options(self))


def _unsupported(message, *, reason, family=None, format=None, version=None):
    error = UnsupportedFileError(message)
    error.family = family
    error.format = format
    error.version = version
    error.reason = reason
    return error


def _selector(enum, value, reason):
    if value is None or isinstance(value, enum):
        return value
    if not isinstance(value, str):
        raise TypeError(f'{reason} must be text or a {enum.__name__}')
    key = value.lower().lstrip('.') if reason == 'format' else value.lower()
    member = getattr(enum, key, None)
    if isinstance(member, enum):
        return member
    kind = 'file format' if reason == 'format' else 'document family'
    raise _unsupported(f'unsupported {kind}: {value!r}', reason=reason, **{reason: value})


def _bytes(data):
    return data if isinstance(data, bytes) else memoryview(data).tobytes()


def _input_bytes(data):
    if not isinstance(data, str):
        return _bytes(data), None
    if data.lstrip('\ufeff \t\r\n').startswith('<'):
        # The caller already decoded the text. Match its new byte encoding.
        return _XML_ENCODING.sub(r'\1\2UTF-8\2', data).encode('utf-8'), None
    return data.lstrip('\ufeff').encode('utf-8-sig'), AscEncoding.unicode


def _model(document):
    return document.model if isinstance(document, _native.UnitDocument) else document


def _adapter_options(context):
    return None if context.adapter_options is None else dict(context.adapter_options)


def _notice(notice):
    return ConversionNotice(
        rule=notice.rule,
        destination=notice.format,
        message=notice.message,
        paths=tuple(notice.paths),
        recoverability=notice.recoverability,
        severity=notice.severity.name,
        operation='import' if notice.operation == _native.Operation.read else 'export',
        file=notice.file,
        label=notice.label,
    )


@contextmanager
def _diagnostics(report, operation, format, file, label):
    if report is not None and not isinstance(report, ConversionReport):
        raise TypeError('report must be a ConversionReport')
    if label is not None and not isinstance(label, str):
        raise TypeError('diagnostic label must be text')
    collected = _native.ConversionReport()
    start = len(report.notices) if report is not None else 0
    try:
        yield collected
    except Exception as error:
        if report is None:
            raise
        notices = [_notice(notice) for notice in collected.notices]
        if not any(notice.severity == 'error' for notice in notices + report.notices[start:]):
            name = format.name if isinstance(format, Format) else format or getattr(error, 'format', None)
            name = name.lower().lstrip('.') if isinstance(name, str) else None
            notices.append(ConversionNotice(
                rule=f'{operation}-failed', destination=name or 'unknown', message=str(error),
                recoverability='no completed result was returned', severity='error', operation=operation,
                file=str(file) if file is not None else None, label=label,
            ))
        report.notices.extend(notices)
        raise
    else:
        if report is not None:
            report.notices.extend(_notice(notice) for notice in collected.notices)
        else:
            for notice in collected.warnings:
                warnings.warn(ConversionWarning(_notice(notice)), stacklevel=4)


def input_identity(data):
    """Identify a file envelope from a byte buffer or decoded text."""
    buffer, _ = _input_bytes(data)
    identity = _native.input_identity(buffer)
    return DocumentIdentity(family=identity.family.name if identity.family is not None else None,
                            version=identity.version,
                            format=identity.format.name if identity.format is not None else None)


def document_family(document):
    if isinstance(document, SourceDocument):
        identity = model_identity(document)
        if identity.family is None:
            raise _unsupported('could not identify the source family', reason='family',
                               format=identity.format, version=identity.version)
        return identity.family
    return _model(document).family.name


@dataclass(frozen=True, slots=True)
class FormatCapabilities:
    """Python view of the native adapter's version declarations and queries."""

    _adapter: _native.FormatCapabilities

    @property
    def format(self):
        return self._adapter.format.name

    @property
    def family(self):
        return self._adapter.family.name

    @property
    def read_versions(self):
        return tuple(self._adapter.read_versions)

    @property
    def write_versions(self):
        return tuple(self._adapter.write_versions)

    @property
    def write_declarations(self):
        return tuple(self._adapter.write_declarations)

    @property
    def default_write_version(self):
        return self._adapter.default_write_version

    @property
    def asc_application_versions(self):
        return tuple(self._adapter.asc_application_versions)

    def supports_read(self, version):
        return type(version) in (int, str) and self._adapter.supports_read(version)

    def supports_write(self, version):
        return type(version) in (int, str) and self._adapter.supports_write(version)

    def output_version(self, requested=None, *, fallback=False):
        if requested is not None and type(requested) not in (int, str):
            raise _unsupported('invalid output version', reason='version', family=self.family,
                               format=self.format, version=requested)
        return self._adapter.output_version(requested, allow_earlier=fallback)

    def output_versions_for(self, declaration):
        if type(declaration) not in (int, str):
            raise _unsupported('invalid output declaration', reason='version', family=self.family,
                               format=self.format, version=declaration)
        return tuple(self._adapter.output_versions_for(declaration))


def format_capabilities(format, *, family=None):
    """Query the supported format and versions through the native adapters."""
    return FormatCapabilities(_native.format_capabilities(_selector(Format, format, 'format'),
                                                         family=_selector(Family, family, 'family')))


def font_layout(settings=None, *, windows_fonts=False):
    """Resolve a native text layout from font files and measurement settings."""
    if windows_fonts:
        raise ValueError('set text_layout.files to configure system fonts with the native core')
    if settings is None or isinstance(settings, FontLayout):
        return settings
    if not isinstance(settings, Mapping):
        raise TypeError('text_layout must be a FontLayout or a mapping')
    options = dict(settings)
    files = options.pop('files', None)
    if files is not None:
        if not system_fonts_available:
            raise NotImplementedError('this build does not include the optional system font service')
        if not isinstance(files, Mapping):
            raise TypeError('text_layout.files must map families to font files')
        files = {family: tuple(value) if isinstance(value, list) else value for family, value in files.items()}
    hinting = options.get('hinting')
    if isinstance(hinting, str):
        options['hinting'] = getattr(FontHinting, hinting, None)
        if not isinstance(options['hinting'], FontHinting):
            raise ValueError(f'unknown font hinting {hinting!r}')
    return FontLayout(files, **options)


def export_context(format, *, family=None, windows_fonts=False, **settings):
    """Construct an output context with settings validated by its native adapter."""
    layout = font_layout(settings.pop('text_layout', None), windows_fonts=windows_fonts)
    context = ExportContext(font_layout=layout, adapter_options=settings)
    context.validate(format=format, family=family)
    return context


def _parse_model(data, format, family, context, report, label, source):
    options = context if context is not None else ImportContext()
    buffer, encoding = _input_bytes(data)
    return _native.parse(buffer, format=format, family=family, report=report, label=label,
                         asc_encoding=encoding or options.asc_encoding, font_layout=options.font_layout,
                         file=str(source) if source is not None else None, adapter_options=_adapter_options(options))


def parse(data, *, format=None, family=None, context=None, report=None, label=None, source=None):
    """Read a complete editable native document from a byte buffer or decoded text."""
    with _diagnostics(report, 'import', format, source, label) as collected:
        return _parse_model(data, _selector(Format, format, 'format'), _selector(Family, family, 'family'),
                            context, collected, label, source)


def _register_file_adapter(adapters, kind, format, callback):
    if not isinstance(format, str) or not (name := format.lower().lstrip('.')) or not callable(callback):
        raise ValueError(f'{kind} registration needs a format name and callable')
    with _FILE_ADAPTER_LOCK:
        if name in adapters or isinstance(getattr(Format, name, None), Format):
            raise ValueError(f'{kind} already registered: {name}')
        adapters[name] = callback


def register_reader(format, reader):
    """Register a Python file reader for an additional format name."""
    _register_file_adapter(_FILE_READERS, 'reader', format, reader)


def register_writer(format, writer):
    """Register a Python file writer for an additional format name."""
    _register_file_adapter(_FILE_WRITERS, 'writer', format, writer)


def _file_adapter(adapters, format, path):
    if not adapters:
        return None
    name = Path(path).suffix if format is None else format
    return adapters.get(name.lower().lstrip('.')) if isinstance(name, str) else None


def _custom_options(options, **explicit):
    options.update({name: value for name, value in explicit.items() if value is not None})
    return options


def _reject_file_options(options):
    if options:
        name = next(iter(options))
        raise TypeError(f'unexpected file adapter option {name!r}')


def read(path, *, format=None, family=None, context=None, text_layout=None, report=None, label=None, **reader_options):
    """Load a file using the native content detector."""
    reader = _file_adapter(_FILE_READERS, format, path)
    diagnostic_format = Path(path).suffix if reader is not None and format is None else format
    with _diagnostics(report, 'import', diagnostic_format, path, label) as collected:
        if text_layout is not None and context is not None:
            raise TypeError('put the text layout in the supplied import context')
        if reader is not None:
            _selector(Family, family, 'family')
            return reader(path, **_custom_options(reader_options, context=context, text_layout=text_layout))
        _reject_file_options(reader_options)
        options = context if context is not None else ImportContext()
        return _native.read_file(Path(path), format=_selector(Format, format, 'format'),
                                 family=_selector(Family, family, 'family'), report=collected, label=label,
                                 asc_encoding=options.asc_encoding, font_layout=text_layout if text_layout is not None else options.font_layout,
                                 adapter_options=_adapter_options(options))


def _parse_source(data, format, family, context, encoding, retain_source, source, report, label):
    format = _selector(Format, format, 'format')
    family = _selector(Family, family, 'family')
    identity = input_identity(data)
    if identity.format is None or _selector(Format, identity.format, 'format') in _BINARY_FORMATS:
        return _parse_model(data, format, family, context, report, label, source)
    if format is not None and format.name != identity.format:
        raise _unsupported(f'expected {format.name} input, found {identity.format}', reason='format',
                           family=identity.family, format=identity.format, version=identity.version)
    if identity.family is None or (family is not None and family.name != identity.family):
        raise _unsupported(f'unexpected input family {identity.family!r}', reason='family',
                           family=identity.family, format=identity.format, version=identity.version)
    from .source_syntax import load_text_source

    if isinstance(data, str) and identity.format == 'asc':
        data = data.lstrip('\ufeff')
    return load_text_source(data, format=identity.format, family=identity.family, source=source,
                            encoding=encoding, retain_source=retain_source)


def parse_source(data, *, format=None, family=None, context=None, encoding=None,
                 retain_source=True, report=None, label=None, source=None):
    """Inspect public ASC/XML syntax, or decode a binary document with its native reader."""
    source = str(source) if source is not None else None
    with _diagnostics(report, 'import', format, source, label) as collected:
        return _parse_source(data, format, family, context, encoding, retain_source, source, collected, label)


def read_source(path, *, format=None, family=None, context=None, encoding=None,
                retain_source=True, report=None, label=None, **reader_options):
    """Inspect a source file, selecting its format from its contents."""
    reader = _file_adapter(_FILE_READERS, format, path)
    diagnostic_format = Path(path).suffix if reader is not None and format is None else format
    with _diagnostics(report, 'import', diagnostic_format, path, label) as collected:
        if reader is not None:
            _selector(Family, family, 'family')
            return reader(path, **_custom_options(reader_options, context=context, encoding=encoding,
                                                 retain_source=None if retain_source is True else retain_source))
        _reject_file_options(reader_options)
        path = Path(path)
        return _parse_source(path.read_bytes(), format, family, context, encoding, retain_source,
                             str(path), collected, label)


def _export_selection(document, format, family):
    document = _model(document)
    if not isinstance(document, Document):
        raise TypeError('expected an editable native Document; use read() or parse() to import a design')
    target = _selector(Format, format, 'format')
    if target is None:
        raise _unsupported('an output format is required', reason='format')
    selected = _selector(Family, family, 'family')
    if selected is not None and document.family != selected:
        raise _unsupported('output family differs from the document', reason='family',
                           family=document.family.name, format=target.name)
    return document, target


def _serialize(document, target, version, context, report, label, destination):
    options = context if context is not None else ExportContext()
    return _native.serialize(document, format=target, version=options.version if version is None else version,
                             report=report, label=label, allow_earlier_version=options.allow_earlier_version,
                             font_layout=options.font_layout, asc_encoding=options.asc_encoding,
                             file=str(destination) if destination is not None else None,
                             adapter_options=_adapter_options(options))


def serialize(document, *, format, family=None, version=None, context=None, report=None, label=None, destination=None):
    """Serialize an editable document through its native family adapter."""
    with _diagnostics(report, 'export', format, destination, label) as collected:
        document, target = _export_selection(document, format, family)
        return _serialize(document, target, version, context, collected, label, destination)


def project(document, *, format, family=None, version=None, context=None, report=None, label=None):
    """Inspect the ASC or XML syntax produced by the native writer."""
    from .source_syntax import load_text_source

    with _diagnostics(report, 'export', format, None, label) as collected:
        document, target = _export_selection(document, format, family)
        if target in _BINARY_FORMATS:
            raise ValueError('binary output has no text tree. Use serialize().')
        data = _serialize(document, target, version, context, collected, label, None)
        return load_text_source(data, format=target.name, family=document.family.name, retain_source=False)


def write(document, path, *, format=None, family=None, version=None, context=None, report=None, label=None, **writer_options):
    """Serialize a document to a file, inferring the destination format from its suffix by default."""
    format = Path(path).suffix if format is None else format
    staged = None
    try:
        with _diagnostics(report, 'export', format, path, label) as collected:
            writer = _file_adapter(_FILE_WRITERS, format, path)
            if writer is not None:
                _selector(Family, family, 'family')
                return writer(_model(document), path, **_custom_options(writer_options, version=version,
                                                                      context=context, report=report))
            _reject_file_options(writer_options)
            options = context if context is not None else ExportContext()
            document, target = _export_selection(document, format, family)
            save = _native._prepare_write_file if report is None else _native.write_file
            staged = save(Path(path), document, format=target, version=options.version if version is None else version,
                          report=collected, label=label, allow_earlier_version=options.allow_earlier_version,
                          font_layout=options.font_layout, asc_encoding=options.asc_encoding,
                          adapter_options=_adapter_options(options))
        if staged is not None:
            staged.publish()
    finally:
        if staged is not None:
            staged.discard()


def _serialize_as(format, name, *, text=False):
    def convert(self, *, version=None, context=None, report=None, label=None):
        data = serialize(self, format=format, version=version, context=context, report=report, label=label)
        if not text:
            return data
        if format == Format.asc:
            from .common.asc import decode_text
            return decode_text(data)[0]
        return data.decode('utf-8')

    convert.__name__ = name
    return convert


def _save_as(format):
    def save(self, path, *, version=None, context=None, report=None, label=None):
        return write(self, path, format=format, version=version, context=context, report=report, label=label)

    save.__name__ = f'save_{format.name}'
    return save


for _type in (Document, UnitDocument):
    _type.serialize = serialize
    _type.write = write
    for _format in Format:
        _name = _format.name
        setattr(_type, f'to_{_name}_bytes', _serialize_as(_format, f'to_{_name}_bytes'))
        setattr(_type, f'save_{_name}', _save_as(_format))
        if _format not in _BINARY_FORMATS:
            setattr(_type, f'to_{_name}', _serialize_as(_format, f'to_{_name}', text=True))


def _for_family(operation, family):
    @wraps(operation)
    def run(*args, **options):
        return operation(*args, family=family, **options)

    return run


for _family in (schematic, pcb, component, pattern):
    _key = _family.__name__.rsplit('.', 1)[-1]
    for _operation in (export_context, format_capabilities, parse, parse_source, project,
                       read, read_source, serialize, write):
        setattr(_family, _operation.__name__, _for_family(_operation, _key))
    _family.Document = Document
    _family.ImportContext = ImportContext
    _family.ExportContext = ExportContext

schematic.new_document = schematic.new_schematic
component.new_document = component.new_library
pattern.new_document = pattern.new_library
new_schematic = schematic.new_schematic
