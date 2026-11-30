"""Typed XML syntax shared by DipTrace document-family adapters.

Each family supplies its public vocabulary as a dialect. Element ownership,
XML character validation and parsing are independent of family normalization.
"""
from decimal import Decimal
import re
from xml.parsers import expat

from dataclasses import dataclass, field
from .source_tree import SourceDocument, SourceElement
from .syntax_values import Value, _valid_element_name

_NUMBER = re.compile(r'[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?\Z')

@dataclass(frozen=True)
class XmlDialect:
    """Public XML vocabulary; ambiguous names can use (owner, name) keys."""
    format: str = 'xml'
    source_type: str | None = None
    representation: str = 'xml'
    number_attributes: frozenset[str | tuple[str, str]] = field(default_factory=frozenset)
    boolean_attributes: frozenset[str | tuple[str, str]] = field(default_factory=frozenset)
    boolean_text: frozenset[str | tuple[str, str]] = field(default_factory=frozenset)
    number_text: frozenset[tuple[str, str]] = field(default_factory=frozenset)
    root_tag: str = 'Source'


DEFAULT_DIALECT = XmlDialect()


def _number(text):
    if not _NUMBER.fullmatch(text.strip()):
        raise ValueError(f'invalid XML numeric value: {text!r}')
    value = Decimal(text.strip())
    return Value(int(value) if '.' not in text and 'e' not in text.lower() else value,
                 'number', lexeme=text)


def _boolean(text):
    if text not in ('Y', 'N'):
        raise ValueError(f'invalid XML boolean value: {text!r}')
    return Value(text == 'Y', 'boolean')


def _listed(vocabulary, parent, name):
    return name in vocabulary or (parent, name) in vocabulary


def syntax_role(node):
    """Inspect an XML role without creating an otherwise absent notes map."""
    notes = node._annotations
    return notes.get('xml_role') if notes is not None else None


def _attribute_value(name, text, dialect, parent=''):
    if _listed(dialect.boolean_attributes, parent, name):
        return _boolean(text)
    if _listed(dialect.number_attributes, parent, name):
        return _number(text)
    return Value(text, 'string')


def _load_tree(data, document, *, source, dialect, retain_source):
    parser = expat.ParserCreate()
    parser.ordered_attributes = True
    stack = [document.root]
    pending = [[]]

    def flush():
        if pending[-1]:
            stack[-1]._items.append(Value(''.join(pending[-1]), 'string'))
            pending[-1].clear()

    def start(name, attributes):
        if len(stack) > 256:
            raise ValueError('XML nesting exceeds 256 elements')
        if not _valid_element_name(name):
            raise ValueError(f'unsupported XML element name: {name!r}')
        flush()
        node = stack[-1]._append_import(SourceElement(name))
        node._annotations = {'xml_role': 'element'}
        if retain_source:
            node._annotations['xml_line'] = parser.CurrentLineNumber
        for index in range(0, len(attributes), 2):
            key, text = attributes[index:index+2]
            if not _valid_element_name(key):
                raise ValueError(f'invalid element kind: {key!r}')
            attribute = SourceElement(key, _attribute_value(key, text, dialect, name))
            attribute._annotations = {'xml_role': 'attribute'}
            node._append_import(attribute)
        stack.append(node)
        pending.append([])

    def finish(name):
        flush()
        node = stack.pop()
        pending.pop()
        children = [child for child in node.children()
                    if syntax_role(child) != 'attribute']
        values = node.arguments
        if children and not any(str(value.value).strip() for value in values):
            node._items = [item for item in node._items if isinstance(item, SourceElement)]
        elif not children and len(values) == 1:
            text = values[0].value
            parent = stack[-1].kind
            if _listed(dialect.boolean_text, parent, node.kind):
                node._items = [_boolean(text), *node.children()]
            elif (parent, node.kind) in dialect.number_text:
                node._items = [_number(text), *node.children()]

    def comment(text):
        flush()
        node = stack[-1]._append_import(SourceElement('Comment', text))
        node._annotations = {'xml_role': 'comment'}

    def instruction(target, text):
        flush()
        node = stack[-1]._append_import(SourceElement('ProcessingInstruction', target, text))
        node._annotations = {'xml_role': 'instruction'}

    def doctype(*arguments):
        raise ValueError('DipTrace XML does not use document type declarations')

    parser.StartElementHandler = start
    parser.EndElementHandler = finish
    parser.CharacterDataHandler = lambda text: pending[-1].append(text)
    parser.CommentHandler = comment
    parser.ProcessingInstructionHandler = instruction
    parser.StartDoctypeDeclHandler = doctype
    try:
        parser.Parse(data, True)
    except expat.ExpatError as error:
        raise ValueError(f'invalid {dialect.format.upper()} at line {error.lineno}, column {error.offset}: {error}') from error
    root = document.root.child(dialect.root_tag)
    if root is None or dialect.source_type is not None and root.scalar('Type') != dialect.source_type:
        raise ValueError(f'expected {dialect.root_tag} Type="{dialect.source_type}"'
                         if dialect.source_type else f'expected {dialect.root_tag} element')
    document.metadata.update(source_format=dialect.format, source_path=source,
                             source_version=root.scalar('Version'),
                             units=root.scalar('Units'),
                             xml_semantic_mapping_complete=False)
    return document


def load_source(data, *, source=None, dialect=DEFAULT_DIALECT, retain_source=True):
    document = _load_tree(data, SourceDocument(representation=dialect.representation),
                          source=source, dialect=dialect, retain_source=retain_source)
    document._index_children()
    return document
