"""Explicit ASC and XML syntax inspection shared by the library and checker."""

from dataclasses import replace

from .common import asc, xml
from .common.xml_dialects import COMPONENT_XML, PATTERN_XML, PCB_XML, SCHEMATIC_XML


_XML_DIALECTS = {
    (family, dialect.format): replace(dialect, representation='xml')
    for family, dialect in (
        ('schematic', SCHEMATIC_XML), ('pcb', PCB_XML),
        ('component', COMPONENT_XML), ('pattern', PATTERN_XML),
    )
}


def load_text_source(data, *, format, family, source=None, encoding=None, retain_source=True):
    """Parse ordered public syntax, including fields outside the editable model."""
    if format == 'asc':
        return asc.load_source(data, source=source, encoding=encoding, retain_source=retain_source,
                               library=family in ('pattern', 'component'))
    dialect = _XML_DIALECTS[family, format]
    return xml.load_source(data, source=source, dialect=dialect, retain_source=retain_source)
