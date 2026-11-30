#include <diptrace/pcb.hpp>

#include <iostream>

int main() {
    using namespace diptrace;
    constexpr std::string_view design = R"xml(<Source Type="DipTrace-PCB" Version="5.3.5.1" Units="mm">
      <Board>
        <CopperLayers>
          <Lay Id="30"><Name>Top</Name></Lay>
          <Lay Id="91" Type="Plane" NetId="16"><Name>Bottom</Name></Lay>
        </CopperLayers>
        <Components/>
        <Nets><Net Id="16"><Name>Signal</Name><Pads/><Traces/></Net></Nets>
      </Board>
    </Source>)xml";

    ConversionReport report;
    const auto binary = pcb::write_dip(pcb::read_dipxml(design, {.diagnostics = Diagnostics{&report}}));
    const auto board = pcb::read_dip(binary);
    const auto plane = board.root().child("Board").child("Layers").child("Layer", 1);
    auto net = plane.target("Net");
    if (!net) return 1;
    net->set("Name", u"Sensor");

    const auto ascii = pcb::write_asc(board, {.diagnostics = Diagnostics{&report}});
    const auto from_ascii = pcb::read_asc(ascii);
    const auto xml = pcb::write_dipxml(from_ascii, {.diagnostics = Diagnostics{&report}});
    const auto reopened = pcb::read_dipxml(xml);
    const auto saved = reopened.root().child("Board");
    const auto saved_net = saved.child("Layers").child("Layer", 1).target("Net");
    if (saved_net != saved.child("Nets").child("Net") || saved_net->text("Name") != u"Sensor") return 1;
    std::cout << "Renamed the net used by a copper plane and kept its identity through ASC and DIPXML.\n";
}
