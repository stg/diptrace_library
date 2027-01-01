"""ASC lexical syntax shared by the document-family adapters.

This module handles parentheses, scalar values and optional source spelling.
Family normalization, schemas, references and output layout belong to adapters.
"""
from __future__ import annotations

from array import array
from codecs import lookup
from decimal import Decimal
from functools import lru_cache
import re
from weakref import WeakValueDictionary

from .source_tree import SourceDocument, SourceElement
from .syntax_values import SourceSpan, Value
from .text.windows_1252 import decode as decode_ansi


_TOKEN = re.compile(r'\s*([()]|"[^"]*"|[^\s()"]+|")?', re.DOTALL)
_NUMBER = re.compile(r"-?(?:[0-9]+(?:\.[0-9]+)?)(%)?\Z")
_NAME = re.compile(r"[A-Za-z_][A-Za-z_0-9]*\Z")
_END_RECORD = re.compile(r'\(\s*\)\s*\Z')
# These additional bytes decode to characters recognized by Unicode \s.
_ANSI_SPACE = br'\s\x1c-\x1f\xa0'
_ANSI_TOKEN = re.compile(br'['+_ANSI_SPACE+br']*([()]|"[^"]*"|[^'+_ANSI_SPACE+br'()"]+|")?', re.DOTALL)
_ANSI_NAME = re.compile(_NAME.pattern.encode("ascii"))
_ANSI_END_RECORD = re.compile(br'\(['+_ANSI_SPACE+br']*\)['+_ANSI_SPACE+br']*\Z')
_INDEX_KIND_BITS = 12


@lru_cache(maxsize=4096)
def _plain_value(token):
    """Share immutable token values when source positions are not requested."""
    if isinstance(token, bytes):
        token = decode_ansi(token)
    if token.startswith('"'):
        return Value(token[1:-1], 'string', lexeme=token)
    if _NUMBER.fullmatch(token):
        unit = '%' if token.endswith('%') else ''
        number = token.rstrip('%')
        return Value(Decimal(number) if '.' in number else int(number), 'number', unit, token)
    return Value(token, 'symbol', lexeme=token)


def _events(text, end):
    if isinstance(text, bytes):
        tokens, name = _ANSI_TOKEN, _ANSI_NAME
        begin, close, quote = b"(", b")", b'"'
    else:
        tokens, name = _TOKEN, _NAME
        begin, close, quote = "(", ")", '"'
    opening = None
    depth = 0
    for match in tokens.finditer(text, 0, end):
        token = match[1]
        if token is None:
            break
        start, stop = match.span(1)
        if token == quote:
            if stop == end:
                raise ValueError(f"unterminated string at character {start}")
            raise ValueError(f"invalid ASC token at character {start}")
        if opening is not None:
            if not name.fullmatch(token):
                raise ValueError(f"expected element name at character {start}")
            depth += 1
            yield "record", token, opening, stop
            opening = None
        elif token == begin:
            opening = start
        elif token == close:
            if not depth:
                raise ValueError(f"unexpected ')' at character {start}")
            depth -= 1
            yield "end", token, start, stop
        else:
            if not depth:
                raise ValueError(f"value outside an ASC element at character {start}")
            yield "value", token, start, stop
    if depth or opening is not None:
        raise ValueError("unclosed ASC element")


def _load_tree(text, end, *, source, retain_source, retain_record_spans):
    doc = SourceDocument(representation="asc")
    stack = [doc.root]
    starts = [] if retain_source or retain_record_spans else None
    for event, token, start, stop in _events(text, end):
        if event == "record":
            stack.append(stack[-1]._append_import(SourceElement(token)))
            if starts is not None:
                starts.append(start)
        elif event == "end":
            node = stack.pop()
            if starts is not None:
                start = starts.pop()
                if retain_source or node.kind in retain_record_spans:
                    node.source = SourceSpan("asc", start, stop, source)
        else:
            span = SourceSpan("asc", start, stop, source) if retain_source else None
            if not retain_source:
                value = _plain_value(token)
            elif token.startswith('"'):
                value = Value(token[1:-1], "string", lexeme=token, source=span)
            elif _NUMBER.fullmatch(token):
                unit = "%" if token.endswith("%") else ""
                number = token.rstrip("%")
                value = Value(Decimal(number) if "." in number else int(number), "number", unit, token, span)
            else:
                # Some public records use unquoted names, including layer
                # names containing punctuation. Only record heads are names in
                # the identifier grammar; scalar atoms have a wider grammar.
                value = Value(token, "symbol", lexeme=token, source=span)
            stack[-1]._items.append(value)
    doc._index_children()
    doc.metadata.update(source_format="asc", source_path=source)
    return doc


class _AscIndex:
    """Token ranges and record links for a read-only ASC tree."""

    __slots__ = ("text", "rows", "names", "_atom_bit", "_kind_bits", "_kind_mask", "_labels", "_views")

    def __init__(self, text, end):
        self.text = text
        # A record stores a packed name and ordinal, its subtree end and parent.
        # A zero header stores an extended name and ordinal after those links.
        # An atom stores only its token bounds. A tag bit in the start word
        # distinguishes it from a record header without allocating another word.
        # A scalar uses at most two words per character. Even an extended
        # record uses only five words for at least three input characters.
        word_type = "I" if end < 2**31 - 2 else "Q"
        self._atom_bit = atom_bit = 1 << (31 if word_type == "I" else 63)
        self._kind_bits = kind_bits = _INDEX_KIND_BITS
        self._kind_mask = kind_mask = (1 << kind_bits) - 1
        self.rows = rows = array(word_type, (1, 0, 0))
        self.names = names = [None, ""]
        name_ids = {}
        stack = [(0, {})]
        for event, token, start, stop in _events(text, end):
            if event == "record":
                kind = name_ids.get(token)
                if kind is None:
                    name_ids[token] = kind = len(names)
                    names.append(token.decode("ascii") if isinstance(token, bytes) else token)
                parent, counts = stack[-1]
                counts[kind] = ordinal = counts.get(kind, 0)+1
                stack.append((len(rows), {}))
                header = (ordinal << kind_bits) | kind
                if kind <= kind_mask and header < atom_bit:
                    rows.extend((header, 0, parent))
                else:
                    rows.extend((0, 0, parent, kind, ordinal))
            elif event == "end":
                row, _ = stack.pop()
                rows[row+1] = len(rows)
            else:
                rows.extend((atom_bit | start, stop))
        rows[1] = len(rows)
        self._labels = {}
        self._views = WeakValueDictionary()

    def node(self, row):
        current = self._views.get(row)
        if current is None:
            current = self._views[row] = _AscElement(self, row)
        return current

    def item_rows(self, row):
        rows = self.rows
        at = row + (3 if rows[row] else 5)
        end = rows[row+1]
        atom_bit = self._atom_bit
        kind_mask = self._kind_mask
        while at < end:
            header = rows[at]
            if header < atom_bit:
                yield at, header & kind_mask if header else rows[at+3]
                at = rows[at+1]
            else:
                yield at, 0
                at += 2

    def record_identity(self, row):
        header = self.rows[row]
        if header:
            return header & self._kind_mask, header >> self._kind_bits
        return self.rows[row+3], self.rows[row+4]

    def argument(self, row):
        start, stop = self.rows[row] ^ self._atom_bit, self.rows[row+1]
        return _plain_value(self.text[start:stop])


class _AscElement(SourceElement):
    __slots__ = ("_index", "_row", "__weakref__")

    def __init__(self, index, row):
        self._index = index
        self._row = row
        kind, self._ordinal = index.record_identity(row)
        self._kind = index.names[kind]
        self._annotations = self.source = None

    @property
    def parent(self):
        return self._index.node(self._index.rows[self._row+2]) if self._row else None

    @property
    def path(self):
        index, row = self._index, self._row
        rows, names, labels = index.rows, index.names, index._labels
        parts = []
        while row:
            header = rows[row]
            label = labels.get(header)
            if label is None:
                kind, ordinal = index.record_identity(row)
                label = f"{names[kind]}[{ordinal}]"
                if header and len(labels) < 4096:
                    labels[header] = label
            parts.append(label)
            row = rows[row+2]
        return "/" + "/".join(reversed(parts))

    @property
    def items(self):
        index = self._index
        return tuple(index.node(row) if kind else index.argument(row) for row, kind in index.item_rows(self._row))

    @property
    def arguments(self):
        index = self._index
        return tuple(index.argument(row) for row, kind in index.item_rows(self._row) if not kind)

    def children(self, kind=None):
        index = self._index
        return [index.node(row) for row, name in index.item_rows(self._row)
                if name and (kind is None or index.names[name] == kind)]

    def child(self, kind):
        index = self._index
        return next((index.node(row) for row, name in index.item_rows(self._row) if name and index.names[name] == kind),
                    None)


def _syntax_end(text, library):
    pattern = _ANSI_END_RECORD if isinstance(text, bytes) else _END_RECORD
    marker = pattern.search(text) if library else None
    return marker.start() if marker is not None else len(text)


def without_library_terminator(text):
    return text[:_syntax_end(text, True)]


def load_source(data, *, source=None, retain_source=True, encoding=None, library=False, retain_record_spans=()):
    text = data if isinstance(data, str) else decode_text(data, encoding=encoding)[0]
    return _load_tree(text, _syntax_end(text, library), source=source, retain_source=retain_source,
                      retain_record_spans=retain_record_spans)


def load_indexed_source(data, *, source=None, encoding=None, library=False):
    """Inspect an ASC document with values decoded only when visited."""
    data = _token_source(data, encoding)
    index = _AscIndex(data, _syntax_end(data, library))
    doc = SourceDocument(representation="asc")
    doc.root = index.node(0)
    doc.metadata.update(source_format="asc", source_path=source)
    return doc


def top_level_arguments(data, kind, *, encoding=None):
    """Read arguments of one root record while checking syntax without a tree."""
    data = _token_source(data, encoding)
    key = kind.encode('ascii') if isinstance(data, bytes) else kind
    depth = 0
    matches = []
    arguments = None
    for event, token, _, _ in _events(data, len(data)):
        if event == 'record':
            if depth == 0:
                arguments = [] if token == key else None
                if arguments is not None:
                    matches.append(arguments)
            depth += 1
        elif event == 'end':
            depth -= 1
        elif depth == 1 and arguments is not None:
            arguments.append(_plain_value(token).value)
    if len(matches) != 1:
        raise LookupError(f'expected one match for {kind!r}, found {len(matches)}')
    return tuple(matches[0])


def _token_source(data, encoding):
    if isinstance(data, str):
        return data
    data, encoding = _source_bytes(data, encoding)
    return data if lookup(encoding).name == 'cp1252' else data.decode(encoding)


def _source_bytes(data, encoding):
    if not isinstance(data, (bytes, bytearray, memoryview)):
        raise TypeError('ASC input must be bytes, bytearray or memoryview')
    data = bytes(data)
    if encoding is None:
        encoding = "utf-8-sig" if data.startswith(b"\xef\xbb\xbf") else "cp1252"
    return data, encoding


def decode_text(data, *, encoding=None):
    """Decode ASC bytes and return the text and selected character encoding."""
    data, encoding = _source_bytes(data, encoding)
    text = decode_ansi(data) if lookup(encoding).name == 'cp1252' else data.decode(encoding)
    return text, encoding
