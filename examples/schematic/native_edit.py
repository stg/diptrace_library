"""Rename a connector and its net through the native Python editing API."""

from lib import RecordInit, parse, schematic


def main():
    source = schematic.new_schematic('Control')
    sheet = source.one('/Schematic/Pages/Page')
    connector = source.one('/Schematic/Components').add('Part', schematic.new_part(sheet, 'Signal connector', 'J1'))
    pin = connector.child('Pins').add('Pin', schematic.new_pin())
    net = source.one('/Schematic/Nets').add('Net', schematic.new_net('Signal'))
    schematic.assign_net(pin, net)

    wire = net.child('Lines').add('Line', schematic.new_wire(sheet))
    for y, direction in ((0., -1), (12., 1)):
        wire.child('Points').add('pt', RecordInit('WirePoint', fields={'X': 0., 'Y': y, 'Dir': direction}))
    wire['Endpoint1'] = pin

    design = parse(source.to_dch_bytes())
    designators = design.refdes('J')
    connector, = designators.matches('J1')
    connector['RefDes'] = designators.first_free()
    connector.one('Pins/Pin').target('Net')['Name'] = 'Clock'

    for format in ('asc', 'dchxml'):
        saved = parse(design.serialize(format=format))
        saved_pin = saved.one('//Part[RefDes="J2"]/Pins/Pin')
        saved_net = saved.one('//Net[Name="Clock"]')
        assert saved_pin.target('Net') == saved_net
        assert saved_net.one('Lines/Line').target('Endpoint1') == saved_pin

    print('Converted DCH to ASC and DCHXML after editing a connector and its linked net.')


if __name__ == '__main__':
    main()
