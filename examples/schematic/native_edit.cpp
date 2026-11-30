#include <diptrace/io.hpp>

#include <iostream>

int main() {
    using namespace diptrace;
    auto source = schematic::new_schematic(u"Control");
    auto design = source.root().child("Schematic");
    const auto sheet = design.child("Pages").child("Page");
    auto connectors = design.child("Components");
    auto connector = connectors.add("Part", schematic::new_part(sheet, u"Signal connector", u"J1"));
    auto pin = connector.child("Pins").add("Pin", schematic::new_pin());
    const auto signal = design.child("Nets").add("Net", schematic::new_net(u"Signal"));
    schematic::assign_net(pin, signal);
    auto wire = signal.child("Lines").add("Line", schematic::new_wire(sheet));
    auto points = wire.child("Points");
    (void)points.add("pt", {"WirePoint", {{"X", 0.}, {"Y", 0.}, {"Dir", std::int64_t{-1}}}, {}});
    (void)points.add("pt", {"WirePoint", {{"X", 0.}, {"Y", 12.}, {"Dir", std::int64_t{1}}}, {}});
    wire.set("Endpoint1", pin);

    auto document = read(write(source, Format::dch));
    const auto family = schematic::refdes(document, u"J");
    auto placed = family.matches(u"J1").at(0);
    placed.set("RefDes", family.first_free());
    auto connected_net = placed.child("Pins").child("Pin").target("Net").value();
    connected_net.set("Name", u"Clock");

    ConversionReport report;
    const auto ascii = write(document, Format::asc, {.diagnostics = {&report}});
    const auto reopened = read(ascii);
    const auto matches = schematic::refdes(reopened, u"J").matches(u"J2");
    const auto saved_net = reopened.root().child("Schematic").child("Nets").child("Net");
    if (matches.size() != 1 || matches.front().child("Pins").child("Pin").target("Net") != saved_net
        || saved_net.child("Lines").child("Line").target("Endpoint1") != matches.front().child("Pins").child("Pin")
        || saved_net.text("Name") != u"Clock") return 1;

    const auto text = write(document, Format::dchxml);
    const auto from_xml = read(text);
    const auto xml_matches = schematic::refdes(from_xml, u"J").matches(u"J2");
    if (xml_matches.size() != 1) return 1;
    const auto xml_net = xml_matches.front().child("Pins").child("Pin").target("Net");
    if (!xml_net || xml_net->text("Name") != u"Clock") return 1;
    std::cout << "Converted DCH to ASC and DCHXML after editing a connector and its linked net.\n";
}
