"""User-supplied export references, without normalizing away their syntax."""
import gc
from dataclasses import dataclass
from pathlib import Path

import diptracelib as lib
from diptracelib.common import xml
from diptracelib.common.source_tree import SourceElement
from diptracelib.source_syntax import load_text_source
from ..common.cli import PROCESSING_ERRORS
from .comparison import compare, compare_ordered, snapshot


def source_document(data, *, format, family, retain_source=False):
    """Retain unknown fields and ordered values, without unused spelling spans."""
    return load_text_source(data, format=format, family=family, retain_source=retain_source)


def _library_save_token(document):
    if document.metadata.get('source_format') in ('elixml', 'libxml'):
        library = document.root.one('Library')
        return next((node for node in library.children('UID32') if xml.syntax_role(node) == 'attribute'), None)
    return None


def _node_facts(node, path, save_token):
    if xml.syntax_role(node) in ('comment', 'instruction'):
        return
    yield path, ('record', '', node.kind)
    content = []
    argument = 0
    for item in node.items:
        if isinstance(item, SourceElement):
            if xml.syntax_role(item) not in ('attribute', 'comment', 'instruction'):
                content.append(('element', item.kind))
        else:
            content.append(('value', argument))
            argument += 1
    yield path+'/@content', ('order', '', tuple(content))
    for index, value in enumerate(node.arguments):
        kind = 'serialized-number' if value.kind == 'number' else value.kind
        unit = value.unit or ('serialized units' if value.kind == 'number' else '')
        scalar = value.value
        # Saving a standalone library can issue a fresh header token. Preserve
        # its presence and report malformed values or uses elsewhere as usual.
        if node is save_token and type(scalar) is int and 0 <= scalar <= 0xFFFFFFFF:
            kind, unit, scalar = 'save-token', '', None
        yield path+f'/@{index}', (kind, unit, scalar)


def source_snapshot(document):
    """Ignore spelling/indentation and attribute order; retain ordered content."""
    save_token = _library_save_token(document)
    return dict(fact for node in document.root.walk(include_self=True)
                for fact in _node_facts(node, node.path, save_token))


def source_rows(document):
    """Yield the same lexical facts in path order, retaining only local rows.

    Count every sibling when deriving paths, including XML metadata nodes.
    Sorting each node's immediate entries also orders two-digit ordinals and
    argument indices correctly, without building a complete fact dictionary.
    """
    save_token = _library_save_token(document)

    def visit(node, path):
        entries = [(key, False, fact) for key, fact in _node_facts(node, path, save_token)]
        counts = {}
        for child in node.items:
            if isinstance(child, SourceElement):
                counts[child.kind] = ordinal = counts.get(child.kind, 0)+1
                child_path = path.rstrip('/')+'/'+child.kind+f'[{ordinal}]'
                entries.append((child_path, True, child))
        entries.sort(key=lambda entry: entry[0])
        for key, subtree, value in entries:
            if subtree:
                yield from visit(value, key)
            else:
                yield key, value

    yield from visit(document.root, '/')


@dataclass
class Reference:
    path: Path
    format: str
    version: int | str
    declaration: int | str
    candidates: tuple
    units: str | None
    data: bytes

    @classmethod
    def load(cls, path, *, family, version=None, api=lib):
        path = Path(path)
        data = path.read_bytes()
        identity = api.input_identity(data)
        if identity.family != family:
            raise ValueError(f'{path}: reference family {identity.family!r} differs from {family!r}')
        if identity.format != 'asc' and not (identity.format or '').endswith('xml'):
            raise ValueError(f'{path}: references must be ASC or XML exports')
        capabilities = api.format_capabilities(identity.format, family=family)
        candidates = capabilities.output_versions_for(identity.version)
        selected = max(candidates) if version is None else capabilities.output_version(version)
        if selected not in candidates:
            raise ValueError(f'{path}: output schema {selected} does not match '
                             f'reference version {identity.version!r}')
        raw = source_document(data, format=identity.format, family=family)
        # Standalone ASC has fixed shared units rather than a display-unit
        # declaration. XML and placed-design ASC carry their chosen units.
        fixed_units = identity.format == 'asc' and family in ('pattern', 'component')
        if identity.format == 'asc':
            units = (None,) if fixed_units else raw.root.one('Units').values
        else:
            units = (raw.metadata.get('units'),)
        if len(units) != 1 or not (fixed_units or isinstance(units[0], str)):
            raise ValueError(f'{path}: reference must declare its display units')
        result = cls(path, identity.format, selected, identity.version, candidates, units[0], data)
        # Only bytes and header choices survive loading. Release the temporary
        # lexical tree before the caller prepares another complete design.
        del raw, units
        gc.collect()
        return result

    def context(self, family, *, api=lib):
        # Match the reference's declared display units, without borrowing its
        # design data or substituting it for the supplied source model.
        if self.units is None:
            return None
        return api.export_context(self.format, family=family, units=self.units)

    def check(self, generated, *, actual, family, tolerance, source_tolerance, report, api=lib):
        expected = source_document(self.data, format=self.format, family=family)
        output = source_document(generated, format=self.format, family=family)
        structure = compare_ordered(source_rows(expected), source_rows(output), tolerance=source_tolerance)
        del expected, output
        gc.collect()
        model, error = None, None
        try:
            reference = api.parse(self.data, report=report, label=str(self.path))
            reference.validate()
            model = compare(snapshot(reference), actual, tolerance=tolerance)
        except PROCESSING_ERRORS as failure:
            # Unsupported reference content is itself useful evidence. Keep
            # its direct syntax comparison even when model import cannot finish.
            error = str(failure)
        review = error is not None or model['needs_review'] or structure['needs_review']
        rounding = bool((model and model['counts']) or structure['counts'])
        return dict(path=str(self.path), format=self.format, version=self.version,
                    reference_version=self.declaration, matching_versions=self.candidates,
                    model=model, model_error=error, serialized=structure,
                    status='review' if review else 'rounding' if rounding else 'clean')
