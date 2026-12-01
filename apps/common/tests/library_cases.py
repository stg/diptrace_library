"""Small library designs for conversion and comparison checks."""
from importlib import import_module

from apps.common.tests.design_cases import add_item


FAMILIES = (('pattern', 'lib', 'libxml'), ('component', 'eli', 'elixml'))


def example(family):
    api = import_module(f'diptracelib.{family}')
    document = api.new_library('Examples')
    if family == 'pattern':
        pattern = add_item(document.one('/Library/Patterns'), 'Pattern', api.new_pattern('Example'))
    else:
        component = add_item(document.one('/Library/Components'), 'Component', api.new_component('Example', 'U'))
        pattern = add_item(component, 'Pattern', api.new_pattern('Physical'))
    for name, value in dict(PadShape=2, PadWidth=3, PadHeight=3, SurfacePad=True).items():
        pattern[name] = value
    pad = add_item(pattern.one('Pads'), 'Pad', api.new_pad('1'))
    for name, value in dict(PadShape_New=2, PadWidth_New=3, PadHeight_New=3, SurfacePad=True).items():
        pad[name] = value
    if family == 'component':
        pin = add_item(component.one('Parts/Part/Pins'), 'Pin', api.new_pin())
        pin['StringNumber'], pin['Pad'] = '1', pad
    return document
