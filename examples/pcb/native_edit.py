"""Rename the net used by a copper plane and verify the saved link."""

from lib import ConversionReport, pcb


def main():
    source = """<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">
      <Board>
        <CopperLayers>
          <Lay Id="30"><Name>Top</Name></Lay>
          <Lay Id="91" Type="Plane" NetId="16"><Name>Bottom</Name></Lay>
        </CopperLayers>
        <Nets><Net Id="16"><Name>Signal</Name><Pads/><Traces/></Net></Nets>
      </Board>
    </Source>"""
    report = ConversionReport()
    binary = pcb.parse(source, report=report).to_dip_bytes(report=report)
    board = pcb.parse(binary)

    # The plane links to the net record, so renaming the net keeps the link.
    plane = board.one('/Board/Layers/Layer[2]')
    plane.target('Net')['Name'] = 'Sensor'

    asc = board.to_asc_bytes(report=report)
    xml = pcb.parse(asc).to_dipxml_bytes(report=report)
    saved = pcb.parse(xml)
    saved_net = saved.one('/Board/Layers/Layer[2]').target('Net')
    assert saved_net == saved.one('/Board/Nets/Net')
    assert saved_net['Name'] == 'Sensor'

    print('Renamed the copper-plane net and kept the link through ASC and DIPXML.')


if __name__ == '__main__':
    main()
