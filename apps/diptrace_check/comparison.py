"""Compare named model facts without depending on a particular document family."""
from collections import Counter
from decimal import Decimal

from diptracelib import Family

from .acceptance import pattern_default_value
from .report_rows import difference_rows
from .schematic_route_points import shifted_active_route_points


def snapshot(document):
    """Capture typed fields and the targets of their current references."""
    return document._comparison_snapshot()


def model_state(document):
    # Older native builds expose complete snapshots. A current build can keep
    # the compact model and send Python only the changed facts.
    return document if hasattr(document, '_comparison_delta') else snapshot(document)


def model_changes(before, after):
    if isinstance(before, dict):
        return before, after
    left, right = before._comparison_delta(after)
    if (left or right) and before.family == after.family == Family.schematic:
        for path, first, last in shifted_active_route_points(before, after, left, right):
            left[path] = ('reference-position', 'shared length', first)
            right[path] = ('reference-position', 'shared length', last)
    return left, right


def compare_models(before, after, **options):
    left, right = model_changes(before, after)
    return compare(left, right, **options)


def binary_return_rules(left, right, binary_rules, reopened_changes, reopened_rules, owner_match):
    """Keep a binary projection when the full owner survives the return save."""
    original, returned = reopened_changes
    blocked = {owner[0] for path in original.keys() | returned.keys()
               if path not in reopened_rules and original.get(path) != returned.get(path)
               and (owner := owner_match(path))}
    return {path: binary_rules[path] for path in binary_rules.keys() & left.keys() & right.keys()
            if left[path] != right[path] and (owner := owner_match(path)) and owner[0] not in blocked}


def compare_omitted_members(left, right, omitted, aligned, geometry, *, omission_rule, compound_rule):
    """Keep omissions and changes to their surviving neighbours visible."""
    removed_left, removed_right = omitted
    aligned_left, aligned_right = aligned
    removed_paths = removed_left.keys() | removed_right.keys()
    rules = {path: omission_rule for path in removed_paths
             if left.get(path) != right.get(path)
             and (left.get(path), right.get(path)) == (removed_left.get(path), removed_right.get(path))}
    exposed = {}
    for path in aligned_left.keys() | aligned_right.keys():
        a, b = aligned_left.get(path), aligned_right.get(path)
        if a == b:
            continue
        old, saved = left.get(path), right.get(path)
        rule = geometry.get(path)
        if path not in removed_paths:
            if rule is not None and (old, saved) == (a, b):
                rules[path] = rule
        elif old == saved:
            # A change in the survivor can match the former value at its new position.
            exposed[path] = a, b
            if rule is not None:
                rules[path] = rule
        elif rule is not None and old == removed_left.get(path) and a == removed_right.get(path) and saved == b:
            rules[path] = compound_rule
    return rules, exposed


def status(comparisons):
    results = [item for item in comparisons if item is not None]
    if any(item['needs_review'] for item in results):
        return 'review'
    if any(item.get('byte_difference_accepted_by') or set(item['accepted']) - {'within-numeric-tolerance'}
           for item in results):
        return 'accepted'
    if any(item['counts'] for item in results):
        return 'rounding'
    return 'clean'


def compare(before, after, *, tolerance, examples=20, include_differences=False, projection=None,
            projection_rules=None, input_delta=None, source_paths=None, input_path=None):
    """Small scalar numerical differences are reported, never silently removed.

    Integer settings, flags, text and references remain exact. The threshold is
    in each field's documented model unit, not an inferred physical distance.
    """
    changed = [path for path, fact in before.items() if path not in after or fact != after[path]]
    changed.extend(path for path in after if path not in before)
    changes = ((path, before.get(path), after.get(path), path in before, path in after)
               for path in sorted(changed))
    return _compare_changes(changes, tolerance=tolerance, examples=examples,
                            include_differences=include_differences, projection=projection,
                            projection_rules=projection_rules, input_delta=input_delta, source_paths=source_paths,
                            input_path=input_path)


def compare_ordered(before, after, *, tolerance, examples=20, include_differences=False, projection_rules=None,
                    source_paths=None, exact_projection_rule=None, path_projection=None):
    """Compare sorted, unique ``(path, fact)`` rows without storing both maps.

    Use the same classifications and example order as :func:`compare`. Reject
    unordered or duplicate paths so a streaming producer cannot hide content.
    """
    return _compare_changes(_ordered_changes(before, after),
                            tolerance=tolerance, examples=examples,
                            include_differences=include_differences, projection_rules=projection_rules,
                            source_paths=source_paths, exact_projection_rule=exact_projection_rule,
                            path_projection=path_projection)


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


def _compare_changes(changes, *, tolerance, examples, include_differences, projection=None,
                     projection_rules=None, input_delta=None, source_paths=None, exact_projection_rule=None,
                     path_projection=None, input_path=None):
    counts, accepted, maxima = Counter(), Counter(), {}
    input_matches, unexplained_input_matches = Counter(), Counter()
    reference_agrees, important, rounding = [], [], []
    details = difference_rows(include_differences)
    unexplained = 0
    for path, a, b, a_present, b_present in changes:
        delta = None
        rule = None
        if not a_present:
            kind = 'added'
        elif not b_present:
            kind = 'removed'
        elif a[0] == b[0] == 'save-token':
            kind = 'save-token'
            rule = 'standalone-xml-save-token'
        elif (a[:2] == b[:2] and a[0] in ('number', 'serialized-number') and
              not (a[0] == 'serialized-number' and all(type(v) is int for v in (a[2], b[2]))) and
              all(isinstance(v, (int, float, Decimal)) and not isinstance(v, bool) for v in (a[2], b[2]))):
            delta = abs(Decimal(str(a[2]))-Decimal(str(b[2])))
            if not delta.is_finite():
                raise ValueError('non-finite numeric comparison at '+path)
            unit = a[1] or 'unspecified model units'
            maxima[unit] = max(maxima.get(unit, Decimal(0)), delta)
            kind = 'numeric'
            if 0 < tolerance and delta <= tolerance:
                rule = (projection_rules or {}).get(path, 'within-numeric-tolerance')
                kind = 'rounding'
        else:
            kind = 'data'
        if (a is None or a[0] == 'xml-comment') and (b is None or b[0] == 'xml-comment'):
            rule = 'xml-comment-presentation'
        if rule is None and projection is not None:
            rule = pattern_default_value(*projection, path, a, b)
        if rule is None:
            rule = projection_rules.get(path, exact_projection_rule) if projection_rules is not None else exact_projection_rule
        if rule is None and path_projection is not None:
            rule = path_projection(path)
        counts[kind] += 1
        if rule is None:
            unexplained += 1
        else:
            accepted[rule] += 1
        if input_delta is not None:
            original, generated = input_delta
            # A path absent from both sides of the native delta kept its input fact.
            input_fact = original.get(path, None if path in generated else b)
            if input_fact == b:
                input_match = 'generated'
            elif input_fact == a:
                input_match = 'reference'
            else:
                input_match = 'neither'
            input_matches[input_match] += 1
            if rule is None:
                unexplained_input_matches[input_match] += 1
        if rule is not None:
            sample = rounding
        elif input_delta is not None and input_match == 'reference':
            sample = reference_agrees
        else:
            sample = important
        if details is not None or len(sample) < examples:
            difference = dict(path=path, kind=kind, unit=(b or a)[1],
                              before=a[2] if a else None, after=b[2] if b else None, delta=delta,
                              before_type=a[0] if a else None, after_type=b[0] if b else None,
                              accepted_by=rule)
            if input_delta is not None:
                difference.update(input_match=input_match, input=input_fact[2] if input_fact else None,
                                  input_type=input_fact[0] if input_fact else None)
                if input_fact and input_path is not None:
                    if (unprojected := input_path(path)) != path:
                        difference['input_path'] = unprojected
                    if input_fact[0] == 'reference' and (target := input_path(input_fact[2])) != input_fact[2]:
                        difference['input_target_path'] = target
            if source_paths:
                for side, paths, fact in zip(('before', 'after'), source_paths, (a, b)):
                    if (original := paths.get(path)) is not None and original != path:
                        difference[side+'_path'] = original
                    if fact and fact[0] == 'reference':
                        target = paths.get((path, fact[2]), paths.get(fact[2]))
                        if target is not None and target != fact[2]:
                            difference[side+'_target_path'] = target
            if len(sample) < examples:
                sample.append(difference)
            if details is not None:
                details.append(difference)
    result = dict(counts=dict(counts), maximum_numeric_delta_by_unit=maxima,
                  accepted=dict(accepted), unexplained=unexplained, needs_review=bool(unexplained),
                  examples=(reference_agrees+important+rounding)[:examples])
    if details is not None:
        result['differences'] = details
    if input_delta is not None:
        result['input_matches'] = dict(input_matches)
        result['unexplained_input_matches'] = dict(unexplained_input_matches)
    return result
