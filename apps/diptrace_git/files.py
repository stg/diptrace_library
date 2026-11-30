"""Atomic output and inexpensive, worktree-local change detection."""
from dataclasses import asdict, dataclass
import hashlib
import json
import os
from pathlib import Path
import re
import tempfile


def json_bytes(value):
    return (json.dumps(value, ensure_ascii=True, indent=2) + '\n').encode('utf-8')


def read_json(path):
    try:
        value = json.loads(path.read_text(encoding='utf-8'))
    except (ValueError, UnicodeError) as error:
        raise ValueError(f'invalid JSON in {path}: {error}') from None
    if not isinstance(value, dict):
        raise ValueError(f'{path}: expected a JSON object')
    return value


def digest(data, *, text=False):
    # Git may check text out with different line endings. That alone must not
    # replace an otherwise untouched original binary.
    if text:
        data = data.replace(b'\r\n', b'\n')
    return hashlib.sha256(data).hexdigest()


_ATTRIBUTE = rb"\s+([A-Za-z_:][\w:.-]*)\s*=\s*(?:\"([^\"]*)\"|'([^']*)')"
_ATTRIBUTES = re.compile(_ATTRIBUTE)
_LIBRARY_HEADER = re.compile(rb'\A(?:\xef\xbb\xbf)?\s*(?:<\?xml\s+[^?]*\?>\s*)?<Library((?:' + _ATTRIBUTE + rb')+)\s*/?>')
_LIBRARY_TYPES = {'elixml': b'DipTrace-ComponentLibrary', 'libxml': b'DipTrace-PatternLibrary'}


def _save_token(data, format):
    header = _LIBRARY_HEADER.match(data)
    if header is None:
        return None
    matches = list(_ATTRIBUTES.finditer(data, header.start(1), header.end(1)))
    attributes = {match[1]: match for match in matches}
    if len(matches) != len(attributes) or b'UID32' not in attributes or b'Type' not in attributes:
        return None
    type_attribute = attributes[b'Type']
    if (type_attribute[2] or type_attribute[3]) != _LIBRARY_TYPES[format]:
        return None
    token = attributes[b'UID32']
    group = 2 if token[2] is not None else 3
    value = token[group]
    return token.span(group) if value.isdigit() and len(value) <= 10 and int(value) <= 0xFFFFFFFF else None


def equivalent_library_xml(first, second, format):
    """Compare generated library XML while allowing a fresh header token."""
    if format not in _LIBRARY_TYPES:
        return False
    first = first.replace(b'\r\n', b'\n')
    second = second.replace(b'\r\n', b'\n')
    a, b = _save_token(first, format), _save_token(second, format)
    if a is None or b is None:
        return False
    left, right = memoryview(first), memoryview(second)
    return left[:a[0]] == right[:b[0]] and left[a[1]:] == right[b[1]:]


def atomic_write(path, data):
    """Replace a complete file, leaving identical output and its mtime alone."""
    if path.is_file() and path.read_bytes() == data:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    name = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, prefix='.diptrace-git-', delete=False) as out:
            name = Path(out.name)
            out.write(data)
        os.replace(name, path)
    finally:
        if name is not None and name.exists():
            name.unlink()
    return True


@dataclass(frozen=True)
class Stamp:
    mtime_ns: int
    ctime_ns: int
    size: int

    @classmethod
    def read(cls, path):
        stat = path.stat()
        return cls(stat.st_mtime_ns, stat.st_ctime_ns, stat.st_size)


@dataclass
class Snapshot:
    stamp: Stamp
    sha256: str
    data: bytes | None = None

    def saved(self):
        return {'stamp': asdict(self.stamp), 'sha256': self.sha256}


def snapshot(path, cached=None, *, text=False, verify=False):
    if not path.exists():
        return None
    stamp = Stamp.read(path)
    if not verify and cached and cached.get('stamp') == asdict(stamp):
        return Snapshot(stamp, cached['sha256'])
    data = path.read_bytes()
    if Stamp.read(path) != stamp:
        raise ValueError(f'{path}: changed while being read; save and try again')
    return Snapshot(stamp, digest(data, text=text), data)


def unchanged(path, before):
    """Recheck immediately before replacing output, including absent outputs."""
    if before is None:
        return not path.exists()
    return path.exists() and Stamp.read(path) == before.stamp
