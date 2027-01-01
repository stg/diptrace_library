#include <diptrace/pattern.hpp>
#include <diptrace/xml.hpp>
#include <diptrace/wire.hpp>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool value) { ++checks; if (!value) throw std::runtime_error("pattern XML check failed: " + std::to_string(checks)); }
template<class Error, class Action> void rejects(Action action) {
    bool caught = false; try { action(); } catch (const Error&) { caught = true; } check(caught);
}
Record add(Document& document, const Record& parent, std::string_view kind, RecordInit initial) {
    auto result = document.create(initial); auto owner = parent; owner.append(kind, result); return result;
}
Document control(bool missing = false) {
    auto document = pattern::new_library(u"XML \u03a9", u"Unicode & styles");
    auto library = document.root().child("Library");
    auto p = add(document, library.child("Patterns"), "Pattern", pattern::new_pattern(u"Example"));
    auto first = add(document, p.child("Pads"), "Pad", pattern::new_pad(u"1", u"Signal", 3, 6));
    for (const auto name : {"PadHole", "PadHoleH", "PadHoleType", "SurfacePad", "Sided", "PadShape_X", "PadShape_Y", "PadCorner",
            "PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide", "CustomSwell_New", "CustomShrink_New"}) first.set(name, p.get(name));
    for (const auto [own, def] : {std::pair{"PadWidth_New", "PadWidth"}, {"PadHeight_New", "PadHeight"}, {"PadShape_New", "PadShape"},
            {"DisableTopMask", "TopMask_State"}, {"DisableBottomMask", "BotMask_State"}, {"DisableTopPaste", "TopPaste_State"}, {"DisableBottomPaste", "BotPaste_State"}}) first.set(own, p.get(def));
    first.set("Standard", true);
    auto second = first.copy_to(p.child("Pads"), "Pad"); second.update({{"X", 9.}, {"StringNumber", u"2"}, {"Standard", false}});
    auto text = add(document, p.child("Shapes"), "Shape", pattern::new_drawing(7));
    (void)add(document, text.child("Points_New"), "pt", {"Point", {{"X", 3.}, {"Y", 9.}}, {}});
    (void)add(document, text.child("TextLine"), "pt", {"TextLine", {{"Text", u"Text \u03a9 & <value>\r\n\U0001f642"}}, {}});
    text.update({{"FontSize", 2.5}, {"FontMono", true}, {"FontWidth", .3}, {"Pad", second}});
    auto group = add(document, p.child("Pattern_Groups"), "pt", pattern::new_group()); first.set("Group", group); text.set("Group", group);
    auto d = add(document, p.child("Dimensions"), "Dimension", pattern::new_dimension()); d.update({{"Attachment1", first}, {"Anchor1", std::int64_t{0}}, {"X1", 3.}, {"Y1", 6.}});
    auto category = add(document, library.child("Categories"), "Category", {"CatalogCategory", {{"Name", u"Passives"}, {"Index", std::int64_t{7}}}, {}}); p.set("Category", category);
    (void)add(document, p.child("UserFields"), "UserField", {"UserField", {{"Name", u"Supplier"}, {"Value", u"Example"}, {"Type", std::int64_t{0}}}, {}});
    if (missing) text.set("Pad", UnresolvedReference{{{"Index", std::int64_t{1}}}});
    document.validate(); return document;
}
std::vector<std::uint8_t> normalized(std::vector<std::uint8_t> bytes) {
    wire::Reader reader(bytes); (void)reader.take(7); const auto version = reader.integer(); (void)reader.integer(); (void)reader.text(); (void)reader.text();
    if (version >= 26) std::fill_n(bytes.begin()+static_cast<std::ptrdiff_t>(reader.position()), 4, std::uint8_t{0});
    return bytes;
}
struct Capture : xml::Events {
    struct Entry { std::string name; std::map<std::string, std::string> attributes; };
    std::vector<Entry> entries;
    void start(std::string_view name, std::span<const xml::Attribute> attrs, xml::Position) override {
        Entry entry{std::string(name), {}}; for (const auto& v : attrs) entry.attributes[std::string(v.name)] = v.value; entries.push_back(std::move(entry));
    }
    void end(std::string_view, xml::Position) override {}
    void text(std::string_view, xml::Position) override {}
    std::vector<Entry> named(std::string_view name) const { std::vector<Entry> result; for (const auto& entry : entries) if (entry.name == name) result.push_back(entry); return result; }
};
void check_older_explicit_style_reuse() {
    auto document = control();
    auto pads = document.root().child("Library").child("Patterns").child("Pattern").child("Pads");
    auto top = pads.child("Pad", 1);
    auto bottom = top.copy_to(pads, "Pad");
    bottom.update({{"StringNumber", u"3"}, {"X", 15.}, {"Sided", true}});
    auto offset_top = top.copy_to(pads, "Pad");
    offset_top.update({{"StringNumber", u"4"}, {"X", 21.}, {"PadShape_X", .75}});
    auto offset_bottom = offset_top.copy_to(pads, "Pad");
    offset_bottom.update({{"StringNumber", u"5"}, {"X", 27.}, {"Sided", true}});

    const auto text = pattern::write_libxml(document, {.version = "4.3.0.5"});
    Capture capture; xml::parse(text, capture);
    const auto rows = capture.named("Pad");
    check(rows.size() == 5 && capture.named("PadStyle").size() == 4);
    check(rows[1].attributes.at("Style") == rows[2].attributes.at("Style"));
    check(rows[0].attributes.at("Style") != rows[1].attributes.at("Style"));
    check(rows[3].attributes.at("Style") != rows[4].attributes.at("Style"));

    const auto reopened = pattern::read_libxml(text).root().child("Library").child("Patterns").child("Pattern").child("Pads");
    check(!reopened.child("Pad", 1).boolean("Sided") && reopened.child("Pad", 2).boolean("Sided"));
    check(reopened.child("Pad").boolean("Standard") && !reopened.child("Pad", 1).boolean("Standard")
        && !reopened.child("Pad", 2).boolean("Standard"));
    check(reopened.child("Pad", 3).number("PadShape_X") == .75 && reopened.child("Pad", 4).number("PadShape_X") == .75);
}
void check_reference_prefix() {
    auto document = control();
    auto footprint = document.root().child("Library").child("Patterns").child("Pattern");
    const auto pattern_row = [](const Document& doc) { return doc.root().child("Library").child("Patterns").child("Pattern"); };
    footprint.set("RefDes", u"");
    check(!pattern_row(pattern::read_lib(pattern::write_lib(document))).has("RefDes"));
    check(!pattern_row(pattern::read_asc(pattern::write_asc(document))).has("RefDes"));
    for (const auto version : {"4.3.0.5", "5.3.5.1"}) {
        auto text = pattern::write_libxml(document, {.version = version});
        check(text.find("RefDes=") == std::string::npos && footprint.has("RefDes"));
        text.insert(text.find("<Pattern ") + std::string_view{"<Pattern"}.size(), " RefDes=\"\"");
        const auto reopened = pattern::read_libxml(text);
        check(!pattern_row(reopened).has("RefDes"));
        check(!pattern_row(pattern::read_lib(pattern::write_lib(reopened))).has("RefDes"));
    }

    footprint.set("RefDes", u"J");
    check(pattern_row(pattern::read_lib(pattern::write_lib(document))).text("RefDes") == u"J");
    check(pattern_row(pattern::read_asc(pattern::write_asc(document))).text("RefDes") == u"J");
    check(pattern_row(pattern::read_libxml(pattern::write_libxml(document))).text("RefDes") == u"J");
}
void check_older_unnamed_pattern() {
    auto document = pattern::new_library();
    auto patterns = document.root().child("Library").child("Patterns");
    auto unnamed = add(document, patterns, "Pattern", pattern::new_pattern(u""));
    (void)add(document, unnamed.child("Pads"), "Pad", pattern::new_pad(u"1"));
    (void)add(document, patterns, "Pattern", pattern::new_pattern(u"Named"));
    for (const auto version : pattern::xml_write_versions()) {
        const auto text = pattern::write_libxml(document, {.version = std::string(version)});
        Capture elements; xml::parse(text, elements);
        check(elements.named("Name").size() == (version == "4.3.0.5" ? 1 : 2));
        const auto saved = pattern::read_libxml(text).root().child("Library").child("Patterns");
        check(saved.child("Pattern").text("Name").empty());
        check(saved.child("Pattern").child("Pads").child_count("Pad") == 1);
        check(saved.child("Pattern", 1).text("Name") == u"Named");
    }
}
void check_older_group_keys() {
    auto document = control();
    auto pattern = document.root().child("Library").child("Patterns").child("Pattern");
    auto groups = pattern.child("Pattern_Groups");
    auto inactive = groups.add("pt", pattern::new_group());
    inactive.set("Enabled", false);
    auto active = groups.add("pt", pattern::new_group());
    const auto pads = pattern.child("Pads").children("Pad");
    auto first = pads[0], second = pads[1];
    first.set("Group", UnresolvedReference{{{"Index", std::int64_t{1}}}});
    second.set("Group", active);
    for (const auto version : {"4.3.0.5", "4.9.5.0"}) {
        ConversionReport report;
        const auto text = pattern::write_libxml(document, {version, LengthUnit::mm, {&report}});
        Capture capture; xml::parse(text, capture);
        const auto definitions = capture.named("Group"), members = capture.named("Pad");
        check(definitions.size() == 2 && definitions[0].attributes.at("Id") == "0" &&
            definitions[1].attributes.at("Id") == "1");
        check(!members[0].attributes.contains("Group") && members[1].attributes.at("Group") == "1");
        check(std::any_of(report.notices.begin(), report.notices.end(), [](const auto& notice) {
            return notice.rule == "unresolved-local-reference" && notice.severity == Severity::warning;
        }));
        check(first.integer("UnresolvedGroupId") == 1 && second.target("Group") == active);
    }
}

void check_pattern_metadata() {
    auto document = control();
    auto patterns = document.root().child("Library").child("Patterns");
    auto unclassified = patterns.child("Pattern").copy_to(patterns, "Pattern");
    unclassified.update({{"Name", u"Unclassified"}, {"Category", Null{}},
        {"Pattern_Manufacturer", u"Fixture Vendor"}, {"Datasheet", u"https://example.invalid/pattern"}});
    for (const auto version : pattern::xml_write_versions()) {
        const auto text = pattern::write_libxml(document, {.version = std::string(version)});
        const auto manufacturer = text.find("<Manufacturer>Fixture Vendor</Manufacturer>");
        const auto datasheet = text.find("<Datasheet>https://example.invalid/pattern</Datasheet>");
        check(manufacturer < datasheet && datasheet != std::string::npos);
        Capture elements; xml::parse(text, elements);
        const auto categories = elements.named("Category");
        // The catalogue row and the selected pattern retain their classification.
        check(categories.size() == 2);
        const auto reopened = pattern::read_libxml(text).root().child("Library").child("Patterns");
        check(reopened.child("Pattern").target("Category").has_value());
        const auto saved = reopened.child("Pattern", 1);
        check(!saved.target("Category") && saved.integer("Pattern_CategoryIndex") == -1);
        check(saved.text("Pattern_Manufacturer") == u"Fixture Vendor" &&
            saved.text("Datasheet") == u"https://example.invalid/pattern");
    }
}

void verify() {
    check_older_group_keys();
    check_older_explicit_style_reuse();
    check_reference_prefix();
    check_older_unnamed_pattern();
    check_pattern_metadata();
    check(LengthScale{}.to_shared(12) == 36 && LengthScale{}.from_shared(36) == 12);
    check(LengthScale{LengthUnit::inch}.to_shared(1) == 76.2 && LengthScale{LengthUnit::mil}.to_shared(1000) == 76.2);
    check(LengthScale{}.xml_point({3, 6}) == geometry::Point{1, -2});
    check(LengthScale{}.area_to_shared(4) == 36 && LengthScale{}.area_from_shared(36) == 4);
    auto blank = pattern::new_library();
    const auto library = blank.root().child("Library");
    (void)add(blank, library.child("Patterns"), "Pattern", pattern::new_pattern(u"Blank footprint"));
    (void)add(blank, library.child("Categories"), "Category", {"CatalogCategory", {{"Name", u"Empty"}, {"Index", std::int64_t{7}}}, {}});
    const auto classified = add(blank, library.child("Categories"), "Category",
        {"CatalogCategory", {{"Name", u"Packages"}, {"Index", std::int64_t{12}}}, {}});
    (void)add(blank, classified, "Type", {"CatalogType", {{"Name", u"Through hole"}, {"Index", std::int64_t{9}}}, {}});
    for (const auto version : {"4.3.0.5", "5.3.5.1"}) {
        const auto text = pattern::write_libxml(blank, {.version = version});
        Capture elements; xml::parse(text, elements);
        const auto reopened_library = pattern::read_libxml(text).root().child("Library");
        const auto categories = reopened_library.child("Categories");
        const auto key = std::string_view(version) == "4.3.0.5" ? 9 : 0;
        check(elements.named("Types").size() == 2 && elements.named("SubTypes").size() == 1);
        check(categories.child("Category").child_count("Type") == 0
            && categories.child("Category", 1).child("Type").integer("Index") == key
            && categories.child("Category", 1).child("Type").child_count("Subtype") == 0);
        const auto reopened = reopened_library.child("Patterns").child("Pattern");
        for (const auto collection : {"Pads", "Shapes", "Holes", "Dimensions"}) {
            check(elements.named(collection).empty());
            check(reopened.child(collection).child_count() == 0);
        }
    }
    auto document = control(); const auto before = normalized(pattern::write_lib(document));
    ConversionReport report; pattern::XmlOutputContext context; context.diagnostics.report = &report;
    const auto current = pattern::write_libxml(document, context); Capture parsed; xml::parse(current, parsed);
    check(parsed.named("Categories").size() == 1 && parsed.named("Catalog").empty());
    check(parsed.entries.front().attributes.at("Version") == "5.3.5.1" && parsed.entries.front().attributes.at("Units") == "mm");
    check(parsed.named("PadStyle").size() == 1 && parsed.named("Pad").size() == 2);
    check(parsed.named("Pad")[0].attributes.at("Style") == parsed.named("Pad")[1].attributes.at("Style"));
    check(parsed.named("Pad")[1].attributes.at("DefStyle") == "N");
    check(current.find("FontSizeFloat=\"2.5\"") != std::string::npos && current.find("FontMono=\"Y\"") != std::string::npos);
    check(current.find("&amp;") != std::string::npos && current.find("&#13;") != std::string::npos);
    check(normalized(pattern::write_lib(document)) == before);
    context.version = "4.3.0.5"; report.clear(); const auto older = pattern::write_libxml(document, context); Capture legacy; xml::parse(older, legacy);
    check(legacy.named("PadStyle").size() == 2 && legacy.named("Pad")[0].attributes.at("Style") != legacy.named("Pad")[1].attributes.at("Style"));
    check(older.find("FontSizeFloat") == std::string::npos && older.find("DefStyle=") == std::string::npos && older.find("PadId=") == std::string::npos);
    for (const auto rule : {"monospaced-font", "fractional-font-size", "drawing-pad-reference"}) check(std::any_of(report.notices.begin(), report.notices.end(), [&](const auto& notice) { return notice.rule == rule && notice.format == "libxml"; }));
    auto first = document.root().child("Library").child("Patterns").child("Pattern").child("Pads").child("Pad");
    first.set("Sided", true);
    report.clear();
    const auto opposite_side = pattern::read_libxml(pattern::write_libxml(document, context));
    const auto saved_pattern = opposite_side.root().child("Library").child("Patterns").child("Pattern");
    const auto saved_pad = saved_pattern.child("Pads").child("Pad");
    check(saved_pad.boolean("Standard") && saved_pad.boolean("Sided") && !saved_pattern.boolean("Sided"));
    check(std::none_of(report.notices.begin(), report.notices.end(), [](const auto& notice) { return notice.rule == "pad-standard-style"; }));
    first.set("PadHoleH", 2.);
    report.clear();
    const auto adapted = pattern::read_libxml(pattern::write_libxml(document, context));
    const auto adapted_pad = adapted.root().child("Library").child("Patterns").child("Pattern").child("Pads").child("Pad");
    check(!adapted_pad.boolean("Standard") && adapted_pad.number("PadHoleH") == first.number("PadHoleH") && first.boolean("Standard"));
    check(std::count_if(report.notices.begin(), report.notices.end(), [](const auto& notice) {
        return notice.rule == "pad-standard-style" && notice.severity == Severity::warning;
    }) == 1);
    context.version.reset();
    report.clear();
    const auto full = pattern::read_libxml(pattern::write_libxml(document, context));
    check(full.root().child("Library").child("Patterns").child("Pattern").child("Pads").child("Pad").boolean("Standard"));
    check(std::none_of(report.notices.begin(), report.notices.end(), [](const auto& notice) { return notice.rule == "pad-standard-style"; }));
    auto unavailable = control(true); context.version.reset(); Capture missing; xml::parse(pattern::write_libxml(unavailable, context), missing);
    check(missing.named("Pad")[0].attributes.at("Id") == "2" && missing.named("Shape")[0].attributes.at("PadId") == "1");
    context.version = "0.0"; rejects<UnsupportedFileError>([&] { (void)pattern::write_libxml(document, context); });
    context.version.reset(); context.units = static_cast<LengthUnit>(99); rejects<std::invalid_argument>([&] { (void)pattern::write_libxml(document, context); });
    check(pattern::xml_write_versions().size() == 4);
    auto optional = control();
    auto pad = optional.root().child("Library").child("Patterns").child("Pattern").child("Pads").child("Pad");
    (void)add(optional, pad, "PadTerminal", {"PadTerminal", {{"Type", std::int64_t{0}}, {"X", 0.}, {"Y", 0.}, {"Angle", 0.},
        {"ShapeWidth", 1.}, {"ShapeHeight", 2.}, {"ShapeCorner", 0.}}, {}});
    optional.validate();
    Capture no_contour; xml::parse(pattern::write_libxml(optional), no_contour);
    check(no_contour.named("Terminal").size() == 1);
}
void write(const char* path, std::string_view bytes) { std::ofstream file(path, std::ios::binary); file.write(bytes.data(), static_cast<std::streamsize>(bytes.size())); if (!file) throw std::runtime_error("output write failed"); }
void write(const char* path, std::span<const std::uint8_t> bytes) { write(path, {reinterpret_cast<const char*>(bytes.data()), bytes.size()}); }
}
int main(int argc, char** argv) {
    try {
        if (argc == 4 && std::string_view(argv[1]) == "--write-control") { auto document = control(); write(argv[2], pattern::write_libxml(document)); write(argv[3], pattern::write_lib(document)); return 0; }
        if (argc >= 4 && argc <= 6 && std::string_view(argv[1]) == "--convert-lib") {
            std::ifstream file(argv[2], std::ios::binary); if (!file) throw std::runtime_error("input open failed");
            const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()}; auto document = pattern::read_lib(bytes);
            pattern::XmlOutputContext context; if (argc >= 5) context.version = argv[4]; if (argc == 6) context.units = length_unit(argv[5]);
            write(argv[3], pattern::write_libxml(document, context)); return 0;
        }
        if (argc == 4 && (std::string_view(argv[1]) == "--convert-xml" || std::string_view(argv[1]) == "--cycle-xml")) {
            std::ifstream file(argv[2], std::ios::binary); if (!file) throw std::runtime_error("input open failed");
            const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
            auto document = pattern::read_libxml(bytes);
            if (std::string_view(argv[1]) == "--convert-xml") write(argv[3], pattern::write_lib(document));
            else write(argv[3], pattern::write_libxml(document));
            return 0;
        }
        if (argc != 1) throw std::invalid_argument("unknown XML test option");
        verify(); std::cout << checks << " pattern XML checks passed\n"; return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
