"""Compare named model facts without depending on a particular document family."""
from collections import Counter
from decimal import Decimal


def snapshot(document):
    """Capture typed fields and the targets of their current references."""
    return document._comparison_snapshot()


def compare(before, after, *, tolerance, examples=20):
    """Small scalar numerical differences are reported, never silently removed.

    Integer settings, flags, text and references remain exact. The threshold is
    in each field's documented model unit, not an inferred physical distance.
    """
    changes = ((path, before.get(path), after.get(path), path in before, path in after)
               for path in sorted(before.keys() | after.keys())
               if before.get(path) != after.get(path))
    return _compare_changes(changes, tolerance=tolerance, examples=examples)


def compare_ordered(before, after, *, tolerance, examples=20):
    """Compare sorted, unique ``(path, fact)`` rows without storing both maps.

    Use the same classifications and example order as :func:`compare`. Reject
    unordered or duplicate paths so a streaming producer cannot hide content.
    """
    return _compare_changes(_ordered_changes(before, after),
                            tolerance=tolerance, examples=examples)


def _ordered_rows(rows):
    previous = None
    for path, fact in rows:
        if previous is not None and path <= previous:
            raise ValueError('comparison paths must be sorted and unique: '+path)
        previous = path
        yield path, fact


def _ordered_changes(before, after):
    left, right = iter(_ordered_rows(before)), iter(_ordered_rows(after))
    a, b = next(left, None), next(right, None)
    while a is not None or b is not None:
        if b is None or (a is not None and a[0] < b[0]):
            yield a[0], a[1], None, True, False
            a = next(left, None)
        elif a is None or b[0] < a[0]:
            yield b[0], None, b[1], False, True
            b = next(right, None)
        else:
            if a[1] != b[1]:
                yield a[0], a[1], b[1], True, True
            a, b = next(left, None), next(right, None)


def _compare_changes(changes, *, tolerance, examples):
    counts, important, rounding, maxima = Counter(), [], [], {}
    for path, a, b, a_present, b_present in changes:
        delta = None
        if not a_present:
            kind = 'added'
        elif not b_present:
            kind = 'removed'
        elif (a[:2] == b[:2] and a[0] in ('number', 'serialized-number') and
              not (a[0] == 'serialized-number' and all(type(v) is int for v in (a[2], b[2]))) and
              all(isinstance(v, (int, float, Decimal)) and not isinstance(v, bool) for v in (a[2], b[2]))):
            delta = abs(Decimal(str(a[2]))-Decimal(str(b[2])))
            if not delta.is_finite():
                raise ValueError('non-finite numeric comparison at '+path)
            unit = a[1] or 'unspecified model units'
            maxima[unit] = max(maxima.get(unit, Decimal(0)), delta)
            kind = 'rounding' if delta <= tolerance else 'numeric'
        else:
            kind = 'data'
        counts[kind] += 1
        sample = rounding if kind == 'rounding' else important
        if len(sample) < examples:
            sample.append(dict(path=path, kind=kind, unit=(b or a)[1],
                               before=a[2] if a else None, after=b[2] if b else None, delta=delta))
    return dict(counts=dict(counts), maximum_numeric_delta_by_unit=maxima,
                needs_review=any(n for kind, n in counts.items() if kind != 'rounding'),
                examples=(important+rounding)[:examples])
