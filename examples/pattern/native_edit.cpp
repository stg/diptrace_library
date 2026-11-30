#include <diptrace/pattern.hpp>

#include <iostream>

int main() {
    using namespace diptrace;
    auto library = pattern::new_library(u"Example library");
    auto patterns = library.root().child("Library").child("Patterns");
    auto footprint = library.create(pattern::new_pattern(u"Two pads"));
    patterns.append("Pattern", footprint);

    auto pads = footprint.child("Pads");
    auto first = library.create(pattern::new_pad(u"1", u"Signal", -2, 0));
    auto second = library.create(pattern::new_pad(u"2", u"Return", 2, 0));
    pads.append("Pad", first);
    pads.append("Pad", second);
    first.update({{"PadWidth_New", 2.}, {"PadHeight_New", 1.}});
    second.update({{"PadWidth_New", 2.}, {"PadHeight_New", 1.}});

    auto shapes = footprint.child("Shapes");
    auto line = library.create(pattern::new_drawing());
    shapes.append("Shape", line);
    auto points = line.child("Points_New");
    for (const auto x : {-2., 2.}) {
        auto point = library.create({"Point", {{"X", x}, {"Y", 2.}}, {}});
        points.append("pt", point);
    }
    line.set("Pad", first);

    // Reorder the collection: the drawing still selects the same pad, and its
    // numeric compatibility view follows that pad's new position automatically.
    second.move_to(pads, "Pad", 0);
    std::cout << "Drawing pad position: " << line.integer("PadId") << '\n';

    // Placement is data editing: existing drawing points do not follow a pad.
    first.set("X", -3.);
    if (points.child("pt").number("X") != -2.) return 1;
    library.validate();

    const auto reopened = pattern::read_lib(pattern::write_lib(library));
    const auto saved = reopened.root().child("Library").child("Patterns").child("Pattern");
    if (saved.child("Shapes").child("Shape").target("Pad") != saved.child("Pads").child("Pad", 1)) return 1;
    std::cout << "Kept the drawing's pad link through LIB.\n";
}
