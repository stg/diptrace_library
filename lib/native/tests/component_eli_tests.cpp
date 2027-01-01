#include <diptrace/component.hpp>
#include <diptrace/detail/binary_footprint_input.hpp>
#include <diptrace/pattern.hpp>
#include <diptrace/wire.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <numbers>
#include <span>

namespace {
using namespace diptrace;

void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

std::vector<std::uint8_t> load(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    require(static_cast<bool>(input), "could not open ELI fixture");
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

Record first_component(const Document& document) {
    return document.root().child("Library").child("Components").child("Component");
}

void disabled_origin_pins_stay_unpositioned() {
    auto library = component::new_library();
    auto entries = library.root().child("Library").child("Components");
    auto entry = entries.add("Component", component::new_component(u"Coordinate control"));
    auto pins = entry.child("Parts").child("Part").child("Pins");
    const auto add = [&](const char16_t* name, geometry::Point position, bool enabled) {
        auto pin = pins.add("Pin", component::new_pin());
        pin.update({{"Name", std::u16string{name}}, {"Length", 2.}, {"X", position.x}, {"Y", position.y},
                    {"Enabled", enabled}});
    };
    add(u"Start", {-3., -4.}, true);
    add(u"End", {3., 4.}, true);
    add(u"Unpositioned", {0., 0.}, false);
    add(u"Authored position", {8., 6.}, false);

    auto binary = component::write_eli(library, {.version = 31});
    const auto displace = [&](std::u16string_view name, geometry::Point original, geometry::Point displaced) {
        wire::Writer signature;
        signature.number(original.x);
        signature.number(original.y);
        signature.number(2.);
        signature.text(name);
        const auto match = std::search(binary.begin(), binary.end(), signature.data().begin(), signature.data().end());
        require(match != binary.end(), "find the saved pin coordinates");
        require(std::search(std::next(match), binary.end(), signature.data().begin(), signature.data().end()) == binary.end(),
            "saved pin coordinates have one fixture match");
        wire::Writer replacement;
        replacement.number(displaced.x);
        replacement.number(displaced.y);
        std::copy(replacement.data().begin(), replacement.data().end(), match);
    };
    displace(u"Start", {-3., -4.}, {0., 0.});
    displace(u"End", {3., 4.}, {6., 8.});

    auto reopened = component::read_eli(binary);
    pins = first_component(reopened).child("Parts").child("Part").child("Pins");
    const auto coordinates = [](const Record& pin) { return geometry::Point{pin.number("X"), pin.number("Y")}; };
    require(coordinates(pins.child("Pin", 0)) == geometry::Point{-3., -4.}, "enabled zero is an authored position");
    require(coordinates(pins.child("Pin", 2)) == geometry::Point{0., 0.}, "disabled zero stays at zero on import");
    require(coordinates(pins.child("Pin", 3)) == geometry::Point{5., 2.}, "authored disabled position is centered");

    pins.child("Pin", 0).update({{"X", -2.}, {"Y", -2.}});
    pins.child("Pin", 1).update({{"X", 4.}, {"Y", 6.}});
    const auto check_saved = [&](const Document& saved) {
        const auto saved_pins = first_component(saved).child("Parts").child("Part").child("Pins");
        require(coordinates(saved_pins.child("Pin", 2)) == geometry::Point{0., 0.}, "disabled zero stays zero on save");
        require(coordinates(saved_pins.child("Pin", 3)) == geometry::Point{4., 0.}, "save retains the authored disabled position");
    };
    check_saved(component::read_eli(component::write_eli(reopened, {.version = 31})));
    check_saved(component::read_asc(component::write_asc(reopened)));
}

void stored_footprint_text_angles() {
    constexpr std::array stored{.5236, 1.5708, -3.1416, .5411, 3.1415};
    constexpr std::array expected{std::numbers::pi / 6, std::numbers::pi / 2, -std::numbers::pi, .5411, 3.1415};
    const auto compose = [&](Record shapes) {
        for (const auto angle : stored) {
            auto drawing = shapes.add("Shape", pattern::new_drawing(7));
            drawing.set("TextAngle", angle);
        }
    };
    const auto verify = [&](Record shapes) {
        require(shapes.child_count("Shape") == expected.size(), "binary footprint text rows");
        for (std::size_t index = 0; index < expected.size(); ++index) {
            const auto angle = shapes.child("Shape", index).number("TextAngle");
            require(std::abs(angle - expected[index]) < 1e-14, "binary footprint text rotation");
        }
    };

    auto components = component::new_library();
    auto entries = components.root().child("Library").child("Components");
    auto entry = entries.add("Component", component::new_component(u"Angle control"));
    auto footprint = entry.add("Pattern", component::new_pattern(u"Drawing control"));
    compose(footprint.child("Shapes"));
    for (const auto version : {31, 32, 33}) {
        const auto saved = component::read_eli(component::write_eli(components, {.version = version}));
        verify(first_component(saved).child("Pattern").child("Shapes"));
    }

    auto patterns = pattern::new_library();
    auto footprints = patterns.root().child("Library").child("Patterns");
    auto standalone = footprints.add("Pattern", pattern::new_pattern(u"Drawing control"));
    compose(standalone.child("Shapes"));
    for (const auto version : {24, 25, 26}) {
        const auto saved = pattern::read_lib(pattern::write_lib(patterns, {.version = version}));
        verify(saved.root().child("Library").child("Patterns").child("Pattern").child("Shapes"));
    }
}

void stored_symbol_text_angles() {
    constexpr std::array stored{.5236, 1.5708, -1.5708, 3.1415, -.5237, .5411};
    constexpr std::array restored{std::numbers::pi / 6, std::numbers::pi / 2,
                                  -std::numbers::pi / 2, 3.1415, -.5237, .5411};
    auto components = component::new_library();
    auto entries = components.root().child("Library").child("Components");
    auto entry = entries.add("Component", component::new_component(u"Symbol angle control"));
    const auto shapes = [](const Record& part_entry) {
        return part_entry.child("Parts").child("Part").child("Shapes");
    };
    for (const auto angle : stored) {
        auto drawing = shapes(entry).add("Shape", component::new_drawing(10));
        drawing.set("TextAngle", angle);
        (void)drawing.child("Points_New").add("pt", {"Point", {{"X", 0.}, {"Y", 0.}}, {}});
        (void)drawing.child("TextLine").add("pt", {"TextLine", {{"Text", u"Angle control"}}, {}});
    }
    const auto verify = [&](const Document& saved, const auto& expected) {
        const auto drawings = shapes(first_component(saved));
        require(drawings.child_count("Shape") == expected.size(), "symbol text row count");
        for (std::size_t index = 0; index < expected.size(); ++index)
            require(std::abs(drawings.child("Shape", index).number("TextAngle") - expected[index]) < 1e-14,
                "symbol text angle follows the selected format");
    };
    for (const auto version : {31, 32, 33}) {
        const auto saved = component::read_eli(component::write_eli(components, {.version = version}));
        verify(saved, restored);
        verify(component::read_elixml(component::write_elixml(saved)), restored);
        verify(component::read_asc(component::write_asc(saved)), stored);
    }
    verify(component::read_elixml(component::write_elixml(components)), stored);
}

void unnamed_footprint_with_alternate_names() {
    auto document = component::new_library();
    auto entries = document.root().child("Library").child("Components");
    auto entry = entries.add("Component", component::new_component(u"Alternate package"));
    auto footprint = entry.add("Pattern", component::new_pattern());
    auto names = footprint.child("PossibleNames");
    (void)names.add("PossibleName", {"PossibleName", {{"Name", u"Package A"}}, {}});
    (void)names.add("PossibleName", {"PossibleName", {{"Name", u"Package B"}}, {}});
    (void)entries.add("Component", component::new_component(u"No footprint"));

    const auto verify = [](const Document& saved) {
        const auto entries = saved.root().child("Library").child("Components");
        const auto entry = entries.child("Component");
        require(entry.child_count("Pattern") == 1, "possible names retain the unnamed attachment");
        const auto footprint = entry.child("Pattern");
        const auto names = footprint.child("PossibleNames");
        require(footprint.text("Name").empty() && !footprint.child("Pads").child_count("Pad"),
            "possible names do not add a primary name or pad geometry");
        require(names.child_count("PossibleName") == 2 && names.child("PossibleName").text("Name") == u"Package A"
                && names.child("PossibleName", 1).text("Name") == u"Package B",
            "unnamed footprint retains its ordered possible names");
        require(!entries.child("Component", 1).child_count("Pattern"), "an empty attachment stays absent");
    };

    auto saved = component::read_asc(component::write_asc(document));
    verify(saved);
    for (const auto version : {"4.3.0.5", "4.9.5.0", "5.3.5.1"}) {
        saved = component::read_elixml(component::write_elixml(saved, {std::string(version)}));
        verify(saved);
    }
    for (const auto version : {31, 32, 33}) {
        saved = component::read_eli(component::write_eli(saved, {.version = version}));
        verify(saved);
    }
    verify(component::read_asc(component::write_asc(saved)));
}

void unnamed_footprint_with_settings() {
    auto document = component::new_library();
    auto entries = document.root().child("Library").child("Components");
    const std::vector<NamedValue> fields{
        {"Name_Description", u"Footprint description"}, {"Name_Unique", u"Alternate identity"},
        {"Pattern_Manufacturer", u"Example manufacturer"}, {"RecoveryCode", u"Recovered footprint"},
        {"RecoveryCode_Generator", false}, {"RecoveryCode_Model", false},
        {"Pattern_CategoryName", u"Example classification"},
        {"PadWidth", 2.75}, {"PadHeight", 1.875}, {"PadShape", std::int64_t{2}},
    };
    for (const auto& field : fields) {
        auto entry = entries.add("Component", component::new_component(u"Metadata control"));
        auto footprint = entry.add("Pattern", component::new_pattern());
        footprint.set(field.name, field.value);
        if (field.name == "Pattern_CategoryName") footprint.set("Pattern_CategoryIndex", std::int64_t{3});
    }
    (void)entries.add("Component", component::new_component(u"No footprint"));

    const auto verify = [&](const Document& saved) {
        const auto entries = saved.root().child("Library").child("Components");
        for (std::size_t i = 0; i < fields.size(); ++i) {
            const auto entry = entries.child("Component", i);
            require(entry.child_count("Pattern") == 1, "authored settings retain the unnamed attachment");
            const auto footprint = entry.child("Pattern");
            require(footprint.get(fields[i].name) == fields[i].value, "unnamed footprint settings survive");
            if (fields[i].name == "Pattern_CategoryName")
                require(footprint.integer("Pattern_CategoryIndex") == 3, "named classification keeps its index");
            require(footprint.text("Name").empty() && !footprint.child("Pads").child_count("Pad"),
                "settings do not generate a footprint name or pad");
        }
        require(!entries.child("Component", fields.size()).child_count("Pattern"), "an empty attachment stays absent");
    };

    verify(component::read_asc(component::write_asc(document)));
    for (const auto version : {"4.3.0.5", "4.9.5.0", "5.3.5.1"})
        verify(component::read_elixml(component::write_elixml(document, {std::string(version)})));
    for (const auto version : {31, 32, 33})
        verify(component::read_eli(component::write_eli(document, {.version = version})));
}

void unnamed_footprint_with_3d_configuration() {
    auto document = component::new_library();
    auto entries = document.root().child("Library").child("Components");
    struct Setting { std::string_view vector; NamedValue value; };
    const Setting settings[]{
        {"", {"Model3DFile_Variable", u"Alternate.step"}}, {"", {"NoSearch", true}},
        {"", {"Mirror", true}}, {"", {"KeepPins", true}}, {"", {"Units", std::int64_t{2}}},
        {"", {"Type", std::int64_t{2}}}, {"", {"AutoColor", std::int64_t{0}}},
        {"", {"AutoHeight", 4.25}}, {"", {"IPC_XOff", 4.25}},
        {"Offset", {"Z", 2.25}}, {"Rotate", {"X", 30.}}, {"Zoom", {"Y", 2.}},
    };
    for (const auto& setting : settings) {
        auto entry = entries.add("Component", component::new_component(u"3D settings"));
        auto model = entry.add("Pattern", component::new_pattern()).child("Model3D");
        auto owner = setting.vector.empty() ? model : model.child(setting.vector);
        owner.set(setting.value.name, setting.value.value);
    }
    auto empty = entries.add("Component", component::new_component(u"No footprint"));
    (void)empty.add("Pattern", component::new_pattern());

    const auto verify = [&](const Document& saved) {
        const auto components = saved.root().child("Library").child("Components");
        for (std::size_t index = 0; index < std::size(settings); ++index) {
            const auto entry = components.child("Component", index);
            require(entry.child_count("Pattern") == 1, "independent 3D settings retain the unnamed attachment");
            const auto footprint = entry.child("Pattern");
            const auto model = footprint.child("Model3D");
            const auto& setting = settings[index];
            const auto owner = setting.vector.empty() ? model : model.child(setting.vector);
            require(owner.get(setting.value.name) == setting.value.value, "the individual 3D setting survives");
            require(footprint.text("Name").empty() && !footprint.child("Pads").child_count("Pad"),
                "the 3D setting preserves a padless unnamed attachment");
        }
        require(!components.child("Component", std::size(settings)).child_count("Pattern"),
            "an unchanged 3D block leaves the attachment absent");
    };

    for (const auto version : {31, 32, 33}) verify(component::read_eli(component::write_eli(document, {.version = version})));
    for (const auto application : {"4.3.0.5", "4.9.5.0", "5.3.5.1"}) {
        const auto asc = component::read_asc(component::write_asc(document, {.target_application = application}));
        const auto xml = component::read_elixml(component::write_elixml(document, {std::string(application)}));
        verify(asc);
        verify(xml);
        verify(component::read_eli(component::write_eli(xml)));
        verify(component::read_elixml(component::write_elixml(asc, {std::string(application)})));
    }
}

void unnamed_footprint_with_physical_settings() {
    auto document = component::new_library();
    auto entries = document.root().child("Library").child("Components");
    const std::vector<NamedValue> settings{
        {"OriginX", 2.5}, {"LockProperties", true}, {"Number1", std::int64_t{7}},
        {"PadCorner", 23.0}, {"Spacing1", 0.7}, {"PadHole", 1.5},
        {"PatternOrientation", 2.0}, {"TopMask_State", std::int64_t{1}},
    };
    for (const auto& setting : settings) {
        auto entry = entries.add("Component", component::new_component(u"Padless footprint"));
        auto footprint = entry.add("Pattern", component::new_pattern());
        footprint.set(setting.name, setting.value);
    }
    auto empty = entries.add("Component", component::new_component(u"Empty attachment"));
    (void)empty.add("Pattern", component::new_pattern());
    auto symbol = entries.add("Component", component::new_component(u"No attachment")).child("Parts").child("Part");
    symbol.set("LockProperties", true);
    symbol.set("Origin_X", 4.25);

    const auto verify = [&](const Document& saved) {
        const auto imported = saved.root().child("Library").child("Components");
        for (std::size_t i = 0; i < settings.size(); ++i) {
            const auto entry = imported.child("Component", i);
            require(entry.child_count("Pattern") == 1, "saved physical setting retains the unnamed attachment");
            const auto footprint = entry.child("Pattern");
            require(footprint.get(settings[i].name) == settings[i].value, "unnamed attachment retains the saved setting");
            require(footprint.text("Name").empty() && !footprint.child("Pads").child_count("Pad"),
                "saved properties do not create a name or pad");
        }
        require(!imported.child("Component", settings.size()).child_count("Pattern"), "an unchanged default attachment stays absent");
        const auto unattached = imported.child("Component", settings.size() + 1);
        require(!unattached.child_count("Pattern"), "the generated placeholder stays absent");
        const auto part = unattached.child("Parts").child("Part");
        require(part.boolean("LockProperties") && part.number("Origin_X") == 4.25, "symbol settings survive without a footprint");
    };
    for (const auto version : {31, 32, 33}) {
        const auto first = component::read_eli(component::write_eli(document, {.version = version}));
        verify(first);
        verify(component::read_eli(component::write_eli(first, {.version = version})));
        for (const auto application : {"4.3.0.5", "4.9.5.0", "5.3.5.1"}) {
            const auto through_asc = component::read_asc(component::write_asc(first, {.target_application = application}));
            verify(through_asc);
            verify(component::read_eli(component::write_eli(through_asc, {.version = version})));
        }
    }
    for (const auto application : {"4.3.0.5", "4.9.5.0", "5.3.5.1"}) {
        const auto first = component::read_elixml(component::write_elixml(document, {.version = std::string(application)}));
        verify(first);
        verify(component::read_elixml(component::write_elixml(first, {.version = std::string(application)})));
        verify(component::read_eli(component::write_eli(first, {.version = 33})));
    }
}

void multipart(const std::filesystem::path& fixtures) {
    for (const auto version : {31, 32, 33}) {
        const auto bytes = load(fixtures / ("multipart_" + std::to_string(version) + ".eli"));
        auto document = component::read_eli(bytes);
        auto owner = first_component(document);
        auto parts = owner.child("Parts");
        require(owner.text("Name") == u"Example component" && parts.child_count("Part") == 2, "component metadata");
        auto first = parts.child("Part");
        auto second = parts.child("Part", 1);
        require(first.text("Value") == u"First value" && second.text("Value") == u"Second value", "independent part values");
        require(second.text("ModelString") == u"ExampleB" && second.text("Manufacturer") == u"Example maker", "shared and part-local metadata");
        require(owner.child_count("Pattern") == 1, "primary footprint ownership");
        require(owner.child("UserFields").child("UserField").text("Value") == u"First note", "primary user fields");
        second.set("Name", u"Renamed");
        require(first.text("Name") == u"Renamed" && owner.text("Name") == u"Renamed", "editing imported shared data");
        document.validate();
    }
}

void footprint_links(const std::filesystem::path& fixtures) {
    auto document = component::read_eli(load(fixtures / "parameters.eli"));
    auto owner = first_component(document);
    auto pads = owner.child("Pattern").child("Pads");
    auto pins = owner.child("Parts").child("Part").child("Pins");
    auto first_pad = pads.child("Pad"), second_pad = pads.child("Pad", 1);
    require(pins.child("Pin").target("Pad") == first_pad && pins.child("Pin", 1).target("Pad") == second_pad, "pin identities");
    require(pins.child("Pin").number("NameFontSize") == 3.25 && pins.child("Pin").boolean("NameFontMono"), "fractional monospaced pin size");
    require(owner.child("Pattern").child("Shapes").child("Shape").target("Pad") == second_pad, "drawing pad identity");
    second_pad.move_to(pads, "Pad", 0);
    require(pins.child("Pin").integer("Number") == 2 && pins.child("Pin", 1).integer("Number") == 1, "pin projections follow order");
    document.validate();

    for (const auto version : component::eli_write_versions()) {
        ConversionReport report;
        const component::EliOutputContext context{version, {&report, {}, {}}};
        const auto bytes = component::write_eli(document, context);
        const auto reopened = component::read_eli(bytes);
        const auto entry = first_component(reopened);
        const auto footprint = entry.child("Pattern");
        const auto restored_pads = footprint.child("Pads");
        const auto restored = entry.child("Parts").child("Part").child("Pins");
        require(restored.child("Pin").target("Pad") == restored_pads.child("Pad", 1)
            && restored.child("Pin", 1).target("Pad") == restored_pads.child("Pad"), "ELI projects edited pad order into pin links");
        require((footprint.child("Shapes").child("Shape").target("Pad") == restored_pads.child("Pad")) == (version >= 32),
            "drawing-to-pad output gate");
        require(restored.child("Pin").number("NameFontSize") == (version >= 33 ? 3.25 : 3.), "pin compatibility font size");
        require(restored.child("Pin").boolean("NameFontMono") == (version >= 33), "pin mono output gate");
        const auto reported = [&](std::string_view rule) {
            return std::any_of(report.notices.begin(), report.notices.end(),
                [&](const auto& notice) { return notice.rule == rule && notice.severity == Severity::warning; });
        };
        require(reported("drawing-pad-reference") == (version < 32), "drawing link downgrade notice");
        require(reported("fractional-font-size") == (version < 33) && reported("monospaced-font") == (version < 33),
            "font downgrade notices");
        require(pins.child("Pin").number("NameFontSize") == 3.25 && pins.child("Pin").boolean("NameFontMono")
            && owner.child("Pattern").child("Shapes").child("Shape").target("Pad") == second_pad, "export keeps the source editable facts");
    }
}

void save_multipart(const std::filesystem::path& fixtures) {
    auto document = component::read_eli(load(fixtures / "multipart_33.eli"));
    auto entry = first_component(document);
    auto second = entry.child("Parts").child("Part", 1);
    second.update({{"Name", u"Edited component"}, {"Value", u"Edited second value"}});
    const auto restored = first_component(component::read_eli(component::write_eli(document)));
    require(restored.text("Name") == u"Edited component", "shared metadata written after editing a part");
    require(restored.child("Parts").child("Part", 1).text("Value") == u"Edited second value", "edited local part value written");
    require(restored.child("UserFields").child("UserField").text("Value") == u"First note", "user fields written on primary part");
    require(restored.child("Pattern").text("Name") == entry.child("Pattern").text("Name"), "primary pattern survives save");
}

void independent_symbol_and_footprint_frames() {
    auto document = component::new_library();
    auto entry = document.create(component::new_component(u"Offset connector", u"J"));
    document.root().child("Library").child("Components").append("Component", entry);
    auto footprint = document.create(component::new_pattern(u"Offset footprint"));
    entry.append("Pattern", footprint);
    auto pad = document.create(pattern::new_pad(u"1", u"", 20., 30.));
    pad.update({{"PadWidth_New", 2.}, {"PadHeight_New", 3.}});
    footprint.child("Pads").append("Pad", pad);
    auto part = entry.child("Parts").child("Part");
    part.set("Origin_X", 10.);
    auto drawing = document.create(component::new_drawing(1));
    part.child("Shapes").append("Shape", drawing);
    for (double x : {12., 16.})
        drawing.child("Points_New").append("pt", document.create({"Point", {{"X", x}, {"Y", 1.}}, {}}));

    for (int pass = 0; pass < 3; ++pass) {
        document = component::read_eli(component::write_eli(document));
        const auto restored = first_component(document);
        const auto saved_part = restored.child("Parts").child("Part");
        const auto vertex = saved_part.child("Shapes").child("Shape").child("Points_New").child("pt");
        require(vertex.number("X") - saved_part.number("Origin_X") == 2.,
            "symbol drawings use the symbol frame when a separate footprint is present");
    }
}

void legacy_attachment_default_ipc_offsets() {
    wire::Writer file;
    const auto integers = [&](std::initializer_list<int> values) {
        for (const auto value : values) file.integer(value);
    };
    const auto numbers = [&](std::initializer_list<double> values) {
        for (const auto value : values) file.number(value);
    };
    constexpr std::uint8_t signature[]{6, 'D', 'T', 'E', 'L', 'I', 'B'};
    file.bytes(signature);
    file.integer(24);
    file.text(u"Library"); file.text(u"");
    integers({0, 0}); // Categories, folders.
    const auto count_offset = file.data().size();
    file.integer(1); // Entries.
    const auto entry_offset = file.data().size();
    file.integer(1); // Parts.
    file.boolean(true); file.integer(0); file.text(u"");
    integers({0, 0, 0, 0}); numbers({1, 1});
    const auto name_offset = file.data().size();
    file.text(u"Component");
    const auto refdes_offset = file.data().size();
    file.text(u"J"); file.text(u""); file.boolean(false);

    integers({0, 0}); // Internal connections and pattern type.
    for (int i = 0; i < 4; ++i) file.boolean(false);
    integers({0, 0}); numbers({0, 0}); file.boolean(false); file.number(0); file.boolean(false);
    file.integer(0); numbers({2, 2, 1, 1}); file.integer(2); file.boolean(false);
    numbers({.5, .5}); file.integer(0); file.text(u"Displaced hole");
    numbers({0, 0, 0, 0}); // Pattern and symbol origins.
    integers({0, 0, 0, 1}); // Pad contour, pads, drawings and holes.
    file.boolean(true); numbers({2, 3, 1, .5}); file.boolean(false);
    integers({0, 0, 0}); // Dimensions, footprint groups and user fields.
    file.text(u"Model.step"); numbers({1, 2, 3, 0, 0, 0, 1, 1, 1});
    file.boolean(false); file.boolean(false); file.integer(0);
    file.integer(-1); file.text(u""); integers({-1, 0, 0}); // Footprint catalogue and aliases.

    integers({0, 0, 0, 0, 0}); // Pins, drawings, symbol groups, user fields and model type.
    file.text(u""); integers({0, -1, 0}); // Simulation lines, folder and verification.
    file.text(u""); file.text(u""); file.text(u""); integers({-1, 0});

    const auto document = component::read_eli(file.data());
    const auto footprint = first_component(document).child("Pattern");
    const auto model = footprint.child("Model3D");
    require(footprint.number("OriginX") == -2 && footprint.number("OriginY") == -3,
        "legacy attachment geometry is centered");
    require(model.number("IPC_XOff") == -2 && model.number("IPC_YOff") == -3,
        "legacy attachment IPC defaults shift with the saved coordinates");
    require(model.child("Offset").number("X") == 1 && model.child("Offset").number("Y") == 2,
        "legacy file-model offsets retain their saved values");
    const auto evidence = detail::legacy_component_footprint_grid(file.data(), true);
    require(evidence.drawing_frames.size() == 1, "one legacy footprint frame");
    const auto& frame = evidence.drawing_frames.begin()->second;
    require(frame.size.x == 2 && frame.size.y == 2 && frame.origin.x == 0 && frame.origin.y == 0
        && frame.center.x == 2 && frame.center.y == 3, "legacy measurements come from before centering");
    require(detail::legacy_component_footprint_grid(file.data()).drawing_frames.empty(),
        "ordinary grid evidence does not retain frames");

    const auto physical_file = component::write_eli(document, {.version = 31});
    const auto physical = detail::legacy_component_footprint_grid(physical_file, true, true);
    constexpr auto path = "/Library[1]/Components[1]/Component[1]/Pattern[1]";
    const auto& physical_frame = physical.drawing_frames.at(path);
    require(physical_frame.origin.x == -2. && physical_frame.origin.y == -3.
        && physical_frame.center.x == 0. && physical_frame.center.y == 0. && physical.drawing_midpoints.empty(),
        "physical coordinates expose their saved frame without normalized drawing midpoints");
    const auto& extent = physical.saved_extents.at(path);
    require(extent[0] == 10'000 && extent[1] == 10'000,
        "saved physical-format footprint extents are available to XML verification");
    const auto default_evidence = detail::legacy_component_footprint_grid(physical_file);
    require(default_evidence.saved_extents.empty() && default_evidence.drawing_frames.empty(),
        "physical-format frame and extent evidence is opt-in");

    // Both positions use the same saved footprint. A library entry's position
    // does not change the default 3D anchor relative to that footprint.
    const std::span<const std::uint8_t> bytes(file.data());
    wire::Writer pair;
    pair.bytes(bytes.first(count_offset));
    pair.integer(2);
    pair.bytes(bytes.subspan(entry_offset, name_offset - entry_offset));
    pair.text(u"Other component");
    pair.bytes(bytes.subspan(refdes_offset));
    pair.bytes(bytes.subspan(entry_offset));
    const auto paired = component::read_eli(component::write_eli(component::read_eli(pair.data())));
    const auto entries = paired.root().child("Library").child("Components").children("Component");
    require(entries.size() == 2, "both legacy components survive a native save");
    for (const auto& owner : entries) {
        const auto pattern = owner.child("Pattern");
        const auto placement = pattern.child("Model3D");
        require(placement.number("IPC_XOff") == pattern.number("OriginX")
                && placement.number("IPC_YOff") == pattern.number("OriginY"),
            "legacy default 3D placement keeps its saved origin-relative position for each component");
    }
}

void symbol_width_uses_saved_geometry() {
    auto document = component::new_library();
    auto entry = document.create(component::new_component(u"Symbol", u"U"));
    document.root().child("Library").child("Components").append("Component", entry);
    auto drawing = document.create(component::new_drawing(1));
    entry.child("Parts").child("Part").child("Shapes").append("Shape", drawing);
    for (auto x : {-1.000049, 1.000049})
        drawing.child("Points_New").append("pt", document.create({"Point", {{"X", x}, {"Y", 0.}}, {}}));

    const component::EliOutputContext context{32};
    const auto first = component::write_eli(document, context);
    const auto reopened = component::read_eli(first);
    const auto part = first_component(reopened).child("Parts").child("Part");
    require(part.number("Width") == 2., "the stored symbol endpoints have a width of two");
    require(component::write_eli(reopened, context) == first,
        "the first ELI output derives its header width from its saved endpoints");
}

void malformed(const std::filesystem::path& fixtures) {
    auto bytes = load(fixtures / "multipart_31.eli");
    bytes.pop_back();
    ConversionReport report;
    try {
        (void)component::read_eli(bytes, {{&report, {}, {}}});
        throw std::runtime_error("truncated ELI was accepted");
    } catch (const wire::ReadError&) {}
    require(report.notices.back().severity == Severity::error && report.notices.back().operation == Operation::import_, "import diagnostic");

    wire::Writer header;
    constexpr std::uint8_t signature[]{6, 'D', 'T', 'E', 'L', 'I', 'B'};
    header.bytes(signature);
    header.integer(34);
    try {
        (void)component::read_eli(header.data());
        throw std::runtime_error("unsupported revision was accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.reason == "version" && error.version == FormatVersion{34}, "structured version error");
    }
    try {
        (void)component::write_eli(component::new_library(), {30, {&report, {}, {}}});
        throw std::runtime_error("unsupported ELI output revision was accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.family == "component" && error.format == "eli" && error.version == FormatVersion{30}, "structured output version error");
    }
    require(report.notices.back().severity == Severity::error && report.notices.back().operation == Operation::export_,
        "export diagnostic");
}

void write_unavailable_symbol_groups() {
    auto library = component::new_library();
    const auto entry = library.root().child("Library").child("Components").add("Component", component::new_component(u"Symbol"));
    const auto part = entry.child("Parts").child("Part");
    const auto group = part.child("Groups").add("pt", pattern::new_group());
    auto pins = part.child("Pins");
    auto allowed = pins.add("Pin", component::new_pin());
    auto colliding = pins.add("Pin", component::new_pin());
    auto out_of_range = pins.add("Pin", component::new_pin());
    const auto missing = UnresolvedReference{{{"Index", std::int64_t{1}}}};
    allowed.set("Group", missing);
    colliding.set("Group", UnresolvedReference{{{"Index", std::int64_t{0}}}});
    out_of_range.set("Group", UnresolvedReference{{{"Index", std::int64_t{1'000'001}}}});
    auto drawing = part.child("Shapes").add("Shape", component::new_drawing());
    drawing.update({{"Type", std::int64_t{0}}, {"Enabled", false}, {"Group", missing}});

    for (const auto version : component::eli_write_versions()) {
        ConversionReport report;
        const auto data = component::write_eli(library, {.version = version, .diagnostics = {&report}});
        const auto saved = component::read_eli(data);
        const auto restored = first_component(saved).child("Parts").child("Part");
        const auto restored_pins = restored.child("Pins");
        require(restored_pins.child("Pin", 0).get("Group") == Value{missing},
            "ELI keeps an unavailable pin group beyond the saved group table");
        require(std::holds_alternative<Null>(restored_pins.child("Pin", 1).get("Group")) &&
                std::holds_alternative<Null>(restored_pins.child("Pin", 2).get("Group")),
            "ELI leaves colliding and unrepresentable group selectors unassigned");
        const auto drawings = restored.child("Shapes");
        if (version < 33)
            require(drawings.child("Shape").get("Group") == Value{missing}, "early ELI keeps inactive drawing groups");
        else
            require(drawings.child_count("Shape") == 0, "current ELI compacts inactive drawings");
        const auto warned = std::ranges::count_if(report.notices, [](const auto& notice) {
            return notice.rule == "unresolved-local-reference" && notice.severity == Severity::warning;
        });
        require(warned == 2, "ELI warns for the two selectors that cannot be retained");
        const auto repeated = component::write_eli(saved, {.version = version});
        if (version < 33)
            require(repeated == data, "early ELI unavailable group output is stable");
        else {
            const auto reopened = component::read_eli(repeated);
            require(first_component(reopened).child("Parts").child("Part").child("Pins").child("Pin").get("Group") == Value{missing},
                "current ELI keeps the unavailable group on repeated saves");
        }
    }
}

void supported_headers() {
    constexpr std::uint8_t signature[]{6, 'D', 'T', 'E', 'L', 'I', 'B'};
    constexpr std::uint8_t ansi_name[]{2, 'M', 0xe4};
    constexpr std::uint8_t no_hint[]{0};
    constexpr std::uint8_t identifier[4]{};
    for (auto version : component::eli_read_versions()) {
        wire::Writer file;
        file.bytes(signature);
        file.integer(version);
        if (version < 24) {
            file.bytes(ansi_name);
            file.bytes(no_hint);
        } else {
            file.text(u"M\u00e4");
            file.text(u"");
        }
        if (version >= 33) file.bytes(identifier);
        if (version >= 24) file.integer(0); // categories
        file.integer(0); // folders
        file.integer(0); // components
        const auto document = component::read_eli(file.data());
        require(document.root().child("Library").text("Name") == u"M\u00e4", "ANSI/Unicode header transition");
        require(document.root().child("Library").child("Components").child_count() == 0, "empty library");
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "expected portable ELI fixture directory");
        const std::filesystem::path fixtures = argv[1];
        disabled_origin_pins_stay_unpositioned();
        stored_footprint_text_angles();
        stored_symbol_text_angles();
        unnamed_footprint_with_alternate_names();
        unnamed_footprint_with_settings();
        unnamed_footprint_with_3d_configuration();
        unnamed_footprint_with_physical_settings();
        multipart(fixtures);
        save_multipart(fixtures);
        footprint_links(fixtures);
        independent_symbol_and_footprint_frames();
        legacy_attachment_default_ipc_offsets();
        symbol_width_uses_saved_geometry();
        malformed(fixtures);
        write_unavailable_symbol_groups();
        supported_headers();
        std::cout << "Component ELI read, edit and write checks passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
