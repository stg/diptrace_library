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
    const auto input = directory / "example.eli";
    const auto output = directory / "edited.elixml";

    auto source = component::new_library(u"Example components");
    auto entries = source.root().child("Library").child("Components");
    auto entry = entries.add("Component", component::new_component(u"Two terminals", u"J"));
    auto footprint = entry.add("Pattern", component::new_pattern(u"Two pads"));
    auto pins = entry.child("Parts").child("Part").child("Pins");
    auto pads = footprint.child("Pads");

    // The positions of the symbol pins and footprint pads are independent.
    const auto add_terminal = [&](std::u16string number, std::u16string name, double x, std::int64_t orientation) {
        auto pad = pads.add("Pad", pattern::new_pad(number, {}, x));
        pad.update({{"SurfacePad", true}, {"PadShape_New", std::int64_t{2}}, {"PadWidth_New", 1.8}, {"PadHeight_New", 2.4}});
        auto pin = pins.add("Pin", component::new_pin());
        pin.update({{"X", x * 3.}, {"Name", std::move(name)}, {"StringNumber", std::move(number)},
                    {"Orientation", orientation}, {"Pad", pad}});
    };
    add_terminal(u"1", u"SIGNAL", -3., 0);
    add_terminal(u"2", u"RETURN", 3., 2);
    write_file(input, source, Format::eli);

    auto edited = read_file(input);
    auto component = edited.root().child("Library").child("Components").child("Component");
    auto pin = component.child("Parts").child("Part").child("Pins").child("Pin");
    pin.set("Name", u"INPUT");
    auto pad = pin.target("Pad").value();
    pad.move_to(component.child("Pattern").child("Pads"), "Pad", 1);
    write_file(output, edited, Format::elixml);

    const auto reopened = read_file(output);
    const auto saved = reopened.root().child("Library").child("Components").child("Component");
    const auto saved_pin = saved.child("Parts").child("Part").child("Pins").child("Pin");
    const auto moved_pad = saved.child("Pattern").child("Pads").child("Pad", 1);
    if (saved_pin.text("Name") != u"INPUT" || moved_pad.text("StringNumber") != u"1" || saved_pin.target("Pad") != moved_pad)
        throw std::runtime_error("The edited pin must still select pad 1 after the reorder");
    std::cout << "Created " << input << " and verified the pin assignment in " << output << '\n';
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
