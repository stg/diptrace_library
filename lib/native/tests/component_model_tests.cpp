#include <diptrace/component.hpp>
#include <diptrace/io.hpp>
#include <diptrace/pattern.hpp>

#include <cmath>
#include <iostream>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool valid) {
    ++checks;
    if (!valid) throw std::runtime_error("component model check failed: " + std::to_string(checks));
}
template<class Exception, class Action> void rejects(Action action) {
    bool caught = false;
    try { action(); } catch (const Exception&) { caught = true; }
    check(caught);
}

void add_point(Document& document, Record shape, double x, double y) {
    shape.child("Points_New").append("pt", document.create({"Point", {{"X", x}, {"Y", y}}, {}}));
}
struct Example {
    Document document = component::new_library(u"Parts");
    Record library = document.root().child("Library");
    Record components = library.child("Components");
    Record owner = document.create(component::new_component(u"Device", u"U", u"Gate A"));
    Record parts = owner.child("Parts");
    Record first = parts.child("Part");
    Record second = document.create(component::new_part(u"Gate B"));
    Example() {
        components.append("Component", owner);
        parts.append("Part", second);
    }
};
void ownership_and_metadata() {
    Example e;
    check(e.library.text("Name") == u"Parts");
    check(e.first.text("PartName") == u"Gate A" && e.second.text("PartName") == u"Gate B");
    e.first.update({{"Name", u"Renamed"}, {"Value", u"First"}});
    e.second.update({{"Manufacturer", u"Example"}, {"ModelString", u"GateB"}, {"Value", u"Second"}});
    check(e.owner.text("Name") == u"Renamed" && e.second.text("Name") == u"Renamed");
    check(e.first.text("Manufacturer") == u"Example" && e.owner.text("Manufacturer") == u"Example");
    check(e.first.text("Value") == u"First" && e.second.text("Value") == u"Second" && e.second.text("ModelString") == u"GateB");
    rejects<std::invalid_argument>([&] { e.first.update({{"Name", u"Partial"}, {"Verification", Tuple{true}}}); });
    check(e.owner.text("Name") == u"Renamed");

    auto folders = e.library.child("Subfolders");
    auto folder = e.document.create({"LibrarySubfolder", {{"Name", u"Folder"}}, {}});
    auto before = e.document.create({"LibrarySubfolder", {{"Name", u"First folder"}}, {}});
    folders.append("Folder", folder);
    folders.append("Folder", before);
    e.owner.set("Folder", folder);
    before.move_to(folders, "Folder", 0);
    check(e.owner.target("Folder") == folder && e.first.integer("SubfolderIndex") == 1);
    rejects<ReferenceError>([&] { folder.detach(); });
    auto catalogue = e.library.child("Categories");
    auto logical = e.document.create({"CatalogCategory", {{"Name", u"Logical"}, {"Index", std::int64_t{7}}}, {}});
    catalogue.append("Category", logical);
    e.second.update({{"Component_CategoryName", u"Logical"}, {"Value", u"Updated"}});
    auto physical = e.document.create(component::new_pattern(u"Footprint"));
    e.owner.append("Pattern", physical);
    physical.update({{"Pattern_CategoryName", u"Physical"}, {"Pattern_CategoryIndex", std::int64_t{7}}});
    logical.set("Name", u"Logical renamed");
    check(e.owner.target("Category") == logical && e.first.text("Component_CategoryName") == u"Logical renamed");
    check(physical.text("Pattern_CategoryName") == u"Physical" && physical.integer("Pattern_CategoryIndex") == 7);
    e.document.validate();

    auto other = e.document.create(component::new_component(u"Other", u"R"));
    e.components.append("Component", other);
    e.second.move_to(other.child("Parts"), "Part");
    check(e.second.text("Name") == u"Other" && e.second.text("Value") == u"Updated");
    rejects<std::invalid_argument>([&] { e.first.detach(); });
    auto independent = e.document.clone();
    independent.validate();
    e.document.validate();
}

void symbol_and_footprint() {
    Example e;
    auto physical = e.document.create(component::new_pattern(u"Body"));
    e.owner.append("Pattern", physical);
    auto pads = physical.child("Pads");
    auto pad = e.document.create(pattern::new_pad(u"7", u"Contact", 2., 3.));
    auto another = e.document.create(pattern::new_pad(u"8"));
    pads.append("Pad", pad);
    pads.append("Pad", another);
    auto pin = e.document.create(component::new_pin());
    auto second_pin = e.document.create(component::new_pin());
    e.first.child("Pins").append("Pin", pin);
    e.second.child("Pins").append("Pin", second_pin);
    pin.update({{"StringNumber", u"A"}, {"X", 2.}, {"Y", 6.}, {"ShowName", false}, {"Pad", pad}});
    second_pin.set("Pad", pad);
    another.move_to(pads, "Pad", 0);
    check(pin.integer("Number") == 2 && second_pin.integer("PadId") == 2 && pin.text("StringNumber") == u"A");
    check(pad.incoming().size() == 2);
    rejects<ReferenceError>([&] { pad.erase(); });

    auto group = e.document.create(pattern::new_group());
    auto other_group = e.document.create(pattern::new_group());
    e.first.child("Groups").append("pt", group);
    e.second.child("Groups").append("pt", other_group);
    pin.set("Group", group);
    check(pin.integer("GroupId") == 0 && group.number("X") == .5 && group.number("Y") == 6.);
    pin.update({{"Name", u"!W"}, {"Type", std::int64_t{14}}, {"Orientation", std::int64_t{3}},
        {"NameFontMono", true}, {"PinNameRotate", std::int64_t{1}}, {"PinNameXShift", 2.},
        {"PinNameYShift", -1.}, {"ShowName", true}});
    // The same authored pin in the component model oracle gives this envelope.
    check(std::abs(group.number("X") - .9740692307692305) < 1e-12 && group.number("Y") == 2.25);
    pin.update({{"Type", std::int64_t{0}}, {"Orientation", std::int64_t{0}}, {"ShowName", false}});
    rejects<ReferenceError>([&] { pin.set("Group", other_group); });
    rejects<ReferenceError>([&] { group.set("Enabled", false); });
    auto shape = e.document.create(component::new_drawing());
    e.first.child("Shapes").append("Shape", shape);
    add_point(e.document, shape, 0., 0.);
    add_point(e.document, shape, 4., 2.);
    shape.set("Group", group);
    check(e.first.number("Width") == 4. && e.first.number("Height") == 6.);
    check(group.number("X") == 1.5 && group.number("Y") == 3.);
    pin.set("Enabled", false);
    check(e.first.number("Height") == 2. && group.number("X") == 2.);
    rejects<std::invalid_argument>([&] { e.first.set("Width", 100.); });

    auto field = e.document.create({"UserField", {{"Name", u"Label"}, {"Value", u"Selected"}, {"Type", std::int64_t{0}}}, {}});
    e.owner.child("UserFields").append("UserField", field);
    auto text = e.document.create(component::new_drawing(10));
    e.first.child("Shapes").append("Shape", text);
    add_point(e.document, text, 50., 50.);
    text.set("UserField", field);
    check(text.target("UserField") == field && text.integer("FontType") == 20 && e.first.number("Width") == 4.);
    e.document.validate();
    auto copy = e.owner.copy_to(e.components, "Component");
    const auto copied_pin = copy.child("Parts").child("Part").child("Pins").child("Pin");
    check(copied_pin.target("Pad") == copy.child("Pattern").child("Pads").child("Pad", 1));
    check(copied_pin.target("Group") == copy.child("Parts").child("Part").child("Groups").child("pt"));
    e.document.validate();
}

void unavailable_without_footprint() {
    Example e;
    auto pin = e.document.create(component::new_pin());
    e.first.child("Pins").append("Pin", pin);
    pin.set("Pad", UnresolvedReference{{{"Index", std::int64_t{23}}}});
    e.owner.set("Folder", UnresolvedReference{{{"Index", std::int64_t{8}}}});
    check(pin.integer("PadId") == 23 && !e.owner.child_count("Pattern"));
    rejects<ReferenceError>([&] { (void)pin.target("Pad"); });
    for (const auto format : {Format::eli, Format::asc, Format::elixml}) {
        const auto reopened = read(write(e.document, format));
        const auto component = reopened.root().child("Library").child("Components").child("Component");
        const auto saved_pin = component.child("Parts").child("Part").child("Pins").child("Pin");
        check(std::holds_alternative<UnresolvedReference>(component.get("Folder")) && component.integer("SubfolderIndex") == 8);
        check(std::holds_alternative<UnresolvedReference>(saved_pin.get("Pad")) && saved_pin.integer("PadId") == 23);
        check(!component.child_count("Pattern"));
    }
    auto shape = e.document.create(component::new_drawing());
    e.first.child("Shapes").append("Shape", shape);
    auto pattern = e.document.create(component::new_pattern());
    rejects<ReferenceError>([&] { e.owner.append("Pattern", pattern); });
    check(!pattern.parent() && pin.integer("PadId") == 23);
    auto cloned = e.document.clone();
    cloned.validate();
    pin.remove("Pad");
    e.owner.append("Pattern", pattern);
    check(pin.integer("Number") == -1 && e.owner.child("Pattern") == pattern);
    e.document.validate();
}

void unavailable_slot_among_active_pads() {
    Example e;
    auto physical = e.owner.add("Pattern", component::new_pattern(u"Body"));
    auto pads = physical.child("Pads");
    auto first = pads.add("Pad", pattern::new_pad(u"1", u"Input", -4.));
    (void)pads.add("Pad", pattern::new_pad(u"2", u"Supply"));
    auto third = pads.add("Pad", pattern::new_pad(u"3", u"Output", 4.));
    const auto terminal = third.add("PadTerminal", {"PadTerminal", {{"Type", std::int64_t{0}}, {"Angle", 0.},
        {"X", 0.}, {"Y", 0.}, {"ShapeWidth", 1.}, {"ShapeHeight", 1.}, {"ShapeCorner", 0.}}, {}});
    auto missing = e.first.child("Pins").add("Pin", component::new_pin());
    auto assigned = e.first.child("Pins").add("Pin", component::new_pin());
    auto second_missing = e.second.child("Pins").add("Pin", component::new_pin());
    missing.set("Pad", UnresolvedReference{{{"Index", std::int64_t{2}}}});
    second_missing.set("Pad", UnresolvedReference{{{"Index", std::int64_t{4}}}});
    assigned.set("Pad", third);
    auto connection = physical.child("InternalConnections").add("IntCon", pattern::new_internal_connection());
    connection.update({{"Pad1", first}, {"Pad2", third}});
    auto dimension = physical.child("Dimensions").add("Dimension", pattern::new_dimension());
    dimension.update({{"Attachment1", third}, {"Anchor1", std::int64_t{0}},
                      {"Attachment2", terminal}, {"Anchor2", std::int64_t{0}}});
    auto drawing = physical.child("Shapes").add("Shape", pattern::new_drawing());
    add_point(e.document, drawing, -4., 1.);
    add_point(e.document, drawing, 4., 1.);
    drawing.set("Pad", third);

    for (const auto format : {Format::eli, Format::asc}) {
        auto document = e.document.clone();
        for (int cycle = 0; cycle < 2; ++cycle) {
            ConversionReport report;
            document = read(write(document, format, {.diagnostics = {&report}}));
            const auto owner = document.root().child("Library").child("Components").child("Component");
            const auto saved = owner.child("Pattern");
            const auto saved_pads = saved.child("Pads");
            const auto last = saved_pads.child("Pad", 2);
            const auto saved_parts = owner.child("Parts");
            const auto first_pins = saved_parts.child("Part").child("Pins");
            const auto saved_missing = first_pins.child("Pin");
            const auto saved_second_missing = saved_parts.child("Part", 1).child("Pins").child("Pin");
            check(saved_pads.child_count("Pad") == 3 && last.text("StringNumber") == u"3");
            check(std::holds_alternative<UnresolvedReference>(saved_missing.get("Pad"))
                && saved_missing.integer("UnresolvedPadId") == 2);
            check(std::holds_alternative<UnresolvedReference>(saved_second_missing.get("Pad"))
                && saved_second_missing.integer("UnresolvedPadId") == 4);
            check(first_pins.child("Pin", 1).target("Pad") == last);
            check(saved.child("InternalConnections").child("IntCon").target("Pad2") == last);
            const auto saved_dimension = saved.child("Dimensions").child("Dimension");
            check(saved_dimension.target("Attachment1") == last
                && saved_dimension.target("Attachment2") == last.child("PadTerminal"));
            if (format == Format::eli) check(saved.child("Shapes").child("Shape").target("Pad") == last);
            for (const auto& notice : report.notices)
                if (notice.rule == "unresolved-local-reference") check(notice.severity == Severity::info);
        }
    }
    check(assigned.target("Pad") == third && missing.integer("UnresolvedPadId") == 2
        && pads.child_count("Pad") == 3);
}

void asc_footprint_keeps_relative_coordinates() {
    Example e;
    auto footprint = e.owner.add("Pattern", component::new_pattern(u"Asymmetric"));
    auto pad = footprint.child("Pads").add("Pad", pattern::new_pad(u"1", {}, 0., .1255));
    pad.update({{"PadWidth_New", 1.}, {"PadHeight_New", 1.}, {"SurfacePad", true}});
    auto line = footprint.child("Shapes").add("Shape", pattern::new_drawing());
    add_point(e.document, line, -1., -1.);
    add_point(e.document, line, 1., 1.0001);

    auto saved = write(e.document, Format::asc);
    for (int cycle = 0; cycle < 6; ++cycle) {
        const auto reopened = read(saved);
        const auto current = reopened.root().child("Library").child("Components").child("Component").child("Pattern");
        const auto origin = current.number("OriginY");
        const auto pads = current.child("Pads");
        const auto points = current.child("Shapes").child("Shape").child("Points_New");
        check(std::abs(origin + .00005) < 1e-12
            && std::abs(pads.child("Pad").number("Y") - origin - .1255) < 1e-12
            && std::abs(points.child("pt", 1).number("Y") - origin - 1.0001) < 1e-12);
        check(write(reopened, Format::asc) == saved);
    }
}

void xml_pin_name_terminators() {
    Example e;
    auto pins = e.first.child("Pins");
    auto first = pins.add("Pin", component::new_pin());
    auto second = pins.add("Pin", component::new_pin());
    const std::u16string embedded{u"Signal\0extra", 12};
    const std::u16string terminated{u"Clock\0", 6};
    first.set("Name", embedded);
    second.set("Name", terminated);

    ConversionReport report;
    const auto saved = read(write(e.document, Format::elixml, {.diagnostics = {&report}}));
    const auto reopened = saved.root().child("Library").child("Components").child("Component")
        .child("Parts").child("Part").child("Pins");
    check(reopened.child("Pin").text("Name") == u"Signal" && reopened.child("Pin", 1).text("Name") == u"Clock");
    check(first.text("Name") == embedded && second.text("Name") == terminated);
    std::size_t warnings = 0, infos = 0;
    for (const auto& notice : report.notices) if (notice.rule == "pin-name-terminator") {
        warnings += notice.severity == Severity::warning;
        infos += notice.severity == Severity::info;
    }
    check(warnings == 1 && infos == 1);
    const auto binary = read(write(e.document, Format::eli));
    const auto saved_pins = binary.root().child("Library").child("Components").child("Component")
        .child("Parts").child("Part").child("Pins");
    check(saved_pins.child("Pin").text("Name") == embedded && saved_pins.child("Pin", 1).text("Name") == terminated);
}
}

int main() {
    try {
        ownership_and_metadata();
        symbol_and_footprint();
        unavailable_without_footprint();
        unavailable_slot_among_active_pads();
        asc_footprint_keeps_relative_coordinates();
        xml_pin_name_terminators();
        std::cout << checks << " component model checks passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
