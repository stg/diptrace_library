"""ASC lexical syntax shared by the document-family adapters.

This module handles parentheses, scalar values and optional source spelling.
Family normalization, schemas, references and output layout belong to adapters.
"""
from __future__ import annotations

from decimal import Decimal
from functools import lru_cache
import re

from .source_tree import SourceDocument, SourceElement
from .syntax_values import SourceSpan, Value


_TOKEN = re.compile(r'\s+|[()]|"[^"]*"|[^\s()"]+', re.DOTALL)
_NUMBER = re.compile(r"-?(?:[0-9]+(?:\.[0-9]+)?)(%)?\Z")
_NAME = re.compile(r"[A-Za-z_][A-Za-z_0-9]*\Z")
_END_RECORD = re.compile(r'\(\s*\)\s*\Z')


@lru_cache(maxsize=4096)
def _plain_value(token):
    """Share immutable token values when source positions are not requested."""
    if token.startswith('"'):
        return Value(token[1:-1], 'string', lexeme=token)
    if _NUMBER.fullmatch(token):
        unit = '%' if token.endswith('%') else ''
        number = token.rstrip('%')
        return Value(Decimal(number) if '.' in number else int(number), 'number', unit, token)
    return Value(token, 'symbol', lexeme=token)


def _load_tree(text, *, source, retain_source):
    doc = SourceDocument(representation="asc")
    stack = [doc.root]
    starts = [] if retain_source else None
    expecting_name = False
    cursor = 0
    for match in _TOKEN.finditer(text):
        if match.start() != cursor:
            raise ValueError(f"invalid ASC token at character {cursor}")
        cursor = match.end()
        token = match.group()
        if token.isspace():
            continue
        if expecting_name:
            if not _NAME.fullmatch(token):
                raise ValueError(f"expected element name at character {match.start()}")
            stack[-1]._kind = token
            expecting_name = False
        elif token == "(":
            node = SourceElement("")
            node._parent = stack[-1]
            stack[-1]._items.append(node)
            stack.append(node)
            if starts is not None:
                starts.append(match.start())
            expecting_name = True
        elif token == ")":
            if len(stack) == 1:
                raise ValueError(f"unexpected ')' at character {match.start()}")
            node = stack.pop()
            if starts is not None:
                node.source = SourceSpan("asc", starts.pop(), match.end(), source)
        else:
            if len(stack) == 1:
                raise ValueError(f"value outside an ASC element at character {match.start()}")
            span = SourceSpan("asc", match.start(), match.end(), source) if retain_source else None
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
    if cursor != len(text):
        raise ValueError(f"unterminated string at character {cursor}")
    if expecting_name or len(stack) != 1:
        raise ValueError("unclosed ASC element")
    doc._index_children()
    doc.metadata.update(source_format="asc", source_path=source)
    return doc


def without_library_terminator(text):
    marker = _END_RECORD.search(text)
    return text[:marker.start()] if marker is not None else text


def load_source(data, *, source=None, retain_source=True, encoding=None, library=False):
    text = data if isinstance(data, str) else decode_text(data, encoding=encoding)[0]
    if library:
        text = without_library_terminator(text)
    return _load_tree(text, source=source, retain_source=retain_source)


def decode_text(data, *, encoding=None):
    """Decode ASC bytes and return the text and selected character encoding."""
    if not isinstance(data, (bytes, bytearray, memoryview)):
        raise TypeError('ASC input must be bytes, bytearray or memoryview')
    data = bytes(data)
    if encoding is None:
        encoding = "utf-8-sig" if data.startswith(b"\xef\xbb\xbf") else "cp1252"
    import codecs
    if codecs.lookup(encoding).name == 'cp1252':
        from .text.windows_1252 import decode
        text = decode(data)
    else:
        text = data.decode(encoding)
    return text, encoding
