"""Read JSON export settings and ask the selected library API to resolve them."""
import json
from pathlib import Path

import diptracelib as lib


def read_settings(path):
    settings = json.loads(Path(path).read_text(encoding='utf-8')) if path is not None else {}
    if not isinstance(settings, dict):
        raise ValueError('export context must be a JSON object')
    return settings


def load_context(path: Path | None = None, *, format: str, family: str, windows_fonts=False, api=lib):
    """Choose the detected family's context; absent configuration stays optional."""
    if path is None and not windows_fonts:
        api.format_capabilities(format, family=family)
        return None
    settings = read_settings(path)
    if windows_fonts:
        settings['windows_fonts'] = True
    return api.export_context(format, family=family, **settings)
