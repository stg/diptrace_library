"""Account for canonical comparisons separately from round-trip results."""


def reference_coverage(lanes, mixed_cycles):
    """Count supplied references and completed views at each tested target."""
    targets = {}

    def target(profile):
        key = (profile['format'], profile['version'], profile.get('target_application'))
        row = targets.setdefault(key, dict(format=key[0], version=key[1], supplied=0,
            model_checked=0, serialized_checked=0, model_import_errors=0, serialized_errors=0, byte_fallbacks=0))
        if key[2] is not None:
            row['target_application'] = key[2]
        return row

    for lane in lanes:
        row = target(lane)
        for comparison in lane['references']:
            row['supplied'] += 1
            row['model_checked'] += comparison['model'] is not None
            row['serialized_checked'] += comparison['serialized'] is not None
            row['model_import_errors'] += comparison['model_error'] is not None
            row['serialized_errors'] += comparison.get('serialized_error') is not None
            row['byte_fallbacks'] += comparison.get('byte_fallback') is not None
    for route in mixed_cycles:
        for step in route['sequence']:
            target(step)
    return list(targets.values())
