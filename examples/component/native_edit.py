"""Edit a two-part component and link one of its pins to a footprint pad."""

from lib import component, pattern


def main():
    library = component.new_library('Logic')
    entries = library.one('/Library/Components')
    gate = entries.add('Component', component.new_component('Dual gate', 'U', 'Gate A'))
    second = gate.child('Parts').add('Part', component.new_part('Gate B'))

    # The component owns the shared name. Each part has its own value.
    second.update({'Name': 'Dual buffer', 'Value': 'Buffer B'})

    footprint = gate.add('Pattern', component.new_pattern('Example footprint'))
    pad = footprint.child('Pads').add('Pad', pattern.new_pad('1', 'Input'))
    pin = second.child('Pins').add('Pin', component.new_pin())
    pin.update({'Name': 'Input', 'Pad': pad})

    saved = component.parse(library.to_eli_bytes()).one('/Library/Components/Component')
    assert saved.one('Parts/Part[1]')['Name'] == 'Dual buffer'
    assert saved.one('Parts/Part[2]')['Value'] == 'Buffer B'
    assert saved.one('Parts/Part[2]/Pins/Pin').target('Pad') == saved.one('Pattern/Pads/Pad')

    print('Saved the component and its pin-to-pad link in ELI.')


if __name__ == '__main__':
    main()
