#include <diptrace/pattern.hpp>
#include <diptrace/wire.hpp>
#include <diptrace/detail/footprint_model.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool value) { ++checks; if (!value) throw std::runtime_error("LIB check failed: " + std::to_string(checks)); }
std::vector<std::uint8_t> normalized(std::vector<std::uint8_t> data) {
    wire::Reader header(data); (void)header.take(7); const auto version = header.integer();
    (void)header.integer(); (void)header.text(); (void)header.text();
    if (version >= 26) std::fill_n(data.begin() + static_cast<std::ptrdiff_t>(header.position()), 4, std::uint8_t{0});
    return data;
}
Document fixture() {
    auto document = pattern::new_library(u"Native control", u"Header and geometry");
    auto p = document.create(pattern::new_pattern(u"Offset footprint"));
    auto patterns = document.root().child("Library").child("Patterns"); patterns.append("Pattern", p);
    auto pad = document.create(pattern::new_pad(u"1", u"Signal", 10, 20));
    auto pads = p.child("Pads"); pads.append("Pad", pad);
    pad.update({{"PadWidth_New", 2.}, {"PadHeight_New", 4.}, {"SurfacePad", true}});
    auto fields = p.child("UserFields");
    auto user = document.create({"UserField", {{"Name", u"Link"}, {"Value", u"https://example.com"}, {"Type", std::int64_t{1}}}, {}});
    fields.append("UserField", user);
    auto text = document.create(pattern::new_drawing(7)); auto shapes = p.child("Shapes"); shapes.append("Shape", text);
    auto anchor = document.create({"Point", {{"X", 12.}, {"Y", 25.}}, {}}); auto points = text.child("Points_New"); points.append("pt", anchor);
    auto line = document.create({"TextLine", {{"Text", u"Vector label"}}, {}}); auto lines = text.child("TextLine"); lines.append("pt", line);
    text.update({{"FontSize", 2.5}, {"FontMono", true}}); text.set("Pad", pad);
    auto group = document.create(pattern::new_group()); auto groups = p.child("Pattern_Groups"); groups.append("pt", group);
    pad.set("Group", group); text.set("Group", group);
    auto dimension = document.create(pattern::new_dimension()); auto dimensions = p.child("Dimensions"); dimensions.append("Dimension", dimension);
    dimension.update({{"Attachment1", pad}, {"Anchor1", std::int64_t{0}}, {"X1", 10.}, {"Y1", 20.}});
    return document;
}
Record add(Document& document, const Record& owner, std::string_view kind, RecordInit initial) {
    auto node = document.create(initial); auto parent = owner; parent.append(kind, node); return node;
}
void complex_relationships() {
    auto document = fixture();
    auto library = document.root().child("Library"), p = library.child("Patterns").child("Pattern");
    auto pad = p.child("Pads").child("Pad"), group = p.child("Pattern_Groups").child("pt");
    auto category = add(document, library.child("Categories"), "Category",
        {"CatalogCategory", {{"Name", u"Category"}, {"Index", std::int64_t{80}}}, {}});
    auto type = add(document, category, "Type", {"CatalogType", {{"Name", u"Type"}, {"Index", std::int64_t{200}}}, {}});
    auto subtype = add(document, type, "Subtype", {"CatalogSubtype", {{"Name", u"Subtype"}, {"Index", std::int64_t{500}}}, {}});
    p.set("Category", category);
    auto classification = add(document, p.child("Pattern_CategoryTypes"), "CategoryType", {"LibraryClassification", {}, {}});
    classification.update({{"TypeDefinition", type}, {"SubTypeDefinition", subtype}});
    auto shape = add(document, p.child("Shapes"), "Shape", pattern::new_drawing(8));
    for (const auto x : {9., 10., 11.})
        (void)add(document, shape.child("Points_New"), "pt", {"Point", {{"X", x}, {"Y", 20.}}, {}});
    auto terminal = add(document, pad, "PadTerminal", {"PadTerminal", {{"Type", std::int64_t{3}}, {"X", 0.}, {"Y", 0.},
        {"Angle", .3}, {"ShapeWidth", 1.}, {"ShapeHeight", 2.}, {"ShapeCorner", 0.}},
        {{"ShapePoints", {"Points", {}, {{"pt", {"Point", {{"X", 0.}, {"Y", 0.}}, {}}}}}}}});
    auto hole = add(document, p.child("Holes"), "Hole", {"LibraryHole", {{"Enabled", true}, {"Locked", false},
        {"X", 10.}, {"Y", 20.}, {"Diam", .5}, {"HoleDiam", .4}}, {}});
    hole.set("Group", group);
    auto d = add(document, p.child("Dimensions"), "Dimension", pattern::new_dimension());
    d.update({{"Attachment1", shape.child("Points_New").child("pt", 1)}, {"Attachment2", terminal.child("ShapePoints").child("pt")}});
    auto missing = add(document, p.child("Dimensions"), "Dimension", pattern::new_dimension());
    missing.update({{"Attachment1", UnresolvedReference{{{"Connected", std::int64_t{3}}, {"Point", std::int64_t{99}}}}},
        {"AttachmentContainer1", terminal}, {"Attachment2", hole}, {"Anchor2", std::int64_t{4}}});
    (void)add(document, p, "Suppliers", {"Suppliers", {{"PartNumber", u"Part 1"}, {"Manufacturer", u"Maker"},
        {"Pattern", u"Package"}, {"Supplier", u"Seller"}, {"Currency", u"EUR"}}, {}});
    ConversionReport report; pattern::LibOutputContext context; context.diagnostics.report = &report;
    const auto original = pattern::write_lib(document, context);
    const auto source = original;
    auto restored = pattern::read_lib(original);
    check(original == source);
    auto q = restored.root().child("Library").child("Patterns").child("Pattern");
    auto current_pad = q.child("Pads").child("Pad"), current_shape = q.child("Shapes").child("Shape", 1);
    auto current_terminal = current_pad.child("PadTerminal");
    check(q.target("Category") == restored.root().child("Library").child("Categories").child("Category"));
    auto current_classification = q.child("Pattern_CategoryTypes").child("CategoryType");
    check(current_classification.target("SubTypeDefinition") == q.target("Category")->child("Type").child("Subtype"));
    auto dims = q.child("Dimensions");
    check(dims.child("Dimension", 1).target("Attachment1") == current_shape.child("Points_New").child("pt", 1));
    check(dims.child("Dimension", 1).target("Attachment2") == current_terminal.child("ShapePoints").child("pt"));
    check(!dims.child("Dimension", 2).target("Attachment1") && !dims.child("Dimension", 2).target("AttachmentContainer1"));
    check(report.notices.size() == 1 && report.notices.front().rule == "unresolved-local-reference" &&
        report.notices.front().severity == Severity::warning && missing.target("AttachmentContainer1") == terminal && missing.integer("Point1") == 99);
    check(dims.child("Dimension", 2).target("Attachment2") == q.child("Holes").child("Hole") && dims.child("Dimension", 2).integer("Point2") == 4);
    check(q.child("Suppliers").text("PartNumber") == u"Part 1");
    // Construct a missing-child input by changing one uniquely identified public
    // endpoint tuple. Normal output intentionally unassigns unavailable targets.
    // The reader must nevertheless retain the known container of such an input.
    wire::Writer endpoint;
    for (const auto code : {3, 1, 0, 1}) endpoint.integer(code);
    auto unavailable_input = original;
    const auto found = std::search(unavailable_input.begin(), unavailable_input.end(), endpoint.data().begin(), endpoint.data().end());
    check(found != unavailable_input.end() && std::search(found + static_cast<std::ptrdiff_t>(endpoint.data().size()), unavailable_input.end(),
        endpoint.data().begin(), endpoint.data().end()) == unavailable_input.end());
    wire::Writer unavailable_point; unavailable_point.integer(99);
    std::copy(unavailable_point.data().begin(), unavailable_point.data().end(), found + 9);
    auto incomplete = pattern::read_lib(unavailable_input);
    auto incomplete_p = incomplete.root().child("Library").child("Patterns").child("Pattern");
    auto incomplete_d = incomplete_p.child("Dimensions").child("Dimension", 1);
    check(incomplete_d.target("AttachmentContainer2") == incomplete_p.child("Pads").child("Pad").child("PadTerminal") && incomplete_d.integer("Point2") == 99);
    // Edit imported identities, then encode fresh data. All referring projections
    // follow current collections/labels, without a rebuild or source payload.
    current_shape.child("Points_New").child("pt", 1).move_to(current_shape.child("Points_New"), "pt", 0);
    q.target("Category")->set("Name", u"Renamed");
    current_pad.set("StringNumber", u"42");
    check(dims.child("Dimension", 1).integer("Point1") == 0 && q.text("Pattern_CategoryName") == u"Renamed");
    auto rewritten = pattern::write_lib(restored);
    auto edited = pattern::read_lib(rewritten);
    auto final = edited.root().child("Library").child("Patterns").child("Pattern");
    check(final.child("Pads").child("Pad").text("StringNumber") == u"42" && final.text("Pattern_CategoryName") == u"Renamed");
    check(final.child("Dimensions").child("Dimension", 1).integer("Point1") == 0);
    check(normalized(pattern::write_lib(edited)) == normalized(rewritten));
}
void receiving_geometry_cache() {
    for (const auto angle : {.314159265, 1.570796327, 2.17892345}) {
        auto document = pattern::new_library();
        auto p = add(document, document.root().child("Library").child("Patterns"), "Pattern", pattern::new_pattern(u"Precision control"));
        auto pad = add(document, p.child("Pads"), "Pad", pattern::new_pad(u"1", u"Pad", 1.12345, -3.78765));
        pad.update({{"PadWidth_New", 1.234567}, {"PadHeight_New", 2.345678}, {"PadAngle", angle}, {"Standard", false}});
        const auto bytes = pattern::write_lib(document);
        wire::Reader header(bytes); (void)header.take(7); check(header.integer() == 26 && header.integer() == 1);
        (void)header.text(); (void)header.text(); (void)header.take(4); check(header.integer() == 0);
        for (int i = 0; i < 4; ++i) (void)header.boolean();
        const auto width = header.number(), height = header.number();
        auto restored = pattern::read_lib(bytes);
        const auto body = *detail::footprint_body_bounds(restored.root().child("Library").child("Patterns").child("Pattern"));
        check(width == wire::number_ticks(body.width()) / 10'000. && height == wire::number_ticks(body.height()) / 10'000.);
        check(pad.number("X") == 1.12345 && pad.number("Y") == -3.78765 && pad.number("PadAngle") == angle);
        check(normalized(pattern::write_lib(restored)) == normalized(bytes));
    }
}
void half_tick_footprint_frame() {
    auto document = pattern::new_library();
    const auto p = add(document, document.root().child("Library").child("Patterns"), "Pattern", pattern::new_pattern());
    const auto pad = [&](std::u16string number, double x, double width) {
        auto row = add(document, p.child("Pads"), "Pad", pattern::new_pad(std::move(number), u"", x, 0.));
        row.update({{"PadWidth_New", width}, {"PadHeight_New", .5}, {"PadShape_New", std::int64_t{2}},
            {"SurfacePad", true}, {"Standard", false}});
    };
    pad(u"1", -3.0002, 6.0517);
    pad(u"2", -8.5336, 3.9184);
    const auto shape = add(document, p.child("Shapes"), "Shape", pattern::new_drawing(1));
    for (const auto x : {1.3784, 4.9407})
        (void)add(document, shape.child("Points_New"), "pt", {"Point", {{"X", x}, {"Y", .1234}}, {}});

    for (int pass = 0; pass < 3; ++pass) {
        document = pattern::read_lib(pattern::write_lib(document));
        const auto footprint = document.root().child("Library").child("Patterns").child("Pattern");
        const auto vertex = footprint.child("Shapes").child("Shape").child("Points_New").child("pt", 1);
        check(std::abs(vertex.number("X") - footprint.number("OriginX") - 4.9407) < 1e-10);
    }
}
void verify() {
    complex_relationships();
    receiving_geometry_cache();
    half_tick_footprint_frame();
    auto document = fixture();
    auto pattern_row = document.root().child("Library").child("Patterns").child("Pattern");
    const auto pad = pattern_row.child("Pads").child("Pad");
    for (const auto revision : pattern::lib_write_versions()) {
        ConversionReport report; pattern::LibOutputContext context; context.version = revision; context.diagnostics.report = &report;
        const auto bytes = pattern::write_lib(document, context); wire::Reader input(bytes);
        const auto signature = input.take(7); check(signature[0] == 6 && signature[1] == 'D' && signature[6] == 'B');
        check(input.integer() == revision && input.integer() == 1);
        check(input.text() == u"Native control" && input.text() == u"Header and geometry");
        check(pad.number("X") == 10 && pad.number("Y") == 20);
        check((revision == 26) == report.notices.empty());
        report.clear(); check(report.notices.empty());
        auto restored = pattern::read_lib(bytes);
        check(restored.root().kind() == document.root().kind());
        auto p = restored.root().child("Library").child("Patterns").child("Pattern");
        check(!p.has("Value"));
        auto xml_restored = pattern::read_libxml(pattern::write_libxml(restored));
        check(!xml_restored.root().child("Library").child("Patterns").child("Pattern").has("Value"));
        auto current_pad = p.child("Pads").child("Pad"), shape = p.child("Shapes").child("Shape");
        check(current_pad.number("X") == 0 && current_pad.number("Y") == 0 && p.number("Width") == 2 && p.number("Height") == 4);
        check(p.number("OriginX") == -10 && p.number("OriginY") == -20);
        check(shape.number("FontSize") == (revision == 26 ? 2.5 : 2) && shape.boolean("FontMono") == (revision == 26));
        check((revision >= 25) == shape.target("Pad").has_value());
        check(p.child("Dimensions").child("Dimension").target("Attachment1") == current_pad);
        auto previous = normalized(pattern::write_lib(restored, context));
        for (int i = 0; i < 3; ++i) {
            auto next = pattern::read_lib(previous); const auto repeat = normalized(pattern::write_lib(next, context));
            check(repeat == previous); previous = repeat;
        }
    }
    pattern_row.set("Value", u"Reference value");
    auto with_value = pattern::read_lib(pattern::write_lib(document));
    auto xml_with_value = pattern::read_libxml(pattern::write_libxml(with_value));
    check(xml_with_value.root().child("Library").child("Patterns").child("Pattern").text("Value") == u"Reference value");
    pattern_row.set("Value", u"");
    auto xml_with_empty = pattern::read_libxml(pattern::write_libxml(document));
    auto empty_row = xml_with_empty.root().child("Library").child("Patterns").child("Pattern");
    check(empty_row.has("Value") && empty_row.text("Value").empty());
    auto without_value = pattern::read_lib(pattern::write_lib(document));
    check(!without_value.root().child("Library").child("Patterns").child("Pattern").has("Value"));
    check(pattern_row.has("Value") && pattern_row.text("Value").empty());
    ConversionReport report; pattern::LibOutputContext bad; bad.version = 999; bad.diagnostics.report = &report;
    bool rejected = false;
    try { (void)pattern::write_lib(document, bad); } catch (const UnsupportedFileError& error) {
        rejected = error.family == "pattern" && error.format == "lib" && error.reason == "version" && std::get<int>(*error.version) == 999;
    }
    check(rejected && report.notices.size() == 1 && report.notices.front().severity == Severity::error);
    wire::Writer raw; const std::uint8_t data[]{1, 2, 3}; raw.bytes(data); raw.bytes(raw.data());
    check(raw.data() == std::vector<std::uint8_t>({1, 2, 3, 1, 2, 3}));
    const auto complete = pattern::write_lib(document);
    for (std::size_t n = 0; n < complete.size(); ++n) {
        bool rejected_prefix = false;
        try { (void)pattern::read_lib(std::span(complete).first(n)); } catch (const std::exception&) { rejected_prefix = true; }
        check(rejected_prefix);
    }
    auto trailing = complete; trailing.push_back(0);
    bool rejected_trailing = false;
    try { (void)pattern::read_lib(trailing); } catch (const wire::ReadError&) { rejected_trailing = true; }
    check(rejected_trailing);
    check(pattern::read_lib(pattern::write_lib(pattern::new_library())).root().child("Library").child("Patterns").child_count() == 0);
}
}
int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string_view(argv[1]) == "--write") {
            const auto bytes = pattern::write_lib(fixture());
            std::ofstream out(argv[2], std::ios::binary); out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!out) throw std::runtime_error("could not write control output");
            return 0;
        }
        if (argc == 4 && std::string_view(argv[1]) == "--convert") {
            std::ifstream input(argv[2], std::ios::binary);
            if (!input) throw std::runtime_error("could not open control input");
            const std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
            auto document = pattern::read_lib(data);
            const auto bytes = pattern::write_lib(document);
            std::ofstream out(argv[3], std::ios::binary); out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (!out) throw std::runtime_error("could not write control output");
            return 0;
        }
        verify(); std::cout << checks << " LIB checks passed\n"; return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
