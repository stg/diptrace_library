#include <diptrace/asc.hpp>
#include <diptrace/component.hpp>
#include <diptrace/pattern.hpp>
#include <diptrace/wire.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

namespace {
using namespace diptrace;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

std::vector<std::uint8_t> load_bytes(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    require(static_cast<bool>(stream), "could not open component fixture");
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

Document load(const std::filesystem::path& path) {
    return component::read_asc(wire::decode_windows_1252(load_bytes(path)));
}

Record first_component(const Document& document) {
    return document.root().child("Library").child("Components").child("Component");
}

void multipart(const std::filesystem::path& fixtures) {
    for (const auto version : {31, 32, 33}) {
        const auto document = load(fixtures / ("multipart_" + std::to_string(version) + ".asc"));
        const auto entry = first_component(document);
        const auto parts = entry.child("Parts");
        const auto first = parts.child("Part"), second = parts.child("Part", 1);
        require(entry.text("Name") == u"Example component" && parts.child_count("Part") == 2, "multipart component");
        require(first.text("Value") == u"First value" && second.text("Value") == u"Second value", "per-part values");
        require(second.child("ModelBody").child("Line").text("Text") == u"Detail B", "model body line");
        const auto pads = entry.child("Pattern").child("Pads");
        require(pads.child_count("Pad") == 2, "physical boundary slots are inactive");
        require(first.child("Pins").child("Pin").target("Pad") == pads.child("Pad"), "bind primary pin to pad");
        require(second.child("Pins").child("Pin", 1).target("Pad") == pads.child("Pad", 1), "bind secondary pin to shared pad");
        const auto category = entry.target("Category");
        require(category && category->text("Name") == u"First category", "primary catalogue selection");
    }
}

void selections(const std::filesystem::path& fixtures) {
    const auto connections = load(fixtures / "connections.asc");
    const auto footprint = first_component(connections).child("Pattern");
    const auto pair = footprint.child("InternalConnections").child("IntCon");
    const auto pads = footprint.child("Pads");
    require(pair.target("Pad1") == pads.child("Pad") && pair.target("Pad2") == pads.child("Pad", 1), "internal pad connection");
    for (const auto name : {"text_31.asc", "text_33.asc"}) {
        auto document = load(fixtures / name);
        const auto entry = first_component(document);
        auto note = entry.child("UserFields").child("UserField");
        const auto second = entry.child("Parts").child("Part", 1);
        const auto shape = second.child("Shapes").child("Shape", 7);
        require(shape.target("UserField") == note && note.text("Value") == u"First note", "shared user-field selection");
        note.set("Value", u"Edited note");
        const auto saved = first_component(component::read_eli(component::write_eli(document)));
        require(saved.child("UserFields").child("UserField").text("Value") == u"Edited note", "ASC edits can be saved as ELI");
    }
}

void rejected() {
    ConversionReport report;
    try {
        (void)component::read_asc(u"(Source \"DipTrace-ElementLibrary\" 900)", {{&report}});
        throw std::runtime_error("unsupported ASC revision was accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.reason == "version" && error.version == FormatVersion{900}, "component ASC revision diagnostic");
    }
    require(report.notices.size() == 1 && report.notices.front().operation == Operation::import_, "structured import notice");
    component::AscOutputContext context;
    context.target_application = "5.2.0.1";
    try {
        (void)component::write_asc(component::new_library(), context);
        throw std::runtime_error("unsupported component ASC application profile was accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.family == "component" && error.version == FormatVersion{std::string("5.2.0.1")},
            "component output keeps its own application support");
    }
}

void write_controls(const std::filesystem::path& fixtures) {
    auto document = load(fixtures / "text_33.asc");
    auto entry = first_component(document);
    auto pin = entry.child("Parts").child("Part").child("Pins").child("Pin");
    pin.update({{"NameFontSize", 3.25}, {"NameFontMono", true}});
    entry.set("Name", u"Edited part");
    for (const auto version : component::asc_application_versions()) {
        ConversionReport report;
        component::AscOutputContext context;
        context.target_application = std::string(version);
        context.diagnostics.report = &report;
        const auto text = component::write_asc(document, context);
        const auto text_lines = text.find(u"(TextLines");
        const auto anchors = text.find(u"(Points_New");
        require(anchors != std::u16string::npos && text_lines < anchors,
            "symbol drawing text lines precede the saved anchor points");
        const auto reopened = component::read_asc(text);
        const auto restored = first_component(reopened);
        const auto main = restored.child("Parts").child("Part");
        const auto restored_pin = main.child("Pins").child("Pin");
        const auto pads = restored.child("Pattern").child("Pads");
        require(restored.text("Name") == u"Edited part" && restored_pin.target("Pad") == pads.child("Pad"), "ASC write retains edits and pin association");
        require(restored_pin.number("NameFontSize") == (version == "5.3.5.1" ? 3.25 : 3.), "ASC receiving profile font size");
        require(!restored_pin.boolean("NameFontMono") && pin.boolean("NameFontMono"), "ASC conversion remains detached");
        const auto warned = [&](std::string_view rule) {
            return std::any_of(report.notices.begin(), report.notices.end(), [&](const auto& item) {
                return item.rule == rule && item.operation == Operation::export_ && item.severity == Severity::warning;
            });
        };
        require(warned("monospaced-font") && warned("fractional-font-size") == (version != "5.3.5.1"),
            "ASC profile diagnostics describe the font projection");
        require(main.child("Shapes").child("Shape", 7).target("UserField") == restored.child("UserFields").child("UserField"),
            "ASC output preserves an authored text selection");
        require(component::write_asc(reopened, context) == text, "ASC output stable across reopen");
    }
}

void write_attachment(const std::filesystem::path& fixtures) {
    auto document = load(fixtures / "connections.asc");
    auto pads = first_component(document).child("Pattern").child("Pads");
    pads.child("Pad", 1).move_to(pads, "Pad", 0);
    const auto reopened = component::read_asc(component::write_asc(document));
    const auto footprint = first_component(reopened).child("Pattern");
    const auto restored = footprint.child("Pads");
    const auto pair = footprint.child("InternalConnections").child("IntCon");
    require(pair.target("Pad1") == restored.child("Pad", 1) && pair.target("Pad2") == restored.child("Pad"),
        "ASC output uses current pad ordinals for internal connections");

    auto unplaced = component::new_library();
    auto collection = unplaced.root().child("Library").child("Components");
    collection.append("Component", unplaced.create(component::new_component(u"No footprint")));
    const auto restored_unplaced = component::read_asc(component::write_asc(unplaced));
    require(first_component(restored_unplaced).child_count("Pattern") == 0, "generated footprint borders do not create an attachment");
}

void write_footprint_text_orientation() {
    auto document = component::new_library();
    auto components = document.root().child("Library").child("Components");
    auto entry = components.add("Component", component::new_component(u"Labelled component"));
    auto footprint = entry.add("Pattern", component::new_pattern(u"Labelled footprint"));
    auto shapes = footprint.child("Shapes");
    auto drawing = shapes.add("Shape", pattern::new_drawing(7));
    drawing.set("TextAngle", -3.1);
    auto points = drawing.child("Points_New"), lines = drawing.child("TextLine");
    (void)points.add("pt", {"Point", {{"X", 1.}, {"Y", 2.}}, {}});
    (void)lines.add("pt", {"TextLine", {{"Text", u"Rotated label"}}, {}});

    for (const auto version : component::asc_application_versions()) {
        component::AscOutputContext context;
        context.target_application = std::string(version);
        const auto written = component::write_asc(document, context);
        const auto at = written.find(u"(Shape 7 ");
        require(at != std::u16string::npos, "attached footprint text header");
        asc::Reader header(std::u16string_view(written).substr(at));
        header.begin(u"Shape");
        (void)header.integer(); (void)header.boolean(); (void)header.integer();
        for (int index = 0; index != 6; ++index) (void)header.number();
        (void)header.text(); (void)header.text(); (void)header.boolean();
        for (int index = 0; index != 3; ++index) (void)header.number();
        require(header.integer() == -2, "compatibility orientation is a signed quarter-turn count");

        const auto reopened = component::read_asc(written);
        const auto text = first_component(reopened).child("Pattern").child("Shapes").child("Shape");
        require(text.number("TextAngle") == -3.1 && text.child("TextLine").child("pt").text("Text") == u"Rotated label",
            "named angle retains the full rotation and text");
        require(text.child("Points_New").child_count("pt") == 1, "attached footprint text retains its anchor");
    }
}

void write_symbol_layers(const std::filesystem::path& fixtures) {
    auto document = load(fixtures / "text_33.asc");
    const auto part = first_component(document).child("Parts").child("Part");
    auto pins = part.child("Pins");
    auto inactive = document.create(component::new_pin());
    inactive.set("Enabled", false);
    pins.append("Pin", inactive);
    pins.append("Pin", document.create(component::new_pin()));
    auto shapes = part.child("Shapes");
    shapes.child("Shape", 3).set("Enabled", false);
    shapes.child("Shape", 4).set("Type", std::int64_t{0});

    const auto saved = component::write_asc(document);
    const auto offset = saved.find(u"(Layers");
    require(offset != std::u16string::npos, "symbol layer section");
    asc::Reader layout{std::u16string_view(saved).substr(offset), asc::Dialect::library};
    layout.begin(u"Layers");
    for (const int number : {0, 1}) {
        layout.begin(u"Layer");
        layout.begin(u"Enabled");
        require(layout.boolean(), "enabled symbol layer");
        layout.end();
        layout.begin(u"Number");
        require(layout.integer() == number, "symbol layer order");
        layout.end();
        const auto member = [&](int expected) {
            layout.begin(u"pt");
            require(layout.integer() == expected, "symbol layer member position");
            layout.end();
        };
        layout.begin(u"Pins");
        if (number == 0) member(1);
        layout.end();
        layout.begin(u"Shapes");
        if (number == 1) for (const int ordinal : {1, 2, 5, 6}) member(ordinal);
        layout.end();
        layout.end();
    }
    layout.end();

    const auto reopened = component::read_asc(saved);
    const auto restored = first_component(reopened).child("Parts").child("Part");
    const auto restored_pins = restored.child("Pins");
    const auto restored_shapes = restored.child("Shapes");
    require(restored_pins.child_count("Pin") == 4 && restored_shapes.child_count("Shape") == 8,
        "enabled and disabled symbol records remain in the body");
    require(!restored_pins.child("Pin", 2).boolean("Enabled") && !restored_shapes.child("Shape", 3).boolean("Enabled"),
        "the omitted layer members remain disabled after reopening");
    const auto type_zero = restored_shapes.child("Shape", 4);
    require(type_zero.boolean("Enabled") && type_zero.integer("Type") == 0,
        "the enabled type-zero row remains in the symbol body");
}

void save_vector_text_from_binary(const std::filesystem::path& fixtures) {
    const auto document = component::read_eli(load_bytes(fixtures / "text_33.eli"));
    const auto drawing = first_component(document).child("Pattern").child("Shapes").child("Shape");
    require(drawing.boolean("FontMono"), "binary fixture uses monospaced vector text");
    const auto first = component::write_asc(document);
    const auto reopened = component::read_asc(first);
    const auto restored = first_component(reopened).child("Pattern").child("Shapes").child("Shape");
    require(!restored.boolean("FontMono") && drawing.boolean("FontMono"), "ASC projects the destination font selection");
    require(component::write_asc(reopened) == first, "first write calculates the receiving text box");
}

void read_symbol_point_tables() {
    auto document = component::new_library();
    auto entry = document.root().child("Library").child("Components").add("Component", component::new_component(u"Symbol"));
    auto shapes = entry.child("Parts").child("Part").child("Shapes");
    auto text = shapes.add("Shape", component::new_drawing(10));
    (void)text.child("Points_New").add("pt", {"Point", {{"X", 2.}, {"Y", 3.}}, {}});
    (void)text.child("TextLine").add("pt", {"TextLine", {{"Text", std::u16string{u"Label"}}}, {}});

    const auto saved = component::write_asc(document);
    const auto begin = saved.find(u"(Points");
    const auto current = saved.find(u"(Points_New", begin);
    require(begin != saved.npos && current != saved.npos, "both symbol point tables are present");
    asc::Reader compatibility{std::u16string_view(saved).substr(begin), asc::Dialect::library};
    compatibility.begin(u"Points");
    compatibility.begin(u"pt");
    const auto x = compatibility.number().value, y = compatibility.number().value;
    compatibility.end();
    compatibility.discard_record_body();
    const auto old_count = compatibility.position();
    asc::Reader anchors{std::u16string_view(saved).substr(current), asc::Dialect::library};
    anchors.begin(u"Points_New");
    anchors.discard_record_body();
    const auto current_count = anchors.position();

    auto legacy_only = saved;
    legacy_only.erase(current, current_count);
    const auto decoded_legacy = component::read_asc(legacy_only);
    const auto decoded_points = [](const Document& library) {
        return first_component(library).child("Parts").child("Part").child("Shapes").child("Shape").child("Points_New");
    };
    const auto legacy_point = decoded_points(decoded_legacy);
    require(legacy_point.child_count("pt") == 1 && legacy_point.child("pt").number("X") == x
        && legacy_point.child("pt").number("Y") == y, "a text box without a current table still supplies its first corner as an anchor");
    const auto emitted = component::write_asc(decoded_legacy);
    require(component::write_asc(component::read_asc(emitted)) == emitted, "the recovered anchor saves stably");

    auto later = saved;
    later.insert(current+current_count, u" (Points (pt 7 11) (pt 8 12))");
    later.erase(begin, old_count);
    const auto decoded_later = component::read_asc(later);
    const auto later_point = decoded_points(decoded_later);
    require(later_point.child_count("pt") == 1 && later_point.child("pt").number("X") == 7.
        && later_point.child("pt").number("Y") == 11., "the later table selects the live anchor");

    auto legacy_line = legacy_only;
    const std::u16string_view text_type = u"(Type 10)";
    const auto type = legacy_line.find(text_type);
    require(type != legacy_line.npos, "symbol text drawing type");
    legacy_line.replace(type, text_type.size(), u"(Type 1)");
    const auto decoded_line = component::read_asc(legacy_line);
    require(decoded_points(decoded_line).child_count("pt") == 2, "legacy line vertices remain editable");
}

void write_unavailable_symbol_groups() {
    auto document = component::new_library();
    const auto entry = document.root().child("Library").child("Components").add("Component", component::new_component(u"Symbol"));
    const auto part = entry.child("Parts").child("Part");
    const auto group = part.child("Groups").add("pt", pattern::new_group());
    auto pins = part.child("Pins");
    auto connected = pins.add("Pin", component::new_pin());
    auto unavailable = pins.add("Pin", component::new_pin());
    auto overlapping = pins.add("Pin", component::new_pin());
    const auto missing = UnresolvedReference{{{"Index", std::int64_t{1}}}};
    connected.set("Group", group);
    unavailable.set("Group", missing);
    overlapping.set("Group", UnresolvedReference{{{"Index", std::int64_t{0}}}});
    auto drawing = part.child("Shapes").add("Shape", component::new_drawing());
    drawing.update({{"Type", std::int64_t{0}}, {"Enabled", false}, {"Group", missing}});

    for (const auto version : component::asc_write_versions()) {
        ConversionReport report;
        component::AscOutputContext context;
        context.version = version;
        context.diagnostics.report = &report;
        const auto text = component::write_asc(document, context);
        const auto saved = component::read_asc(text);
        const auto restored = first_component(saved).child("Parts").child("Part");
        const auto restored_pins = restored.child("Pins");
        require(restored_pins.child("Pin", 0).target("Group") == restored.child("Groups").child("pt"),
            "ASC keeps the existing group connection");
        require(restored_pins.child("Pin", 1).get("Group") == Value{missing},
            "ASC keeps an unavailable pin group beyond the saved group table");
        require(restored.child("Shapes").child("Shape").get("Group") == Value{missing},
            "ASC keeps an inactive drawing with its unavailable group");
        require(std::holds_alternative<Null>(restored_pins.child("Pin", 2).get("Group")),
            "ASC leaves a colliding unavailable group unassigned");
        const auto group_notices = [&](Severity severity) {
            return std::ranges::count_if(report.notices, [=](const auto& notice) {
                return notice.rule == "unresolved-local-reference" && notice.severity == severity;
            });
        };
        require(group_notices(Severity::info) == 2 && group_notices(Severity::warning) == 1,
            "ASC distinguishes preserved and colliding group selectors");
        require(component::write_asc(saved, context) == text, "ASC unavailable group output is stable");
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        require(argc == 2, "expected standalone component fixture directory");
        multipart(argv[1]);
        selections(argv[1]);
        write_controls(argv[1]);
        write_attachment(argv[1]);
        write_footprint_text_orientation();
        write_symbol_layers(argv[1]);
        save_vector_text_from_binary(argv[1]);
        read_symbol_point_tables();
        write_unavailable_symbol_groups();
        rejected();
        std::cout << "Component ASC read, edit and write checks passed.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
