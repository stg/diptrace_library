"""Verify the redundant ASC box after sheet text loses its quotes."""
from fractions import Fraction
import re

from diptracelib import _diptrace_native

from .reference import _source_rows


_RULE = 'schematic-asc-sanitized-text-box'
_SHAPE = re.compile(r'(/Schematic\[1\]/Shapes\[1\]/Shape\[\d+\])(?:/TextLine\[1\]/pt\[\d+\])?')
_STYLE = ('Type', 'FontName', 'VectorFont', 'FontSize', 'FontWidth', 'FontScale', 'TextHorz', 'TextVert', 'LineSpacing')
_COORDINATES = tuple(f'/Points[1]/pt[{point}]/@{axis}' for point in (1, 2) for axis in (0, 1))


def _anchor(drawing):
    return tuple((point['X'], point['Y']) for point in drawing.child('Points_New').children('pt'))


def _text(drawing):
    return tuple(row['Text'] for row in drawing.child('TextLine').children('pt'))


def _shape_rows(shape, paths):
    ordinary, coordinates = {}, {}
    for path, fact in _source_rows(shape, shape.path):
        if path in paths:
            if fact[:2] != ('serialized-number', 'serialized units'):
                return None, None
            coordinates[path] = Fraction(fact[2]) * 10_000
        else:
            ordinary[path] = fact
    return ordinary, coordinates


def schematic_asc_text_box_projection(original, saved, owners, font_layout):
    paths = {match[1] for owner in owners if (match := _SHAPE.fullmatch(owner))}
    measure = getattr(_diptrace_native, '_schematic_asc_sheet_text_box', None)
    if not paths or measure is None or not hasattr(original, 'select') or not hasattr(saved, 'select'):
        return None

    candidates = {}
    for path in paths:
        before, after = original.select(path), saved.select(path)
        if len(before) != 1 or len(after) != 1:
            continue
        a, b = before[0], after[0]
        if (a['Type'] != 10 or any(a.get(name) != b.get(name) for name in _STYLE)
                or not (anchor := _anchor(a)) or len(anchor) != 1 or anchor != _anchor(b)):
            continue
        text, written = _text(a), _text(b)
        if text != written and tuple(re.sub('["\r\n]', '!', line) for line in text) == written:
            candidates[path] = a, b
    if not candidates:
        return None

    def projection(earlier, later):
        rules = {}
        for path, (original_shape, saved_shape) in candidates.items():
            first, last = earlier.select(path), later.select(path)
            if len(first) != 1 or len(last) != 1:
                continue
            a, b = first[0], last[0]
            fields = a.children('Orientation')
            if len(fields) != 1 or len(fields[0].values) != 1:
                continue
            turns = fields[0].values[0]
            if type(turns) is not int or turns not in range(4):
                continue
            coordinate_paths = tuple(path + suffix for suffix in _COORDINATES)
            first_body, first_box = _shape_rows(a, coordinate_paths)
            last_body, last_box = _shape_rows(b, coordinate_paths)
            if first_body is None or first_body != last_body or first_box.keys() != last_box.keys() or len(first_box) != 4:
                continue
            try:
                first_expected = tuple(measure(original_shape, turns, font_layout))
                last_expected = tuple(measure(saved_shape, turns, font_layout))
            except (LookupError, RuntimeError, ValueError, OverflowError):
                continue
            if (tuple(first_box[key] for key in coordinate_paths) == first_expected
                    and tuple(last_box[key] for key in coordinate_paths) == last_expected):
                rules.update((key, _RULE) for key in coordinate_paths if first_box[key] != last_box[key])
        return rules

    return projection
