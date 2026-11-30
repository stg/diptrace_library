#include <diptrace/io.hpp>

#include <iostream>

int main(int argc, char* argv[]) try {
    using namespace diptrace;
    if (argc != 2) {
        std::cerr << "Usage: " << argv[0] << " OUTPUT_DIRECTORY\n";
        return 2;
    }
    const std::filesystem::path directory(argv[1]);
    std::filesystem::create_directories(directory);
    const auto input = directory / "example.dip";
    const auto output = directory / "edited.dipxml";

    auto source = pcb::new_document();
    auto board = source.root().child("Board");
    auto rules = board.child("NetClasses").add("NetClass", pcb::new_net_class(u"Default"));
    rules.update({{"AllLayers", true}, {"AllVias", true}, {"RouteAllLayers", true}});
    auto properties = rules.add("LayProperties", {"PcbClassLayerProperties", {}, {}});
    (void)properties.add("LayProperty", {"PcbClassLayerProperty", {{"Width", .6}, {"Clearance", .45}}, {}});
    board.set("DefaultClass", rules);
    auto net = board.child("Nets").add("Net", pcb::new_net(u"SIGNAL"));
    net.set("Class", rules);

    auto connector = board.child("Components").add("Component", pcb::new_component(u"Connector", u"J1"));
    connector.update({{"Value", u"Signal input"}, {"X", 30.}, {"Y", 60.}});
    auto via = board.child("ViaStyles").add("ViaStyle", pcb::new_via_style(u"Default", 1.8, .9));
    connector.set("Via", via);
    auto pads = connector.child("Pattern").child("Pads");
    const auto add_pad = [&](std::u16string number, double x) {
        auto pad = pads.add("Pad", pcb::new_pad(std::move(number), {}, x));
        pad.update({{"SurfacePad", true}, {"PadWidth_New", 3.}, {"PadHeight_New", 3.}, {"DirectNet", net}});
        return pad;
    };
    const auto first = add_pad(u"1", -3.), second = add_pad(u"2", 3.);
    auto trace = net.child("Traces").add("Trace", pcb::new_trace());
    const auto top = board.child("Layers").child("Layer");
    for (double x : {27., 33.}) {
        auto point = trace.child("Points").add("Point", pcb::new_point(x, 60., .6));
        point.set("Layer", top);
    }
    trace.update({{"Target1", first}, {"Target2", second}});
    write_file(input, source, Format::dip);

    auto edited = read_file(input);
    auto part = edited.root().child("Board").child("Components").child("Component");
    part.set("RefDes", document_refdes(edited, u"J").first_free());
    auto signal = part.child("Pattern").child("Pads").child("Pad").target("Net").value();
    signal.set("Name", u"INPUT");
    write_file(output, edited, Format::dipxml);

    const auto reopened = read_file(output);
    const auto view = reopened.root().child("Board");
    const auto saved = view.child("Components").child("Component");
    const auto pad = saved.child("Pattern").child("Pads").child("Pad");
    const auto saved_net = pad.target("Net").value();
    if (saved.text("RefDes") != u"J2" || saved_net.text("Name") != u"INPUT"
        || saved_net.child("Traces").child("Trace").target("Target1") != pad)
        throw std::runtime_error("The pad and trace must stay linked to the edited net");
    std::cout << "Created " << input << " and verified the edited net in " << output << '\n';
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
