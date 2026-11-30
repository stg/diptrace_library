#include <diptrace/io.hpp>
#include <diptrace/units.hpp>

#include <cmath>
#include <iostream>

int main(int argc, char* argv[]) try {
    using namespace diptrace;
    if (argc != 2) {
        std::cerr << "Usage: " << argv[0] << " OUTPUT_DIRECTORY\n";
        return 2;
    }
    const std::filesystem::path directory(argv[1]);
    std::filesystem::create_directories(directory);
    const auto input = directory / "example.lib";
    const auto output = directory / "edited.libxml";
    const LengthScale mm(LengthUnit::mm);

    auto source = pattern::new_library(u"Example footprints");
    auto footprint = source.root().child("Library").child("Patterns").add("Pattern", pattern::new_pattern(u"Two pads"));
    auto pads = footprint.child("Pads");
    auto first = pads.add("Pad", pattern::new_pad(u"1", {}, mm.to_shared(-.5)));
    auto second = pads.add("Pad", pattern::new_pad(u"2", {}, mm.to_shared(.5)));
    for (auto pad : {first, second}) {
        pad.update({{"SurfacePad", true}, {"PadShape_New", std::int64_t{2}},
                    {"PadWidth_New", mm.to_shared(.6)}, {"PadHeight_New", mm.to_shared(.8)}});
    }
    write_file(input, source, Format::lib);

    auto edited = read_file(input);
    auto pad = edited.root().child("Library").child("Patterns").child("Pattern").child("Pads").child("Pad");
    pad.update({{"Name", u"Signal"}, {"PadWidth_New", mm.to_shared(.75)}});
    write_file(output, edited, Format::libxml);

    const auto reopened = read_file(output);
    const auto saved = reopened.root().child("Library").child("Patterns").child("Pattern").child("Pads").child("Pad");
    if (saved.text("StringNumber") != u"1" || saved.text("Name") != u"Signal"
        || std::abs(mm.from_shared(saved.number("PadWidth_New")) - .75) > 1e-6)
        throw std::runtime_error("Pad 1 must retain the edited width in millimetres");
    std::cout << "Created " << input << " and verified the pad width in " << output << '\n';
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
