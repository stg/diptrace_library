"""Store complete report rows without retaining every comparison in memory."""

import json
from os import SEEK_END


class DifferenceSpool:
    """Store completed comparisons as contiguous ranges in one temporary binary stream."""

    def __init__(self, stream):
        self._stream = stream

    def rows(self):
        return _StoredRows(self._stream)


class _StoredRows:
    def __init__(self, stream):
        self._stream = stream
        self._first = self._last = stream.seek(0, SEEK_END)

    def append(self, row):
        self._stream.write(json.dumps(row, default=str, separators=(',', ':')).encode('utf-8') + b'\n')
        self._last = self._stream.tell()

    def encoded_rows(self):
        self._stream.seek(self._first)
        while self._stream.tell() < self._last:
            line = self._stream.readline()
            if not line.endswith(b'\n'):
                raise OSError('Incomplete difference report row')
            yield line[:-1].decode('utf-8')


def difference_rows(option):
    if isinstance(option, DifferenceSpool):
        return option.rows()
    return [] if option else None


def write_spooled_json(stream, result):
    """Write the usual report shape, reading each stored row once per occurrence."""
    def object_key(key):
        if not isinstance(key, str):
            if key is not None and not isinstance(key, (int, float)):
                raise TypeError(f'Unsupported JSON object key: {type(key).__name__}')
            key = json.dumps(key)
        return json.dumps(key) + ': '

    def write(value, depth):
        if isinstance(value, _StoredRows):
            stream.write('[')
            for index, row in enumerate(value.encoded_rows()):
                stream.write(',\n' if index else '\n')
                stream.write('  ' * (depth + 1) + row)
            if value._first != value._last:
                stream.write('\n' + '  ' * depth)
            stream.write(']')
            return
        if isinstance(value, dict):
            opening, closing = '{', '}'
            entries = ((object_key(key), item) for key, item in value.items())
        elif isinstance(value, (tuple, list)):
            opening, closing = '[', ']'
            entries = (('', item) for item in value)
        else:
            stream.write(json.dumps(value, default=str))
            return
        stream.write(opening)
        for index, (key, item) in enumerate(entries):
            stream.write(',\n' if index else '\n')
            stream.write('  ' * (depth + 1) + key)
            write(item, depth + 1)
        if value:
            stream.write('\n' + '  ' * depth)
        stream.write(closing)

    write(result, 0)
