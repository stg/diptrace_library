#include <diptrace/schematic.hpp>
#include <diptrace/detail/binary_header.hpp>
#include <diptrace/formats.hpp>
#include <diptrace/text.hpp>
#include <diptrace/wire.hpp>

#include "../src/schematic_marking_layout.hpp"
#include "../src/schematic_dch_input.hpp"
#include "../src/schematic_dch_output.hpp"
#include "../src/schematic_route_import.hpp"
#include "../src/schematic_schema.hpp"

#include <algorithm>
#include <iostream>
#include <cmath>
#include <numbers>
#include <set>
#include <stdexcept>
#include <tuple>

namespace {
using namespace diptrace;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<class Error = std::invalid_argument, class Action>
void rejects(Action action) {
    try { action(); }
    catch (const Error&) { return; }
    throw std::runtime_error("invalid schematic edit unexpectedly succeeded");
}

void placed_records() {
    auto document = schematic::new_schematic(u"Control");
    require(document.schema()->reference_targets("Wire", "Endpoint1") ==
        std::vector<std::string_view>{"Pin", "WirePoint", "PageConnector"},
        "the catalogue exposes the endpoint types used by validation");
    auto drawing = document.root().child("Schematic");
    auto pages = drawing.child("Pages");
    auto components = drawing.child("Components");
    auto first = pages.child("Page");
    auto second = pages.add("Page", schematic::new_page(u"Power"));
    auto input = components.add("Part", schematic::new_part(first, u"Input", u"R001"));
    auto output = components.add("Part", schematic::new_part(second, u"Output", u"R3"));
    auto shape = drawing.child("Shapes").add("Shape", schematic::new_shape(first));
    auto net = drawing.child("Nets").add("Net", schematic::new_net(u"Signal"));
    auto wire = net.child("Lines").add("Line", schematic::new_wire(second));
    require(input.integer("Page") == 0 && output.integer("Page") == 1, "parts select their owning sheets by identity");
    second.move_to(pages, "Page", 0);
    require(input.target("Sheet") == first && input.integer("Page") == 1 && output.target("Sheet") == second
        && output.integer("Page") == 0 && drawing.integer("ActiveSheet") == 1,
        "sheet placement and active sheet follow reordered identities");
    require(shape.target("Sheet") == first && shape.integer("Page") == 1
        && wire.target("Sheet") == second && wire.integer("Page") == 0,
        "drawings and wires keep their sheets when the pages are reordered");
    rejects([&] { first.erase(); });

    const auto family = schematic::refdes(document, u"R");
    require(family.matches(u"R1") == std::vector<Record>{input} && family.first_free() == u"R2", "live RefDes views use real schematic records");
    const auto before = document.memory().records;
    rejects([&] { (void)components.add("Part", schematic::new_part(first, u"Alias", u"R1")); });
    require(components.child_count("Part") == 2 && document.memory().records == before,
        "failed attach rolls back its provisional subtree");
    rejects([&] { output.set("RefDes", u"R1"); });
    require(output.text("RefDes") == u"R3", "atomic RefDes rejects a conflicting rename");
    auto foreign = schematic::new_schematic();
    const auto foreign_page = foreign.root().child("Schematic").child("Pages").child("Page");
    rejects<std::out_of_range>([&] { (void)components.add("Part", schematic::new_part(foreign_page, u"Foreign", u"U1")); });
    require(document.memory().records == before && components.child_count("Part") == 2, "add cannot keep a foreign reference");
    document.validate();
}

void net_class_routing_dimensions() {
    auto document = schematic::new_schematic(u"Routing rules");
    const auto drawing = document.root().child("Schematic");
    auto rule = drawing.child("NetClasses").child("NetClass");
    rule.update({{"Width", .75}, {"Clearance", 0.}});
    auto nets = drawing.child("Nets");
    auto first = nets.add("Net", schematic::new_net(u"First"));
    auto second = nets.add("Net", schematic::new_net(u"Second"));
    first.set("Class", rule);
    second.set("Class", rule);
    require(first.number("Width") == .75 && second.number("Clearance") == 0. &&
        first.field_definition("Width")->unit == "shared length", "net dimensions reflect the assigned class and its units");
    rejects([&] { first.set("Width", 1.5); });
    rejects([&] { first.remove("Width"); });
    rule.set("Width", 1.25);
    require(first.number("Width") == 1.25 && second.number("Width") == 1.25, "one edit updates every net using the class");

    const auto xml_model = schematic::read_dchxml(schematic::write_dchxml(document));
    const auto native_model = schematic::read_dch(schematic::write_dch(xml_model));
    const auto native_drawing = native_model.root().child("Schematic");
    const auto saved = native_drawing.child("Nets").child("Net");
    require(saved.number("Width") == 1.25 && saved.number("Clearance") == 0. &&
        saved.target("Class") == native_drawing.child("NetClasses").child("NetClass"),
        "DCHXML and DCH retain the authoritative class, including zero clearance");

    auto asc = schematic::write_asc(document);
    const auto net_width = asc.find(u"(Width 1.25)", asc.find(u"(Nets"));
    require(net_width != asc.npos, "ASC materializes the assigned routing value on the net");
    asc.replace(net_width, std::u16string_view{u"(Width 1.25)"}.size(), u"(Width 1.5)");
    ConversionReport report;
    const auto reopened = schematic::read_asc(asc, {.diagnostics = {&report}});
    const auto reopened_net = reopened.root().child("Schematic").child("Nets").child("Net");
    require(reopened_net.number("Width") == 1.25 && std::ranges::any_of(report.notices, [](const auto& notice) {
        return notice.rule == "schematic-net-class-routing-copy" && notice.severity == Severity::info &&
            notice.paths == std::vector<std::string>{"/Schematic[1]/Nets[1]/Net[1]/Width"};
    }), "ASC reports a stale net routing copy and derives the current class value");

    first.set("Class", Null{});
    const auto unassigned = schematic::read_dch(schematic::write_dch(document)).root().child("Schematic").child("Nets").child("Net");
    require(first.number("Width") == -1. && second.number("Width") == 1.25 &&
        !unassigned.target("Class") && unassigned.integer("NetClass") == -1 && unassigned.number("Width") == -1.,
        "an unassigned net stays unassigned across a DCH save");
}

void pad_activity_follows_slot() {
    auto document = schematic::new_schematic();
    const auto drawing = document.root().child("Schematic");
    auto parts = drawing.child("Components");
    const auto part = parts.add("Part", schematic::new_part(drawing.child("Pages").child("Page"), u"Part", u"U1"));
    auto pads = part.child("Pattern").child("Pads");
    const auto fixture_pad = [](std::u16string name, std::int64_t number) {
        auto record = detail::default_schematic_pad();
        std::ranges::find(record.values, "Name", &NamedValue::name)->value = std::move(name);
        std::ranges::find(record.values, "Number_New", &NamedValue::name)->value = number;
        return record;
    };
    (void)pads.add("Pad", detail::default_schematic_pad());
    auto active = pads.add("Pad", fixture_pad(u"Active", 1));
    auto inactive = pads.add("Pad", fixture_pad(u"Inactive", 1));
    (void)pads.add("Pad", detail::default_schematic_pad());
    require(active.follows_ordinal("Number_New") && !inactive.follows_ordinal("Number_New"),
            "a matching number in a new slot activates that pad");
    inactive.move_to(pads, "Pad", 1);
    require(active.integer("Number_New") == 2 && active.follows_ordinal("Number_New")
            && inactive.integer("Number_New") == 1 && !inactive.follows_ordinal("Number_New"),
            "active pads follow their position and literal markers do not activate on collision");

    const auto copied = document.clone();
    const auto copied_pads = copied.root().child("Schematic").child("Components").child("Part").child("Pattern").child("Pads");
    require(!copied_pads.child("Pad", 1).follows_ordinal("Number_New") && copied_pads.child("Pad", 1).integer("Number_New") == 1
            && copied_pads.child("Pad", 2).follows_ordinal("Number_New"), "cloning preserves both activity states");

    ConversionReport report;
    const auto bytes = schematic::write_dch(document, {std::nullopt, {&report}});
    require(std::ranges::any_of(report.notices, [](const auto& notice) {
        return notice.rule == "pad-activity-marker" && notice.severity == Severity::info;
    }), "DCH reports an inactive marker adapted to its destination");
    const auto reopened = schematic::read_dch(bytes);
    const auto saved_pads = reopened.root().child("Schematic").child("Components").child("Part").child("Pattern").child("Pads");
    require(saved_pads.child("Pad", 1).integer("Number_New") == -1 && !saved_pads.child("Pad", 1).follows_ordinal("Number_New")
            && saved_pads.child("Pad", 2).integer("Number_New") == 2 && saved_pads.child("Pad", 2).follows_ordinal("Number_New"),
            "DCH reopens with the intended activity and order");

    active.update({{"X", 8.}, {"Y", -5.}, {"PadWidth_New", 2.}, {"PadHeight_New", 4.}});
    schematic::AscOutputContext context;
    context.diagnostics.report = &report;
    context.compact_inactive = false;
    report.clear();
    const auto asc = schematic::write_asc(document, context);
    const auto asc_reopened = schematic::read_asc(asc);
    const auto placed = asc_reopened.root().child("Schematic").child("Components").child("Part").child("Pattern");
    const auto shifted = placed.child("Pads").child("Pad", 2);
    require(placed.number("Width") == 2. && placed.number("Height") == 4.
            && placed.number("OriginX") == -8. && placed.number("OriginY") == 5.
            && shifted.number("X") == 0. && shifted.number("Y") == 0.
            && shifted.follows_ordinal("Number_New") && active.number("X") == 8.
            && placed.child("Pads").child("Pad", 1).integer("Number_New") == -1,
            "ASC derives a centered footprint while retaining the active pad and inactive marker semantics");
    require(schematic::write_asc(asc_reopened, context) == asc, "placed footprint ASC output is stable on a second save");
    require(schematic::write_dch(reopened) == bytes, "adapted pad activity is stable on another save");

    rejects([&] { inactive.update({{"Number_New", std::int64_t{1}}, {"Name", std::int64_t{7}}}); });
    require(!inactive.follows_ordinal("Number_New"), "a rejected edit leaves pad activity unchanged");
    inactive.set("Number_New", std::int64_t{1});
    require(inactive.follows_ordinal("Number_New"), "setting the current position activates an existing pad");
    inactive.set("Number_New", std::int64_t{-1});
    require(!inactive.follows_ordinal("Number_New"), "assigning a literal marker deactivates the pad");
    inactive.set("Number_New", Null{});
    require(inactive.follows_ordinal("Number_New") && inactive.integer("Number_New") == 1,
            "authoring can explicitly activate a pad");
    const auto extra = inactive.copy_to(pads, "Pad", 2);
    require(extra.follows_ordinal("Number_New") && extra.integer("Number_New") == 2,
            "copied active pads use their new slot without a reference to the source");
    document.validate();
}

void hierarchy_edits() {
    auto document = schematic::new_schematic();
    auto drawing = document.root().child("Schematic");
    auto pages = drawing.child("Pages");
    const auto first = pages.child("Page");
    auto linked_page = pages.add("Page", schematic::new_page(u"Subsheet"));
    linked_page.set("PageHiddenId", std::int64_t{51});
    auto components = drawing.child("Components");
    auto block = components.add("Part", schematic::new_part(first, u"Block", u"H1"));
    auto port = components.add("Part", schematic::new_part(linked_page, u"Connector", u"J1"));
    port.set("PartType", std::int64_t{3});
    block.remove("PageHiddenId");
    block.update({{"PartType", std::int64_t{4}}, {"HierarchyPage", linked_page}});
    auto pins = block.child("Pins");
    auto pin = pins.add("Pin", schematic::new_pin());
    pin.update({{"Number", std::int64_t{-1}}, {"Connector", port}});
    require(block.target("Sheet") == first && block.target("HierarchyPage") == linked_page
        && block.integer("Number1") == 1 && block.integer("PageHiddenId") == 51,
        "hierarchy placement and its destination are independent live page selections");
    require(pin.target("Connector") == port && !pin.target("Pad")
        && pin.integer("Number") == 1 && pin.text("StringNumber") == u"J1",
        "the same hierarchy connector supplies the two saved pin selectors");
    auto independent = components.add("Part", schematic::new_part(first, u"Independent block", u"H2"));
    independent.update({{"PartType", std::int64_t{4}}, {"HierarchyPage", linked_page}, {"PageHiddenId", std::int64_t{77}}});
    linked_page.set("PageHiddenId", std::int64_t{52});
    linked_page.move_to(pages, "Page", 0);
    port.move_to(components, "Part", 0);
    port.set("RefDes", u"J5");
    require(block.integer("Number1") == 0 && block.integer("PageHiddenId") == 52 && independent.integer("PageHiddenId") == 77
        && pin.integer("Number") == 0 && pin.text("StringNumber") == u"J5",
        "reordering and renaming update the linked fields and preserve independent page IDs");
    rejects<ReferenceError>([&] { port.set("PartType", std::int64_t{0}); });
    rejects<ReferenceError>([&] { pin.set("Number", std::int64_t{8}); });
    rejects([&] { pin.set("StringNumber", u"Different"); });
    rejects<ReferenceError>([&] { pin.set("Connector", independent); });
    require(pin.target("Connector") == port && pin.text("StringNumber") == u"J5",
        "invalid edits preserve the resolved relationship");

    block.set("HierarchyPage", Null{});
    require(block.integer("Number1") == -1 && block.integer("PageHiddenId") == 52,
        "clearing a link releases its last visible page ID as an independent value");
    pin.set("Connector", UnresolvedReference{{{"Index", std::int64_t{40}}, {"RefDes", u"Missing"}}});
    require(pin.integer("Number") == 40 && pin.text("StringNumber") == u"Missing",
        "an unavailable connector retains both selectors");
    rejects<ReferenceError>([&] { block.set("Enabled", false); });
    rejects<ReferenceError>([&] { pin.set("Enabled", false); });
    rejects<ReferenceError>([&] { pin.set("Connector", UnresolvedReference{{{"Index", std::int64_t{40}}}}); });
    document.validate();
    pin.remove("Connector");
    block.set("Enabled", false);
    require(pin.integer("Number") == -1 && pin.text("StringNumber") == u"Missing",
        "explicit release permits disabling and preserves the visible pin signature");
    document.validate();
}

void hierarchy_export_projection() {
    auto document = schematic::new_schematic();
    const auto design = document.root().child("Schematic");
    auto pages = design.child("Pages");
    const auto parent = pages.child("Page");
    auto child = pages.add("Page", schematic::new_page(u"Child sheet"));
    child.set("PageHiddenId", std::int64_t{51});
    auto components = design.child("Components");
    (void)components.add("Part", schematic::new_part(parent, u"An ordinary symbol", u"U8"));
    auto port = components.add("Part", schematic::new_part(child, u"Connector", u"Port"));
    port.set("PartType", std::int64_t{3});
    auto block = components.add("Part", schematic::new_part(parent, u"Block", u"H1"));
    block.remove("PageHiddenId");
    block.update({{"PartType", std::int64_t{4}}, {"HierarchyPage", parent}});
    auto other_port = components.add("Part", schematic::new_part(child, u"First connector with an ambiguous name", u"Shared"));
    other_port.set("PartType", std::int64_t{3});
    auto duplicate = components.add("Part", schematic::new_part(child, u"Second connector with an ambiguous name", u"Shared"));
    duplicate.set("PartType", std::int64_t{3});
    auto pins = block.child("Pins");
    auto ordinary = pins.add("Pin", schematic::new_pin());
    ordinary.set("Connector", UnresolvedReference{{{"Index", std::int64_t{0}}, {"RefDes", u"U8"}}});
    auto stale = pins.add("Pin", schematic::new_pin());
    stale.set("Connector", UnresolvedReference{{{"Index", std::int64_t{78}}, {"RefDes", u"Port"}}});
    auto case_mismatch = pins.add("Pin", schematic::new_pin());
    case_mismatch.set("Connector", UnresolvedReference{{{"Index", std::int64_t{79}}, {"RefDes", u"port"}}});

    auto ambiguous = pins.add("Pin", schematic::new_pin());
    ambiguous.set("Connector", UnresolvedReference{{{"Index", std::int64_t{4}}, {"RefDes", u"Shared"}}});

    ConversionReport report;
    schematic::AscOutputContext context;
    context.diagnostics.report = &report;
    for (bool ascii : {false, true}) {
        report.clear();
        const auto copy = ascii ? schematic::read_asc(schematic::write_asc(document, context))
            : schematic::read_dch(schematic::write_dch(document, {52, {&report}}));
        const auto saved = copy.root().child("Schematic");
        const auto placed = saved.child("Components");
        const auto repaired = placed.child("Part", 2);
        const auto saved_pins = repaired.child("Pins");
        require(repaired.target("HierarchyPage") == saved.child("Pages").child("Page", 1)
            && repaired.integer("PageHiddenId") == 51 && saved_pins.child("Pin", 1).target("Connector") == placed.child("Part", 1)
            && saved_pins.child("Pin").get("Connector") == ordinary.get("Connector")
            && saved_pins.child("Pin", 2).get("Connector") == case_mismatch.get("Connector")
            && saved_pins.child("Pin", 3).get("Connector") == ambiguous.get("Connector"),
            "the current connector and child sheet are written without binding ordinary, case-mismatched or ambiguous names");
        require(std::ranges::count_if(report.notices, [](const auto& note) {
            return note.rule == "hierarchy-connector-selection" && note.severity == Severity::info;
        }) == 1 && std::ranges::any_of(report.notices, [](const auto& note) {
            return note.rule == "hierarchy-page-selection" && note.severity == Severity::warning;
        }), "the export report identifies resolved selectors and the displaced authored sheet");
    }
    require(block.target("HierarchyPage") == parent && stale.integer("Number") == 78,
        "hierarchy export leaves the editable source choices intact");
}

void multipart_export_projection() {
    auto document = schematic::new_schematic();
    const auto design = document.root().child("Schematic");
    const auto sheet = design.child("Pages").child("Page");
    auto parts = design.child("Components");
    auto first = parts.add("Part", schematic::new_part(sheet, u"First section", u"U1"));
    auto second = parts.add("Part", schematic::new_part(sheet, u"Second section", u"U1"));
    auto original = first.child("Pattern"), primary = second.child("Pattern");
    original.set("Name", u"Unpopulated");
    primary.update({{"Name", u"Package"}, {"Pattern_Manufacturer", u"Example"}});
    auto physical = primary.child("Model3D");
    physical.update({{"Units", std::int64_t{2}}, {"KeepPins", true}, {"Model3DFile", u"Package.step"}});
    auto pads = primary.child("Pads");
    (void)pads.add("Pad", detail::default_schematic_pad());
    (void)pads.add("Pad", detail::default_schematic_pad());
    auto terminal = pads.add("Pad", detail::default_schematic_pad());
    terminal.update({{"StringNumber", u"2"}, {"Number_New", Null{}}, {"PadWidth_New", 1.},
        {"PadHeight_New", 1.}, {"DisableTopMask", std::int64_t{3}}});
    (void)pads.add("Pad", detail::default_schematic_pad());
    auto pin = first.child("Pins").add("Pin", schematic::new_pin());
    pin.set("Number", std::int64_t{2});

    ConversionReport report;
    schematic::AscOutputContext context;
    context.diagnostics.report = &report;
    for (bool ascii : {false, true}) {
        report.clear();
        const auto rebuilt = ascii ? schematic::read_asc(schematic::write_asc(document, context))
            : schematic::read_dch(schematic::write_dch(document, {52, {&report}}));
        const auto rebuilt_parts = rebuilt.root().child("Schematic").child("Components");
        const auto saved = rebuilt_parts.child("Part");
        const auto pattern = saved.child("Pattern"), model = pattern.child("Model3D");
        const auto projected = pattern.child("Pads").child("Pad", ascii ? 1 : 2);
        require(pattern.text("Name") == u"Package" && pattern.text("Pattern_Manufacturer") == u"Example"
            && model.integer("Units") == 2 && model.boolean("KeepPins") && model.text("Model3DFile") == u"Package.step"
            && projected.text("StringNumber") == u"2" && projected.integer("DisableTopMask") == 3
            && saved.child("Pins").child("Pin").target("Pad") == projected,
            "the selected multipart footprint supplies geometry, extensions and the current pad assignment");
        require(original.text("Name") == u"Unpopulated" && original.child("Pads").child_count("Pad") == 0
            && pin.integer("Number") == 2 && std::ranges::any_of(report.notices, [](const auto& note) {
                return note.rule == "multipart-footprint-selection" && note.severity == Severity::warning;
            }), "the writer reports and leaves the original named footprint editable");
    }

    auto unnamed = document.clone();
    const auto unnamed_parts = unnamed.root().child("Schematic").child("Components");
    unnamed_parts.child("Part", 0).set("RefDes", u"");
    unnamed_parts.child("Part", 1).set("RefDes", u"");
    unnamed_parts.child("Part", 0).child("Pins").child("Pin").set("Number", std::int64_t{-1});
    const auto unnamed_second = unnamed_parts.child("Part", 1);
    auto private_pin = unnamed_second.child("Pins").add("Pin", schematic::new_pin());
    private_pin.set("Pad", unnamed_second.child("Pattern").child("Pads").child("Pad", 2));
    schematic::XmlOutputContext xml_context;
    xml_context.diagnostics.report = &report;
    report.clear();
    for (const auto& saved : {schematic::read_dch(schematic::write_dch(unnamed, {52, {&report}})),
                              schematic::read_asc(schematic::write_asc(unnamed, context)),
                              schematic::read_dchxml(schematic::write_dchxml(unnamed, xml_context))}) {
        const auto reopened = saved.root().child("Schematic").child("Components");
        const auto target = reopened.child("Part", 1).child("Pins").child("Pin").target("Pad");
        require(reopened.child("Part", 0).child("Pattern").text("Name") == u"Unpopulated"
            && reopened.child("Part", 1).child("Pattern").text("Name") == u"Package"
            && target && target->text("StringNumber") == u"2",
            "unnamed placements keep their own footprints in every schematic format");
    }
    require(std::ranges::none_of(report.notices, [](const auto& note) {
        return note.rule == "multipart-footprint-selection";
    }), "a missing reference designator has no multipart footprint donor");

    auto assigned = second.child("Pins").add("Pin", schematic::new_pin());
    assigned.set("Pad", terminal);
    pin.set("Pad", Null{});
    original.child("Pads").erase();
    auto copied = pads.copy_to(original, "Pads");
    copied.child("Pad", 2).set("StringNumber", u"Different terminal");
    rejects<ReferenceError>([&] { (void)schematic::write_dch(document); });
    require(assigned.target("Pad") == terminal, "multipart export refuses to reassign a live pad to a different terminal");
}

void public_asc_input() {
    const auto text = uR"asc(
(Source "DipTrace-Schematic" 46)
(Units "mm")
(Scale 100%)
(Schematic
  (Pages (Page "Overview"))
  (Settings)
  (NetClasses (NetClass "Default" 0 -1 -1 0 0 0 0 0 0))
  (Nets (Net "Signal" (Number 11) (Enabled "Y") (Parts)
    (Lines (Line (Number 21) (Region 0) (Selected "N") (CanUnhide "N") (Arrows 0)
      (Hidden "Y") (ConnectMode1 4) (ConnectMode2 4)
      (Points (pt 0 0 -1) (pt 5 0 1))))))
  (Buses (Bus "Canceled" (Number 7) (Enabled "Y") (Locked "N") (Region -1) (Nets) (Numbers)
    (Lines (Line (Number 18) (Region 0) (Selected "N") (Points (pt 3 4 -1))))))
  (ssimulator (tp 9) (gndnum 11) (gndname "Signal")
    (signals 1 (signal (signal_tp 1) (signal_num 11) (signal_display_name "Voltage")
      (signal_plotted "Y") (signal_visible "Y") (signal_color 16)))
    (sim_ac 5 (pt "lin") (pt "10") (pt "1k") (pt "10k") (pt "Extra"))))
)asc";
    ConversionReport report;
    const auto document = schematic::read_asc(text, {{&report}});
    const auto design = document.root().child("Schematic");
    const auto net = design.child("Nets").child("Net");
    const auto wire = net.child("Lines").child("Line");
    require(wire.child("Points").child("pt", 1).integer("Dir") == 0 && wire.boolean("Hidden"),
            "ASC normalizes wire direction and retains saved visibility");
    require(design.child("Buses").child_count("Bus") == 0, "ASC removes canceled routes without members");
    const auto simulator = design.child("ssimulator");
    const auto signal = simulator.child("signals").child("signal");
    require(simulator.target("GroundNet") == net && signal.target("SignalTarget") == net && signal.integer("signal_num") == 0,
            "ASC simulator uses saved keys to bind reference identities");
    require(simulator.child("sim_ac").child("Item").text("Value") == u"Extra"
            && simulator.child("OptionsDC").integer("Iteration") == 100,
            "ASC retains additional simulator arguments and completes missing options");
    require(std::ranges::any_of(report.notices, [](const auto& notice) { return notice.rule == "bus-modernization"; }),
            "ASC reports canceled bus cleanup");
    require(std::ranges::binary_search(schematic::asc_read_versions(), 46), "ASC capability exposes its reader revision");
    document.validate();
    const auto reopened = schematic::read_dch(schematic::write_dch(document, {std::nullopt, {&report}}));
    const auto restored = reopened.root().child("Schematic");
    const auto restored_simulator = restored.child("ssimulator");
    require(!design.target("ActivePage") && restored.target("ActivePage") == restored.child("Pages").child("Page"),
            "DCH selects the first sheet for ASC input without mutating the source document");
    require(std::ranges::any_of(report.notices, [](const auto& notice) {
        return notice.rule == "active-sheet-default" && notice.severity == Severity::info;
    }), "DCH reports the first-page fallback");
    require(restored_simulator.target("GroundNet") == restored.child("Nets").child("Net")
            && restored_simulator.child("sim_ac").child("Item").text("Value") == u"Extra",
            "the ASC model writes DCH with ordinary simulation identities and settings");
}

void asc_placed_pad_boundaries() {
    auto source = schematic::new_schematic();
    const auto design = source.root().child("Schematic");
    const auto part = design.child("Components").add("Part",
        schematic::new_part(design.child("Pages").child("Page"), u"Connector", u"J1"));
    auto footprint = part.child("Pattern");
    footprint.set("CustomSwell_New", 0.25);
    auto pads = footprint.child("Pads");
    auto first = pads.add("Pad", detail::default_schematic_pad());
    auto terminal = pads.add("Pad", detail::default_schematic_pad());
    auto last = pads.add("Pad", detail::default_schematic_pad());
    first.set("CustomSwell_New", 1.5);
    last.set("PadMask_Percent", 70.);
    terminal.update({{"Number_New", std::int64_t{1}}, {"Name", u"Signal"}, {"PadWidth_New", 2.}, {"PadHeight_New", 2.},
        {"DisableTopMask", std::int64_t{1}}, {"CustomSwell_New", 0.125}, {"PadMask_Percent", 60.}});

    const auto loaded = schematic::read_asc(schematic::write_asc(source));
    const auto saved = schematic::read_dch(schematic::write_dch(loaded));
    for (const auto* document : {&loaded, &saved}) {
        const auto pattern = document->root().child("Schematic").child("Components").child("Part").child("Pattern");
        const auto rows = pattern.child("Pads");
        require(rows.child_count("Pad") == 3 && pattern.number("CustomSwell_New") == 0.25,
            "placed ASC restores boundary slots without changing the saved footprint default");
        for (auto position : {0, 2}) {
            const auto boundary = rows.child("Pad", position);
            for (auto field : {"CustomSwell_New", "CustomShrink_New", "PadMask_Percent", "PadMask_EdgeGap",
                               "PadMask_SegmentGap", "PadMask_SegmentSide"})
                require(boundary.number(field) == 0., "placed ASC initializes omitted boundary mask and paste fields");
        }
        const auto pad = rows.child("Pad", 1);
        require(pad.text("Name") == u"Signal" && pad.follows_ordinal("Number_New")
            && pad.integer("DisableTopMask") == 1 && pad.number("CustomSwell_New") == 0.125
            && pad.number("CustomShrink_New") == -1000. && pad.number("PadMask_Percent") == 60.,
            "the physical pad retains its independent override, inherited value and settings");
    }
}

void asc_output_connectivity() {
    const auto source = uR"asc(
(Source "DipTrace-Schematic" 46)
(Units "mm")
(Scale 100%)
(Schematic
  (Pages (Page "Overview"))
  (Settings)
  (NetClasses (NetClass "Default" 0 -1 -1 0 0 0 0 0 0))
  (PageConnectors (PageConnector "Bus port" 2 0 (Number 9) (Enabled "Y")
    (Selected "N") (Connected "Y") (Region 0) (Locked "N")))
  (Shapes
    (Shape (Type 10) (Page 0) (RelatedNet 11) (TextAngle 0.25)
      (TextLine (pt "Positive!") (pt "Second line")) (Points_New (pt 3.5 5.25)))
    (Shape (Type 10) (Page 0) (RelatedBus 77) (TextAngle 7.85395) (Points_New (pt 4 5)))
    (Shape (Type 11) (Page 0) (BitmapIndex 2) (Picture_Width 4) (Picture_Height 5)
      (Points_New (pt 6 7))))
  (Nets
    (Net "Positive" (Number 11) (Enabled "Y") (ActiveLine 40) (ActivePoint 1) (Parts)
      (Lines
        (Line (Number 40) (Region 0) (Selected "N") (CanUnhide "N") (Arrows 0) (Hidden "N")
          (ConnectMode1 4) (ConnectMode2 3) (Connect2 88) (ConnectL2 1) (ConnectB2 77)
          (Points (pt 0 0 -1) (pt 2 0 0)))
        (Line (Number 90) (Region 0) (Selected "N") (CanUnhide "N") (Arrows 0) (Hidden "N")
          (ConnectMode1 4) (ConnectMode2 1) (Connect2 0) (ConnectL2 7)
          (Points (pt 0 1 -1) (pt 2 1 0)))))
    (Net "Negative" (Number 29) (Enabled "Y") (Parts) (Lines)))
  (Buses (Bus "Signals" (Number 77) (Enabled "Y") (Locked "N") (Region 0)
    (Nets (pt 11) (pt 29)) (Numbers (pt 4))
    (Lines (Line (Number 88) (Region 0) (Selected "N") (ConnectMode1 4) (Connect1 9)
      (Points (pt 2 0 -1) (pt 2 4 1))))))
  (DifferentialPairs (DifferentialPair "Pair" "Y" 11 29 0 "N" 0))
  (ssimulator (tp 10) (gndnum 11) (gndname "Return")
    (signals 2
      (signal (signal_tp 1) (signal_num 11) (signal_display_name "Voltage")
        (signal_plotted "Y") (signal_visible "Y") (signal_color 16))
      (signal (signal_tp 1) (signal_num 0) (signal_display_name "Unavailable")
        (signal_plotted "N") (signal_visible "Y") (signal_color 18)))
    (sim_ac 5 (pt "lin") (pt "10") (pt "1k") (pt "10k") (pt "Extra"))))
)asc";
    const auto document = schematic::read_asc(source);
    const auto design = document.root().child("Schematic");
    const auto nets = design.child("Nets");
    auto positive = nets.child("Net");
    positive.move_to(nets, "Net", 1);
    const auto lines = positive.child("Lines");
    auto attached = lines.child("Line");
    attached.move_to(lines, "Line", 1);
    attached.set("Hidden", true);

    const auto simulator = design.child("ssimulator");
    auto digital = simulator.child("sim_digital");
    digital.set("GroupBuses", u"1");
    auto general = simulator.child("OptionsGeneral");
    general.set("Temp", u"37");
    const auto shapes = design.child("Shapes");
    auto label = shapes.child("Shape");
    label.set("FontMono", true);
    auto picture = shapes.child("Shape", 2);
    picture.set("PictureFlipped", true);
    ConversionReport report;
    schematic::AscOutputContext context;
    context.diagnostics.report = &report;
    const auto encoded = schematic::write_asc(document, context);
    const auto reopened = schematic::read_asc(encoded);
    const auto restored = reopened.root().child("Schematic");
    const auto new_nets = restored.child("Nets");
    const auto new_positive = new_nets.child("Net", 1);
    const auto new_lines = new_positive.child("Lines");
    const auto new_attached = new_lines.child("Line", 1);
    const auto bus = restored.child("Buses").child("Bus");
    const auto bus_wire = bus.child("Lines").child("Line");
    const auto new_shapes = restored.child("Shapes");
    const auto new_label = new_shapes.child("Shape");
    const auto new_picture = new_shapes.child("Shape", 2);
    const auto anchor = new_label.child("Points_New").child("pt");
    require(new_label.target("NetLabelTarget") == new_positive
            && new_shapes.child("Shape", 1).target("BusLabelTarget") == bus
            && new_label.target("Sheet") == restored.child("Pages").child("Page"),
            "ASC sheet labels follow the current net, bus and sheet identities");
    require(anchor.number("X") == 3.5 && anchor.number("Y") == 5.25
            && new_label.child("Points_New").child_count("pt") == 1
            && new_label.child("TextLine").child("pt").text("Text") == u"Positive!"
            && new_label.child("TextLine").child("pt", 1).text("Text") == u"Second line",
            "ASC keeps the authored anchor and lines alongside the compatibility box");
    require(new_label.number("TextAngle") == 0 && new_shapes.child("Shape", 1).number("TextAngle") == 1.5708
            && label.number("TextAngle") == .25 && shapes.child("Shape", 1).number("TextAngle") == 7.85395
            && std::ranges::any_of(report.notices, [](const auto& notice) {
                return notice.rule == "schematic-angle-normalization" && notice.severity == Severity::info;
            }), "ASC adapts sheet drawing angles to supported rotations while retaining the authored values");
    require(new_picture.integer("BitmapIndex") == 2 && new_picture.text("Picture_File").empty()
            && picture.boolean("PictureFlipped") && label.boolean("FontMono"),
            "ASC retains the unresolved picture source and leaves source font and flip settings intact");
    for (const auto* rule : {"unresolved-picture-reference", "picture-flipped", "monospaced-font", "asc-reader-text-normalization"})
        require(std::ranges::any_of(report.notices, [rule](const auto& notice) {
            return notice.rule == rule && notice.severity == Severity::warning;
        }), "ASC reports a known sheet drawing compatibility limit");
    require(new_positive.text("Name") == u"Positive"
            && new_positive.target("ActiveRoute") == new_attached.child("Points").child("pt", 1)
            && new_attached.target("Endpoint2") == bus_wire.child("Points").child("pt", 1),
            "ASC writes the current active and cross-bus identities after reordering");
    require(!new_attached.boolean("Hidden") && attached.boolean("Hidden"),
            "ASC applies power visibility settings without changing the saved wire flags in the model");
    const auto unavailable = new_lines.child("Line").get("Endpoint2");
    require(unavailable == lines.child("Line").get("Endpoint2")
            && std::holds_alternative<UnresolvedReference>(unavailable),
            "ASC reserves a missing local wire key even when its number could be assigned during export");
    const auto pair = restored.child("DifferentialPairs").child("DifferentialPair");
    require(pair.target("PositiveNet") == new_positive && pair.target("NegativeNet") == new_nets.child("Net")
            && bus.child("Nets").child("pt").target("Net") == new_positive
            && bus_wire.target("Endpoint1") == restored.child("PageConnectors").child("PageConnector"),
            "ASC preserves differential pair, bus membership and page-connector links");
    const auto new_simulator = restored.child("ssimulator");
    const auto signals = new_simulator.child("signals");
    require(new_simulator.target("GroundNet") == new_positive
            && signals.child("signal").target("SignalTarget") == new_positive
            && signals.child("signal", 1).get("SignalTarget") == simulator.child("signals").child("signal", 1).get("SignalTarget")
            && std::holds_alternative<UnresolvedReference>(signals.child("signal", 1).get("SignalTarget")),
            "ASC preserves both live simulator targets and the unavailable net key");
    require(new_simulator.integer("tp") == 10 && new_simulator.child("sim_ac").child("Item").text("Value") == u"Extra"
            && new_simulator.child("sim_digital").text("GroupBuses") == u"-"
            && digital.text("GroupBuses") == u"1" && general.text("Temp") == u"37",
            "ASC adapts omitted advanced options without changing mode, arguments or the source");
    require(std::ranges::count_if(report.notices, [](const auto& notice) {
        return notice.rule == "simulator-options" && notice.severity == Severity::warning;
    }) == 2, "ASC reports the omitted simulator settings");
    require(schematic::write_asc(reopened) == encoded,
            "ASC connectivity projection is stable on a second conversion");
    context.legacy_picture_files = {u"", u"", u"Images/Board.bmp"};
    report.clear();
    const auto with_filenames = schematic::read_asc(schematic::write_asc(document, context));
    const auto mapped = with_filenames.root().child("Schematic").child("Shapes").child("Shape", 2);
    require(mapped.integer("BitmapIndex") == -1 && mapped.text("Picture_File") == u"Images/Board.bmp"
            && picture.integer("BitmapIndex") == 2 && picture.text("Picture_File").empty()
            && std::ranges::none_of(report.notices, [](const auto& notice) {
                return notice.rule == "unresolved-picture-reference";
            }), "ASC accepts an explicitly supplied legacy filename for this export");
    auto edited = design;
    edited.set("HidePower", true);
    report.clear();
    const auto deferred = schematic::read_asc(schematic::write_asc(document, context));
    require(deferred.root().child("Schematic").child("Nets").child("Net", 1)
                .child("Lines").child("Line", 1).boolean("Hidden")
            && std::ranges::any_of(report.notices, [](const auto& notice) {
                return notice.rule == "wire-visibility-deferred";
            }), "ASC retains visibility when a required attachment is unavailable");
    reopened.validate();
}

void public_asc_output_version() {
    const auto document = schematic::new_schematic();
    const auto revision = schematic::asc_default_write_version();
    const auto text = schematic::write_asc(document);
    const auto identity = identify(wire::encode_windows_1252(text));
    require(identity.family == Family::schematic && identity.format == Format::asc
        && identity.version == FormatVersion{revision}
        && std::ranges::binary_search(schematic::asc_write_versions(), revision),
        "the default ASC output and the capability query use the same revision");

    ConversionReport report;
    schematic::AscOutputContext context;
    context.version = -1;
    context.diagnostics.report = &report;
    rejects<UnsupportedFileError>([&] { (void)schematic::write_asc(document, context); });
    require(report.notices.size() == 1 && report.notices.front().severity == Severity::error
        && report.notices.front().operation == Operation::export_, "unsupported ASC revisions produce an export error");
}

void binary_output_prefix() {
    using detail::DchOutputExtent;
    auto document = schematic::new_schematic(u"Main");
    auto drawing = document.root().child("Schematic");
    auto pages = drawing.child("Pages");
    const auto main = pages.child("Page");
    const auto detail_page = pages.add("Page", schematic::new_page(u"Detail"));
    drawing.set("ActivePage", detail_page);
    auto components = drawing.child("Components");
    auto block = components.add("Part", schematic::new_part(main, u"Block", u"H1"));
    auto port = components.add("Part", schematic::new_part(detail_page, u"Port", u"J1"));
    port.set("PartType", std::int64_t{3});
    block.update({{"PartType", std::int64_t{4}}, {"HierarchyPage", detail_page}, {"Angle", -450.}});
    auto pin = block.child("Pins").add("Pin", schematic::new_pin());
    pin.update({{"Number", std::int64_t{-1}}, {"Connector", port}, {"NameFontSize", 7.5}});
    port.set("RefDes", u"J5");
    ConversionReport report;
    const auto header = detail::write_dch_prefix(document, DchOutputExtent::header);
    wire::Reader encoded_count(std::span<const std::uint8_t>{header}.last(3));
    require(detail::require_binary_header(header, Format::dch).version == 46 && encoded_count.integer() == 2,
        "default output revision and component count come from the current schematic");
    const auto bytes = detail::write_dch_prefix(document, DchOutputExtent::placed_components, 52, {&report});
    detail::DchInput reopened(bytes);
    const auto head = reopened.preamble();
    const auto first = reopened.placed_symbol(head);
    (void)reopened.placed_footprint(first.part);
    const auto second = reopened.placed_symbol(head);
    (void)reopened.placed_footprint(second.part);
    require(reopened.version() == 52 && first.component_key == 0 && second.component_key == 1 && !reopened.cursor().remaining(),
        "native output writes complete placed records with current sequential keys");
    const auto result = reopened.rows().finish().root().child("Schematic");
    const auto restored = result.child("Components").child("Part");
    const auto restored_pin = restored.child("Pins").child("Pin");
    require(result.target("ActivePage") == result.child("Pages").child("Page", 1)
        && restored.integer("Number1") == 1 && restored_pin.integer("Number") == 1 && restored_pin.text("StringNumber") == u"J5",
        "saved values use the current page, hierarchy connector and RefDes");
    require(std::abs(restored.number("Angle") - 270.) < .004 && restored_pin.number("NameFontSize") == 8.
        && block.number("Angle") == -450. && pin.number("NameFontSize") == 7.5
        && report.notices.size() == 1 && report.notices[0].rule == "schematic-angle-normalization",
        "binary compatibility fields project angles and font sizes without altering the current model");
    rejects<UnsupportedFileError>([&] { (void)detail::write_dch_prefix(document, DchOutputExtent::header, 45); });

    auto net = drawing.child("Nets").add("Net", schematic::new_net(u"Signal"));
    schematic::assign_net(pin, net);
    (void)net.child("Parts").add("pt", {"NetMember", {{"Pin", UnresolvedReference{{
        {"PartIndex", std::int64_t{0}}, {"PinIndex", std::int64_t{0}}}}}}, {}});
    auto missing_port = block.child("Pins").add("Pin", schematic::new_pin());
    missing_port.update({{"Number", std::int64_t{-1}}, {"Connector", UnresolvedReference{{
        {"Index", std::int64_t{2}}, {"RefDes", u"Unavailable"}}}}});
    auto withheld_net = port.child("Pins").add("Pin", schematic::new_pin());
    withheld_net.set("UnconfirmedNet", UnresolvedReference{{{"Index", std::int64_t{0}}}});
    (void)drawing.child("DifferentialPairs").add("DifferentialPair",
        {"DifferentialPair", {{"Name", u"Test pair"}, {"Enabled", true}, {"CustomColor", false},
            {"WireColor", std::int64_t{0}}, {"PositiveNet", net}}, {}});
    drawing.child("Settings").set("GridSize", .00125);
    pin.update({{"SignalDelay", 2.125}, {"NetName", u"Authored label"}});
    const auto common = detail::write_dch_prefix(document, DchOutputExtent::common);
    detail::DchInput complete(common);
    const auto base_head = complete.preamble();
    std::vector<detail::DchPlacedSymbol> symbols;
    for (std::uint32_t i = 0; i != base_head.component_count; ++i) {
        symbols.push_back(complete.placed_symbol(base_head));
        (void)complete.placed_footprint(symbols.back().part);
    }
    require(symbols[0].component_key == 1 && symbols[1].component_key == 2,
        "a saved key can be reused when its designation differs from the unavailable connector");
    const auto connectors = complete.page_connectors(base_head);
    const auto shapes = complete.sheet_drawings(base_head);
    const auto topology = complete.topology(base_head, symbols, connectors, shapes);
    complete.page_layouts(base_head);
    complete.tables(base_head, topology);
    const auto settings = complete.settings(base_head);
    complete.early_extensions(base_head, symbols);
    const auto cache = complete.library_cache(base_head);
    complete.common_extensions(base_head, settings, topology, symbols, cache);
    require(!complete.cursor().remaining(), "native DCH prefix ends at the common extension block");
    const auto reopened_drawing = complete.finish_design(base_head, symbols).root().child("Schematic");
    const auto reopened_net = reopened_drawing.child("Nets").child("Net");
    const auto reopened_parts = reopened_drawing.child("Components");
    const auto reopened_pins = reopened_parts.child("Part").child("Pins");
    const auto reopened_pin = reopened_pins.child("Pin");
    const auto saved_members = reopened_net.child("Parts");
    require(saved_members.child("pt").target("Pin") == reopened_pin
        && std::holds_alternative<UnresolvedReference>(saved_members.child("pt", 1).get("Pin"))
        && saved_members.child("pt", 1).integer("PartIndex") == 0 && reopened_pin.target("Net") == reopened_net
        && reopened_pin.target("Connector") == reopened_parts.child("Part", 1)
        && std::holds_alternative<UnresolvedReference>(reopened_pins.child("Pin", 1).get("Connector"))
        && reopened_pins.child("Pin", 1).integer("Number") == 2,
        "base export keeps the unresolved selector unavailable and remaps live connector and net links");
    const auto reopened_pair = reopened_drawing.child("DifferentialPairs").child("DifferentialPair");
    const auto reopened_withheld_pin = reopened_parts.child("Part", 1).child("Pins").child("Pin");
    require(reopened_pair.target("PositiveNet") == reopened_net
        && std::holds_alternative<UnresolvedReference>(reopened_withheld_pin.get("UnconfirmedNet"))
        && reopened_withheld_pin.integer("NetNumber") == 0
        && reopened_pin.text("NetName") == u"Authored label" && reopened_pin.number("SignalDelay") == 2.125
        && reopened_drawing.child("Settings").number("GridSize") == .00125,
        "early and common extensions preserve authored settings and reuse the same net keys");

    const auto asc = schematic::write_asc(document);
    const auto block_start = asc.find(u"(Part \"Block\" \"H1\"");
    const auto port_start = asc.find(u"(Part \"Port\" \"J5\"");
    require(block_start < port_start && port_start != std::u16string::npos, "ASC emits the current ordered placements");
    const auto block_fields = std::u16string_view(asc).substr(block_start, port_start - block_start);
    require(block_fields.find(u"(Orientation 3)") != std::u16string::npos
        && block_fields.find(u"(Angle 270)") != std::u16string::npos
        && block_fields.find(u"(Number 2)") != std::u16string::npos
        && block_fields.find(u"(NetNumber 1)") != std::u16string::npos
        && block_fields.find(u"(StringNumber \"J5\")") != std::u16string::npos
        && block_fields.find(u"(NameFontSize 7.5)") != std::u16string::npos,
        "ASC projects the live hierarchy and net keys, connector name and fractional pin size");

    auto sim = drawing.child("ssimulator");
    sim.update({{"GroundNet", net}, {"tp", std::int64_t{10}}});
    sim.child("sim_digital").set("StartTime", u"2ns");
    net.set("HiddenId", std::int64_t{50});
    pin.set("NameFontMono", true);
    auto pattern = block.child("Pattern");
    pattern.update({{"Width", 3.}, {"Height", 3.}});
    auto boundary_pads = pattern.child("Pads");
    (void)boundary_pads.add("Pad", detail::default_schematic_pad());
    (void)boundary_pads.add("Pad", detail::default_schematic_pad());
    auto footprint_drawing = pattern.child("Shapes").add("Shape", detail::default_schematic_footprint_drawing());
    footprint_drawing.set("Type", std::int64_t{1});
    auto footprint_points = footprint_drawing.child("Points_New");
    (void)footprint_points.add("pt", {"Point", {{"X", 1.00005}, {"Y", 0.}}, {}});
    (void)footprint_points.add("pt", {"Point", {{"X", 2.}, {"Y", 0.}}, {}});
    (void)footprint_drawing.child("TextLine").add("pt", {"TextLine", {{"Text", u""}}, {}});
    auto text_drawing = pattern.child("Shapes").add("Shape", detail::default_schematic_footprint_drawing());
    text_drawing.set("Type", std::int64_t{7});
    (void)text_drawing.child("Points_New").add("pt", {"Point", {{"X", 1.}, {"Y", 0.}}, {}});
    auto text_lines = text_drawing.child("TextLine");
    (void)text_lines.add("pt", {"TextLine", {{"Text", u""}}, {}});
    (void)text_lines.add("pt", {"TextLine", {{"Text", u"Marking"}}, {}});
    require(schematic::dch_read_versions().front() == 29 && schematic::dch_read_versions().back() == 52
        && schematic::dch_default_write_version() == 46 && schematic::dch_write_versions().size() == 7,
        "DCH capability queries describe the revisions used by native input and output");
    for (const auto revision : schematic::dch_write_versions()) {
        ConversionReport conversion;
        const auto saved = schematic::write_dch(document, {revision, {&conversion}});
        const auto restored_document = schematic::read_dch(saved);
        restored_document.validate();
        const auto restored_schematic = restored_document.root().child("Schematic");
        const auto stored_net = restored_schematic.child("Nets").child("Net");
        const auto stored_sim = restored_schematic.child("ssimulator");
        const auto stored_pin = restored_schematic.child("Components").child("Part").child("Pins").child("Pin");
        const auto drawings = restored_schematic.child("Components").child("Part").child("Pattern").child("Shapes");
        const auto restored_lines = drawings.child("Shape", text_drawing.ordinal()).child("TextLine");
        require(drawings.child("Shape", footprint_drawing.ordinal()).child("TextLine").child_count("pt") == 0
            && restored_lines.child_count("pt") == 2 && restored_lines.child("pt").text("Text").empty()
            && restored_lines.child("pt", 1).text("Text") == u"Marking",
            "DCH omits the geometric placeholder while retaining text drawing lines");
        require(stored_sim.target("GroundNet") == stored_net
            && stored_net.integer("HiddenId") == (revision >= 47 ? 50 : 0)
            && stored_pin.number("NameFontSize") == (revision == 52 ? 7.5 : 8.)
            && stored_pin.boolean("NameFontMono") == (revision == 52)
            && stored_sim.integer("tp") == (revision >= 50 ? 10 : 0)
            && stored_sim.child("sim_digital").text("StartTime") == (revision >= 50 ? u"2ns" : u"#"),
            "complete output applies revision gates while preserving current reference targets");
        const auto wrote_notice = [&](std::string_view rule) {
            return std::ranges::any_of(conversion.notices, [&](const auto& notice) { return notice.rule == rule; });
        };
        require(wrote_notice("net-hidden-id") == (revision == 46)
            && wrote_notice("digital-simulation") == (revision < 50)
            && wrote_notice("simulator-options") == (revision < 50)
            && wrote_notice("fractional-font-size") == (revision < 52)
            && wrote_notice("monospaced-font") == (revision < 52),
            "known revision projections report information without rewriting the current model");
        require(saved == schematic::write_dch(restored_document, {revision, {}}),
            "native DCH output stabilizes across a complete reopen");
        if (revision == 46) {
            using Field = detail::DchCompatibilityField;
            const auto spans = detail::dch_compatibility_spans(saved);
            auto variant = saved;
            std::set<Field> changed;
            for (auto span = spans.rbegin(); span != spans.rend(); ++span) {
                if (!changed.insert(span->field).second) continue;
                const auto original = std::span(saved).subspan(span->begin, span->end - span->begin);
                wire::Reader cursor(original);
                wire::Writer replacement;
                switch (span->field) {
                    case Field::footprint_corners:
                        replacement.number(cursor.number() == .75 ? .6 : .75);
                        replacement.bytes(original.subspan(cursor.position()));
                        break;
                    case Field::geometric_empty_line:
                        require(cursor.count("drawing lines") == 0, "geometric compatibility span marks the line count");
                        replacement.integer(1);
                        replacement.text(u"");
                        break;
                    case Field::boundary_pad_group:
                    case Field::boundary_drawing_kind:
                    case Field::drawing_boundary_pad:
                        replacement.integer(cursor.integer() == 0 ? -1 : 0);
                        break;
                }
                const auto data = std::move(replacement).finish();
                variant.erase(variant.begin() + span->begin, variant.begin() + span->end);
                variant.insert(variant.begin() + span->begin, data.begin(), data.end());
            }
            require(changed.size() == 3 && variant != saved, "fixture varies all three typed DCH compatibility ranges");
            require(schematic::write_dch(schematic::read_dch(variant), {revision, {}}) == saved,
                "changes to compatibility spans leave the authoritative DCH data intact");
        }
    }
    require(net.integer("HiddenId") == 50 && pin.boolean("NameFontMono") && sim.integer("tp") == 10
        && footprint_points.child("pt").number("X") == 1.00005,
        "writing current and earlier revisions preserves full precision and current model facts");
}

void stable_binary_caption_geometry() {
    auto source = schematic::new_schematic();
    auto design = source.root().child("Schematic");
    auto parts = design.child("Components");
    auto part = parts.add("Part", schematic::new_part(design.child("Pages").child("Page"), u"Part", u"U1"));
    part.update({{"Width", 1.}, {"Height", .400125}});
    design.set_member("ShowRefDes_Global", "Align", std::int64_t{2});
    design.set_member("ShowValue_Global", "Show", std::int64_t{2});
    const auto encoded = schematic::write_dch(source);
    const auto reopened = schematic::read_dch(encoded);
    const auto saved = reopened.root().child("Schematic").child("Components").child("Part");
    const auto anchor = saved.child("Shapes").child("Shape").child("Points_New").child("pt");
    require(saved.number("Height") == .4001 && std::abs(anchor.number("Y") + .2001) <= .0001000001
        && part.number("Height") == .400125 && schematic::write_dch(reopened) == encoded,
        "DCH derives caption anchors from the same geometry that the editor will reopen");
}

void net_members() {
    auto document = schematic::new_schematic();
    auto drawing = document.root().child("Schematic");
    const auto sheet = drawing.child("Pages").child("Page");
    auto components = drawing.child("Components");
    auto part = components.add("Part", schematic::new_part(sheet, u"Example", u"U1"));
    auto other = components.add("Part", schematic::new_part(sheet, u"Another", u"U2"));
    auto pins = part.child("Pins");
    auto first = pins.add("Pin", schematic::new_pin());
    auto second = pins.add("Pin", schematic::new_pin());
    auto nets = drawing.child("Nets");
    auto signal = nets.add("Net", schematic::new_net(u"Signal"));
    auto power = nets.add("Net", schematic::new_net(u"Power"));
    auto signal_members = signal.child("Parts");
    auto power_members = power.child("Parts");
    schematic::assign_net(second, signal);
    auto member = signal_members.child("pt");
    require(member.target("Pin") == second && second.target("Net") == signal && second.integer("NetNumber") == 0,
        "one identity link supplies pin visibility and both net adapters' indices");
    require(member.integer("PartIndex") == 0 && member.integer("PinIndex") == 1, "member projects part and pin positions");
    second.move_to(pins, "Pin", 0);
    other.move_to(components, "Part", 0);
    signal.move_to(nets, "Net", 1);
    require(member.integer("PartIndex") == 1 && member.integer("PinIndex") == 0 && second.integer("NetNumber") == 1,
        "component, pin and net reorder updates all ordinal views");
    const auto before = document.memory().records;
    rejects([&] { (void)power_members.add("pt", {"NetMember", {{"Pin", second}}, {}}); });
    require(document.memory().records == before && second.incoming().size() == 1 && !power_members.child_count("pt"),
        "duplicate membership rolls back the new rows and incoming indexes");
    schematic::assign_net(first, power);
    schematic::assign_net(second, power);
    require(!signal_members.child_count("pt") && power_members.child("pt", 1) == member && second.target("Net") == power,
        "reassignment moves the existing member after the current rows");
    require(!signal.target("Class") && power.integer("NetClass") == -1, "an unassigned net has no class selector");
    auto classes = drawing.child("NetClasses");
    auto selected_class = classes.child("NetClass");
    power.set("Class", selected_class);
    require(power.target("Class") == selected_class, "net class assignment preserves selected identity");
    const auto cloned = document.clone();
    auto cloned_drawing = cloned.root().child("Schematic");
    auto cloned_pin = cloned_drawing.child("Components").child("Part", 1).child("Pins").child("Pin");
    require(cloned_pin.target("Net") == cloned_drawing.child("Nets").child("Net"), "clone remaps membership to cloned records");

    schematic::assign_net(second, std::nullopt);
    require(!member.valid() && !second.target("Net") && second.integer("NetNumber") == -1, "disconnect removes only its membership");
    second.set("UnconfirmedNet", UnresolvedReference{{{"Index", std::int64_t{60}}}});
    require(second.integer("NetNumber") == 60, "a missing imported net selection retains its declared key");
    rejects([&] { schematic::assign_net(second, power); });
    require(second.integer("NetNumber") == 60 && power_members.child_count("pt") == 1,
        "assigning a pin with an unresolved claim is atomic");
    rejects([&] { (void)nets.add("Net", schematic::new_net(u"Another net")); });
    require(nets.child_count("Net") == 2, "unavailable net selection guards changes to the net candidate set");
    const auto unresolved = power_members.add("pt", {"NetMember", {{"Pin", UnresolvedReference{{
        {"PartIndex", std::int64_t{47}}, {"PinIndex", std::int64_t{6}}}}}}, {}});
    require(unresolved.integer("PartIndex") == 47 && unresolved.integer("PinIndex") == 6,
        "both selectors of an unavailable pin survive in one reference");
    document.validate();
}

void bound_symbol_text_edits() {
    auto document = schematic::new_schematic();
    auto drawing = document.root().child("Schematic");
    auto part = drawing.child("Components").add("Part", schematic::new_part(drawing.child("Pages").child("Page"), u"Relay", u"K1"));
    auto shape = part.child("Shapes").add("Shape", detail::default_schematic_drawing());
    shape.set("Type", std::int64_t{10});
    (void)shape.child("Points_New").add("pt", {"Point", {{"X", 2.5}, {"Y", -.5}}, {}});
    part.set("PartDescriptor", u"B");
    part.set_member("ShowRefDes", 1, std::int64_t{1});
    auto lines = shape.child("TextLine");
    auto line = lines.add("pt", {"TextLine", {{"Text", u"Literal"}}, {}});
    shape.set("FontType", std::int64_t{2});
    require(line.text("Text") == u"K1.B" && shape.boolean("ShowPart"), "reference caption projects the current part suffix");
    rejects([&] { line.set("Text", u"Conflicting caption"); });
    rejects([&] { shape.set("ShowPart", false); });
    part.set("RefDes", u"K12");
    require(line.text("Text") == u"K12.B" && line == lines.child("pt"), "edits follow binding and keep the line identity");
    shape.set("FontType", std::int64_t{0});
    part.set("RefDes", u"K17");
    require(line.text("Text") == u"K12.B", "releasing a caption keeps its last displayed text as literal");
    auto extra = lines.add("pt", {"TextLine", {{"Text", u"Second line"}}, {}});
    rejects<ReferenceError>([&] { shape.set("FontType", std::int64_t{2}); });
    require(shape.integer("FontType") == 0 && line.text("Text") == u"K12.B" && extra.text("Text") == u"Second line",
        "binding cannot silently discard authored lines");
    extra.erase();
    auto users = part.child("UserFields");
    auto first = users.add("UserField", detail::default_schematic_user_field());
    auto second = users.add("UserField", detail::default_schematic_user_field());
    second.set("Value", u"Measured");
    shape.set("FontType", std::int64_t{21});
    second.move_to(users, "UserField", 0);
    require(shape.target("UserField") == second && shape.integer("FontType") == 20
        && line.text("Text") == u"Measured", "user caption keeps the selected field through reorder");
    rejects<ReferenceError>([&] { second.erase(); });
    part.set("Enabled", false);
    second.set("Value", u"New measurement");
    require(line.text("Text") == u"Measured", "inactive captions keep their current text");
    part.set("Enabled", true);
    require(line.text("Text") == u"New measurement", "reactivation projects the current field");
    const auto asc = schematic::write_asc(document);
    require(asc.find(u"(FontType 20)") != std::u16string::npos
        && asc.find(u"(Name \"New measurement\")") != std::u16string::npos
        && asc.find(u"(pt \"New measurement\")") != std::u16string::npos,
        "ASC draws a bound caption from the updated field and its current ordinal");
    auto clone = document.clone();
    auto clone_part = clone.root().child("Schematic").child("Components").child("Part");
    auto clone_shape = clone_part.child("Shapes").child("Shape");
    clone_part.child("UserFields").child("UserField").set("Value", u"Clone");
    require(clone_shape.child("TextLine").child("pt").text("Text") == u"Clone"
        && line.text("Text") == u"New measurement", "cloned captions follow independently owned user fields");
    shape.set("FontType", std::int64_t{99});
    require(std::holds_alternative<UnresolvedReference>(shape.get("UserField"))
        && line.text("Text") == u"New measurement", "unavailable captions keep the editable text");
    line.set("Text", u"Unavailable field");
    require(line.text("Text") == u"Unavailable field", "unavailable caption content is literal");
    document.validate();
    clone.validate();
}

void projected_symbol_markings() {
    auto document = schematic::new_schematic();
    auto design = document.root().child("Schematic");
    auto part = design.child("Components").add("Part", schematic::new_part(design.child("Pages").child("Page"), u"Sensor", u"U12"));
    part.update({{"Width", 8.}, {"Height", 4.}, {"Value", u"Probe"}, {"PartDescriptor", u"B"}});
    auto pin = part.child("Pins").add("Pin", schematic::new_pin());
    pin.set("Orientation", std::int64_t{1});
    auto drawings = part.child("Shapes");
    auto retained = drawings.add("Shape", detail::default_schematic_drawing());
    retained.update({{"Enabled", false}, {"Type", std::int64_t{0}}});
    (void)retained.child("Points_New").add("pt", {"Point", {{"X", 1.}, {"Y", 0.}}, {}});
    auto vacancy = drawings.add("Shape", detail::default_schematic_drawing());
    vacancy.update({{"Enabled", false}, {"Type", std::int64_t{0}}});
    auto user = part.child("UserFields").add("UserField", detail::default_schematic_user_field());
    user.update({{"Name", u"Test ID"}, {"Value", u"P42"}});
    (void)design.child("ShowUserfield_Global").add("pt", {"GlobalUserField",
        {{"Name", u"Test ID"}, {"Value", u"testid"}, {"Show", std::int64_t{1}}, {"Align", std::int64_t{7}}}, {}});
    const text::Layout text_layout;
    const auto user_fields = detail::project_user_field_choices(design);
    const detail::SchematicMarkingLayout layout(design, {}, false, text_layout, user_fields);
    const auto plan = layout.project(part, drawings.children("Shape"));
    require(plan.captions.size() == 3 && plan.captions[0].slot == 1 && plan.captions[0].text == u"U12.B"
        && plan.captions[0].anchor == geometry::Point{-4, 0} && plan.captions[0].show_part
        && plan.captions[1].anchor == geometry::Point{4, 0} && plan.captions[1].text == u"Probe"
        && plan.captions[2].anchor.x > 4 && plan.captions[2].text == u"P42",
        "automatic captions reuse empty slots and lay out the free edge, opposite edge and additional rows");
    const auto asc = schematic::write_asc(document);
    require(asc.find(u"(pt \"U12.B\")") != std::u16string::npos && asc.find(u"(pt \"P42\")") != std::u16string::npos
        && drawings.child_count("Shape") == 2 && !vacancy.boolean("Enabled")
        && retained.child("Points_New").child("pt").number("X") == 1.,
        "generated captions are a save-time projection over the unchanged editable model");
    vacancy.update({{"MarkingGenerated", true}, {"FontType", std::int64_t{2}}});
    (void)vacancy.child("Points_New").add("pt", {"Point", {{"X", 9.}, {"Y", 0.}}, {}});
    part.set_member("ShowRefDes", 0, std::int64_t{2});
    const auto hidden = layout.project(part, drawings.children("Shape"));
    require(hidden.hidden == std::vector<std::size_t>{1} && hidden.captions.size() == 2
        && vacancy.child("Points_New").child("pt").number("X") == 9.,
        "an explicitly hidden generated caption keeps its source decoration and does not become a vacancy");
}

void stable_asc_generated_caption() {
    auto document = schematic::new_schematic();
    auto design = document.root().child("Schematic");
    auto part = design.child("Components").add("Part",
        schematic::new_part(design.child("Pages").child("Page"), u"Connector", u"J1"));
    part.set("Height", 15.478125);
    for (const auto name : {"ShowName", "ShowValue", "ShowManufacturer", "ShowDatasheet"})
        part.set_member(name, 0, std::int64_t{2});
    part.set_member("ShowRefDes", 0, std::int64_t{1});
    part.set_member("ShowRefDes", 2, std::int64_t{2});

    const auto asc = schematic::write_asc(document);
    auto restored = schematic::read_asc(asc);
    auto saved_part = restored.root().child("Schematic").child("Components").child("Part");
    const auto caption = saved_part.child("Shapes").child("Shape");
    require(caption.boolean("MarkingGenerated") && caption.child("Points_New").child("pt").number("Y") == -7.739,
        "the automatic caption uses the ASC height on the first save");
    require(schematic::write_asc(restored) == asc, "caption and bounds repeat exactly after opening ASC");
    require(part.number("Height") == 15.478125 && part.child("Shapes").child_count("Shape") == 0,
        "caption projection leaves the editable design unchanged");

    saved_part.set("Height", 20.);
    const auto edited = schematic::read_asc(schematic::write_asc(restored));
    const auto edited_caption = edited.root().child("Schematic").child("Components").child("Part")
        .child("Shapes").child("Shape");
    require(edited_caption.child("Points_New").child("pt").number("Y") == -10.,
        "a dimension edit recalculates the saved caption position");
}

void stable_asc_marking_angles() {
    auto document = schematic::new_schematic();
    auto design = document.root().child("Schematic");
    auto part = design.child("Components").add("Part",
        schematic::new_part(design.child("Pages").child("Page"), u"Connector", u"J1"));
    constexpr auto quarter = std::numbers::pi / 2.;
    const std::pair<std::string_view, double> markings[]{
        {"ShowRefDes", quarter}, {"ShowName", 2. * quarter}, {"ShowValue", 3. * quarter},
        {"ShowManufacturer", 2. * quarter}, {"ShowDatasheet", 3. * quarter},
    };
    const auto angle = [](const Record& owner, std::string_view field) {
        return std::get<double>(std::get<Tuple>(owner.get(field)).back());
    };
    for (const auto& [field, exact] : markings) {
        auto value = std::get<Tuple>(part.get(field));
        value.back() = exact;
        part.set(field, std::move(value));
    }
    const auto asc = schematic::write_asc(document);
    const auto restored = schematic::read_asc(asc);
    const auto saved = restored.root().child("Schematic").child("Components").child("Part");
    const auto binary = schematic::read_dch(schematic::write_dch(restored));
    const auto binary_part = binary.root().child("Schematic").child("Components").child("Part");
    for (const auto& [field, exact] : markings) {
        require(angle(saved, field) == exact && angle(binary_part, field) == exact,
            "ASC marking angles restore the same exact quarter turns as DCH");
    }
    require(schematic::write_asc(restored) == asc, "restoring marking angles keeps ASC output stable");

    auto changed = asc;
    const auto start = changed.find(u"(ShowRefDes ");
    const auto end = changed.find(u')', start);
    const auto number = changed.find(u"1.5708", start);
    require(number < end, "ASC includes the canonical quarter-turn print on the reference marking");
    changed.replace(number, 6, u"1.5709");
    const auto off_grid = schematic::read_asc(changed);
    require(angle(off_grid.root().child("Schematic").child("Components").child("Part"), "ShowRefDes") == 1.5709,
        "an explicit angle outside the canonical spelling remains available for editing");
}

void asc_export_options() {
    PathVariables paths;
    paths.main_dir = u"X:/Editor";
    paths.custom = {{u"parts", u"%maindir%/Parts", true}, {u"saved", u"X:/Other", false}};
    require(paths.select(u"", u"x:/editor/Parts/Library.eli") == u"%parts%/Library.eli"
        && paths.select(u"%saved%/Legacy.eli", u"X:/Other/Legacy.eli") == u"%saved%/Legacy.eli"
        && paths.select(u"%unknown%/Legacy.eli", u"") == u"%unknown%/Legacy.eli"
        && paths.select(u"", u"X:/Editor-extra/Library.eli") == u"X:/Editor-extra/Library.eli"
        && paths.select(u"", u"X:/Design/Model.step", u"X:/Design", false) == u"X:/Design/Model.step"
        && paths.select(u"", u"X:/\u03a9/folder/Model.step", u"x:/\u03c9/FOLDER") == u"%projectdir%/Model.step",
        "path aliases are textual, case-compatible and configurable");
    PathVariables cyclic;
    cyclic.custom = {{u"one", u"%two%"}, {u"two", u"%one%"}};
    rejects([&] { (void)cyclic.select(u"%one%/a", u"Unchanged"); });
    cyclic.custom[1].directory = u"%one%%one%";
    rejects([&] { (void)cyclic.select(u"%one%/a", u"Unchanged"); });

    auto document = schematic::new_schematic();
    auto design = document.root().child("Schematic");
    const auto sheet = design.child("Pages").child("Page");
    auto parts = design.child("Components");
    auto part = parts.add("Part", schematic::new_part(sheet, u"Device", u"U1"));
    part.set("LibPath", u"X:/Editor/Parts/Library.eli");
    auto model = part.child("Pattern").child("Model3D");
    model.set("Model3DFile", u"X:/Design/Model.step");
    auto supplier = part.child("Suppliers");
    if (supplier.has("MainSupplier")) supplier.remove("MainSupplier");
    auto spare = parts.add("Part", schematic::new_part(sheet, u"Spare", u"U2"));
    spare.update({{"Enabled", false}, {"LibPath", u"X:/Editor/Parts/Spare.eli"}, {"LibPath_Variable", u"Previous.eli"}});
    spare.child("Suppliers").set("MainSupplier", false);
    design.set("ProjectLibs_Type", std::int64_t{2});
    auto libraries = design.child("ProjectLibs_Libs");
    auto library = libraries.add("Lib", {"LibraryPath", {{"Path", u"X:/Editor/Parts/Library.eli"}}, {}});
    for (const auto name : {"ShowRefDes_Global", "ShowName_Global", "ShowValue_Global", "ShowManufacturer_Global", "ShowDatasheet_Global"})
        design.set_member(name, 0, std::int64_t{2});
    auto user = part.child("UserFields").add("UserField", detail::default_schematic_user_field());
    user.update({{"Name", u"Test Label"}, {"Value", u"Current"}});
    auto choices = design.child("ShowUserfield_Global");
    const auto add_choice = [&](std::u16string name, std::u16string key, std::int64_t show) {
        (void)choices.add("pt", {"GlobalUserField", {{"Name", std::move(name)}, {"Value", std::move(key)},
            {"Show", show}, {"Align", std::int64_t{7}}}, {}});
    };
    add_choice(u"Unused", u"unused", 1);
    add_choice(u"Old Label", u"testlabel", 1);
    auto picture = design.child("Shapes").add("Shape", detail::default_schematic_sheet_drawing());
    picture.update({{"Sheet", sheet}, {"Type", std::int64_t{11}}, {"BitmapIndex", std::int64_t{1}}});

    schematic::AscOutputContext context;
    context.project_dir = u"X:/Design";
    context.compact_inactive = false;
    context.path_variables = paths;
    context.refresh_user_fields = true;
    context.additional_user_fields = {{u"Duplicate", u"testlabel", 2, 7}, {u"Future Label", u"futurelabel", 2, 7}};
    context.default_main_supplier = true;
    ConversionReport report;
    context.diagnostics.report = &report;
    const auto before = schematic::write_dch(document);
    const auto bytes = schematic::write_asc(document, context);
    const auto projected = schematic::read_asc(bytes).root().child("Schematic");
    const auto saved_parts = projected.child("Components");
    const auto saved = saved_parts.child("Part");
    require(saved.text("LibPath") == u"X:/Editor/Parts/Library.eli" && saved.text("LibPath_Variable") == u"%parts%/Library.eli"
        && saved.child("Pattern").child("Model3D").text("Model3DFile_Variable") == u"%projectdir%/Model.step"
        && saved_parts.child("Part", 1).text("LibPath_Variable") == u"Previous.eli"
        && projected.child("ProjectLibs_Libs").child("Lib").text("VariablePath") == u"%parts%/Library.eli"
        && std::get<std::u16string>(library.get("VariablePath", u"")).empty(), "ASC applies path aliases to eligible saved fields");
    const auto saved_choices = projected.child("ShowUserfield_Global");
    require(saved_choices.child_count("pt") == 2 && saved_choices.child("pt").text("Name") == u"Test Label"
        && saved_choices.child("pt").integer("Show") == 1 && saved_choices.child("pt", 1).text("Value") == u"futurelabel"
        && bytes.find(u"(FieldName1 \"Test Label\")") != bytes.npos
        && saved.child("Shapes").child("Shape").child("TextLine").child("pt").text("Text") == u"Current",
        "the refreshed registry drives current, generated and compatibility marking output");
    require(saved.child("Suppliers").boolean("MainSupplier") && !saved_parts.child("Part", 1).child("Suppliers").boolean("MainSupplier")
        && std::ranges::count_if(report.notices, [](const auto& n) { return n.rule == "supplier-preference-default"; }) == 1
        && std::ranges::any_of(report.notices, [](const auto& n) { return n.rule == "global-user-field-choices"; })
        && schematic::write_dch(document) == before && !supplier.has("MainSupplier"),
        "export defaults and choice refresh report without changing authored values");

    schematic::DchOutputContext binary_context;
    binary_context.version = 52;
    binary_context.project_dir = context.project_dir;
    binary_context.units = LengthUnit::mil;
    binary_context.path_variables = paths;
    binary_context.refresh_user_fields = true;
    binary_context.additional_user_fields = context.additional_user_fields;
    binary_context.default_main_supplier = true;
    binary_context.use_part_font_color = true;
    binary_context.legacy_picture_files = {u"", u"X:/Design/Images/Fixture.png"};
    binary_context.marking_style = schematic::MarkingStyle{.font_size = 3.25, .font_width = .4, .font_scale = 1.25,
        .vector = false, .font_color = 0x336699, .font_name = u"Fixture Font", .monospaced = true};
    report.clear();
    binary_context.diagnostics.report = &report;
    const auto binary = schematic::read_dch(schematic::write_dch(document, binary_context)).root().child("Schematic");
    const auto binary_settings = binary.child("Settings");
    const auto binary_parts = binary.child("Components");
    const auto binary_part = binary_parts.child("Part");
    const auto generated = binary_part.child("Shapes").child("Shape");
    const auto saved_picture = binary.child("Shapes").child("Shape");
    require(!binary.boolean("PartFontVector") && binary.number("PartFontWidth") == .4 && binary_settings.boolean("UnitsMIL")
        && binary_settings.number("PartFontSize") == 3.25 && binary_settings.boolean("PartFontMono")
        && binary_settings.boolean("UsePartFontColor") && binary_settings.integer("PartFontColor") == 0x336699,
        "DCH persists marking settings and display choices from the export context");
    require(generated.boolean("MarkingGenerated") && generated.text("FontName") == u"Fixture Font"
        && generated.number("FontSize") == 3.25 && generated.boolean("FontMono")
        && generated.child("TextLine").child("pt").text("Text") == u"Current"
        && part.child("Shapes").child_count("Shape") == 0,
        "DCH materializes current label content and font settings in the output view");
    require(saved_picture.integer("BitmapIndex") == -1 && saved_picture.text("Picture_File") == u"X:/Design/Images/Fixture.png"
        && saved_picture.text("Picture_File_Variable") == u"%projectdir%/Images/Fixture.png"
        && picture.integer("BitmapIndex") == 1 && picture.text("Picture_File").empty(),
        "DCH resolves legacy pictures from supplied filenames without changing the source");
    require(binary.text("ProjectDir") == u"X:/Design" && binary_part.text("LibPath_Variable") == u"%parts%/Library.eli"
        && binary_part.child("Pattern").child("Model3D").text("Model3DFile_Variable") == u"%projectdir%/Model.step"
        && binary_parts.child("Part", 1).text("LibPath_Variable") == u"Previous.eli"
        && binary.child("ProjectLibs_Libs").child("Lib").text("VariablePath") == u"%parts%/Library.eli",
        "DCH saves custom paths while retaining the disabled placement's expression");
    require(binary_part.child("Suppliers").boolean("MainSupplier") && !binary_parts.child("Part", 1).child("Suppliers").boolean("MainSupplier")
        && binary.child("ShowUserfield_Global").child("pt").text("Name") == u"Test Label"
        && binary.child("ShowUserfield_Global").child("pt", 1).text("Value") == u"futurelabel"
        && schematic::write_dch(document) == before && !supplier.has("MainSupplier"),
        "DCH saves user-field and supplier defaults without changing source data");
}

void cache_prefix_edits() {
    auto document = schematic::new_schematic();
    auto owner = document.root().child("Schematic");
    auto slots = owner.child("CacheLib").child("Slots");
    auto links = owner.child("DesignCache_Links");
    auto first = slots.add("Slot", {"LibrarySlot", {{"LibPath", u"First"}}, {}});
    auto second = slots.add("Slot", {"LibrarySlot", {{"LibPath", u"Second"}}, {}});
    auto add_link = [&](std::int64_t index) { return links.add("Link", {"DesignCacheLink", {{"SlotIndex", index}}, {}}); };
    auto a = add_link(0), b = add_link(1), unavailable = add_link(-7);
    require(!a.target("Slot") && a.integer("SlotIndex") == 0, "entries outside an empty prefix are literal");
    owner.set("DesignCache_Count", 0);
    require(a.target("Slot") == first && !b.target("Slot"), "expansion binds only the active links");
    rejects<ReferenceError>([&] { b.move_to(links, "Link", 0); });
    require(links.child("Link") == a && a.target("Slot") == first && !b.target("Slot"),
        "reordering cannot push a live link out of the prefix");
    second.move_to(slots, "Slot", 0);
    require(a.integer("SlotIndex") == 1 && b.integer("SlotIndex") == 1,
        "active link follows its target while an inactive code keeps its number");
    b.set("SlotIndex", 0);
    owner.set("DesignCache_Count", 2);
    require(a.target("Slot") == first && b.target("Slot") == second
        && unavailable.integer("SlotIndex") == -7 && std::holds_alternative<UnresolvedReference>(unavailable.get("Slot")),
        "expansion resolves current ordinals and keeps even negative unavailable selectors");
    rejects<ReferenceError>([&] { owner.update({{"DesignCache_Count", 1}, {"ProjectLibs_Name", u"Changed"}}); });
    require(owner.integer("DesignCache_Count") == 2 && owner.text("ProjectLibs_Name") != u"Changed",
        "an unavailable link guards the prefix and the mixed edit is atomic");
    unavailable.set("Slot", Null{});
    auto clone = document.clone();
    auto clone_owner = clone.root().child("Schematic");
    auto clone_links = clone_owner.child("DesignCache_Links");
    auto clone_slots = clone_owner.child("CacheLib").child("Slots");
    require(clone_links.child("Link").target("Slot") == clone_slots.child("Slot", 1)
        && !clone_links.child("Link", 2).target("Slot") && clone_links.child("Link", 2).integer("SlotIndex") == -7,
        "clone remaps active identities and preserves an explicitly released code");
    owner.set("DesignCache_Count", 1);
    rejects<ReferenceError>([&] { owner.set("DesignCache_Count", 0); });
    b.set("Slot", Null{});
    owner.set("DesignCache_Count", 0);
    require(!b.target("Slot") && b.integer("SlotIndex") == 0, "release allows shrink without destroying the index");
    rejects<ReferenceError>([&] { a.detach(); });
    a.erase();
    require(!a.valid() && b.target("Slot") == second && b.ordinal() == 0,
        "explicit deletion promotes the entry that moves into the active prefix");
    auto copy = unavailable.copy_to(links, "Link", links.child_count("Link"));
    require(!copy.target("Slot") && copy.integer("SlotIndex") == -7, "copy into the capacity suffix keeps the literal code");
    document.validate();
    clone.validate();
}

void dch_text(wire::Writer& writer, int version, std::u16string_view value) {
    if (version >= 32) writer.text(value);
    else {
        const auto encoded = wire::encode_windows_1252(value);
        writer.integer(static_cast<std::int32_t>(encoded.size()));
        writer.bytes(encoded);
    }
}

constexpr std::uint8_t after_block[] = {0xa5};

wire::Writer dch_preamble(int version, double scale, int legacy_pictures = 0, int active_page = 1,
                          int components = 1) {
    wire::Writer writer;
    if (version == 29) {
        constexpr std::uint8_t signature[] = {11, 'D', 'T', 'S', 'C', 'H', 'E', 'M', '2', '.', '2', '2'};
        writer.bytes(signature);
    } else detail::write_binary_header(writer, Format::dch, version);
    const auto text = [&](std::u16string_view value) { dch_text(writer, version, value); };
    writer.number(scale);
    writer.integer(12);
    writer.integer(-8);
    writer.integer(active_page);
    writer.integer(2);
    text(u"Control");
    writer.integer(2); // Compatibility PageType.
    text(u"Pôwer");
    writer.integer(3); // Compatibility PageType.
    writer.integer(legacy_pictures);
    for (const int n : {2, 1, 5, 3}) writer.integer(n);
    writer.boolean(true);
    writer.number(0.5);
    writer.number(-1.25);
    text(u"");
    text(u"Rating");
    writer.boolean(true);
    writer.number(.3);
    writer.number(1.25);
    writer.integer(1);
    text(u"Power class");
    writer.integer(2);
    writer.number(1.5);
    writer.number(.25);
    writer.integer(7);
    writer.integer(components);
    return writer;
}

void binary_prefix() {
    for (const auto version : {29, 32, 36, 40, 42, 52}) {
        auto data = dch_preamble(version, .755, 1);
        data.bytes(after_block);
        detail::DchInput input(data.data());
        ConversionReport report;
        const auto head = input.preamble({&report});
        require(input.version() == version && head.pages.size() == 2 && head.net_classes.size() == 1
            && head.component_count == 1 && input.cursor().remaining() == 1 && input.cursor().take(1)[0] == 0xa5,
            "preamble stops before the placed component");
        require((version < 42 ? 1u : 0u) == report.notices.size(), "only old companion counts report unavailable names");
        require(head.legacy_labels.has_value() == (version < 40), "only old files need the earlier label data");
        if (head.legacy_labels)
            require((*head.legacy_labels)[0].alignment == 2 && (*head.legacy_labels)[1].alignment == 7
                && (*head.legacy_labels)[1].user_field == u"Rating", "legacy alignment is modernized");
        const auto document = input.rows().finish(); // Inspect the isolated prefix transaction in this test.
        const auto root = document.root();
        const auto schematic = root.child("Schematic");
        const auto pages = schematic.child("Pages");
        require(root.number("Scale") == 75.5 && root.number("Xpos") == (version < 36 ? 12 : 0)
            && root.number("Ypos") == (version < 36 ? -8 : 0), "only old root viewport integers carry meaning");
        require(schematic.target("ActivePage") == pages.child("Page", 1) && pages.child("Page", 1).text("Name") == u"Pôwer"
            && pages.child("Page", 1).integer("PageType") == 0, "direct page identity and correct stored name");
        const auto cls = schematic.child("NetClasses").child("NetClass");
        require(cls.text("Name") == u"Power class" && cls.integer("UpdateId") == 7 && cls.number("Width") == 1.5
            && cls.number("MaxUncoupledLength") == (version < 35 ? 30 : 0), "leading and extended net class fields are distinct");
        document.validate();
    }
    for (const double factor : {0., 1'001.}) {
        auto data = dch_preamble(52, factor, 0, 9);
        data.bytes(after_block);
        detail::DchInput decoder(data.data());
        (void)decoder.preamble();
        const auto document = decoder.rows().finish();
        require(document.root().number("Scale") == (factor == 0. ? 1. : 100'000.), "DCH view scale is clamped");
        require(document.root().child("Schematic").integer("ActiveSheet") == 9, "unavailable active sheet retains its key");
    }
    const auto too_new = dch_preamble(53, 1.);
    rejects<UnsupportedFileError>([&] { (void)detail::DchInput(too_new.data()); });
    const auto negative_pictures = dch_preamble(29, 1., -1);
    detail::DchInput malformed(negative_pictures.data());
    rejects<wire::ReadError>([&] { (void)malformed.preamble(); });
}

void placed_symbol_bytes(wire::Writer& writer, int version) {
    const auto text = [&](std::u16string_view value) { dch_text(writer, version, value); };
    writer.boolean(true);  // Enabled
    writer.boolean(false); // Selected
    for (const int n : {6, 1, 2, 1, 0, 8, 37}) writer.integer(n);
    for (const double n : {30.25, -2.5, 12., 18.}) writer.number(n);
    for (const auto s : {u"Signal", u"J4", u"Shunt", u"J", u"Socket"}) text(s);
    writer.integer(5);
    writer.integer(3);
    writer.boolean(true);  // Lock properties
    writer.integer(2);
    writer.integer(0);
    text(u"Contact");
    text(u"B");
    writer.boolean(true);  // Allow parts
    for (const int n : {2, 5, 1}) writer.integer(n);
    for (const double n : {3., 4., 5., 6.}) writer.number(n);
    text(u"Socket B");
    writer.integer(125);
    writer.integer(1); // User fields.
    text(u"Rating");
    text(u"16A");
    writer.integer(0);
    writer.integer(0);
    writer.integer(-1);
    writer.boolean(true);
    writer.number(version < 40 ? 90. : 1.5708);
    text(u"Connectors");
    writer.integer(4);

    writer.integer(1); // Model lines.
    text(u".MODEL");
    text(u"Test model");
    text(u"Datasheet");
    writer.boolean(true);
    writer.boolean(false);
    writer.integer(1); // Pins.
    writer.boolean(true);
    for (const int n : {4, 1, 17, 23}) writer.integer(n);
    for (const double n : {4.25, -7.5, 9.,}) writer.number(n);
    text(u"VIN");
    text(u"A17");
    writer.boolean(true);
    writer.boolean(false);
    for (const double n : {1., 2., 3., 4.}) writer.number(n);
    writer.integer(2);
    writer.boolean(true);
    writer.boolean(false);
    text(u"PWR+");
    writer.boolean(false);
    writer.integer(8);
    writer.number(.28);
    writer.number(1.1);

    writer.integer(3); // Symbol drawings.
    for (const int type : {10, 6, 700}) {
        writer.boolean(true);
        writer.integer(1);
        writer.integer(type);
        writer.integer(9);
        writer.color(0x224466);
        writer.integer(0);
        text(u"Arial");
        text(u"Liné");
        writer.number(.3);
        const int points = version >= 40 && type != 6 ? 1 : 2;
        writer.integer(points);
        writer.number(2.);
        writer.number(3.);
        if (points == 2) {
            writer.number(10.);
            writer.number(7.);
        }
        writer.boolean(false);
        writer.boolean(true);
        writer.number(.24);
        writer.number(1.05);
    }
}

void binary_placed_symbol() {
    for (const auto version : {29, 39, 40, 52}) {
        const bool legacy = version < 40;
        auto data = dch_preamble(version, .755);
        placed_symbol_bytes(data, version);
        data.bytes(after_block);
        detail::DchInput input(data.data());
        const auto head = input.preamble();
        const auto pending = input.placed_symbol(head);
        require(input.cursor().remaining() == 1 && input.cursor().take(1)[0] == after_block[0],
            "placed symbol ends before its footprint");
        require(pending.component_key == 37 && pending.group_key == 8 && pending.pin_claims.size() == 1
            && pending.pin_claims.front().net_key == 23, "saved selectors are available for later binding");
        require(pending.legacy_labels.has_value() == legacy, "loads only needed obsolete label inputs");
        if (pending.legacy_labels)
            require((*pending.legacy_labels)[0].user_field == 0 && (*pending.legacy_labels)[1].x == 5.,
                "legacy marking choice and position await layout modernization");
        if (legacy) {
            const auto settings = input.rows().append("Settings", head.schematic, "Settings", {{"PartFontSize", std::int64_t{2}}});
            const auto users = *input.rows().child(pending.part, "UserFields");
            input.rows().update("ComponentUserField", input.rows().children(users, "UserField").front(), {{"Name", u"  "}});
            for (const auto name : {u"RATING", u"Part Code", u"PartCode"})
                (void)input.rows().append("ComponentUserField", users, "UserField", {{"Name", name}});
            input.modernize_labels(head, settings, std::array{pending});
        }
        input.modernize_user_fields(head, std::array{pending});
        const auto document = input.rows().finish();
        const auto drawing = document.root().child("Schematic");
        const auto part = drawing.child("Components").child("Part");
        require(part.integer("Number") == 0 && part.text("RefDes") == u"J4" && part.text("BaseName") == u"Socket"
            && part.integer("HiddenId") == 125 && part.boolean("Locked") && part.boolean("HorzFlip")
            && part.target("Sheet") == drawing.child("Pages").child("Page", 1), "placed component stores current data and page identity");
        require(part.number("Angle") == (legacy ? 90. : 90.0002), "old degrees and current radians produce the model angle");
        require(part.child("ModelBody").child("Line").text("Text") == u".MODEL"
            && part.child("UserFields").child("UserField").text("Value") == u"16A", "component text is stored as owned rows");
        if (legacy) {
            const auto label = std::get<Tuple>(part.get("ShowName"));
            require(label == Tuple{std::int64_t{1}, std::int64_t{1}, std::int64_t{8}, std::int64_t{0}, std::int64_t{-1},
                12., -5., std::numbers::pi / 2.}, "legacy label choices produce one current position and angle");
            const auto registry = drawing.child("ShowUserfield_Global");
            const auto global = registry.child("pt");
            require(global.text("Name") == u"Rating" && global.text("Value") == u"rating" && global.integer("Align") == 7
                && part.child("UserFields").child("UserField").text("Name") == u"Untitled", "global keys and empty label names modernize");
            const auto blank = registry.child("pt", 1), code = registry.child("pt", 2);
            require(registry.child_count("pt") == 3 && global.integer("Show") == 1
                && blank.text("Name") == u"Untitled" && blank.text("Value") == u"untitled"
                && code.text("Name") == u"Part Code" && code.text("Value") == u"partcode"
                && code.integer("Show") == 2 && code.integer("Align") == 7,
                "legacy user-field choices keep saved selectors and complete the table in first-use order");
        } else require(!drawing.child_count("ShowUserfield_Global"),
            "modern placed fields do not synthesize a registry before the saved extension is read");
        const auto pin = part.child("Pins").child("Pin");
        require(pin.text("StringNumber") == u"A17" && pin.boolean("FConnect") && pin.boolean("Hidden")
            && pin.number("X") == 4.25 && pin.number("NameFontSize") == 8. && !pin.target("Net"), "pin facts are independent of pending net binding");
        const auto shapes = part.child("Shapes");
        const auto label = shapes.child("Shape");
        const auto point = label.child("Points_New").child("pt");
        const auto lines = label.child("TextLine");
        require(lines.child_count("pt") == (legacy ? 1u : 0u)
            && (!legacy || lines.child("pt").text("Text") == u"Liné")
            && label.child("Points_New").child_count("pt") == 1
            && point.number("Y") == (legacy ? 7. : 3.), "text uses its anchor and the revision's authoritative line list");
        const auto contour = shapes.child("Shape", 1);
        require(contour.integer("Type") == (legacy ? 8 : 6)
            && contour.child("Points_New").child_count("pt") == (legacy ? 31 : 2),
            "legacy ellipse corner geometry becomes the current polygon");
        const auto generated = shapes.child("Shape", 2);
        require(generated.boolean("MarkingGenerated") == !legacy && generated.boolean("Enabled") == !legacy
            && generated.child("Points_New").child_count("pt") == (legacy ? 0u : 1u), "legacy generated markings are cleared");
        document.validate();
    }
}

void legacy_label_text_envelope() {
    constexpr int version = 39;
    for (const auto& [text_x, enabled, position] : {
             std::tuple{-9.9, true, 2}, std::tuple{-10.1, true, 8}, std::tuple{-10.1, false, 2}}) {
        auto bytes = dch_preamble(version, 1.);
        placed_symbol_bytes(bytes, version);
        detail::DchInput input(bytes.data());
        const auto head = input.preamble();
        std::array symbols{input.placed_symbol(head)};
        auto& pending = symbols.front();
        *pending.legacy_labels = {detail::DchPlacedLabel{0, 2}, detail::DchPlacedLabel{1}};
        input.rows().update("Part", pending.part, {{"Width", 21.}, {"Height", 21.}});
        const auto shapes = *input.rows().child(pending.part, "Shapes");
        const auto shape = input.rows().children(shapes, "Shape").front();
        input.rows().update("SymbolDrawing", shape, {{"Enabled", enabled}, {"FontSize", std::int64_t{2}}, {"TextAngle", 0.}});
        const auto points = *input.rows().child(shape, "Points_New");
        input.rows().update("Point", input.rows().children(points, "pt").front(), {{"X", text_x}, {"Y", 0.}});
        const auto lines = *input.rows().child(shape, "TextLine");
        input.rows().update("TextLine", input.rows().children(lines, "pt").front(), {{"Text", u"X"}});
        const auto settings = input.rows().append("Settings", head.schematic, "Settings");
        input.modernize_labels(head, settings, symbols);
        const auto document = input.rows().finish();
        const auto part = document.root().child("Schematic").child("Components").child("Part");
        const auto label = std::get<Tuple>(part.get("ShowRefDes"));
        require(std::get<std::int64_t>(label.at(2)) == position,
            "legacy text just outside the original selection inset makes the caption explicit");
        if (position == 8)
            require(std::get<double>(label.at(5)) == 0. && std::get<double>(label.at(6)) == -10.5,
                "legacy text keeps the original top-edge caption anchor");
    }
}

void legacy_label_font_context() {
    struct Font final : text::SystemFontMetrics {
        text::Metrics measure(std::u16string_view line, std::u16string_view family, double size) const override {
            require(line == u"J4" && family == u"Fixture Sans" && size == 25., "legacy label passes text, family and point size to the provider");
            return {100., 20.};
        }
    };
    auto data = dch_preamble(39, 1.);
    placed_symbol_bytes(data, 39);
    detail::DchInput input(data.data());
    const auto head = input.preamble();
    std::array symbols{input.placed_symbol(head)};
    *symbols.front().legacy_labels = {detail::DchPlacedLabel{0, 7, -1, 1., 0.}, detail::DchPlacedLabel{1}};
    input.rows().update("Schematic", head.schematic, {{"PartFontVector", false}});
    input.rows().update("Part", symbols.front().part, {{"Width", 2.}, {"Height", 10.}});
    const auto settings = input.rows().append("Settings", head.schematic, "Settings", {{"PartFontSize", std::int64_t{3}}});
    const text::Layout layout(std::make_shared<Font>());
    input.modernize_labels(head, settings, symbols, {5, u"Fixture Sans", &layout});
    const auto document = input.rows().finish();
    const auto design = document.root().child("Schematic");
    require(design.child("Settings").text("MarkingFontName") == u"Fixture Sans",
        "regenerated labels use the selected legacy system family on subsequent exports");
    const auto part = design.child("Components").child("Part");
    require(std::get<Tuple>(part.get("ShowRefDes")) == Tuple{std::int64_t{0}, std::int64_t{0},
        std::int64_t{8}, std::int64_t{0}, std::int64_t{1}, -1., -1., std::numbers::pi / 2.},
        "measured legacy marking uses the selected free edge and keeps the stored font size");
}

void binary_bound_text_storage() {
    constexpr int version = 39;
    auto bytes = dch_preamble(version, 1.);
    placed_symbol_bytes(bytes, version);
    detail::DchInput input(bytes.data());
    const auto head = input.preamble();
    const std::array symbols{input.placed_symbol(head)};
    const auto shapes = *input.rows().child(symbols.front().part, "Shapes");
    const auto shape = input.rows().children(shapes, "Shape").front();
    const auto lines = *input.rows().child(shape, "TextLine");
    input.rows().update("SymbolDrawing", shape, {{"UserField", std::int64_t{3}}});
    (void)input.rows().append("TextLine", lines, "pt", {{"Text", u"Redundant calculated line"}});
    const auto settings = input.rows().append("Settings", head.schematic, "Settings");
    input.modernize_labels(head, settings, symbols);
    input.modernize_symbol_text(head, symbols);
    auto document = input.finish_records();
    auto part = document.root().child("Schematic").child("Components").child("Part");
    const auto caption = part.child("Shapes").child("Shape").child("TextLine");
    require(caption.child_count("pt") == 1 && caption.child("pt").text("Text") == u"Shunt",
        "import reduces saved derived lines to one field-backed caption");
    part.set("Value", u"New value");
    require(caption.child("pt").text("Text") == u"New value", "published line reads the updated component value");
    document.validate();
}

void footprint_bytes(wire::Writer& writer, int version, bool cached = false) {
    const auto text = [&](std::u16string_view value) { dch_text(writer, version, value); };
    writer.integer(1); // Internal connection.
    writer.integer(0); // First saved pad slot.
    writer.integer(2);
    writer.integer(4); // Generator type.
    for (bool flag : {true, false, true, false}) writer.boolean(flag);
    writer.integer(2);
    writer.integer(3);
    writer.number(2.5);
    writer.number(3.5);
    writer.boolean(false);
    writer.number(4.5);
    writer.boolean(true);
    writer.integer(1);
    for (const double value : {30., 20., 4., 5.}) writer.number(value);
    writer.integer(2);
    writer.boolean(false);
    writer.number(0.5);
    writer.number(0.75);
    writer.integer(0);
    text(u"Footprint");
    for (const double value : {1., 3., -2., 6.}) writer.number(value);
    const auto user_field = [&] {
        writer.integer(1);
        text(u"Manufacturer");
        text(u"Example");
        writer.integer(0);
    };
    if (!cached) {
        writer.boolean(true);
        user_field();
    }
    writer.integer(1); // Default pad contour.
    writer.number(1.);
    writer.number(2.);

    writer.integer(1); // Pads.
    writer.boolean(true);
    writer.integer(1);
    writer.number(4.);
    writer.number(5.);
    text(u"01");
    text(u"Pôle");
    for (const double value : {3., 4., .5, .75}) writer.number(value);
    writer.integer(1);
    writer.boolean(true);
    writer.integer(3);
    writer.boolean(false);
    writer.integer(1); // Pad contour.
    writer.number(-1.);
    writer.number(2.);
    for (bool flag : {true, false, true, false, false, true}) writer.boolean(flag);
    writer.number(.06);
    writer.number(-1000.);

    writer.integer(1); // Drawings.
    writer.integer(7); // Text type.
    for (const double value : {0.1, 0.2, 0.3, 0.4, 0., 0.}) writer.number(value);
    writer.boolean(false);
    writer.integer(2);
    text(u"Label");
    text(u"Arial");
    writer.boolean(true);
    writer.integer(7);
    writer.number(1.25);
    writer.number(.25);
    writer.integer(1);
    writer.integer(1);
    writer.number(.3);
    writer.integer(2);
    for (const double value : {0.1, 0.2, 0.3, 0.4}) writer.number(value);

    writer.integer(1); // Holes.
    writer.boolean(true);
    for (const double value : {-4., -3., 3., 2.}) writer.number(value);
    writer.boolean(false);

    writer.integer(1); // Dimensions.
    writer.boolean(true);
    writer.boolean(false);
    for (const int n : {2, 0, 0, 1, 11, 2, 0, 1, 0, 4}) writer.integer(n);
    for (const double n : {1., 2., 3., 4., 5., 6., 1.5}) writer.number(n);
    writer.integer(1);
    writer.boolean(true);
    text(u"Arial");
    writer.integer(6);
    writer.number(1.);
    writer.number(.25);
    writer.boolean(false);
    writer.number(0.);
    writer.integer(2);
    writer.integer(1);
    text(u"Pitch");

    if (cached) {
        writer.integer(1); // Obsolete group membership is consumed.
        writer.boolean(true);
        writer.integer(9);
        writer.integer(1);
        writer.integer(17);
        writer.integer(0);
        writer.integer(0);
        user_field();
    }
    text(u"Footprint.step");
    for (const double n : {1., 2., 3., 0., 20., 0., 2., 2., 2.}) writer.number(n);
    writer.boolean(true);
    writer.boolean(false);
}

void footprint_classification_bytes(wire::Writer& writer, int version) {
    writer.integer(2);
    dch_text(writer, version, u"Surface Mount");
    writer.integer(7);
    writer.integer(1);
    dch_text(writer, version, u"Discrete");
    dch_text(writer, version, u"Chip");
    writer.integer(3);
    writer.integer(4);
    writer.integer(1);
    dch_text(writer, version, u"Alternate");
}

void component_classification_bytes(wire::Writer& writer, int version) {
    dch_text(writer, version, u"Test Manufacturer");
    dch_text(writer, version, u"Passive");
    writer.integer(8);
    writer.integer(0);
}

void binary_early_extensions() {
    for (const auto version : {29, 31, 32, 33, 52}) {
        auto writer = dch_preamble(version, 1.);
        placed_symbol_bytes(writer, version);
        footprint_bytes(writer, version);
        if (version >= 31) {
            writer.integer(2);
            dch_text(writer, version, u"Ground");
        }
        if (version >= 32) {
            footprint_classification_bytes(writer, version);
            component_classification_bytes(writer, version);
        }
        if (version >= 33)
            for (const int value : {100, 101, 87}) writer.integer(value);
        writer.bytes(after_block);

        detail::DchInput input(writer.data());
        const auto head = input.preamble();
        const std::array symbols{input.placed_symbol(head)};
        (void)input.placed_footprint(symbols[0].part);
        input.early_extensions(head, symbols);
        require(input.cursor().remaining() == 1, "placed extensions consume only the fields present in this revision");
        const auto document = input.rows().finish();
        const auto schematic = document.root().child("Schematic");
        const auto part = schematic.child("Components").child("Part");
        const auto pattern = part.child("Pattern");
        require(pattern.child("Model3D").integer("Units") == (version >= 31 ? 2 : -1)
            && part.child("Pins").child("Pin").text("NetName") == (version >= 31 ? u"Ground" : u""),
            "3D units and pin net names follow the revision 31 gate");
        require(pattern.integer("Mounting") == (version >= 32 ? 2 : -1)
            && part.text("Manufacturer") == (version >= 32 ? u"Test Manufacturer" : u"")
            && pattern.child_count("PossibleNames") == (version >= 32 ? 1u : 0u),
            "placed classifications and aliases follow the revision 32 gate");
        require(schematic.child("Pages").child("Page", 1).integer("PageHiddenId") == (version >= 33 ? 101 : 0)
            && part.integer("PageHiddenId") == (version >= 33 ? 87 : 0), "page identities from revision 33");
    }
}

void binary_library_cache() {
    for (const auto version : {34, 44, 45, 52}) {
        auto writer = dch_preamble(version, 1., 0, 1, 0);
        const auto text = [&](std::u16string_view value) { dch_text(writer, version, value); };
        text(u"Project");
        writer.integer(1);
        writer.integer(2);
        writer.integer(1); text(u"Folder");
        writer.integer(1); text(u"Local.eli");
        writer.boolean(true);
        writer.integer(0);
        writer.integer(1);
        writer.integer(0);
        writer.integer(1); text(u"Passive"); writer.integer(8);
        writer.integer(1); text(u"Resistor"); writer.integer(5);
        writer.integer(1); text(u"Film"); writer.integer(9);
        writer.integer(1); text(u"General");
        writer.integer(2); // Second slot deliberately empty.
        writer.integer(1);
        writer.boolean(true);
        writer.integer(0);
        text(u"Variant");
        for (const int value : {1, 2, 3, 4}) writer.integer(value);
        writer.number(10.);
        writer.number(15.);
        text(u"Example symbol");
        text(u"R");
        text(u"5k");
        writer.boolean(false);
        footprint_bytes(writer, version, true);
        writer.integer(2); // Model3D units.
        footprint_classification_bytes(writer, version);
        writer.integer(1); // Pin.
        writer.boolean(true);
        for (const int value : {2, 1, 17}) writer.integer(value);
        for (const double value : {4., -3., 5.}) writer.number(value);
        text(u"Node");
        text(u"17");
        writer.boolean(false);
        for (const double value : {1., 2., 3., 4.}) writer.number(value);
        writer.integer(2);
        writer.boolean(true);
        text(u"wiper");
        writer.integer(6);
        writer.number(.2);
        writer.number(1.5);
        writer.integer(0); // Symbol drawings.
        writer.integer(0); // Obsolete symbol groups.
        writer.integer(1); text(u"Tolerance"); text(u"1%"); writer.integer(0);
        writer.integer(2);
        text(u"Simulation description");
        writer.integer(1); text(u".MODEL");
        writer.integer(0);
        writer.integer(3);
        for (const bool flag : {true, false, true}) writer.boolean(flag);
        text(u"Use low current");
        component_classification_bytes(writer, version);
        writer.integer(0);
        text(u"Explicit library path");
        text(u"Unused path");
        writer.bytes(after_block);

        detail::DchInput input(writer.data());
        const auto head = input.preamble();
        ConversionReport report;
        if (version >= 45) {
            rejects<wire::ReadError>([&] { (void)input.library_cache(head, {&report}); });
            continue;
        }
        const auto definitions = input.library_cache(head, {&report});
        require(definitions.size() == 1 && input.cursor().remaining() == 1, "cache definition ends at the next extension");
        require(report.notices.size() == 1 && report.notices[0].severity == Severity::info
            && report.notices[0].rule == "unused-library-path", "old empty slots report unused paths");
        const auto cached = definitions.front().symbol;
        const auto groups = input.rows().append("LocalGroups", cached, "Groups");
        for (const auto id : {std::int64_t{37}, std::int64_t{74}})
            (void)input.rows().append("LocalGroup", groups, "pt",
                {{"Enabled", true}, {"Id", id}, {"X", 0.}, {"Y", 0.}});
        const auto pin = input.rows().children(*input.rows().child(cached, "Pins"), "Pin").front();
        input.rows().update("CachedPin", pin, {{"GroupRef", std::int64_t{1}}});
        input.modernize_geometry({}, definitions);
        const auto document = input.rows().finish();
        const auto owner = document.root().child("Schematic");
        const auto cache = owner.child("CacheLib");
        const auto slots = cache.child("Slots");
        const auto definition = slots.child("Slot").child("Definition");
        const auto part = definition.child("Part");
        require(slots.child("Slot").text("LibPath") == u"Explicit library path" && slots.child("Slot", 1).text("LibPath").empty()
            && cache.child("Categories").child("Category").child("Type").child("Subtype").integer("Index") == 9,
            "local cache paths and classification keys");
        require(part.child("Pins").child("Pin").text("ModelSig") == u"wiper"
            && part.text("Datasheet") == u"Use low current" && part.text("ModelNote") == u"Use low current"
            && part.child("UserFields").child("UserField").text("Value") == u"1%"
            && std::get<Tuple>(part.get("Verification")) == Tuple{true, false, true, false, false, false, false},
            "cached symbol model, pin, user field and normalized verification flags");
        const auto cached_groups = part.child("Groups");
        const auto cached_pin = part.child("Pins").child("Pin");
        require(part.number("Width") == (version < 40 ? 0. : 10.) && part.number("Height") == (version < 40 ? 0. : 15.)
            && cached_pin.number("X") == 4. && cached_pin.number("Y") == -3.
            && part.number("Origin_X") == -2. && part.number("Origin_Y") == 6.,
            "cached bounds use no selection minimum and preserve the library frame");
        auto group = cached_groups.child("pt", 1);
        require(cached_pin.target("GroupRef") == group && group.integer("Id") == 74,
            "cached pin group selects a local position independently of group Id");
        group.move_to(cached_groups, "pt", 0);
        require(cached_pin.target("GroupRef") == group && cached_pin.integer("Group") == 0,
            "cached membership follows reordered group identity");
        const auto footprint = definition.child("Pattern");
        require(footprint.child("UserFields").child("UserField").text("Value") == u"Example"
            && footprint.child("Model3D").integer("Units") == 2
            && footprint.child("PossibleNames").child("PossibleName").text("Name") == u"Alternate",
            "the shared footprint decoder receives cached footprint fields in cache order");
        document.validate();
    }
}

void asc_library_cache() {
    auto document = schematic::new_schematic();
    auto design = document.root().child("Schematic");
    auto slots = design.child("CacheLib").child("Slots");
    auto first = slots.add("Slot", {"LibrarySlot", {{"LibPath", u"Local.eli"}}, {}});
    rejects([&] { (void)schematic::write_asc(document); });
    auto definition = first.add("Definition", {"LibraryDefinition", {}, {}});
    const std::int64_t zero = 0;
    auto part = definition.add("Part", {"CachedPart", {{"Enabled", true}, {"PartType", zero}, {"PartName", u""},
        {"ShowNumbers", zero}, {"Type", zero}, {"Number2", zero}, {"Width", 8.}, {"Height", 4.},
        {"LockProperties", false}, {"Origin_X", 0.}, {"Origin_Y", 0.}, {"ModelType", zero}, {"ModelString", u""},
        {"Datasheet", u""}, {"SubfolderIndex", zero}, {"Component_CategoryName", u""},
        {"Component_CategoryIndex", zero}, {"Name", u"First variant"}, {"RefDes", u"R"},
        {"Verification", Tuple{false, false, false, false, false, false, false}}},
        {{"Suppliers", {"Suppliers", {}, {}}}}});
    const auto placed_defaults = detail::default_schematic_part();
    const auto pattern_defaults = std::ranges::find(placed_defaults.children, "Pattern", &ChildInit::name);
    auto pattern = definition.add("Pattern", pattern_defaults->record);
    pattern.set("TopMask_State", std::int64_t{3});
    auto pads = pattern.child("Pads");
    (void)pads.add("Pad", detail::default_schematic_pad());
    auto terminal = pads.add("Pad", detail::default_schematic_pad());
    terminal.update({{"StringNumber", u"01"}, {"Number_New", Null{}}, {"PadWidth_New", 1.}, {"PadHeight_New", 1.}});
    (void)pads.add("Pad", detail::default_schematic_pad());
    auto drawings = pattern.child("Shapes");
    const auto first_drawing = drawings.child_count("Shape");
    const auto add_drawing = [&](std::int64_t kind, std::optional<std::u16string_view> line) {
        auto drawing = drawings.add("Shape", detail::default_schematic_footprint_drawing());
        drawing.set("Type", kind);
        auto points = drawing.child("Points_New");
        (void)points.add("pt", {"Point", {{"X", 0.}, {"Y", 0.}}, {}});
        if (kind != 7) (void)points.add("pt", {"Point", {{"X", 1.}, {"Y", 1.}}, {}});
        if (line) (void)drawing.child("TextLine").add("pt", {"TextLine", {{"Text", *line}}, {}});
    };
    add_drawing(1, std::nullopt);
    add_drawing(1, u"");
    add_drawing(7, std::nullopt);
    add_drawing(7, u"");
    add_drawing(7, u"Marking");
    auto pins = part.add("Pins", {"CachedPins", {}, {}});
    const auto source_pin = pins.add("Pin", {"CachedPin", {{"Enabled", true}, {"Locked", false}, {"ModelSig", u""}, {"Type", zero},
        {"Orientation", zero}, {"Length", 1.}, {"Name", u"Signal"}, {"ShowName", true}, {"PinNumXShift", 0.},
        {"PinNumYShift", 0.}, {"PinNameXShift", 0.}, {"PinNameYShift", 0.}, {"ElectricType", zero},
        {"NameFontSize", 2.}, {"NameFontWidth", 0.}, {"NameFontScale", 1.}, {"PinNameRotate", 0.},
        {"PinNumRotate", 0.}, {"X", 0.}, {"Y", 0.}, {"Pad", terminal}, {"NameFontMono", true}}, {}});
    auto variant = definition.copy_to(first, "Definition");
    variant.child("Part").set("Name", u"Second variant");
    auto another = first.copy_to(slots, "Slot");
    another.set("LibPath", u"Other.eli");
    auto links = design.child("DesignCache_Links");
    auto active = links.add("Link", {"DesignCacheLink", {{"SlotIndex", zero}}, {}});
    (void)links.add("Link", {"DesignCacheLink", {{"SlotIndex", std::int64_t{777}}}, {}});
    design.set("DesignCache_Count", zero);
    another.move_to(slots, "Slot", 0);
    require(active.target("Slot") == first && active.integer("SlotIndex") == 1,
        "the test reorders the selected cache slot before writing it");
    ConversionReport report;
    const auto ascii = schematic::write_asc(document, {.diagnostics = Diagnostics{&report}});
    const auto restored = schematic::read_asc(ascii);
    const auto restored_design = restored.root().child("Schematic");
    const auto restored_slot = restored_design.child("CacheLib").child("Slots").child("Slot", 1);
    const auto restored_links = restored_design.child("DesignCache_Links");
    const auto restored_primary = restored_slot.child("Definition");
    const auto restored_variant = restored_slot.child("Definition", 1);
    require(restored_links.child("Link").target("Slot") == restored_slot
        && restored_links.child("Link", 1).integer("SlotIndex") == 777
        && !restored_links.child("Link", 1).target("Slot"), "ASC restores the active and literal cache entries");
    require(restored_variant.child("Part").text("Name") == u"Second variant"
        && restored_primary.child("Pattern").integer("TopMask_State") == 3
        && restored_primary.child("Part").child("Pins").child("Pin").target("Pad")
            == restored_primary.child("Pattern").child("Pads").child("Pad", 1)
        && restored_variant.child("Pattern").child("Pads").child_count("Pad") == 0
        && !restored_variant.child("Part").child("Pins").child("Pin").target("Pad"),
        "ASC restores each cached symbol and attaches its only footprint to the primary variant");
    const auto restored_pin = restored_variant.child("Part").child("Pins").child("Pin");
    require(restored_pin.has("NameFontMono") && !restored_pin.boolean("NameFontMono")
        && source_pin.boolean("NameFontMono") && std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "monospaced-font" && notice.severity == Severity::warning;
        }), "ASC imports the proportional pin font and reports the omitted authored choice");
    const auto restored_drawings = restored_primary.child("Pattern").child("Shapes");
    const auto text_lines = [&](std::size_t index) { return restored_drawings.child("Shape", first_drawing + index).child("TextLine"); };
    require(text_lines(0).child_count("pt") == 0 && text_lines(1).child_count("pt") == 1
        && text_lines(1).child("pt").text("Text").empty() && text_lines(2).child_count("pt") == 0
        && text_lines(3).child_count("pt") == 1 && text_lines(3).child("pt").text("Text").empty()
        && text_lines(4).child("pt").text("Text") == u"Marking",
        "ASC preserves empty, explicitly blank and legacy single-line footprint drawing text");
    require(schematic::write_asc(restored) == ascii, "footprint drawing text is stable on repeated ASC output");
    auto variant_pad = variant.child("Pattern").child("Pads").child("Pad", 1);
    variant_pad.set("StringNumber", u"02");
    require(schematic::write_asc(document, {.diagnostics = Diagnostics{&report}}) == ascii
        && variant.child("Part").child("Pins").child("Pin").target("Pad") == variant_pad
        && std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "cached-secondary-pad-assignment" && notice.severity == Severity::warning;
        }), "ASC reports the omitted secondary assignment and leaves its distinct target intact in the source");
}

void stable_asc_footprint_compatibility_points() {
    auto document = schematic::new_schematic();
    auto design = document.root().child("Schematic");
    auto part = design.child("Components").add("Part",
        schematic::new_part(design.child("Pages").child("Page"), u"Connector", u"J1"));
    auto shapes = part.child("Pattern").child("Shapes");
    const auto add_shape = [&](std::int64_t type, std::initializer_list<geometry::Point> vertices) {
        auto shape = shapes.add("Shape", detail::default_schematic_footprint_drawing());
        shape.set("Type", type);
        auto points = shape.child("Points_New");
        for (const auto point : vertices)
            (void)points.add("pt", {"Point", {{"X", point.x}, {"Y", point.y}}, {}});
    };
    add_shape(0, {});
    add_shape(2, {{-.25, -.25}, {.25, .25}});
    add_shape(1, {{.12344, -.10126}, {-.12344, .10126}});
    add_shape(0, {});

    const auto asc = schematic::write_asc(document);
    const auto restored = schematic::read_asc(asc);
    const auto points = restored.root().child("Schematic").child("Components").child("Part")
        .child("Pattern").child("Shapes").child("Shape", 2).child("Points_New");
    require(points.child("pt").number("X") == .1234 && points.child("pt").number("Y") == -.1013,
        "ASC retains the drawing coordinates at its saved precision");
    require(schematic::write_asc(restored) == asc,
        "normalized ASC drawing coordinates agree with the first saved absolute coordinates");
}

void stable_asc_footprint_at_rounded_pad_angle() {
    auto document = schematic::new_schematic();
    auto design = document.root().child("Schematic");
    auto part = design.child("Components").add("Part",
        schematic::new_part(design.child("Pages").child("Page"), u"Connector", u"J1"));
    auto pattern = part.child("Pattern");
    pattern.set("OriginX", .9329);
    auto pads = pattern.child("Pads");
    (void)pads.add("Pad", detail::default_schematic_pad());
    auto pad = pads.add("Pad", detail::default_schematic_pad());
    pad.update({{"StringNumber", u"1"}, {"Number_New", Null{}}, {"X", 2.7249},
        {"PadShape_New", std::int64_t{1}}, {"PadWidth_New", .9}, {"PadHeight_New", 2.55},
        {"PadAngle", std::numbers::pi / 2.}});
    (void)pads.add("Pad", detail::default_schematic_pad());
    auto drawings = pattern.child("Shapes");
    (void)drawings.add("Shape", detail::default_schematic_footprint_drawing());
    auto drawing = drawings.add("Shape", detail::default_schematic_footprint_drawing());
    drawing.set("Type", std::int64_t{1});
    auto points = drawing.child("Points_New");
    (void)points.add("pt", {"Point", {{"X", -4.}, {"Y", 0.}}, {}});
    (void)points.add("pt", {"Point", {{"X", 0.}, {"Y", 0.}}, {}});
    (void)drawings.add("Shape", detail::default_schematic_footprint_drawing());

    const auto asc = schematic::write_asc(document);
    const auto restored = schematic::read_asc(asc);
    const auto footprint = restored.root().child("Schematic").child("Components").child("Part").child("Pattern");
    const auto terminal = footprint.child("Pads").child("Pad", 1);
    require(footprint.number("OriginX") == .9329 && terminal.number("X") == 2.7249
        && terminal.number("PadAngle") == 1.5708, "the first ASC save keeps the frame and stores the angle at its text precision");
    require(schematic::write_asc(restored) == asc, "the printed quarter-turn does not shift the ASC selection frame");

    pad.set("PadAngle", 1.571);
    const auto rotated = schematic::read_asc(schematic::write_asc(document));
    const auto rotated_footprint = rotated.root().child("Schematic").child("Components").child("Part").child("Pattern");
    const auto rotated_pad = rotated_footprint.child("Pads").child("Pad", 1);
    require(rotated_footprint.number("OriginX") == .933 && rotated_pad.number("X") == 2.725
        && rotated_pad.number("PadAngle") == 1.571, "an independently angled pad still selects its geometric frame");
}

void legacy_symbol_geometry() {
    for (const int version : {39, 40}) {
        auto data = dch_preamble(version, 1.);
        placed_symbol_bytes(data, version);
        footprint_bytes(data, version);
        detail::DchInput input(data.data());
        const auto head = input.preamble();
        const std::array symbols{input.placed_symbol(head)};
        (void)input.placed_footprint(symbols.front().part);
        const auto settings = input.rows().append("Settings", head.schematic, "Settings");
        input.modernize_labels(head, settings, symbols);
        input.modernize_geometry(symbols, {});
        const auto document = input.finish_records();
        const auto part = document.root().child("Schematic").child("Components").child("Part");
        require(part.number("Origin_X") == -2. && part.number("Origin_Y") == 6., "independent footprint origin is unchanged by symbol rebasing");
        if (version == 40) {
            require(part.number("X") == 30.25 && part.number("Width") == 12.
                && part.child("Pattern").number("Width") == 30., "current file dimensions and positions do not run the legacy upgrade");
            continue;
        }
        const auto pin = part.child("Pins").child("Pin");
        const auto point = part.child("Shapes").child("Shape").child("Points_New").child("pt");
        const auto label = std::get<Tuple>(part.get("ShowName"));
        const auto x = part.number("X"), y = part.number("Y");
        require(x == 36.25 && part.number("Width") == 8. && part.number("Angle") == 90.,
            "older rotated placed symbols recover body size and the center in sheet axes");
        const auto near = [](double actual, double expected) { return std::abs(actual - expected) < 1e-12; };
        require(x + pin.number("X") == 34.5 && near(y + pin.number("Y"), -10.)
            && x + point.number("X") == 32.25 && near(y + point.number("Y"), 4.5)
            && x + std::get<double>(label[5]) == 42.25 && near(y + std::get<double>(label[6]), -7.5),
            "pin, ordinary drawing and explicit label anchors keep their sheet positions");
        require(part.child("Pattern").number("Width") == 3. && part.child("Pattern").number("Height") == 3.,
            "legacy footprint text is excluded and an enabled hole contributes to the envelope");
    }
}

void legacy_embedded_library() {
    constexpr int version = 29;
    const std::array names{u"Signal", u"Sense", u"Signal", u"Alternate", u"Skipped", u"Port", u""};
    const std::array references{u"J4", u"R6", u"J5", u"J4", u"J7", u"", u"Q1"};
    auto bytes = dch_preamble(version, 1., 0, 1, static_cast<int>(names.size()));
    for (std::size_t i = 0; i != names.size(); ++i) {
        placed_symbol_bytes(bytes, version);
        footprint_bytes(bytes, version);
    }
    detail::DchInput input(bytes.data());
    const auto head = input.preamble();
    std::vector<detail::DchPlacedSymbol> symbols;
    for (std::size_t i = 0; i != names.size(); ++i) {
        auto symbol = input.placed_symbol(head);
        (void)input.placed_footprint(symbol.part);
        input.rows().update("Part", symbol.part, {{"Name", names[i]}, {"RefDes", references[i]}, {"Enabled", i != 4}});
        symbols.push_back(std::move(symbol));
    }
    input.rows().update("Part", symbols[5].part, {{"PartType", std::int64_t{2}}});
    const auto users = *input.rows().child(symbols.front().part, "UserFields");
    input.rows().update("ComponentUserField", input.rows().children(users, "UserField").front(), {{"Name", u"  "}});
    const auto disabled_users = *input.rows().child(symbols[4].part, "UserFields");
    input.rows().update("ComponentUserField", input.rows().children(disabled_users, "UserField").front(),
        {{"Name", u"Only Disabled"}});
    (void)input.rows().append("SheetDrawings", head.schematic, "Shapes");
    const auto settings = input.rows().append("Settings", head.schematic, "Settings");
    input.project_extensions(head, settings, {});
    input.modernize_labels(head, settings, symbols);
    input.modernize_geometry(symbols, {});
    input.modernize_cache(head, symbols);
    input.modernize_user_fields(head, symbols);
    const auto document = input.finish_records();
    document.validate();
    const auto schematic = document.root().child("Schematic");
    require(std::ranges::none_of(schematic.child("ShowUserfield_Global").children("pt"),
        [](const auto& row) { return row.text("Name") == u"Only Disabled"; }),
        "disabled placed fields do not populate the legacy global choices");
    const auto slots = schematic.child("CacheLib").child("Slots");
    const auto first = slots.child("Slot");
    require(slots.child_count("Slot") == 3 && first.child_count("Definition") == 2
        && first.child("Definition", 1).child("Part").text("Name") == u"Alternate"
        && slots.child("Slot", 1).child("Definition").child("Part").text("Name") == u"Sense"
        && schematic.integer("DesignCache_Count") == 2 && schematic.child("DesignCache_Links").child_count("Link") == 3,
        "first-use symbol names keep only the first physical component and all its variants");
    const auto placed = schematic.child("Components");
    const auto port = placed.child("Part", 5);
    require(placed.child_count("Part") == names.size() && port.text("Name") == u"Port" && port.text("RefDes").empty()
        && port.child("Pattern").child("Pads").child_count("Pad") != 0
        && slots.child("Slot", 2).child("Definition").child("Part").text("Name").empty()
        && placed.child("Part", 6).text("RefDes") == u"Q1",
        "a late unassigned port keeps its placed data, and an assigned blank name still creates a cache entry");
    require(schematic.child("DesignCache_Links").child("Link").target("Slot") == first,
        "synthesized links are published as slot identities");
    const auto original = schematic.child("Components").child("Part");
    const auto definition = first.child("Definition");
    const auto cached = definition.child("Part");
    const auto pin = original.child("Pins").child("Pin"), cached_pin = cached.child("Pins").child("Pin");
    require(cached.text("RefDes") == u"J" && cached_pin.number("X") == -pin.number("Y")
        && cached_pin.number("Y") == pin.number("X") && cached_pin.integer("Orientation") == (pin.integer("Orientation") + 1) % 4
        && cached.child("Shapes").child_count("Shape") == 2 && !cached.child("Shapes").child("Shape").boolean("ShowPart")
        && original.child("Shapes").child("Shape").boolean("ShowPart"),
        "cached symbol geometry returns to its unplaced quarter-turn frame");
    require(cached.child("UserFields").child("UserField").text("Name") == u"  "
        && original.child("UserFields").child("UserField").text("Name") == u"Untitled",
        "blank placed names are defaulted after adding the independent cache");
    const auto placed_pattern = original.child("Pattern"), pattern = definition.child("Pattern");
    const auto placed_pad = placed_pattern.child("Pads").child("Pad");
    const auto cached_pad = pattern.child("Pads").child("Pad");
    const auto connection = pattern.child("InternalConnections").child("IntCon");
    require(cached_pad != placed_pad && connection.target("Pad1") == cached_pad
        && std::holds_alternative<UnresolvedReference>(connection.get("Pad2"))
        && pattern.child("Shapes").child("Shape").integer("Type") == 0
        && placed_pattern.child("Shapes").child("Shape").integer("Type") == 7,
        "copied patterns own their links and their drawing boundary settings");
}

void stable_dch_grid_encoding() {
    const auto document = schematic::new_schematic();
    auto settings = document.root().child("Schematic").child("Settings");
    const auto just_above_half_tick = std::nextafter(.47625, 1.);
    for (const auto source : {just_above_half_tick, 1000. / 91.5, 1000. / 2307.5, std::nextafter(400., 0.)}) {
        settings.set("GridSize", source);
        for (const auto version : schematic::dch_write_versions()) {
            const auto first = schematic::write_dch(document, {.version = version});
            const auto reopened = schematic::read_dch(first);
            const auto saved = reopened.root().child("Schematic").child("Settings").number("GridSize");
            require(std::abs(saved - source) < .0001 && schematic::write_dch(reopened, {.version = version}) == first,
                "the saved grid fraction and legacy field are stable across DCH saves");
            if (source == just_above_half_tick)
                require(saved == .47625, "the compatibility field follows the fractional grid at a rounding tie");
        }
        require(settings.number("GridSize") == source, "grid output preserves the editable input value");
    }
}

void stable_dch_footprint_drawing_boundaries() {
    auto document = schematic::new_schematic();
    auto design = document.root().child("Schematic");
    auto part = design.child("Components").add("Part",
        schematic::new_part(design.child("Pages").child("Page"), u"Connector", u"J1"));
    auto pattern = part.child("Pattern");
    pattern.update({{"Width", 18.}, {"Height", 12.}});
    auto shapes = pattern.child("Shapes");
    for (const auto kind : {-1, -1, 1, -1}) {
        auto shape = shapes.add("Shape", detail::default_schematic_footprint_drawing());
        shape.set("Type", std::int64_t{kind});
        auto points = shape.child("Points_New");
        for (const auto x : {-3., 3.})
            (void)points.add("pt", {"Point", {{"X", x}, {"Y", 2.}}, {}});
    }

    const auto normal = schematic::write_dch(document);
    const auto layout = detail::dch_footprint_layouts(normal);
    const auto& drawings = layout.placed.at(0).drawings;
    const std::array expected{0, -1, 1, 0};
    require(drawings.size() == expected.size(), "DCH keeps the interior drawing slots");
    for (std::size_t i = 0; i < drawings.size(); ++i)
        require(drawings[i].type == expected[i], "DCH emits zero only for the equivalent inactive boundary kind");

    wire::Writer old_kind;
    old_kind.integer(-1);
    auto old_file = normal;
    std::size_t boundaries = 0;
    for (const auto& range : detail::dch_compatibility_spans(normal)) {
        if (range.field != detail::DchCompatibilityField::boundary_drawing_kind) continue;
        require(range.end - range.begin == old_kind.data().size(), "reserved kind occupies one saved integer");
        std::ranges::copy(old_kind.data(), old_file.begin() + range.begin);
        ++boundaries;
    }
    require(boundaries == 2, "only the two inactive boundary kinds are equivalent");
    const auto restored = schematic::read_dch(old_file);
    const auto saved = restored.root().child("Schematic").child("Components").child("Part")
        .child("Pattern").child("Shapes");
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const auto shape = saved.child("Shape", i);
        const auto points = shape.child("Points_New");
        require(shape.integer("Type") == expected[i] && points.child_count("pt") == 2
            && points.child("pt", 0).number("X") == -3. && points.child("pt", 1).number("Y") == 2.,
            "import normalizes the reserved drawing kind and preserves the physical points");
    }
    require(schematic::write_dch(restored) == normal && shapes.child("Shape").integer("Type") == -1,
        "reserved drawing normalization settles on the first write and leaves the edited source unchanged");
}

void binary_common_extensions() {
    for (const auto version : {34, 35, 36, 37, 38, 39, 52}) {
        auto writer = dch_preamble(version, 1.);
        placed_symbol_bytes(writer, version);
        footprint_bytes(writer, version);
        if (version >= 35) {
            for (const auto value : {2.5, 5., 4., 3., 2.}) writer.number(value);
            writer.integer(1);
            writer.boolean(true);
            dch_text(writer, version, u"Data");
            for (const auto value : {37, 87, 0}) writer.integer(value);
            writer.boolean(true);
            writer.color(0x223344);
        }
        if (version >= 36)
            for (const auto value : {.25, -.75, 1.125, -2.375, .0625, 7.25}) writer.number(value);
        if (version >= 37) writer.number(1.25);
        if (version >= 38)
            for (const auto value : {1, 2, 1, 0}) writer.integer(value);
        if (version >= 39) {
            writer.number(9.25);
            writer.integer(version == 39 ? 125 : 0);
        }
        writer.bytes(after_block);

        detail::DchInput input(writer.data());
        const auto head = input.preamble();
        const std::array symbols{input.placed_symbol(head)};
        (void)input.placed_footprint(symbols[0].part);
        const auto nets = input.rows().append("Nets", head.schematic, "Nets");
        const auto positive = input.rows().append("Net", nets, "Net", {{"Name", u"Data+"}});
        (void)input.rows().append("Net", nets, "Net", {{"Name", u"Aux"}});
        detail::DchTopology topology;
        topology.nets.push_back({positive, 37});
        const auto settings = input.rows().append("Settings", head.schematic, "Settings");
        input.common_extensions(head, settings, topology, symbols, {});
        require(input.cursor().remaining() == 1, "the common extensions reach the drawing extension boundary");
        auto document = input.rows().finish();
        const auto schematic = document.root().child("Schematic");
        const auto classes = schematic.child("NetClasses");
        const auto pairs = schematic.child("DifferentialPairs");
        if (version >= 35) {
            auto owner = schematic.child("Nets");
            auto plus = owner.child("Net");
            const auto pair = pairs.child("DifferentialPair");
            require(pair.target("PositiveNet") == plus && pair.integer("PosNet") == 0
                && std::holds_alternative<UnresolvedReference>(pair.get("NegativeNet"))
                && pair.integer("NegNet") == 87 && pair.target("Class") == classes.child("NetClass")
                && classes.child("NetClass").number("DifClearance") == 2.5, "pairs use current net/class identities");
            plus.move_to(owner, "Net", 1);
            require(pair.integer("PosNet") == 1 && pair.target("PositiveNet") == plus, "pair link survives net reorder");
        } else require(!pairs.child_count("DifferentialPair") && classes.child("NetClass").number("DifClearance") == -1.,
            "older formats use the current class defaults");
        require(document.root().number("Xpos") == (version >= 36 ? .25 : 12.)
            && schematic.child("Pages").child("Page", 1).number("PageXPos") == (version >= 36 ? .0625 : 0.),
            "fractional viewport is authoritative from revision 36");
        const auto symbol = schematic.child("Components").child("Part");
        require(symbol.child("Pins").child("Pin").number("SignalDelay") == (version >= 37 ? 1.25 : 0.)
            && symbol.child("Pattern").child("Pads").child("Pad").integer("DisableTopMask") == (version >= 38 ? 1 : 2),
            "pin delay and mask state use their version gates");
        require(schematic.child("Settings").number("GridSize") == (version == 39 ? 9.25 / 125 : version == 52 ? 9.25 : 3.),
            "grid decoding applies the scaled value and the minimum divisor");
        document.validate();
    }
}

void binary_placed_footprint() {
    for (const auto version : {29, 40, 52}) {
        auto data = dch_preamble(version, .755);
        placed_symbol_bytes(data, version);
        footprint_bytes(data, version);
        data.bytes(after_block);
        detail::DchInput input(data.data());
        const auto head = input.preamble();
        const auto symbol = input.placed_symbol(head);
        const auto footprint = input.placed_footprint(symbol.part);
        require(input.cursor().remaining() == 1 && input.cursor().take(1)[0] == after_block[0],
            "complete base component ends at the following block");
        require(footprint.drawing_vertices == (version < 40 ? std::vector<std::uint32_t>{} : std::vector<std::uint32_t>{2}),
            "modern normalized geometry records only its pending physical point count");
        const auto document = input.rows().finish();
        auto part = document.root().child("Schematic").child("Components").child("Part");
        const auto pattern = part.child("Pattern");
        require(pattern.text("Name") == u"Footprint" && pattern.number("Width") == 30.
            && part.boolean("ShowOrigin") && part.number("Origin_X") == -2.
            && pattern.child("InternalConnections").child("IntCon").integer("Y") == 2,
            "pattern parameters and local connection keys arrive independently of placement");
        const auto pads = pattern.child("Pads");
        const auto pad = pads.child("Pad");
        require(pad.number("PadWidth_New") == 3. && pad.integer("DisableTopMask") == 2
            && pad.integer("DisableBottomPaste") == 2 && pad.boolean("Locked")
            && pad.child("PadPoints_New").child("pt").number("Y") == 2.,
            "placed and standalone readers share the base pad geometry");
        auto connection = pattern.child("InternalConnections").child("IntCon");
        require(connection.target("Pad1") == pad
            && std::holds_alternative<UnresolvedReference>(connection.get("Pad2")),
            "pad connections resolve saved slots and retain unavailable selections");
        connection.set("Pad2", pad);
        auto pin = part.child("Pins").child("Pin");
        require(!pin.target("Pad") && pin.integer("Number") == 17,
            "a pin number stays literal when the file has no pad assignment domain");
        pin.set("Pad", pad);
        require(pin.integer("Number") == 0, "an assigned pin projects the live pad position");
        const auto second = pad.copy_to(pads, "Pad", 0);
        require(connection.target("Pad1") == pad && connection.integer("X") == 1
            && connection.integer("Y") == 1, "both pad endpoints follow the live order");
        require(pin.target("Pad") == pad && pin.integer("Number") == 1,
            "reordering a footprint does not reassign its pins");
        rejects<ReferenceError>([&] { pin.set("Enabled", false); });
        rejects<ReferenceError>([&] { part.set("PartType", std::int64_t{1}); });
        pin.update({{"Enabled", false}, {"Number", std::int64_t{17}}});
        require(!pin.target("Pad") && pin.integer("Number") == 17 && !pin.boolean("Enabled"),
            "a literal pin number and role change replace the live assignment atomically");
        connection.set("Y", std::int64_t{0});
        require(connection.target("Pad2") == second, "editing the index selects the same live association");
        const auto drawing = pattern.child("Shapes").child("Shape");
        const auto points = drawing.child("Points_New");
        const auto lines = drawing.child("TextLine");
        require(lines.child_count("pt") == (version < 40 ? 1u : 0u)
            && (version >= 40 || lines.child("pt").text("Text") == u"Label"), "base footprint text is current before revision 40");
        if (version < 40)
            require(points.child_count("pt") == 1 && points.child("pt").number("X") == 3.
                && points.child("pt").number("Y") == 8., "legacy text anchor is converted to physical coordinates");
        else
            require(!points.child_count("pt"), "modern compatibility points do not enter the model");
        const auto dimension = pattern.child("Dimensions").child("Dimension");
        require(pattern.child("Holes").child("Hole").number("HoleDiam") == 2.
            && dimension.text("PointerText") == u"Pitch",
            "base hole and attached dimension data");
        if (version < 40)
            require(dimension.integer("Point1") == 21 && dimension.integer("SubObject1") == 1,
                "legacy pad anchor codes modernize before the attachment is published");
        const auto model = pattern.child("Model3D");
        require(model.text("Model3DFile") == u"Footprint.step" && model.boolean("Mirror")
            && model.child("Rotate").number("Y") == 20. && model.child("Zoom").number("Z") == 2.,
            "base 3D vectors are owned in the physical model");
        document.validate();
    }
}

void sheet_objects_bytes(wire::Writer& writer, int version) {
    const auto text = [&](std::u16string_view value) { dch_text(writer, version, value); };
    writer.integer(2); // Connectors.
    for (const auto page : {1, 8}) {
        writer.boolean(true);
        writer.boolean(false);
        writer.boolean(true);
        writer.number(3.5);
        writer.number(-2.);
        writer.integer(page);
        writer.integer(4); // Saved bus key.
        writer.integer(37 + page);
        writer.integer(2); // Region.
        writer.integer(-1);
        text(u"Port");
        writer.boolean(true);
    }

    writer.integer(2); // Sheet drawings.
    for (const int type : {10, 11}) {
        writer.boolean(true);
        writer.boolean(false);
        writer.integer(2); // Earlier orientation.
        writer.integer(type);
        writer.integer(6); // Font size.
        writer.color(0x112233);
        writer.color(0x445566);
        writer.color(0x778899);
        writer.integer(0); // Font type.
        writer.integer(1); // Page.
        writer.integer(-1);
        writer.number(.3);
        text(u"Arial");
        text(u"Label");
        writer.integer(3); // Earlier bitmap slot.
        writer.integer(2);
        for (const double value : {1., 2., 5., 6.}) writer.number(value);
        writer.integer(19);
        writer.integer(-1);
        writer.boolean(false);
        writer.boolean(true);
        writer.number(.25);
        writer.number(1.);
    }
}

void binary_sheet_objects() {
    for (const auto version : {29, 40, 41, 42, 52}) {
        auto data = dch_preamble(version, .755, 0, 1, 0);
        sheet_objects_bytes(data, version);
        data.bytes(after_block);
        detail::DchInput input(data.data());
        const auto head = input.preamble();
        const auto keys = input.page_connectors(head);
        ConversionReport report;
        (void)input.sheet_drawings(head, {&report});
        require(keys.size() == 2 && keys[0].key == 38 && keys[1].key == 45, "connector keys survive until routes are read");
        require(input.cursor().remaining() == 1 && input.cursor().take(1)[0] == after_block[0],
            "sheet drawings end at the net section");
        require(report.notices.size() == (version < 40 ? 0u : 1u),
            "modern text anchor normalization is reported");
        const auto document = input.rows().finish();
        auto drawing = document.root().child("Schematic");
        auto pages = drawing.child("Pages");
        auto target = pages.child("Page", 1);
        const auto connectors = drawing.child("PageConnectors");
        const auto connector = connectors.child("PageConnector");
        const auto missing = connectors.child("PageConnector", 1);
        require(connector.target("Sheet") == target && connector.integer("Number") == 0
            && connector.boolean("Connected") && missing.integer("Page") == 8
            && std::holds_alternative<UnresolvedReference>(missing.get("Sheet")),
            "page connector stores stable page identity or an explicit missing selector");
        require(connector.integer("BusNumber") == 4 && std::holds_alternative<UnresolvedReference>(connector.get("Bus")),
            "a connector prefix retains a bus selection until its collection is available");
        const auto shapes = drawing.child("Shapes");
        const auto text = shapes.child("Shape");
        const auto points = text.child("Points_New");
        require(text.target("Sheet") == target && text.integer("BitmapIndex") == -1 && points.child_count("pt") == 1
            && points.child("pt").number("X") == (version < 40 ? 5. : 1.),
            "sheet text retains the authoritative anchor");
        const auto picture = shapes.child("Shape", 1);
        require(picture.integer("BitmapIndex") == (version < 42 ? 3 : -1)
            && picture.child("Points_New").child_count("pt") == 2,
            "only legacy pictures keep their companion selector");
        target.move_to(pages, "Page", 0);
        require(connector.integer("Page") == 0 && text.integer("Page") == 0 && missing.integer("Page") == 8,
            "page moves update resolved objects and preserve unresolved keys");
        document.validate();
    }
}

void topology_bytes(wire::Writer& writer, bool duplicate) {
    const auto route = [&](bool bus, int key, std::array<int, 4> first, std::array<int, 4> second) {
        for (const int value : {first[1], second[1], first[2], second[2], first[3], second[3],
                                1, first[0], second[0], 123, 2, key}) writer.integer(value);
        if (!bus) writer.boolean(false);
        writer.integer(2);
        writer.number(1.);
        writer.number(2.);
        writer.integer(1);
        writer.number(1.);
        writer.number(7.);
        writer.integer(0);
        writer.boolean(true);
        writer.integer(4);
        if (!bus) {
            writer.boolean(false);
            writer.integer(1);
        }
    };
    writer.integer(2); // Nets.
    for (const int key : {23, 70}) {
        for (bool flag : {true, true, false, false}) writer.boolean(flag);
        for (const int value : {key == 23 ? 17 : 127, key == 23 ? 1 : 4, key, 99}) writer.integer(value);
        writer.text(key == 23 ? u"Signal" : u"Return");
        writer.number(.3);
        writer.number(-1.);
        writer.integer(key == 23 ? 0 : 80); // Class position.
        writer.boolean(false);
        writer.integer(key == 23 ? 2 : 0); // Members.
        if (key == 23) {
            writer.integer(37);
            writer.integer(0);
            writer.integer(duplicate ? 37 : 910);
            writer.integer(0);
        }
        writer.integer(key == 23 ? 3 : 0);
        if (key == 23) {
            route(false, 17, {0, 37, 0, -1}, {-1, 78, 0, 33});
            route(false, 18, {1, 17, 99, 301}, {1, 741, 1, -1});
            route(false, 19, {3, 26, 1, 9}, {-1, -1, -1, -1});
        }
        writer.boolean(false);
        writer.boolean(true);
        writer.color(0x112233);
    }
    writer.integer(2); // Buses.
    writer.boolean(true);
    writer.boolean(false);
    for (const int value : {27, 9, 9, 0, 0}) writer.integer(value);
    writer.text(u"Signal bus");
    writer.integer(2);
    writer.integer(23);
    writer.integer(92);
    writer.integer(2);
    route(true, 26, {4, 38, 0, -1}, {5, -1, -1, -1});
    route(true, 27, {2, 26, 1, 9}, {0, -1, -1, -1});
    writer.boolean(true);
    writer.integer(1);
    writer.integer(16);
    writer.boolean(true);
    writer.boolean(false);
    for (const int value : {-1, -1, 4, 0, 0}) writer.integer(value);
    writer.text(u"Other bus");
    writer.integer(0); // Members.
    writer.integer(1);
    route(true, 45, duplicate ? std::array{4, 38, 0, -1} : std::array{0, -1, -1, -1}, {0, -1, -1, -1});
    writer.boolean(false);
    writer.integer(0); // Assigned numbers.
    writer.integer(2); // Groups.
    for (const int key : {4, 8}) {
        writer.boolean(true);
        writer.boolean(false);
        writer.integer(key);
        writer.number(2.5);
        writer.number(16.25);
    }
}

void binary_topology() {
    for (const bool duplicate : {false, true}) {
        auto bytes = dch_preamble(52, .755);
        placed_symbol_bytes(bytes, 52);
        footprint_bytes(bytes, 52);
        sheet_objects_bytes(bytes, 52);
        topology_bytes(bytes, duplicate);
        bytes.bytes(after_block);
        detail::DchInput input(bytes.data());
        const auto head = input.preamble();
        const std::array placed{input.placed_symbol(head)};
        (void)input.placed_footprint(placed[0].part);
        const auto connectors = input.page_connectors(head);
        const auto drawings = input.sheet_drawings(head);
        input.rows().update("SheetDrawing", drawings[0].object,
            {{"NetLabelTarget", std::int64_t{23}}, {"BusLabelTarget", std::int64_t{9}}});
        input.rows().update("SheetDrawing", drawings[1].object, {{"NetLabelTarget", std::int64_t{23}}});
        const auto source = input.topology(head, placed, connectors, drawings);
        require(source.nets.size() == 2 && source.nets.front().key == 23 && source.buses.front().key == 9
            && input.cursor().remaining() == 1 && input.cursor().take(1)[0] == after_block[0],
            "topology consumes every base group and stops at the page layout");
        const auto document = input.rows().finish();
        auto schematic = document.root().child("Schematic");
        auto nets = schematic.child("Nets");
        auto net = nets.child("Net");
        const auto pin = schematic.child("Components").child("Part").child("Pins").child("Pin");
        const auto members = net.child("Parts");
        require(members.child("pt").target("Pin") == pin && members.child("pt").integer("PartIndex") == 0,
            "saved component key resolves to the pin's current owner");
        if (duplicate) {
            auto duplicate_member = members.child("pt", 1);
            require(duplicate_member.target("Pin") == pin, "both imported membership declarations remain inspectable");
            rejects<ReferenceError>([&] { (void)pin.target("Net"); });
            duplicate_member.erase();
        } else {
            require(members.child("pt", 1).integer("PartIndex") == 910
                && std::holds_alternative<UnresolvedReference>(members.child("pt", 1).get("Pin"))
                && std::holds_alternative<Null>(pin.get("UnconfirmedNet")),
                "unknown member is explicit and agreeing pin claims are consolidated");
        }
        require(pin.target("Net") == net && nets.child("Net", 1).integer("NetClass") == 80,
            "primary pin ownership and unavailable net classes");
        const auto route = net.child("Lines").child("Line");
        auto bus = schematic.child("Buses").child("Bus");
        const auto bus_member = bus.child("Nets").child("pt");
        auto label = schematic.child("Shapes").child("Shape");
        const auto picture = schematic.child("Shapes").child("Shape", 1);
        require(label.target("NetLabelTarget") == net && label.target("BusLabelTarget") == bus
            && picture.integer("RelatedNet") == 23, "active net and bus labels use saved identities while other drawings keep literal codes");
        rejects<ReferenceError>([&] { label.set("Type", std::int64_t{1}); });
        require(label.integer("Type") == 10, "an attached label needs explicit unlinking before changing its drawing type");
        require(route.integer("NetNumber") == 0 && route.child("Points").child("pt", 1).number("Y") == 7.
            && bus_member.target("Net") == net && bus.child("Nets").child("pt", 1).integer("NetIndex") == 92,
            "wire coordinates and bus membership use the current graph");
        const auto join = net.child("Lines").child("Line", 1);
        const auto branch = net.child("Lines").child("Line", 2);
        const auto vertices = route.child("Points");
        auto other_net = nets.child("Net", 1);
        require(net.target("ActiveRoute") == vertices.child("pt", 1) && net.integer("ActiveLine") == 0
            && net.integer("ActivePoint") == 1 && other_net.integer("ActiveLine") == 127
            && other_net.integer("ActivePoint") == 4
            && std::holds_alternative<UnresolvedReference>(other_net.get("ActiveRoute")),
            "route selections use sparse keys and preserve missing selections");
        rejects<ReferenceError>([&] { other_net.set("ActiveRoute", route); });
        require(route.target("Endpoint1") == pin && route.integer("Connect1") == 0
            && route.integer("Connect2") == -1 && route.integer("Number") == 0,
            "pin links project current positions and discard free endpoint selectors");
        require(join.target("SegmentStart1") == vertices.child("pt")
            && join.target("Endpoint1") == vertices.child("pt", 1) && join.integer("ConnectL1") == 1
            && join.integer("Connect2") == 741 && std::holds_alternative<UnresolvedReference>(join.get("Endpoint2")),
            "segment joins bind adjacent identities, clamp a known index and retain missing keys");
        auto buses = bus.child("Lines");
        const auto port_wire = buses.child("Line");
        auto other_bus = schematic.child("Buses").child("Bus", 1);
        auto other_wire = other_bus.child("Lines").child("Line");
        auto port = schematic.child("PageConnectors").child("PageConnector");
        auto independent = schematic.child("PageConnectors").child("PageConnector", 1);
        require(independent.target("UnattachedBus") == other_bus && independent.target("Bus") == other_bus
            && independent.integer("BusNumber") == 1, "an unattached connector can name a bus by its saved key");
        if (duplicate) {
            require(std::holds_alternative<UnresolvedReference>(port.get("Bus")) && port.integer("BusNumber") == -1,
                "contradictory imported bus attachments remain inspectable");
            other_wire.set("Endpoint1", Null{});
        } else rejects<ReferenceError>([&] { other_wire.set("Endpoint1", port); });
        require(port.target("Bus") == bus && port.integer("BusNumber") == 0 && !port.target("UnattachedBus"),
            "explicit wire attachment takes precedence over the contradictory saved reverse key");
        rejects<ReferenceError>([&] { port.set("UnattachedBus", other_bus); });
        rejects<ReferenceError>([&] { other_wire.set("Endpoint1", independent); });
        independent.set("UnattachedBus", Null{});
        other_wire.set("Endpoint1", independent);
        require(independent.target("Bus") == other_bus && !independent.target("UnattachedBus"),
            "the connector follows newly attached wires after its assignment is released");
        auto selected_bus_wire = buses.child("Line", 1);
        require(bus.target("ActiveRoute") == selected_bus_wire && bus.integer("ActiveLine") == 1
            && bus.integer("ActivePoint") == 9, "an unavailable point keeps its wire identity and point selector");
        rejects<ReferenceError>([&] { selected_bus_wire.erase(); });
        require(branch.target("Endpoint1") == port_wire.child("Points").child("pt", 1)
            && port_wire.target("Endpoint1") == schematic.child("PageConnectors").child("PageConnector")
            && port_wire.integer("ConnectMode2") == 5
            && buses.child("Line", 1).target("Endpoint1") == port_wire.child("Points").child("pt", 1),
            "bus segment and connector links use the same vertex and port identities");
        auto group_collection = schematic.child("Groups");
        auto group = group_collection.child("Group");
        require(route.target("GroupRef") == group && route.integer("Group") == 0, "group keys resolve to ordered group identities");
        group.move_to(group_collection, "Group", 1);
        require(route.integer("Group") == 1 && route.target("GroupRef") == group, "group reordering preserves identity");
        rejects<ReferenceError>([&] {
            auto points = route.child("Points");
            (void)points.add("pt", {"WirePoint", {{"X", 2.}, {"Y", 2.}, {"Dir", std::int64_t{0}}}, {}}, 1);
        });
        require(vertices.child_count("pt") == 2, "an insertion which splits an attached segment is atomic");
        rejects<ReferenceError>([&] { schematic::assign_net(pin, nets.child("Net", 1)); });
        auto target_wire = route;
        target_wire.move_to(net.child("Lines"), "Line", 2);
        require(join.integer("Connect1") == 2 && join.target("Endpoint1") == vertices.child("pt", 1),
            "route reordering updates the selector projection and preserves the segment");
        net.move_to(nets, "Net", 1);
        require(route.integer("NetNumber") == 1 && bus_member.integer("NetIndex") == 1
            && pin.integer("NetNumber") == 1 && bus.child("Lines").child("Line").integer("BusNumber") == 0
            && label.integer("RelatedNet") == 1 && label.target("NetLabelTarget") == net,
            "net reordering updates route, member, pin and label projections");
        auto selected_point = vertices.child("pt", 1);
        selected_point.move_to(vertices, "pt", 0);
        require(net.target("ActiveRoute") == selected_point && net.integer("ActiveLine") == 2
            && net.integer("ActivePoint") == 0, "the active route projection follows the current wire and vertex order");
        other_bus.move_to(schematic.child("Buses"), "Bus", 0);
        require(port.integer("BusNumber") == 1 && independent.integer("BusNumber") == 0,
            "reverse bus ownership follows current bus ordering");
        document.validate();
    }
}

void imported_net_route_style() {
    // Repair selected unresolved fields on a synthetic design to exercise both
    // the import deferral and the resolved, transitive visibility calculation.
    for (const auto& options : {std::array{false, false}, std::array{true, false}, std::array{true, true}}) {
        const auto [hide_power, connected] = options;
        auto bytes = dch_preamble(52, 1.);
        placed_symbol_bytes(bytes, 52);
        footprint_bytes(bytes, 52);
        sheet_objects_bytes(bytes, 52);
        topology_bytes(bytes, false);
        detail::DchInput input(bytes.data());
        const auto head = input.preamble();
        const std::array placed{input.placed_symbol(head)};
        (void)input.placed_footprint(placed.front().part);
        const auto ports = input.page_connectors(head);
        const auto drawings = input.sheet_drawings(head);
        (void)input.topology(head, placed, ports, drawings);
        auto document = input.finish_records();
        auto schematic = document.root().child("Schematic");
        auto part = schematic.child("Components").child("Part");
        auto net = schematic.child("Nets").child("Net");
        auto lines = net.child("Lines");
        auto seed = lines.child("Line");
        auto joined = lines.child("Line", 1);
        auto branch = lines.child("Line", 2);
        auto direction = seed.child("Points").child("pt", 1);
        part.set("Type", std::int64_t{1});
        schematic.set("HidePower", hide_power);
        seed.set("Hidden", !hide_power);
        if (connected) {
            part.update({{"X", 0.}, {"Y", 0.}});
            auto pin = part.child("Pins").child("Pin");
            pin.update({{"X", 1.}, {"Y", 2.}, {"Length", 0.}});
            auto other_net = schematic.child("Nets").child("Net", 1);
            other_net.set("Class", schematic.child("NetClasses").child("NetClass"));
            auto label = schematic.child("Shapes").child("Shape");
            label.set("RelatedNet", std::int64_t{-1});
            net.child("Parts").child("pt", 1).erase();
            auto bus_member = schematic.child("Buses").child("Bus").child("Nets").child("pt", 1);
            bus_member.set("Net", other_net);
            auto port = schematic.child("PageConnectors").child("PageConnector", 1);
            port.set("Sheet", schematic.child("Pages").child("Page"));
            joined.set("Endpoint2", Null{});
            const auto host = joined.child("Points");
            branch.update({{"Endpoint1", host.child("pt", 1)}, {"SegmentStart1", host.child("pt")}});
        }
        ConversionReport report;
        detail::modernize_imported_net_routes(schematic, "dch", {&report});
        require(direction.integer("Dir") == (connected ? 1 : 0), "two-point axes require consistent routing");
        require(seed.boolean("Hidden") == connected && joined.boolean("Hidden") == connected
            && branch.boolean("Hidden") == connected,
            "visibility clears stale flags, defers on unknown attachments, and follows transitive wire identities");
        require(!report.notices.empty() && report.notices.front().severity == (connected ? Severity::info : Severity::warning),
            "axis normalization and deferral report the observed outcome");
        document.validate();
    }
}

RecordInit route(std::initializer_list<std::array<int, 3>> vertices) {
    RecordInit points{"WirePoints", {}, {}};
    for (const auto& [x, y, direction] : vertices)
        points.children.push_back({"pt", {"WirePoint", {{"X", double(x)}, {"Y", double(y)},
                                                        {"Dir", std::int64_t{direction}}}, {}}});
    return {"Wire", {{"Region", std::int64_t{0}}, {"Hidden", false}, {"Selected", false},
                     {"CanUnhide", false}, {"Arrows", std::int64_t{0}}}, {{"Points", std::move(points)}}};
}

void coalesce_edited_routes() {
    auto document = schematic::new_schematic();
    auto nets = document.root().child("Schematic").child("Nets");
    auto net = nets.add("Net", schematic::new_net(u"Signal"));
    auto lines = net.child("Lines");
    const auto host = lines.add("Line",
        route({{0, 0, -1}, {3, 0, 0}, {3, 0, 0}, {3, 0, 0}, {3, 0, 0}, {3, 0, 1}, {3, 0, 0}, {9, 0, 0}}));
    auto points = host.child("Points");
    const auto original = points.children("pt");
    const auto repeated = lines.add("Line", route({{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {9, 0, 0}}));
    const auto repeated_points = repeated.child("Points");
    const auto unmarked = repeated_points.child("pt", 2);
    auto branch = lines.add("Line", route({{3, 0, -1}, {3, 6, 1}}));
    branch.update({{"Endpoint1", original[3]}, {"SegmentStart1", original[2]}});
    net.set("ActiveRoute", original[4]);

    const auto unavailable = [](std::int64_t mode) {
        return UnresolvedReference{{{"Mode", mode}, {"Object", std::int64_t{99}}, {"Point", std::int64_t{1}}}};
    };
    auto disabled = nets.add("Net", schematic::new_net(u"Disabled"));
    disabled.set("Enabled", false);
    auto disabled_wire = disabled.child("Lines").add("Line", route({{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {9, 0, 0}}));
    disabled_wire.set("Endpoint1", unavailable(1));

    branch.set("Endpoint2", unavailable(1));
    rejects<ReferenceError>([&] { (void)schematic::coalesce_routes(document, true); });
    require(points.children("pt") == original && unmarked.parent() == repeated_points,
        "a local unresolved segment blocks all planned changes");
    branch.set("Endpoint2", unavailable(15));
    rejects<ReferenceError>([&] { (void)schematic::coalesce_routes(document, true); });
    require(points.children("pt") == original && unmarked.parent() == repeated_points,
        "an unknown endpoint domain blocks all planned changes");
    branch.set("Endpoint2", unavailable(0));

    const auto removed = schematic::coalesce_routes(document, true);
    require(removed.size() == 3 && removed[0].line == host && removed[0].point == original[1]
        && removed[0].position == 1 && removed[1].point == original[6] && removed[1].position == 6
        && removed[2].line == repeated && removed[2].point == unmarked && removed[2].position == 2,
        "removed records retain their identities and original document order");
    require(!removed[0].point.parent() && !removed[1].point.parent() && !unmarked.parent()
        && points.children("pt") == std::vector<Record>{original[0], original[2], original[3], original[4], original[5], original[7]},
        "endpoints, segment vertices, active point and directional mark stay attached");
    require(branch.target("Endpoint1") == original[3] && branch.target("SegmentStart1") == original[2]
        && branch.integer("ConnectL1") == 2 && net.target("ActiveRoute") == original[4] && net.integer("ActivePoint") == 3,
        "reference ordinals follow the retained point identities");
    require(branch.get("Endpoint2") == Value{unavailable(0)} && disabled_wire.get("Endpoint1") == Value{unavailable(1)}
        && disabled_wire.child("Points").child_count("pt") == 4 && schematic::coalesce_routes(document, true).empty(),
        "unrelated unresolved references and disabled nets retain their data");
    document.validate();

    auto recovered = removed[2].point;
    recovered.move_to(repeated_points, "pt", removed[2].position);
    require(recovered.parent() == repeated_points && recovered.ordinal() == 2,
        "removed handles remain usable for undo");
    rejects<ReferenceError>([&] { (void)schematic::coalesce_routes(document); });
    require(recovered.parent() == repeated_points, "a later affected net blocks earlier planned changes");
    disabled_wire.set("Endpoint1", Null{});
    require(schematic::coalesce_routes(document).size() == 2, "default cleanup also covers disabled nets");
    document.validate();
}

void compact_asc_records() {
    auto document = schematic::new_schematic();
    auto design = document.root().child("Schematic");
    const auto sheet = design.child("Pages").child("Page");
    auto parts = design.child("Components");
    auto inactive_part = parts.add("Part", schematic::new_part(sheet, u"Unused", u"U1"));
    inactive_part.set("Enabled", false);
    auto part = parts.add("Part", schematic::new_part(sheet, u"Sensor", u"U2"));
    auto pins = part.child("Pins");
    auto inactive_pin = pins.add("Pin", schematic::new_pin());
    inactive_pin.set("Enabled", false);
    auto pin = pins.add("Pin", schematic::new_pin());
    pin.set("Length", 0.);
    auto spare_pin = pins.add("Pin", schematic::new_pin());
    auto drawings = part.child("Shapes");
    auto vacancy = drawings.add("Shape", detail::default_schematic_drawing());
    vacancy.update({{"Enabled", false}, {"Type", std::int64_t{0}}});
    design.set_member("ShowRefDes_Global", 0, std::int64_t{2});
    design.set_member("ShowValue_Global", 0, std::int64_t{2});

    auto pattern = part.child("Pattern");
    auto pads = pattern.child("Pads");
    (void)pads.add("Pad", detail::default_schematic_pad());
    auto inactive_pad = pads.add("Pad", detail::default_schematic_pad());
    inactive_pad.update({{"StringNumber", u"Unused"}, {"Number_New", std::int64_t{-1}}});
    auto pad = pads.add("Pad", detail::default_schematic_pad());
    pad.update({{"StringNumber", u"2"}, {"Number_New", Null{}}, {"PadWidth_New", 2.}, {"PadHeight_New", 2.}});
    (void)pads.add("Pad", detail::default_schematic_pad());
    pin.set("Pad", pad);
    auto local = pattern.child("InternalConnections");
    (void)local.add("IntCon", {"InternalConnection", {{"Pad1", pad}, {"Pad2", pad}}, {}});

    const std::int64_t zero = 0;
    auto dimensions = pattern.child("Dimensions");
    (void)dimensions.add("Dimension", {"Dimension", {{"Enabled", true}, {"Locked", false}, {"Type", zero},
        {"Attachment1", pad}, {"Anchor1", zero}, {"Anchor2", Null{}},
        {"Layer", zero}, {"X1", 0.}, {"Y1", 0.}, {"X2", 1.}, {"Y2", 0.},
        {"XD", 0.}, {"YD", 1.}, {"ArrowSize", 1.}, {"Units", zero}, {"VectorFont", true}, {"FontName", u""},
        {"FontSize", 2.}, {"FontScale", 1.}, {"FontWidth", -1.}, {"ShowUnits", true}, {"Angle", 0.},
        {"ExternalRadius", zero}, {"PointerMode", zero}, {"PointerText", u"width"}}, {}});

    auto nets = design.child("Nets");
    auto inactive_net = nets.add("Net", schematic::new_net(u"Unused"));
    inactive_net.set("Enabled", false);
    schematic::assign_net(spare_pin, inactive_net);
    auto net = nets.add("Net", schematic::new_net(u"Signal"));
    schematic::assign_net(pin, net);
    auto lines = net.child("Lines");
    auto wire = lines.add("Line", route({{0, 0, -1}, {0, 10, 1}}));
    wire.set("Endpoint1", pin);

    const auto before = schematic::write_dch(document);
    schematic::AscOutputContext context;
    ConversionReport report;
    context.diagnostics.report = &report;
    const auto ascii = schematic::write_asc(document, context);
    const auto reopened = schematic::read_asc(ascii);
    const auto result = reopened.root().child("Schematic");
    const auto kept_parts = result.child("Components");
    const auto kept_part = kept_parts.child("Part");
    const auto kept_pin = kept_part.child("Pins").child("Pin");
    const auto kept_net = result.child("Nets").child("Net");
    require(kept_parts.child_count("Part") == 1 && kept_part.child("Pins").child_count("Pin") == 2
        && kept_part.child("Shapes").child_count("Shape") == 0 && result.child("Nets").child_count("Net") == 1
        && std::holds_alternative<Null>(kept_part.child("Pins").child("Pin", 1).get("Net"))
        && kept_net.child("Parts").child("pt").target("Pin") == kept_pin
        && kept_net.child("Lines").child("Line").target("Endpoint1") == kept_pin,
        "ASC compacts disabled placements, pins and nets while routing and membership keep their pin");
    const auto kept_pattern = kept_part.child("Pattern");
    const auto kept_pads = kept_pattern.child("Pads");
    const auto kept_pad = kept_pads.child("Pad", 1);
    const auto kept_dimension = kept_pattern.child("Dimensions").child("Dimension");
    require(kept_pads.child_count("Pad") == 3 && kept_pad.integer("Number_New") == 1
        && kept_pin.target("Pad") == kept_pad
        && kept_dimension.target("Attachment1") == kept_pad
        && kept_pattern.child("InternalConnections").child("IntCon").target("Pad1") == kept_pad,
        "ASC compacts pads using the same current identity for pins, dimensions and pad links");
    require(kept_dimension.get("FontMono") == Value{false}, "ASC dimensions without a font flag use proportional text");
    auto with_font = ascii;
    const auto dimension_start = with_font.find(u"(Dimension\n");
    require(dimension_start != std::u16string::npos, "the ASC fixture includes a dimension");
    with_font.insert(dimension_start + std::u16string_view{u"(Dimension"}.size(), u" (FontMono \"Y\")");
    const auto explicit_font = schematic::read_asc(with_font);
    require(explicit_font.root().child("Schematic").child("Components").child("Part").child("Pattern")
                .child("Dimensions").child("Dimension").get("FontMono") == Value{true},
        "ASC reading retains an explicit monospaced dimension font");
    require(schematic::write_dch(document) == before && schematic::write_asc(reopened, context) == ascii,
        "ASC compaction preserves the source and stabilizes after reopening");
    require(std::ranges::any_of(report.notices, [](const auto& notice) {
        return notice.rule == "inactive-empty-drawings" && notice.severity == Severity::info && notice.paths.size() == 1;
    }) && std::ranges::any_of(report.notices, [](const auto& notice) {
        return notice.rule == "inactive-records" && notice.severity == Severity::warning && notice.paths.size() == 4;
    }), "ASC reports removed content separately from an empty inactive drawing");

    schematic::DchOutputContext dch_context;
    dch_context.compact_inactive = true;
    dch_context.diagnostics.report = &report;
    report.clear();
    const auto binary = schematic::write_dch(document, dch_context);
    const auto binary_document = schematic::read_dch(binary);
    const auto binary_design = binary_document.root().child("Schematic");
    const auto binary_part = binary_design.child("Components").child("Part");
    const auto binary_pin = binary_part.child("Pins").child("Pin");
    const auto binary_pattern = binary_part.child("Pattern");
    const auto binary_pad = binary_pattern.child("Pads").child("Pad", 1);
    const auto binary_net = binary_design.child("Nets").child("Net");
    require(binary_design.child("Components").child_count("Part") == 1 && binary_design.child("Nets").child_count("Net") == 1
        && binary_pattern.child("Pads").child_count("Pad") == 3 && binary_part.child("Pins").child_count("Pin") == 2
        && binary_pin.target("Pad") == binary_pad && binary_pattern.child("Dimensions").child("Dimension").target("Attachment1") == binary_pad
        && binary_pattern.child("InternalConnections").child("IntCon").target("Pad1") == binary_pad
        && binary_net.child("Lines").child("Line").target("Endpoint1") == binary_pin
        && !binary_part.child("Pins").child("Pin", 1).target("Net")
        && schematic::write_dch(document) == before && schematic::write_dch(binary_document, dch_context) == binary,
        "DCH compacts positions coherently through all extension blocks");

    pin.set("Pad", inactive_pad);
    rejects<ReferenceError>([&] { (void)schematic::write_asc(document, context); });
    rejects<ReferenceError>([&] { (void)schematic::write_dch(document, dch_context); });
    require(pin.target("Pad") == inactive_pad, "rejecting an unsafe omission leaves the live assignment in place");
}

void imported_route_vertices() {
    auto document = schematic::new_schematic();
    const auto drawing = document.root().child("Schematic");
    auto nets = drawing.child("Nets");
    auto net = nets.add("Net", schematic::new_net(u"Signal"));
    auto lines = net.child("Lines");
    const auto host = lines.add("Line", route({{0, 0, 0}, {0, 0, 1}, {0, 0, 0}, {10, 0, 0}}));
    const auto host_points = host.child("Points");
    const auto old_handle = host_points.child("pt", 1);
    const auto anchor = host_points.child("pt", 2);
    const auto end = host_points.child("pt", 3);
    auto branch = lines.add("Line", route({{4, 0, -1}, {4, 10, 1}}));
    branch.update({{"Endpoint1", end}, {"SegmentStart1", anchor}});
    const auto repeated = lines.add("Line", route({{20, 0, -1}, {20, 0, 0}, {20, 0, 0}, {20, 0, 0}, {30, 0, 0}}));
    const auto selected = repeated.child("Points").child("pt", 2);
    net.set("ActiveRoute", selected);
    auto disabled = nets.add("Net", schematic::new_net(u"Disabled"));
    disabled.set("Enabled", false);
    const auto disabled_wire = disabled.child("Lines").add("Line", route({{0, 0, 0}, {0, 0, 0}, {10, 0, 0}}));

    ConversionReport report;
    detail::modernize_imported_net_routes(drawing, "dch", {&report});
    require(host_points.child_count("pt") == 3 && !old_handle.valid()
        && host_points.child("pt", 1) == anchor && anchor.integer("Dir") == 1
        && branch.target("SegmentStart1") == anchor && branch.target("Endpoint1") == end
        && branch.integer("ConnectL1") == 2, "redundant direction hints move to the retained segment anchor");
    require(repeated.child("Points").child_count("pt") == 3 && net.target("ActiveRoute") == selected
        && net.integer("ActivePoint") == 1 && disabled_wire.child("Points").child_count("pt") == 3,
        "coalescing preserves selected vertices and disabled geometry");
    document.validate();
    require(report.notices.size() == 1 && report.notices.front().severity == Severity::info,
        "coalescing and direction transfer are import modernization");
    report.clear();
    detail::modernize_imported_net_routes(drawing, "dch", {&report});
    require(report.notices.empty(), "running the vertex rules again leaves the normalized case stable");
}

void imported_coincident_host_junctions() {
    enum class OtherUse { none, active, dependent };
    for (const bool vertical : {false, true}) for (const bool reverse : {false, true})
        for (const auto other_use : {OtherUse::none, OtherUse::active, OtherUse::dependent}) {
            auto document = schematic::new_schematic();
            const auto drawing = document.root().child("Schematic");
            const auto page = drawing.child("Pages").child("Page");
            auto net = drawing.child("Nets").add("Net", schematic::new_net(u"Coincident host"));
            const auto part = drawing.child("Components").add("Part", schematic::new_part(page, u"Terminal", u"J1"));
            auto pin = part.child("Pins").add("Pin", schematic::new_pin());
            pin.update({{"X", vertical ? 0. : 10.}, {"Y", vertical ? 10. : 0.}, {"Length", 0.}});
            schematic::assign_net(pin, net);

            auto lines = net.child("Lines");
            auto host = lines.add("Line", vertical ? route({{10, 0, -1}, {10, 10, 1}, {10, 10, 0}, {10, 10, 0}})
                                                   : route({{0, 10, -1}, {10, 10, 0}, {10, 10, 0}, {10, 10, 1}}));
            host.set("Sheet", page);
            const auto host_points = host.child("Points").children("pt");
            auto branch = lines.add("Line", reverse
                ? (vertical ? route({{10, 10, -1}, {0, 10, 0}}) : route({{10, 10, -1}, {10, 0, 1}}))
                : (vertical ? route({{0, 10, -1}, {10, 10, 0}}) : route({{10, 0, -1}, {10, 10, 1}})));
            const auto endpoint = reverse ? "Endpoint1" : "Endpoint2";
            const auto pinned = reverse ? "Endpoint2" : "Endpoint1";
            const auto start = reverse ? "SegmentStart1" : "SegmentStart2";
            branch.update({{endpoint, host_points[2]}, {start, host_points[1]}, {pinned, pin}, {"Sheet", page}});

            if (other_use == OtherUse::active) net.set("ActiveRoute", host_points[2]);
            if (other_use == OtherUse::dependent) {
                auto lead = lines.add("Line", route({{10, 10, -1}, {16, 10, 0}}));
                lead.update({{"SegmentStart1", host_points[2]}, {"Endpoint1", host_points[3]}, {"Sheet", page}});
            }
            const auto points = branch.child("Points").children("pt");
            detail::modernize_imported_net_routes(drawing, "dch", {});
            const auto changed = other_use == OtherUse::none;
            require(branch.target(pinned) == pin && branch.target(endpoint) == host_points[changed ? 1 : 2]
                && branch.target(start) == host_points[changed ? 0 : 1], "a coincident selector follows the preceding leg at the same corner");
            require(host.child("Points").child_count("pt") == (changed ? 3u : 4u) && host_points[2].valid() != changed
                && branch.child("Points").children("pt") == points,
                "the unused copy can be removed while all branch geometry and other uses survive");
            if (other_use == OtherUse::active) require(net.target("ActiveRoute") == host_points[2], "retain the selected host handle");
            if (other_use == OtherUse::dependent)
                require(lines.child("Line", 2).target("SegmentStart1") == host_points[2], "retain the second branch's segment");
            ConversionReport report;
            detail::modernize_imported_net_routes(drawing, "dch", {&report});
            require(report.notices.empty(), "the coincident host repair is stable on another import");
            document.validate();
        }
}

void imported_overlapping_junctions() {
    for (const bool vertical : {false, true}) for (const bool select_duplicate : {false, true}) {
        auto document = schematic::new_schematic();
        const auto drawing = document.root().child("Schematic");
        auto nets = drawing.child("Nets");
        auto net = nets.add("Net", schematic::new_net(u"Overlap"));
        net.set("Enabled", !vertical); // The established overlap rule also runs on disabled nets.
        auto components = drawing.child("Components");
        const auto page = drawing.child("Pages").child("Page");
        const auto part = components.add("Part", schematic::new_part(page, u"Port", u"J1"));
        auto pins = part.child("Pins");
        auto pin = pins.add("Pin", schematic::new_pin());
        pin.update({{"X", vertical ? 0. : 10.}, {"Y", vertical ? 10. : 0.}, {"Length", 0.}});
        schematic::assign_net(pin, net);
        auto lines = net.child("Lines");
        const auto host = lines.add("Line", vertical ? route({{5, 3, -1}, {0, 3, 0}, {0, 0, 1}})
                                                       : route({{3, 5, -1}, {3, 0, 1}, {0, 0, 0}}));
        const auto host_points = host.child("Points");
        const auto previous = host_points.child("pt");
        const auto corner = host_points.child("pt", 1);
        const auto former_end = host_points.child("pt", 2);
        auto branch = lines.add("Line", vertical ? route({{0, 0, 0}, {0, 0, 0}, {0, 10, 1}})
                                                  : route({{0, 0, 0}, {0, 0, 0}, {10, 0, 0}}));
        branch.update({{"Endpoint1", former_end}, {"SegmentStart1", corner}, {"Endpoint2", pin}});
        const auto branch_points = branch.child("Points");
        const auto first = branch_points.child("pt");
        const auto duplicate = branch_points.child("pt", 1);
        const auto last = branch_points.child("pt", 2);
        const auto selection = select_duplicate ? duplicate : first;
        net.set("ActiveRoute", selection);

        ConversionReport report;
        detail::modernize_imported_net_routes(drawing, "dch", {&report});
        const bool shortened = vertical || !select_duplicate;
        require(branch.target("Endpoint1") == (shortened ? corner : former_end)
            && branch.target("SegmentStart1") == (shortened ? previous : corner)
            && branch.target("Endpoint2") == pin && branch_points.children("pt").back() == last,
            "overlap repair retargets the real host segment and preserves the pin endpoint");
        require(first.number(vertical ? "Y" : "X") == (shortened ? 3. : 0.)
            && branch_points.child_count("pt") == (shortened && !vertical ? 2u : 3u)
            && net.target("ActiveRoute") == selection && host_points.child_count("pt") == 3,
            "overlap repair preserves selections, host geometry and vertical direction handles");
        if (vertical) require(duplicate.integer("Dir") == 1 && duplicate.number("Y") == 3.,
            "vertical overlap keeps a coincident direction change");
        require(report.notices.size() == (shortened ? 1u : 0u), "overlap reports only an applied repair");
        report.clear();
        detail::modernize_imported_net_routes(drawing, "dch", {&report});
        require(report.notices.empty(), "overlap repair is stable when repeated");
        document.validate();
    }
}

void imported_overlaps_within_the_selected_segment() {
    enum class DependentLead { none, perpendicular, crosses_junction, ends_before_junction };
    for (const bool join_first : {false, true}) for (const auto lead : {DependentLead::none,
            DependentLead::perpendicular, DependentLead::crosses_junction, DependentLead::ends_before_junction})
        for (const bool leave_along_host : {false, true}) {
        auto document = schematic::new_schematic();
        const auto drawing = document.root().child("Schematic");
        auto net = drawing.child("Nets").add("Net", schematic::new_net(u"Overlap"));
        const auto page = drawing.child("Pages").child("Page");
        const auto part = drawing.child("Components").add("Part", schematic::new_part(page, u"Port", u"J1"));
        auto pin = part.child("Pins").add("Pin", schematic::new_pin());
        const auto pin_x = leave_along_host ? 10 : -10;
        pin.update({{"X", static_cast<double>(pin_x)}, {"Y", 0.}, {"Length", 0.}});
        schematic::assign_net(pin, net);
        auto lines = net.child("Lines");
        auto host = lines.add("Line", route({{0, 0, -1}, {3, 0, 0}}));
        host.set("Sheet", page);
        const auto host_start = host.child("Points").child("pt");
        const auto host_end = host.child("Points").child("pt", 1);
        auto branch = lines.add("Line", join_first ? route({{0, 0, 0}, {0, 0, 1}, {pin_x, 0, 0}})
                                                  : route({{pin_x, 0, -1}, {0, 0, 0}, {0, 0, 1}}));
        const auto joined = join_first ? "Endpoint1" : "Endpoint2";
        const auto other = join_first ? "Endpoint2" : "Endpoint1";
        const auto segment = join_first ? "SegmentStart1" : "SegmentStart2";
        branch.update({{joined, host_end}, {segment, host_start}, {other, pin}, {"Sheet", page}});
        const auto points = branch.child("Points");
        const auto handle = points.child("pt", 1);
        const auto end = points.child("pt", join_first ? 0 : 2);
        net.set("ActiveRoute", handle);
        if (lead != DependentLead::none) {
            const auto x = lead == DependentLead::perpendicular ? 0 : lead == DependentLead::crosses_junction ? 7 : 2;
            const auto y = lead == DependentLead::perpendicular ? 7 : 0;
            const auto peer = drawing.child("Components").add("Part", schematic::new_part(page, u"Peer", u"J2"));
            auto peer_pin = peer.child("Pins").add("Pin", schematic::new_pin());
            peer_pin.update({{"X", double(x)}, {"Y", double(y)}, {"Length", 0.}});
            schematic::assign_net(peer_pin, net);
            auto dependent = lines.add("Line", route({{0, 0, -1}, {x, y, int(y != 0)}}));
            dependent.update({{"Endpoint1", join_first ? handle : end},
                {"SegmentStart1", join_first ? end : handle}, {"Endpoint2", peer_pin}, {"Sheet", page}});
        }

        ConversionReport report;
        detail::modernize_imported_net_routes(drawing, "dch", {&report});
        const auto spans_join = lead == DependentLead::none || lead == DependentLead::crosses_junction;
        const auto expected = leave_along_host && spans_join ? 3. : 0.;
        require(end.number("X") == expected && handle.number("X") == expected,
            "an overlap can shorten when any dependent lead already traverses the new junction");
        require(branch.target(joined) == host_end && branch.target(segment) == host_start &&
                branch.target(other) == pin && net.target("ActiveRoute") == handle,
            "shortening an overlapping lead preserves its segment, pin and selected handle");
        require(points.child_count("pt") == 3 && host_start.number("X") == 0. && host_end.number("X") == 3.,
            "shortening the branch preserves the host and the bend direction handle");
        if (lead != DependentLead::none) {
            const auto dependent = lines.child("Line", 2);
            require(dependent.target("Endpoint1") == (join_first ? handle : end) &&
                    dependent.target("SegmentStart1") == (join_first ? end : handle) &&
                    dependent.child("Points").child("pt").number("X") == 0. &&
                    dependent.child("Points").child("pt").number("Y") == 0.,
                "shortening preserves the dependent lead's geometry and attachment");
        }
        report.clear();
        detail::modernize_imported_net_routes(drawing, "dch", {&report});
        require(report.notices.empty(), "a shortened overlap is stable on another import");
        document.validate();
    }
}

void imported_overlaps_at_the_host_corner() {
    for (const bool vertical : {false, true}) for (const bool selected : {false, true}) {
        auto document = schematic::new_schematic();
        const auto drawing = document.root().child("Schematic");
        auto net = drawing.child("Nets").add("Net", schematic::new_net(u"Corner"));
        const auto page = drawing.child("Pages").child("Page");
        const auto part = drawing.child("Components").add("Part", schematic::new_part(page, u"Port", u"J1"));
        auto pin = part.child("Pins").add("Pin", schematic::new_pin());
        pin.update({{"X", vertical ? 0. : 10.}, {"Y", vertical ? 10. : 0.}, {"Length", 0.}});
        schematic::assign_net(pin, net);
        auto lines = net.child("Lines");
        auto host = lines.add("Line", vertical ? route({{0, 0, -1}, {0, 3, 1}, {5, 3, 0}})
                                               : route({{0, 0, -1}, {3, 0, 0}, {3, 5, 1}}));
        host.set("Sheet", page);
        const auto host_points = host.child("Points");
        const auto corner = host_points.child("pt", 1);
        const auto continuation = host_points.child("pt", 2);
        auto branch = lines.add("Line", vertical ? route({{0, 10, -1}, {0, 0, 1}, {0, 0, 0}})
                                                 : route({{10, 0, -1}, {0, 0, 0}, {0, 0, 1}}));
        branch.update({{"Endpoint1", pin}, {"Endpoint2", corner},
            {"SegmentStart2", host_points.child("pt")}, {"Sheet", page}});
        const auto points = branch.child("Points");
        const auto handle = points.child("pt", 1);
        const auto end = points.child("pt", 2);
        if (selected) net.set("ActiveRoute", handle);

        ConversionReport report;
        detail::modernize_imported_net_routes(drawing, "dch", {&report});
        require(branch.target("Endpoint1") == pin && branch.target("Endpoint2") == continuation &&
                branch.target("SegmentStart2") == corner,
            "a shortened overlap ending at a corner selects the following host segment");
        require(end.number(vertical ? "Y" : "X") == 3. && end.integer("Dir") == (vertical ? 1 : 0) &&
                points.child_count("pt") == (selected ? 3u : 2u) &&
                (!selected || net.target("ActiveRoute") == handle),
            "the corner adopts the straight lead direction and retains an explicitly selected handle");
        require(host_points.child_count("pt") == 3 && corner.number(vertical ? "Y" : "X") == 3.,
            "the existing host corner and geometry stay fixed");

        report.clear();
        detail::modernize_imported_net_routes(drawing, "dch", {&report});
        require(report.notices.empty(), "the corner selector is stable through repeated import");
        document.validate();
    }
}

void imported_corner_handles() {
    for (const bool join_first : {false, true}) for (const bool selected : {false, true})
        for (const bool has_previous : {false, true}) {
            auto document = schematic::new_schematic();
            const auto drawing = document.root().child("Schematic");
            auto net = drawing.child("Nets").add("Net", schematic::new_net(u"Corner"));
            const auto page = drawing.child("Pages").child("Page");
            const auto part = drawing.child("Components").add("Part", schematic::new_part(page, u"Port", u"J1"));
            auto pin = part.child("Pins").add("Pin", schematic::new_pin());
            pin.update({{"X", -8.}, {"Y", 0.}, {"Length", 0.}});
            schematic::assign_net(pin, net);

            auto lines = net.child("Lines");
            const auto host = lines.add("Line", has_previous ? route({{0, 8, -1}, {0, 0, 1}, {0, 0, 0}, {20, 0, 0}})
                                                              : route({{0, 0, -1}, {20, 0, 0}}));
            const auto host_points = host.child("Points").children("pt");
            const auto corner = host_points[host_points.size() - 2];
            const auto end = host_points.back();
            auto branch = lines.add("Line", join_first ? route({{0, 0, 0}, {0, 0, 1}, {-8, 0, 0}})
                                                       : route({{-8, 0, -1}, {0, 0, 0}, {0, 0, 1}}));
            const auto joined = join_first ? "Endpoint1" : "Endpoint2";
            const auto other = join_first ? "Endpoint2" : "Endpoint1";
            const auto start = join_first ? "SegmentStart1" : "SegmentStart2";
            branch.update({{joined, end}, {start, corner}, {other, pin}});
            const auto points = branch.child("Points");
            const auto interior = points.child("pt", 1);
            if (selected) net.set("ActiveRoute", interior);

            ConversionReport report;
            detail::modernize_imported_net_routes(drawing, "dch", {&report});
            require(branch.target(joined) == (has_previous ? corner : end)
                && branch.target(start) == (has_previous ? host_points.front() : corner)
                && branch.target(other) == pin && host.child("Points").child_count("pt") == (has_previous ? 3u : 2u),
                "the selected segment changes only at an existing corner, with the same host and pin");
            require(points.child_count("pt") == (has_previous && !selected ? 2u : 3u)
                && (!selected || net.target("ActiveRoute") == interior),
                "only unreferenced redundant handles may be removed");
            if (has_previous) require(points.child("pt", 1).integer("Dir") == 0, "the handle follows the straight lead");
            require(report.notices.size() == (has_previous ? 1u : 0u), "reports reflect actual corner modernization");
            report.clear();
            detail::modernize_imported_net_routes(drawing, "dch", {&report});
            require(report.notices.empty(), "settled corner handles keep their references on another load pass");
            document.validate();
        }
}

void imported_corner_handles_on_covered_leads() {
    for (const bool vertical : {false, true}) for (const bool dependent : {false, true}) {
        auto document = schematic::new_schematic();
        const auto drawing = document.root().child("Schematic");
        auto net = drawing.child("Nets").add("Net", schematic::new_net(u"Covered lead"));
        const auto page = drawing.child("Pages").child("Page");
        const auto part = drawing.child("Components").add("Part", schematic::new_part(page, u"Port", u"J1"));
        auto pin = part.child("Pins").add("Pin", schematic::new_pin());
        pin.update({{"X", vertical ? 4. : -8.}, {"Y", vertical ? -8. : 4.}, {"Length", 0.}});
        schematic::assign_net(pin, net);
        auto lines = net.child("Lines");
        auto host = lines.add("Line", vertical ? route({{4, 3, -1}, {0, 3, 0}, {0, 7, 1}})
                                               : route({{3, 4, -1}, {3, 0, 1}, {7, 0, 0}}));
        host.set("Sheet", page);
        const auto host_points = host.child("Points").children("pt");
        auto branch = lines.add("Line", vertical ? route({{4, -8, -1}, {0, -8, 0}, {0, 7, 1}, {0, 7, 0}})
                                                 : route({{-8, 4, -1}, {-8, 0, 1}, {7, 0, 0}, {7, 0, 1}}));
        branch.update({{"Endpoint1", pin}, {"SegmentStart2", host_points[1]}, {"Endpoint2", host_points[2]}, {"Sheet", page}});
        const auto points = branch.child("Points").children("pt");
        net.set("ActiveRoute", points[2]);
        if (dependent) {
            auto lead = lines.add("Line", vertical ? route({{0, 7, -1}, {6, 7, 0}})
                                                   : route({{7, 0, -1}, {7, 6, 1}}));
            lead.update({{"SegmentStart1", points[2]}, {"Endpoint1", points[3]}, {"Sheet", page}});
        }

        ConversionReport report;
        detail::modernize_imported_net_routes(drawing, "dch", {&report});
        const auto axis = vertical ? "Y" : "X";
        require(branch.target("Endpoint1") == pin && branch.target("SegmentStart2") == host_points[dependent ? 1 : 0]
            && branch.target("Endpoint2") == host_points[dependent ? 2 : 1], "a covered lead joins the nearest existing host corner");
        require(points[2].number(axis) == (dependent ? 7. : 3.) && points[3].number(axis) == points[2].number(axis)
            && net.target("ActiveRoute") == points[2] && points[3].integer("Dir") == (dependent ? !vertical : vertical),
            "a selected branch handle is retained and a dependent branch keeps its geometry");
        require(host_points[1].number(axis) == 3. && host_points[2].number(axis) == 7., "the covered segment remains on the host");
        report.clear();
        detail::modernize_imported_net_routes(drawing, "dch", {&report});
        require(report.notices.empty(), "the overlap repair settles on the first load");
        document.validate();
    }
}

void short_junction_pin_checks_require_a_proposed_repair() {
    auto document = schematic::new_schematic();
    const auto drawing = document.root().child("Schematic");
    const auto page = drawing.child("Pages").child("Page");
    auto components = drawing.child("Components");
    auto nets = drawing.child("Nets");
    auto net = nets.add("Net", schematic::new_net(u"Branch"));
    const auto part = components.add("Part", schematic::new_part(page, u"Port", u"J1"));
    auto pins = part.child("Pins");
    auto pin = pins.add("Pin", schematic::new_pin());
    pin.update({{"X", -15.}, {"Y", 1.}, {"Length", 0.}});
    schematic::assign_net(pin, net);
    auto wires = net.child("Lines");
    auto host = wires.add("Line", route({{-10, 0, -1}, {10, 0, 0}}));
    host.set("Endpoint1", pin);
    const auto host_points = host.child("Points");
    auto branch = wires.add("Line", route({{0, 0, -1}, {0, 10, 1}}));
    const auto branch_points = branch.child("Points");
    branch.update({{"Endpoint1", host_points.child("pt", 1)}, {"SegmentStart1", host_points.child("pt")}});

    ConversionReport report;
    detail::modernize_imported_net_routes(drawing, "asc", {&report});
    require(report.notices.empty() && branch_points.child_count("pt") == 2 && host.target("Endpoint1") == pin,
        "a settled branch does not defer a repair because of its host pin coordinates");

    auto tail = branch_points.child("pt", 1);
    tail.set("X", 3.);
    detail::modernize_imported_net_routes(drawing, "asc", {&report});
    require(report.notices.size() == 1 && report.notices.front().rule == "route-normalization-deferred"
        && report.notices.front().severity == Severity::warning && tail.number("X") == 3.
        && branch.target("Endpoint1") == host_points.child("pt", 1),
        "a proposed junction change still defers when the host pin cannot be verified");
    document.validate();
}

void imported_short_junctions() {
    for (const bool reordered : {false, true}) {
        auto document = schematic::new_schematic();
        const auto drawing = document.root().child("Schematic");
        auto nets = drawing.child("Nets");
        auto net = nets.add("Net", schematic::new_net(u"Junction"));
        const auto page = drawing.child("Pages").child("Page");
        auto components = drawing.child("Components");
        const auto part = components.add("Part", schematic::new_part(page, u"Port", u"J1"));
        auto pins = part.child("Pins");
        auto fixed_branch = pins.add("Pin", schematic::new_pin());
        auto fixed_child = pins.add("Pin", schematic::new_pin());
        fixed_branch.update({{"X", 3.}, {"Y", 17.}, {"Length", 0.}});
        fixed_child.update({{"X", 12.}, {"Y", 12.}, {"Length", 0.}});
        schematic::assign_net(fixed_branch, net);
        schematic::assign_net(fixed_child, net);
        auto wires = net.child("Lines");
        const auto host = wires.add("Line", route({{-10, 0, -1}, {10, 0, 0}}));
        const auto host_points = host.child("Points");
        auto branch = wires.add("Line", route({{0, 0, -1}, {3, 17, 0}}));
        branch.update({{"Endpoint1", host_points.child("pt", 1)}, {"SegmentStart1", host_points.child("pt")},
                       {"Endpoint2", fixed_branch}});
        const auto branch_points = branch.child("Points");
        const auto branch_start = branch_points.child("pt");
        const auto branch_end = branch_points.child("pt", 1);
        auto child = wires.add("Line", route({{1, 8, 0}, {12, 12, 0}}));
        const auto child_points = child.child("Points");
        auto child_join = child_points.child("pt");
        const auto child_end = child_points.child("pt", 1);
        child_join.update({{"X", 1.5}, {"Y", 8.5}});
        child.update({{"Endpoint1", branch_end}, {"SegmentStart1", branch_start}, {"Endpoint2", fixed_child}});
        net.set("ActiveRoute", child_join);
        if (reordered) child.move_to(wires, "Line", 0);

        ConversionReport report;
        detail::modernize_imported_net_routes(drawing, "dch", {&report});
        require(branch_points.child_count("pt") == 3 && branch_points.child("pt") == branch_start
            && branch_points.child("pt", 2) == branch_end && branch_points.child("pt", 1).number("Y") == 17.
            && branch_points.child("pt", 1).number("X") == 0. && branch.target("Endpoint2") == fixed_branch,
            "the inserted bend keeps the original branch endpoints and pin");
        require(child_join.number("X") == 0. && child_join.number("Y") == 12.
            && child.target("SegmentStart1") == branch_start && child.target("Endpoint1") == branch_points.child("pt", 1)
            && child.target("Endpoint2") == fixed_child && child_points.child("pt", 1) == child_end
            && net.target("ActiveRoute") == child_join,
            "the dependent projects onto the settled branch regardless of wire order");
        require(report.notices.size() == 1 && report.notices.front().severity == Severity::info,
            "short-junction repairs report modernization");
        report.clear();
        detail::modernize_imported_net_routes(drawing, "dch", {&report});
        require(report.notices.empty(), "settled short junctions do not drift");
        document.validate();
    }

    auto document = schematic::new_schematic();
    const auto drawing = document.root().child("Schematic");
    auto nets = drawing.child("Nets");
    auto wire_collection = nets.add("Net", schematic::new_net(u"Cycle")).child("Lines");
    auto first = wire_collection.add("Line", route({{0, 0, -1}, {10, 0, 0}}));
    auto second = wire_collection.add("Line", route({{0, 0, -1}, {0, 10, 1}}));
    const auto first_points = first.child("Points");
    const auto second_points = second.child("Points");
    first.update({{"Endpoint1", second_points.child("pt", 1)}, {"SegmentStart1", second_points.child("pt")}});
    second.update({{"Endpoint1", first_points.child("pt", 1)}, {"SegmentStart1", first_points.child("pt")}});
    ConversionReport report;
    detail::modernize_imported_net_routes(drawing, "dch", {&report});
    require(report.notices.size() == 1 && report.notices.front().severity == Severity::warning
        && report.notices.front().message.find("cyclic") != std::string::npos
        && first_points.child_count("pt") == 2 && second_points.child_count("pt") == 2,
        "cyclic routes retain their geometry and report the deferred repair");
    detail::modernize_imported_net_routes(drawing, "dch", {&report, {}, "Second conversion"});
    require(report.notices.size() == 2 && report.notices.back().label == "Second conversion",
        "later imports keep their diagnostics when reusing a report");
    document.validate();
}

void canceled_bus_bytes(wire::Writer& out, bool retained_consumer, bool selected, bool standalone_owner) {
    out.integer(1); // Page connector.
    out.boolean(true);
    out.boolean(false);
    out.boolean(true);
    out.number(0.);
    out.number(0.);
    for (const int value : {1, standalone_owner ? 91 : -1, 81, 0, -1}) out.integer(value);
    out.text(u"Port");
    out.boolean(false);
    out.integer(0); // Sheet drawings.
    out.integer(0); // Nets.
    out.integer(3); // Buses.
    const auto bus = [&](bool enabled, int active, int key, std::u16string_view name, int wires) {
        out.boolean(enabled);
        out.boolean(false);
        for (const int value : {active, active < 0 ? -1 : 0, key, 0, 0}) out.integer(value);
        out.text(name);
        out.integer(0); // Net members.
        out.integer(wires);
    };
    const auto wire = [&](int key, int count, int first_mode, int first_target, int second_mode, int second_target) {
        for (const int value : {first_target, second_target, 1, 1, -1, -1, 1, first_mode, second_mode,
                                90, 0, key, count}) out.integer(value);
        for (int i = 0; i != count; ++i) {
            out.number(5. * i);
            out.number(static_cast<double>(key));
            out.integer(0);
        }
        out.boolean(false);
        out.integer(-1);
    };
    const auto numbers = [&](bool stale) {
        out.boolean(false);
        out.integer(stale ? 1 : 0);
        if (stale) out.integer(72);
    };
    bus(true, selected ? 7 : -1, 90, u"Surviving", 4);
    wire(1, 2, 0, -1, retained_consumer ? 2 : 0, retained_consumer ? 7 : -1);
    wire(7, 1, standalone_owner ? 0 : 4, standalone_owner ? -1 : 81, 2, 9);
    wire(9, 1, 0, -1, 2, 7);
    wire(15, 2, 0, -1, 2, 1);
    numbers(false);
    bus(true, 17, 91, u"Isolated", 1);
    wire(17, 1, 0, -1, 5, -1);
    numbers(true);
    bus(false, -1, 92, u"Disabled", 1);
    wire(23, 1, 0, -1, 0, -1);
    numbers(false);
    out.integer(0); // Groups.
}

void binary_canceled_buses() {
    for (const auto& options : {std::array{false, false, false}, std::array{true, false, false},
                               std::array{false, true, false}, std::array{false, false, true}}) {
        const auto [retained_consumer, selected, standalone_owner] = options;
        auto bytes = dch_preamble(52, 1., 0, 1, 0);
        canceled_bus_bytes(bytes, retained_consumer, selected, standalone_owner);
        detail::DchInput input(bytes.data());
        const auto head = input.preamble();
        const auto connectors = input.page_connectors(head);
        const auto drawings = input.sheet_drawings(head);
        ConversionReport report;
        const Diagnostics diagnostics{&report};
        (void)input.topology(head, {}, connectors, drawings, &diagnostics);
        const auto document = input.finish_records();
        const auto schematic = document.root().child("Schematic");
        const auto buses = schematic.child("Buses");
        const auto bus = buses.child("Bus");
        const auto routes = bus.child("Lines").children("Line");
        const auto port = schematic.child("PageConnectors").child("PageConnector");
        const bool protected_branches = retained_consumer || selected;
        require(routes.size() == (protected_branches ? 4u : 2u)
            && routes.back().target("Endpoint2") == routes.front().child("Points").child("pt", 1),
            "closed sets disappear without changing surviving segment identities");
        require(buses.child_count("Bus") == (standalone_owner ? 3u : 2u)
            && buses.children("Bus").back().text("Name") == u"Disabled",
            "isolated enabled buses disappear unless a connector references them");
        require(port.target("Bus") == (standalone_owner ? buses.child("Bus", 1) : bus)
            && static_cast<bool>(port.target("UnattachedBus")) == !protected_branches,
            "independent and rebound connector assignments survive cleanup");
        require(report.notices.size() == 1 && report.notices.front().rule == "bus-modernization"
            && report.notices.front().severity == Severity::info, "route cleanup produces an informational import notice");
        document.validate();
    }
}

void styled_cell_bytes(wire::Writer& out, int version, std::u16string_view text) {
    out.boolean(false);
    for (const auto value : {7, 1, 2}) out.integer(value);
    out.color(0x20ac);
    dch_text(out, version, text);
    dch_text(out, version, u"Test Font");
    for (const auto value : {1.25, 2.5, 10., 12.}) out.number(value);
    out.boolean(true);
    out.number(.25);
    out.number(1.5);
}

void binary_layout_and_settings() {
    for (const auto version : {29, 32, 39, 52}) {
        auto bytes = dch_preamble(version, 1., 0, 1, 0);
        const auto text = [&](std::u16string_view value) { dch_text(bytes, version, value); };
        bytes.integer(9); // Repeated framing count does not own the page array.
        for (int page = 0; page != 2; ++page) {
            for (const auto value : {300.5, 150.25, 1., 2., 3., 4.}) bytes.number(value);
            for (int block = 0; block != 6; ++block) {
                const auto occupied = page == 0 && block < 2;
                text(occupied ? u"Title" : u"");
                bytes.number(occupied ? 30. : 0.);
                bytes.number(occupied ? 9. : 0.);
                bytes.integer(occupied ? 2 : 0);
                bytes.integer(occupied ? 1 : 0);
                if (occupied) {
                    for (const auto value : {12., 18., 9.}) bytes.number(value);
                    bytes.integer(1);
                    for (const auto edge : {true, false, true, false}) bytes.boolean(edge);
                    bytes.integer(5);
                    for (const auto edge : {false, true, false, true}) bytes.boolean(edge);
                }
                bytes.integer(occupied ? 2 : 0);
                if (occupied) {
                    styled_cell_bytes(bytes, version, u"First");
                    styled_cell_bytes(bytes, version, u"  Heading  \n \n");
                }
            }
            bytes.boolean(true);
            for (const auto value : {6, 9, 1}) bytes.integer(value);
            text(u"Zone Font");
            bytes.integer(8);
            bytes.boolean(false);
            bytes.number(2.75);
            bytes.number(3.25);
            bytes.integer(17);
            bytes.integer(-9);
            bytes.number(page == 0 ? .002 : 1200.);
            bytes.number(.3);
            bytes.integer(7);
        }
        bytes.integer(1);
        bytes.boolean(true);
        bytes.boolean(false);
        for (const auto value : {2, 1, 8, 0, 71, 1}) bytes.integer(value);
        bytes.color(0x332211);
        for (const auto value : {42., 43., 1., 2., 3., 4.}) bytes.number(value);
        text(u"Default Font");
        text(u"Test Table");
        bytes.integer(1);
        bytes.number(6.25);
        bytes.integer(2);
        bytes.number(4.5);
        bytes.number(7.25);
        styled_cell_bytes(bytes, version, u"Cell 1");
        styled_cell_bytes(bytes, version, u"Cell 2");
        bytes.boolean(true);
        bytes.boolean(false);
        bytes.number(.5);
        bytes.number(1.25);
        bytes.boolean(true);
        bytes.number(2.125);
        bytes.boolean(true);
        bytes.color(0x998877);
        bytes.integer(3);
        bytes.integer(5);
        for (const auto flag : {false, false, true, true, false, true, false, false, true}) bytes.boolean(flag);
        for (const auto value : {.25, .5, .75, 1., 1.25}) bytes.number(value);
        for (const auto flag : {false, true, false, true, false, false, true}) bytes.boolean(flag);
        text(u"VCC*");
        text(u"GND*");
        if (version >= 30) bytes.boolean(false);
        bytes.bytes(after_block);

        detail::DchInput input(bytes.data());
        const auto head = input.preamble();
        const auto groups = input.rows().append("SchematicGroups", head.schematic, "Groups");
        const auto first_group = input.rows().append("SchematicGroup", groups, "Group",
            {{"Enabled", true}, {"Selected", false}, {"X", 0.}, {"Y", 0.}});
        (void)input.rows().append("SchematicGroup", groups, "Group",
            {{"Enabled", true}, {"Selected", false}, {"X", 2.}, {"Y", 3.}});
        detail::DchTopology topology;
        topology.groups.emplace(71, first_group);
        input.page_layouts(head);
        input.tables(head, topology);
        (void)input.settings(head);
        require(input.cursor().remaining() == 1 && input.cursor().take(1)[0] == after_block[0],
            "layout through base settings ends at the next block");
        auto document = input.rows().finish();
        const auto design = document.root().child("Schematic");
        const auto pages = design.child("Pages");
        auto first = pages.child("Page");
        auto second = pages.child("Page", 1);
        require(first.number("PageWidth") == 300.5 && first.number("PageScale") == .01
            && second.number("PageScale") == 1000. && first.integer("PageType") == 7
            && first.number("PageXPos") == (version < 36 ? 17. : 0.), "page layout owns zones and dimensions");
        const auto titles = first.child("TitleBlocks");
        const auto block = titles.child("TitleBlock");
        const auto cells = block.child("Cells");
        auto cell = cells.child("Cell");
        const auto contents = block.child("Contents");
        auto field = contents.child("Content", 1);
        require(cell.integer("FieldId") == 1 && cell.target("TitleFieldRef") == field
            && field.text("Text") == u"  Heading  " && field.number("LineSpacing") == 1.2
            && cells.child("Cell", 1).integer("Column") == 1
            && cells.child("Cell", 1).integer("FieldId") == 5, "title grid owns styled content and local field links");
        field.move_to(contents, "Content", 0);
        require(cell.integer("FieldId") == 0 && cell.target("TitleFieldRef") == field, "title fields follow reorder");
        rejects<ReferenceError>([&] { cell.set("TitleFieldRef", titles.child("TitleBlock", 1).child("Contents").child("Content")); });
        require(cell.target("TitleFieldRef") == field, "rejected cross-title field edit preserves the target");
        const auto table = design.child("Tables").child("Table");
        require(table.target("Sheet") == second && table.integer("Page") == 1 && table.integer("Group") == 0
            && table.child("Cells").child("Cell", 1).integer("Row") == 1
            && table.child("Cells").child("Cell", 1).text("Text") == u"Cell 2", "table grid and ownership");
        second.move_to(pages, "Page", 0);
        auto group = design.child("Groups").child("Group");
        group.move_to(design.child("Groups"), "Group", 1);
        require(table.integer("Page") == 0 && table.target("Sheet") == second
            && table.integer("Group") == 1 && table.target("GroupRef") == group, "table follows edition of page and group order");
        const auto settings = design.child("Settings");
        require(settings.boolean("UnitsMIL") && !settings.boolean("UnitsMM") && settings.integer("clAxis") == 0x998877
            && settings.boolean("ERC_PinSuperimpose") == (version == 29)
            && settings.number("GridSize") == (version < 39 ? 2.125 : 3.), "settings gates and units");
        document.validate();
    }
}

void binary_drawing_extensions() {
    constexpr int version = 52;
    auto writer = dch_preamble(version, 1.);
    placed_symbol_bytes(writer, version);
    footprint_bytes(writer, version);
    sheet_objects_bytes(writer, version);
    const auto text = [&](std::u16string_view value) { dch_text(writer, version, value); };
    const auto integers = [&](std::initializer_list<int> values) { for (const auto value : values) writer.integer(value); };
    const auto numbers = [&](std::initializer_list<double> values) { for (const auto value : values) writer.number(value); };
    const auto properties = [&](std::initializer_list<std::u16string_view> lines) {
        writer.number(1.5708);
        integers({1, 2, -1});
        writer.number(1.75);
        writer.integer(static_cast<std::int32_t>(lines.size()));
        for (const auto line : lines) text(line);
    };
    integers({1, 2, 7, 2, 1, 6, 0, 5, 1, 4, 2, 3});
    writer.integer(1);
    text(u"Rating"); text(u"Value"); integers({1, 8});
    writer.boolean(true); writer.integer(9); writer.boolean(false);
    for (const auto count : {5, 5, 4, 4, 4, 4}) {
        for (int i = 0; i != count; ++i) writer.integer(i == 1 ? 2 : 0);
        numbers({1.25, 2.25, -1.5708});
    }
    writer.boolean(true); writer.boolean(false);
    integers({2, 0});
    text(u"Sample body"); text(u"Drawing fixture"); text(u"");
    writer.boolean(false); writer.boolean(false); text(u"Example");
    numbers({.25, .5, .75});
    integers({1, 3}); // One terminal of type polygon.
    numbers({1., 2., 1.5708, 3., 4., 0.});
    writer.integer(3);
    numbers({1., 2., 4., 2., 3., 5.});
    integers({1, 2, 0, 1});
    numbers({.1, .2, 60., .1, .2, .3});
    writer.integer(1);
    numbers({1., 2., 3., 4.});
    writer.integer(0);
    writer.integer(0); // Boundary pad group placeholder.
    numbers({.125, -.5, 2.25, 3.25});
    writer.integer(0); // Pad terminals.
    numbers({75., .125, .25, .375});
    integers({0, 0}); // Pad paste segments.
    numbers({35., -21., 37., -19.}); // Physical positions, without a count.
    properties({u"Current body line 1", u"Current body line 2"});
    writer.boolean(true); writer.integer(0);
    integers({-1, 0});
    writer.integer(2);
    writer.boolean(true); writer.integer(5); numbers({.5, .75});
    writer.boolean(true); writer.integer(14); numbers({1., 2.});
    numbers({-1., 2., 3.}); writer.color(0x112233); writer.integer(2);
    writer.integer(-1); // Pin group.
    for (unsigned i = 0; i != 3; ++i) {
        properties({u"Current symbol"});
        writer.integer(-1);
        writer.boolean(i == 0);
        writer.boolean(i == 2);
    }
    properties({u"Current sheet"});
    properties({});
    writer.bytes(after_block);

    detail::DchInput input(writer.data());
    const auto head = input.preamble();
    const auto symbol = input.placed_symbol(head);
    const std::array footprints{input.placed_footprint(symbol.part)};
    (void)input.page_connectors(head);
    (void)input.sheet_drawings(head);
    (void)input.rows().append("Tables", head.schematic, "Tables");
    for (const auto page : head.pages) (void)input.rows().append("TitleBlocks", page, "TitleBlocks");
    input.drawing_extensions(head, footprints, {});
    require(input.cursor().remaining() == 1 && input.cursor().take(1)[0] == after_block[0], "drawing extension reaches the project fields");
    const auto document = input.rows().finish();
    const auto design = document.root().child("Schematic");
    require(design.child("ShowUserfield_Global").child("pt").text("Name") == u"Rating", "global marking row");
    const auto part = design.child("Components").child("Part");
    const auto style = std::get<Tuple>(part.get("ShowRefDes"));
    require(part.boolean("CustomMarkingFont") && part.number("MarkingFontSize") == 9.
        && std::get<double>(style.back()) == -std::numbers::pi / 2.
        && part.child("UserFields").child("UserField").number("Y") == 2.25, "current marking positions and angles");
    const auto pattern = part.child("Pattern");
    const auto terminal = pattern.child("PadTerminal");
    const auto drawing = pattern.child("Shapes").child("Shape");
    const auto lines = drawing.child("TextLine");
    require(pattern.integer("OriginCommon") == 1 && terminal.number("Angle") == std::numbers::pi / 2.
        && terminal.child("ShapePoints").child_count("pt") == 3
        && pattern.child("PadMask_TopSegments").child("pt").number("Y2") == 4., "current footprint authoring and pad details");
    require(drawing.child("Points_New").child("pt").number("X") == 35.
        && drawing.child("Points_New").child_count("pt") == 2
        && lines.child_count("pt") == 2 && lines.child("pt").text("Text") == u"Current body line 1"
        && drawing.boolean("AllLayers") && drawing.number("LineSpacing") == 1.75, "only current physical geometry and multiline text are stored");
    auto dimension = pattern.child("Dimensions").child("Dimension");
    const auto groups = pattern.child("Pattern_Groups");
    auto group = groups.child("pt");
    require(dimension.target("GroupRef") == group && dimension.integer("Group") == 0
        && drawing.integer("Group") == 0 && !drawing.target("GroupRef"),
        "dimension membership resolves while a boundary drawing keeps its literal code");
    group.move_to(groups, "pt", 1);
    require(dimension.target("GroupRef") == group && dimension.integer("Group") == 1 && group.integer("Id") == 5,
        "footprint membership follows group identity rather than its saved position");
    require(std::holds_alternative<UnresolvedReference>(dimension.get("Attachment1"))
        && dimension.integer("SubObject1") == 1 && dimension.integer("Point1") == 11,
        "modern dimensions preserve unavailable pad positions and fixed anchors");
    const auto pads = pattern.child("Pads");
    const auto pad = pads.child("Pad");
    require(pad.integer("Group") == -1 && !pad.target("GroupRef") && pad.number("PadCorner") == .125,
        "placed boundary pad group zero carries no membership, while pad geometry remains editable");
    pattern.child("InternalConnections").child("IntCon").set("Pad2", pad);
    dimension.update({{"Attachment1", pad}, {"Anchor1", std::int64_t{11}}});
    auto copy = pad.copy_to(pads, "Pad");
    copy.move_to(pads, "Pad", 0);
    require(dimension.target("Attachment1") == pad && dimension.integer("SubObject1") == 1,
        "dimension attachment follows the pad when reordered");
    const auto sheet = design.child("Shapes");
    require(sheet.child("Shape").child("TextLine").child("pt").text("Text") == u"Current sheet"
        && sheet.child("Shape", 1).child("TextLine").child_count("pt") == 0
        && part.child("Shapes").child("Shape").boolean("ShowPart"), "modern sheet and symbol text");
    document.validate();
}

void binary_project_extensions() {
    for (const auto version : {40, 41, 42, 43, 44, 45, 52}) {
        auto writer = dch_preamble(version, 1.);
        placed_symbol_bytes(writer, version);
        footprint_bytes(writer, version);
        sheet_objects_bytes(writer, version);
        const auto text = [&](std::u16string_view value) { dch_text(writer, version, value); };
        if (version >= 41) {
            writer.integer(9); writer.color(0x112233); writer.boolean(true);
            writer.integer(2); writer.integer(1);
        }
        if (version >= 42) {
            for (const auto name : {u"", u"Reference.png"}) {
                for (const auto value : {20., 25., .125}) writer.number(value);
                text(name); writer.boolean(true);
            }
            writer.boolean(true);
        }
        if (version >= 43) {
            for (const auto value : {u"Component", u"Maker", u"Pattern", u"Vendor", u"Item record", u"EUR"}) text(value);
            writer.integer(1);
            writer.integer(100);
            writer.number(1.25);
        }
        if (version >= 44) writer.boolean(true);
        if (version >= 45) {
            for (const auto value : {u"%library%/Item.eli", u"%models%/Item.step", u"",
                                     u"%images%/Reference.png", u"%library%", u"Board project"}) text(value);
        }
        writer.bytes(after_block);

        detail::DchInput input(writer.data());
        const auto head = input.preamble();
        const auto symbol = input.placed_symbol(head);
        (void)input.placed_footprint(symbol.part);
        (void)input.page_connectors(head);
        (void)input.sheet_drawings(head);
        const auto settings = input.rows().append("Settings", head.schematic, "Settings");
        const auto folders = input.rows().append("ProjectFolders", head.schematic, "ProjectLibs_Folders");
        (void)input.rows().append("LibraryPath", folders, "Folder", {{"Path", u"Library folder"}});
        input.project_extensions(head, settings, {}, 4);
        require(input.cursor().remaining() == 1 && input.cursor().take(1)[0] == after_block[0],
            "project extensions stop at simulation");
        const auto document = input.rows().finish();
        const auto owner = document.root().child("Schematic");
        const auto part = owner.child("Components").child("Part");
        const auto font = owner.child("Settings");
        require(font.number("PartFontSize") == (version >= 41 ? 9. : 4.)
            && font.boolean("UsePartFontColor") == (version >= 41)
            && part.child("Pins").child("Pin").number("PinNameRotate") == (version >= 41 ? 2. : 0.),
            "saved fonts take precedence over the legacy import default");
        const auto picture = owner.child("Shapes").child("Shape", 1);
        const auto model = part.child("Pattern").child("Model3D");
        require(picture.text("Picture_File") == (version >= 42 ? u"Reference.png" : u"")
            && picture.integer("BitmapIndex") == (version >= 42 ? -1 : 3)
            && model.boolean("KeepPins") == (version >= 42), "picture and placement properties follow their gate");
        const auto supplier = part.child("Suppliers");
        require(supplier.text("SourceLocator") == (version >= 43 ? u"Item record" : u"")
            && supplier.child("Prices").child_count("Quote") == (version >= 43 ? 1u : 0u)
            && supplier.has("MainSupplier") == (version >= 44), "supplier and optional preference use separate gates");
        require(part.text("LibPath_Variable") == (version >= 45 ? u"%library%/Item.eli" : u"Connectors")
            && model.text("Model3DFile_Variable") == (version >= 45 ? u"%models%/Item.step" : u"Footprint.step")
            && owner.child("ProjectLibs_Folders").child("Folder").text("VariablePath")
                == (version >= 45 ? u"%library%" : u"Library folder")
            && owner.text("ProjectDir") == (version >= 45 ? u"Board project" : u""), "current resources use saved paths and declared fallbacks");
        document.validate();
    }
}

void binary_simulation_and_recent_fields() {
    for (const auto version : {45, 46, 47, 48, 49, 50, 51, 52}) {
        auto writer = dch_preamble(version, 1.);
        placed_symbol_bytes(writer, version);
        footprint_bytes(writer, version);
        sheet_objects_bytes(writer, version);
        const auto text = [&](std::u16string_view value) { dch_text(writer, version, value); };
        const auto integers = [&](std::initializer_list<int> values) {
            for (const auto value : values) writer.integer(value);
        };
        if (version >= 46) {
            integers({257, 4});
            for (const auto& [kind, key] : {std::pair{0, 37}, {1, 71}, {9, 77}, {1, -1}}) {
                integers({kind, key});
                text(u"Display name");
                writer.boolean(true);
                writer.boolean(false);
                writer.color(0x010203);
            }
            writer.integer(1); text(u"Decade");
            writer.integer(12);
            for (int i = 0; i != 11; ++i) text(u"named expression");
            text(u"extra expression");
            integers({0, 0, 71});
            text(u"Ground label");
        }
        if (version >= 47) integers({700, 701});
        if (version >= 48) writer.integer(0);
        if (version >= 49) writer.integer(9);
        if (version >= 50) {
            writer.integer(2); text(u"25ns"); text(u"1ns");
            writer.boolean(false); writer.boolean(true); text(u"30"); text(u"28");
            text(u"1p"); text(u"2p"); writer.integer(31); writer.boolean(true);
            integers({110, 55}); writer.boolean(false);
            for (const auto value : {u"1e-3", u"1e-13", u"1e-3", u"1T", u"1u"}) text(value);
            writer.boolean(false);
            text(u"2e-14");
            integers({8, 12, 6000, 27, 3, 2});
            text(u"1"); text(u"2"); text(u"0.7");
        }
        if (version >= 51) { writer.boolean(false); writer.boolean(true); }
        if (version >= 52) {
            writer.number(7.125);
            for (const auto value : {8.125, 9.125, 10.125, 11.125, 12.125, 13.125, 14.125, 15.125, 16.125}) {
                writer.boolean(true);
                writer.number(value);
            }
            for (const auto value : {17.125, 18.125, 19.125, 20.125, 21.125}) writer.number(value);
        }
        const auto decode = [&](std::span<const std::uint8_t> bytes) {
            detail::DchInput input(bytes);
            const auto head = input.preamble();
            const std::array symbols{input.placed_symbol(head)};
            (void)input.placed_footprint(symbols[0].part);
            (void)input.page_connectors(head);
            (void)input.sheet_drawings(head);
            const auto nets = input.rows().append("Nets", head.schematic, "Nets");
            detail::DchTopology topology;
            topology.nets.push_back({input.rows().append("Net", nets, "Net", {{"Name", u"Signal"}}), 71});
            topology.nets.push_back({input.rows().append("Net", nets, "Net", {{"Name", u"Aux"}}), 72});
            (void)input.rows().append("Tables", head.schematic, "Tables");
            for (const auto page : head.pages) (void)input.rows().append("TitleBlocks", page, "TitleBlocks");
            const auto settings = input.rows().append("Settings", head.schematic, "Settings");
            const auto simulator = input.simulation(head, topology, symbols);
            input.recent_extensions(head, settings, simulator, topology, {});
            return input.finish_records();
        };
        auto document = decode(writer.data());
        const auto drawing = document.root().child("Schematic");
        const auto simulator = drawing.child("ssimulator");
        const auto signals = simulator.child("signals");
        auto nets = drawing.child("Nets");
        auto net = nets.child("Net");
        const auto part = drawing.child("Components").child("Part");
        const auto settings = drawing.child("Settings");
        require(net.integer("HiddenId") == (version >= 47 ? 700 : 0)
            && settings.number("NetNameFontSize") == (version >= 52 ? 19.125 : version >= 49 ? 9. : 4.),
            "late net bindings and label sizes have independent revision gates");
        if (version >= 46) {
            auto current = signals.child("signal");
            const auto voltage = signals.child("signal", 1);
            const auto unknown = signals.child("signal", 2);
            const auto inactive = signals.child("signal", 3);
            require(simulator.integer("tp") == 1 && simulator.target("GroundNet") == net
                && current.target("SignalTarget") == part && voltage.target("SignalTarget") == net
                && unknown.integer("signal_tp") == 9 && unknown.integer("signal_num") == 77
                && inactive.integer("signal_tp") == 1 && inactive.integer("signal_num") == -1,
                "simulation selections preserve kind, identity and unknown targets");
            net.move_to(nets, "Net", 1);
            require(simulator.integer("gndnum") == 1 && voltage.integer("signal_num") == 1
                && voltage.text("signal_display_name") == u"Display name", "simulation follows reordered net identities");
            current.set("SignalTarget", net);
            require(current.integer("signal_tp") == 1 && current.integer("signal_num") == 1, "retargeted signals derive their kind");
            rejects<ReferenceError>([&] {
                current.set("SignalTarget", UnresolvedReference{{{"Index", std::int64_t{9}}}});
            });
            require(simulator.child("sim_ac").text("Variation") == u"Decade" && !simulator.child("sim_ac").has("NumberOfPoints")
                && simulator.child("sim_dc").child("Item").text("Value") == u"extra expression", "simulator argument presence and overflow");
        } else require(!signals.child_count("signal") && simulator.child("sim_ac").text("Variation") == u"#",
            "old files receive authored simulator defaults");
        const auto digital = simulator.child("sim_digital");
        require(digital.text("StartTime") == (version >= 50 ? u"25ns" : u"#")
            && digital.has("StopTime") == (version < 50)
            && simulator.child("OptionsDC").integer("ConductanceSteps") == (version >= 50 ? 31 : 25),
            "advanced simulator supplies current options and partially present digital arguments");
        const auto pattern = part.child("Pattern");
        const auto shape = pattern.child("Shapes").child("Shape");
        require(shape.integer("PadId") == (version >= 48 ? 0 : -1)
            && (version < 48 || shape.target("Pad") == pattern.child("Pads").child("Pad")),
            "footprint drawing follows a current local pad");
        require(drawing.child("Shapes").child("Shape", 1).boolean("PictureFlipped") == (version >= 51)
            && part.child("Pins").child("Pin").boolean("NameFontMono") == (version >= 52)
            && part.child("Pins").child("Pin").number("NameFontSize") == (version >= 52 ? 8.125 : 8.),
            "the final picture and font values follow the revision");
        document.validate();
        auto extra_bytes = writer.data();
        extra_bytes.push_back(0xa5);
        rejects<wire::ReadError>([&] { (void)decode(extra_bytes); });
    }
}
}

int main() {
    try {
        placed_records();
        net_class_routing_dimensions();
        public_asc_output_version();
        pad_activity_follows_slot();
        hierarchy_edits();
        hierarchy_export_projection();
        multipart_export_projection();
        public_asc_input();
        asc_placed_pad_boundaries();
        asc_output_connectivity();
        binary_output_prefix();
        stable_binary_caption_geometry();
        net_members();
        bound_symbol_text_edits();
        projected_symbol_markings();
        stable_asc_generated_caption();
        stable_asc_marking_angles();
        asc_export_options();
        cache_prefix_edits();
        binary_prefix();
        binary_placed_symbol();
        legacy_label_text_envelope();
        legacy_label_font_context();
        binary_bound_text_storage();
        binary_placed_footprint();
        binary_sheet_objects();
        binary_topology();
        imported_net_route_style();
        compact_asc_records();
        coalesce_edited_routes();
        imported_route_vertices();
        imported_coincident_host_junctions();
        imported_overlapping_junctions();
        imported_overlaps_within_the_selected_segment();
        imported_overlaps_at_the_host_corner();
        imported_corner_handles();
        imported_corner_handles_on_covered_leads();
        short_junction_pin_checks_require_a_proposed_repair();
        imported_short_junctions();
        binary_canceled_buses();
        binary_layout_and_settings();
        binary_early_extensions();
        binary_library_cache();
        asc_library_cache();
        stable_asc_footprint_compatibility_points();
        stable_asc_footprint_at_rounded_pad_angle();
        legacy_symbol_geometry();
        legacy_embedded_library();
        stable_dch_grid_encoding();
        stable_dch_footprint_drawing_boundaries();
        binary_common_extensions();
        binary_drawing_extensions();
        binary_project_extensions();
        binary_simulation_and_recent_fields();
        std::cout << "Native schematic ownership and DCH section checks passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
