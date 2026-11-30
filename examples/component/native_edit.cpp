#include <diptrace/component.hpp>
#include <diptrace/pattern.hpp>

#include <iostream>

int main() {
    using namespace diptrace;
    auto document = component::new_library(u"Logic");
    auto entries = document.root().child("Library").child("Components");
    auto gate = document.create(component::new_component(u"Dual gate", u"U", u"Gate A"));
    entries.append("Component", gate);
    auto parts = gate.child("Parts");
    auto second = document.create(component::new_part(u"Gate B"));
    parts.append("Part", second);

    // The name belongs to the component. Value belongs to this part.
    second.update({{"Name", u"Dual buffer"}, {"Value", u"Buffer B"}});

    auto footprint = document.create(component::new_pattern(u"Example footprint"));
    gate.append("Pattern", footprint);
    auto pad = document.create(pattern::new_pad(u"1", u"Input"));
    footprint.child("Pads").append("Pad", pad);

    // An identity link follows its pad even if the pad order or label changes.
    auto pin = document.create(component::new_pin());
    second.child("Pins").append("Pin", pin);
    pin.update({{"Name", u"Input"}, {"Pad", pad}});

    const auto bytes = component::write_eli(document);
    const auto reopened = component::read_eli(bytes);
    const auto saved = reopened.root().child("Library").child("Components").child("Component");
    const auto saved_parts = saved.child("Parts");
    const auto saved_pin = saved_parts.child("Part", 1).child("Pins").child("Pin");
    if (saved_parts.child("Part").text("Name") != u"Dual buffer"
        || saved_pin.target("Pad") != saved.child("Pattern").child("Pads").child("Pad")) return 1;
    std::cout << "Saved and reopened a two-part component with its footprint pad assignment.\n";
}
