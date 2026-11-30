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
    const auto input = directory / "example.dch";
    const auto output = directory / "edited.dchxml";

    auto source = schematic::new_schematic(u"Example");
    const auto sheet = source.root().child("Schematic").child("Pages").child("Page");
    auto model = source.root().child("Schematic");
    auto part = model.child("Components").add("Part", schematic::new_part(sheet, u"Connector", u"J1"));
    part.update({{"Value", u"Signal input"}, {"Width", 12.}, {"Height", 9.}});
    auto pin = part.child("Pins").add("Pin", schematic::new_pin());
    pin.update({{"Number", std::int64_t{1}}, {"StringNumber", u"1"}});
    auto net = model.child("Nets").add("Net", schematic::new_net(u"SIGNAL"));
    schematic::assign_net(pin, net);

    auto wire = net.child("Lines").add("Line", schematic::new_wire(sheet));
    auto points = wire.child("Points");
    const auto x = pin.number("X") - pin.number("Length");
    (void)points.add("pt", {"WirePoint", {{"X", x}, {"Y", 0.}, {"Dir", std::int64_t{-1}}}, {}});
    (void)points.add("pt", {"WirePoint", {{"X", x}, {"Y", 12.}, {"Dir", std::int64_t{1}}}, {}});
    wire.set("Endpoint1", pin);
    write_file(input, source, Format::dch);

    auto edited = read_file(input);
    auto connector = edited.root().child("Schematic").child("Components").child("Part");
    connector.set("Value", u"Edited input");
    auto connected_net = connector.child("Pins").child("Pin").target("Net").value();
    connected_net.set("Name", u"ALTERNATE");
    write_file(output, edited, Format::dchxml);

    const auto reopened = read_file(output);
    const auto saved_pin = reopened.root().child("Schematic").child("Components").child("Part").child("Pins").child("Pin");
    const auto saved_net = saved_pin.target("Net").value();
    if (saved_net.text("Name") != u"ALTERNATE" || saved_net.child("Lines").child("Line").target("Endpoint1") != saved_pin)
        throw std::runtime_error("The wire and pin must still select the renamed net");
    std::cout << "Created " << input << " and verified the edited net in " << output << '\n';
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
