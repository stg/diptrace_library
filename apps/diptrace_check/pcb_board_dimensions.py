"""Verify stored coordinates and display options of PCB board dimensions."""

from collections import defaultdict
import re

from .acceptance import _PCB_BOARD, _asc_scalar, _number_equals, _wire_grid
from .pcb_placement_precision import _wire_number


PCB_ASC_DIMENSION_MONOSPACE = 'dimension-font-monospace'
PCB_ASC_DIMENSION_SELECTION = 'dimension-selection'

_DIMENSIONS = _PCB_BOARD+'/Dimensions[1]/'
_MEMBER = re.compile(r'(?P<owner>/Board\[1\]/Dimensions\[1\]/Dimension\[\d+\])/(?P<field>\w+)')
_IDENTITY = ('@record', 'Enabled', 'Type', 'Layer', 'NonSignalLayer', 'Group', 'Attachment1', 'Attachment2',
             'AttachmentContainer1', 'AttachmentContainer2', 'Connected1', 'Connected2')
_COORDINATES = ('X1', 'Y1', 'X2', 'Y2', 'XD', 'YD')
_LENGTH_FIELDS = (*_COORDINATES, 'ArrowSize')
_LENGTH = ('number', 'shared length')
_DISABLED = ('boolean', '', False)
_OPTION_NOTICES = {'FontMono': PCB_ASC_DIMENSION_MONOSPACE, 'Selected': PCB_ASC_DIMENSION_SELECTION}
_GRID = 'pcb-positional-board-dimension-grid'


def _saved_dimension_geometry(original, reopened, raw):
    a, b = (tuple(row[field] for field in _LENGTH_FIELDS) for row in (original, reopened))
    if (any(not _wire_number(earlier) or not _wire_number(later) or _wire_grid(earlier) != later
            for earlier, later in zip(a, b, strict=True))
            or (a[-1] > 0) != (b[-1] > 0) or (a[-1] < 0) != (b[-1] < 0)):
        return False
    points = [set(zip(values[:6:2], values[1:6:2], strict=True)) for values in (a, b)]
    if len(points[0]) != len(points[1]):
        return False
    if raw is not None:
        for field, measured in zip(_LENGTH_FIELDS, b, strict=True):
            token = _asc_scalar(raw, field)
            if (token is None or token.arguments[0].kind != 'number' or token.arguments[0].unit
                    or not _number_equals(token.values[0], measured)):
                return False
    return True


def pcb_positional_board_dimensions(before, after, left, right, notices, *, load_asc=None):
    """Keep the saved dimension's targets and account for its verified projections."""
    if not hasattr(before, 'select') or not hasattr(after, 'select'):
        return {}
    candidates = defaultdict(set)
    for path in left.keys() | right.keys():
        if not path.startswith(_DIMENSIONS) or left.get(path) == right.get(path) or (match := _MEMBER.fullmatch(path)) is None:
            continue
        field = match['field']
        a, b = left.get(path), right.get(path)
        if ((field in _LENGTH_FIELDS and a is not None and b is not None and a[:2] == b[:2] == _LENGTH)
                or (load_asc is not None and field in _OPTION_NOTICES and b is None and a[:2] == _DISABLED[:2])
                or (load_asc is None and field == 'Selected' and a is None and b == _DISABLED)):
            candidates[match['owner']].add(field)
    rules = {}
    for owner, fields in candidates.items():
        if any(left.get(owner+'/'+key) != right.get(owner+'/'+key) for key in _IDENTITY):
            continue
        old, new = (doc.select(owner) for doc in (before, after))
        if len(old) != 1 or len(new) != 1 or not new[0]['Enabled']:
            continue
        raw = None
        if load_asc is not None:
            rows = load_asc().select(owner)
            if len(rows) != 1:
                continue
            raw = rows[0]
            if any(raw.scalar(field) != new[0][field] for field in ('Type', 'Layer', 'Connected1', 'Connected2')):
                continue
        lengths = fields.intersection(_LENGTH_FIELDS)
        fill_selection = raw is None and 'Selected' in fields
        if (lengths or fill_selection) and _saved_dimension_geometry(old[0], new[0], raw):
            rules.update((owner+'/'+field, _GRID) for field in lengths)
            if fill_selection:
                rules[owner+'/Selected'] = 'pcb-dip-unselected-board-dimension'
        if raw is None:
            continue
        for field in fields & _OPTION_NOTICES.keys():
            path = owner+'/'+field
            if raw.children(field) or (field == 'FontMono' and left[path] != _DISABLED
                                       and left.get(owner+'/FontName') != right.get(owner+'/FontName')):
                continue
            if left[path] == _DISABLED:
                rules[path] = 'pcb-asc-dimension-neutral-options'
            elif owner in notices.get(_OPTION_NOTICES[field], ()):
                rules[path] = _OPTION_NOTICES[field]
    return rules
