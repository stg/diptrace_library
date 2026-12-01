"""Create small application fixtures with either public model during migration."""

import diptracelib as lib
from diptracelib import pcb, schematic


def add_item(parent, kind, draft):
    # Native factories give back a draft; the Python model returns an element.
    if isinstance(draft, getattr(lib, 'RecordInit', ())):
        return parent.add(kind, draft)
    return parent.append(draft)


def add_schematic_part(document, name, reference):
    parts = document.one('/Schematic/Components')
    if hasattr(schematic, 'new_part'):
        sheet = document.one('/Schematic/Pages/Page')
        return parts.add('Part', schematic.new_part(sheet, name, reference))
    return parts.append(schematic.new_symbol(name, reference))


def pcb_layout():
    document = pcb.new_document()
    components = document.one('/Board/Components')
    components.add('Component', pcb.new_component('Connector', 'J1'))
    return document
