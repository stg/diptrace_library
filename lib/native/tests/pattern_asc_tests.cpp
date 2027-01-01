#include <diptrace/pattern.hpp>
#include <diptrace/asc.hpp>
#include <diptrace/wire.hpp>
#include <diptrace/detail/asc_pad.hpp>
#include <diptrace/detail/numeric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <numbers>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool value) { ++checks; if (!value) throw std::runtime_error("pattern ASC check failed: " + std::to_string(checks)); }
template<class Error, class Action> void rejects(Action action) {
    bool caught = false; try { action(); } catch (const Error&) { caught = true; } check(caught);
}
Record add(Document& document, const Record& parent, std::string_view kind, RecordInit initial) {
    auto result = document.create(initial); auto owner = parent; owner.append(kind, result); return result;
}
Document control() {
    auto document = pattern::new_library(u"Native \u03a9", u"Readable control");
    const auto library = document.root().child("Library");
    auto p = add(document, library.child("Patterns"), "Pattern", pattern::new_pattern(u"Package"));
    auto pad = add(document, p.child("Pads"), "Pad", pattern::new_pad(u"1", u"Signal", 10, 20));
    pad.update({{"PadWidth_New", 2.}, {"PadHeight_New", 4.}, {"Standard", false}, {"SurfacePad", true}, {"DisableTopMask", std::int64_t{3}}});
    (void)add(document, pad, "PadTerminal", {"PadTerminal",
        {{"Type", std::int64_t{0}}, {"X", 0.}, {"Y", 0.}, {"Angle", 0.},
         {"ShapeWidth", 1.}, {"ShapeHeight", 1.}, {"ShapeCorner", 0.}}, {}});
    auto text = add(document, p.child("Shapes"), "Shape", pattern::new_drawing(7));
    (void)add(document, text.child("Points_New"), "pt", {"Point", {{"X", 12.}, {"Y", 25.}}, {}});
    (void)add(document, text.child("TextLine"), "pt", {"TextLine", {{"Text", u"Line \"\u03a9\"\nnext"}}, {}});
    (void)add(document, text.child("TextLine"), "pt", {"TextLine", {{"Text", u"Tail"}}, {}});
    text.update({{"FontSize", 2.5}, {"FontMono", true}, {"TextAngle", .31}, {"Pad", pad}});
    auto group = add(document, p.child("Pattern_Groups"), "pt", pattern::new_group());
    pad.set("Group", group); text.set("Group", group);
    auto dimension = add(document, p.child("Dimensions"), "Dimension", pattern::new_dimension());
    dimension.update({{"Attachment1", pad}, {"Anchor1", std::int64_t{0}}, {"X1", 10.}, {"Y1", 20.}});
    auto category = add(document, library.child("Categories"), "Category", {"CatalogCategory", {{"Name", u"Passive"}, {"Index", std::int64_t{80}}}, {}});
    auto type = add(document, category, "Type", {"CatalogType", {{"Name", u"Type"}, {"Index", std::int64_t{200}}}, {}});
    auto subtype = add(document, type, "Subtype", {"CatalogSubtype", {{"Name", u"Subtype"}, {"Index", std::int64_t{500}}}, {}});
    (void)add(document, library.child("Categories"), "Category",
        {"CatalogCategory", {{"Name", u"Empty category"}, {"Index", std::int64_t{81}}}, {}});
    (void)add(document, category, "Type", {"CatalogType", {{"Name", u"Empty type"}, {"Index", std::int64_t{201}}}, {}});
    p.set("Category", category);
    auto classification = add(document, p.child("Pattern_CategoryTypes"), "CategoryType", {"LibraryClassification", {}, {}});
    classification.update({{"TypeDefinition", type}, {"SubTypeDefinition", subtype}});
    (void)add(document, p.child("UserFields"), "UserField", {"UserField", {{"Name", u"Vendor"}, {"Value", u"Acme"}, {"Type", std::int64_t{1}}}, {}});
    document.validate(); return document;
}
std::vector<std::uint8_t> stable(std::vector<std::uint8_t> bytes) {
    wire::Reader in(bytes); (void)in.take(7); const auto version = in.integer(); (void)in.integer(); (void)in.text(); (void)in.text();
    if (version >= 26) std::fill_n(bytes.begin() + static_cast<std::ptrdiff_t>(in.position()), 4, std::uint8_t{0});
    return bytes;
}
void skip(asc::Reader& input) {
    for (;;) {
        const auto token = input.peek();
        if (token.kind == asc::Kind::close) { input.end(); return; }
        if (token.kind == asc::Kind::open) { check(input.begin().has_value()); skip(input); }
        else if (token.kind == asc::Kind::text) (void)input.text();
        else if (token.kind == asc::Kind::atom) (void)input.number();
        else throw std::runtime_error("unfinished ASC control");
    }
}
std::u16string categories_last(std::u16string_view text) {
    asc::Reader input(text, asc::Dialect::library);
    input.begin(u"Source"); skip(input); input.begin(u"Library");
    std::u16string result(text.substr(0, input.position())), categories;
    while (input.peek().kind != asc::Kind::close) {
        const auto start = input.position(); const auto name = input.begin(); skip(input);
        const auto block = text.substr(start, input.position() - start);
        if (name == u"Categories") categories = block; else result.append(block);
    }
    result.append(categories).append(u")\n()\n"); return result;
}
void half_turn_pad_keeps_its_local_outline() {
    auto library = pattern::new_library();
    const auto patterns = library.root().child("Library").child("Patterns");
    const auto footprint = add(library, patterns, "Pattern", pattern::new_pattern(u"Asymmetric footprint"));
    auto pad = add(library, footprint.child("Pads"), "Pad", pattern::new_pad(u"1", u"Asymmetric pad"));
    pad.update({{"PadShape_New", std::int64_t{3}}, {"PadWidth_New", 5.}, {"PadHeight_New", 4.},
                {"PadAngle", 3.1416}, {"Standard", false}, {"SurfacePad", true}});
    const std::array<std::array<double, 2>, 6> vertices{{
        {-3., -2.}, {2., -2.}, {2., 2.}, {0.25, 2.}, {0.25, 0.5}, {-3., 0.5}}};
    for (const auto& [x, y] : vertices)
        (void)add(library, pad.child("PadPoints_New"), "pt", {"Point", {{"X", x}, {"Y", y}}, {}});

    auto from_binary = pattern::read_lib(pattern::write_lib(library));
    const auto ascii = pattern::write_asc(from_binary);
    const auto reopened = pattern::read_asc(ascii);
    const auto selected = reopened.root().child("Library").child("Patterns").child("Pattern").child("Pads").child("Pad");
    check(selected.number("PadAngle") == 3.1416);
    const auto output = selected.child("PadPoints_New").children("pt");
    check(output.size() == vertices.size());
    for (std::size_t i = 0; i < output.size(); ++i)
        check(output[i].number("X") == vertices[i][0] && output[i].number("Y") == vertices[i][1]);
    check(pattern::write_asc(reopened) == ascii);
}

void saved_pad_geometry_is_used_on_the_first_export() {
    for (const double angle : {std::numbers::pi / 2, .273444}) {
        auto library = pattern::new_library();
        const auto patterns = library.root().child("Library").child("Patterns");
        auto footprint = add(library, patterns, "Pattern", pattern::new_pattern(u"Two unequal pad rotations"));
        footprint.set("OriginX", .85);
        auto left = add(library, footprint.child("Pads"), "Pad", pattern::new_pad(u"1", u"", -1.6, 0));
        auto right = add(library, footprint.child("Pads"), "Pad", pattern::new_pad(u"2", u"", 2.4, 0));
        for (auto* pad : {&left, &right})
            pad->update({{"PadShape_New", std::int64_t{2}}, {"PadWidth_New", .6}, {"PadHeight_New", 2.4},
                         {"Standard", false}, {"SurfacePad", true}});
        left.set("PadAngle", angle);

        const auto first = pattern::write_asc(library);
        const auto reopened = pattern::read_asc(first);
        check(pattern::write_asc(reopened) == first);
        const auto restored = reopened.root().child("Library").child("Patterns").child("Pattern");
        const auto pads = restored.child("Pads").children("Pad");
        const auto origin = restored.number("OriginX");
        check(std::abs(pads[0].number("X") - origin - (-2.45)) < 1e-14);
        check(std::abs(pads[1].number("X") - origin - 1.55) < 1e-14);
        check(pads[0].number("PadAngle") == detail::round_four_decimals(angle));
    }

    auto library = pattern::new_library();
    const auto patterns = library.root().child("Library").child("Patterns");
    const auto footprint = add(library, patterns, "Pattern", pattern::new_pattern(u"Half-grid assembly offset"));
    (void)add(library, footprint.child("Pads"), "Pad", pattern::new_pad(u"1", u"", .1001, 0));
    footprint.child("Model3D").set("IPC_XOff", .00005);
    const auto first = pattern::write_asc(library);
    const auto reopened = pattern::read_asc(first);
    const auto restored = reopened.root().child("Library").child("Patterns").child("Pattern");
    check(restored.child("Model3D").number("IPC_XOff") == restored.number("OriginX"));
    check(pattern::write_asc(reopened) == first);
}

void rounded_pad_compatibility_uses_exact_right_angles() {
    auto library = pattern::new_library();
    const auto patterns = library.root().child("Library").child("Patterns");
    const auto footprint = add(library, patterns, "Pattern", pattern::new_pattern(u"Rounded rectangle"));
    auto pad = add(library, footprint.child("Pads"), "Pad", pattern::new_pad(u"1"));
    pad.update({{"PadShape_New", std::int64_t{2}}, {"PadWidth_New", 24.57}, {"PadHeight_New", 32.13},
                {"PadCorner", 3.0525}, {"PadAngle", 3 * std::numbers::pi / 2}, {"Standard", false}, {"SurfacePad", true}});

    const auto ascii = pattern::write_asc(library);
    check(ascii.find(u"(PadAngle 4.7124)") != std::u16string::npos);
    check(ascii.find(u"(Width 32.13)") != std::u16string::npos);
    check(ascii.find(u"(Height 24.57)") != std::u16string::npos);
    check(ascii.find(u"(PadWidth 24.57)") != std::u16string::npos);
    check(ascii.find(u"(PadHeight 32.13)") != std::u16string::npos);
    check(ascii.find(u"(pt 11.535 16.065)") != std::u16string::npos);
    const auto reopened = pattern::read_asc(ascii);
    check(reopened.root().child("Library").child("Patterns").child("Pattern")
          .child("Pads").child("Pad").number("PadAngle") == 4.7124);
    check(pattern::write_asc(reopened) == ascii);

    pad.set("PadAngle", 4.7125);
    const auto angled = pattern::write_asc(library);
    check(angled.find(u"(PadAngle 4.7125)") != std::u16string::npos);
    check(angled.find(u"(PadWidth 24.57)") == std::u16string::npos);
    check(pattern::write_asc(pattern::read_asc(angled)) == angled);
}

void verify() {
    const auto bytes = std::vector<std::uint8_t>{0x80, 0x81, 0x9f, 'A'};
    check(wire::encode_windows_1252(wire::decode_windows_1252(bytes), false) == bytes);
    check(wire::project_windows_1252(u"\u03a9") == u"O");
    check(wire::project_windows_1252(u"\U0001f600") == u"??");
    rejects<std::invalid_argument>([] { (void)wire::encode_windows_1252(u"\u03a9", false); });
    check(detail::round_four_decimals(.00005) == 0 && detail::round_four_decimals(.00015) == .0002);
    check(detail::round_four_decimals(1e300) == 1e300);
    check(detail::round_four_decimals(18.75165) == 18.7516);
    check(detail::round_four_decimals(-1.9048500000000002) == -1.9049);
    check(detail::round_four_decimals(1'000'000'000'000.0001) == 1'000'000'000'000.0001);
    check(detail::round_four_decimals(-1'000'000'000'000.0001) == -1'000'000'000'000.0001);
    check(detail::asc_pad_contour(0, 4, 2, 0).points.size() == 20);
    check(detail::asc_pad_contour(1, 4, 2, 0).points.size() == 16);
    check(detail::asc_pad_contour(2, 4, 2, 15).points.size() == 28);
    check(detail::asc_pad_contour(4, 4, 2, 0).points.size() == 15);
    const auto rotated = detail::asc_pad_contour(2, 4, 2, 0, {}, std::numbers::pi / 2);
    check(rotated.width == 2 && rotated.height == 4);
    half_turn_pad_keeps_its_local_outline();
    saved_pad_geometry_is_used_on_the_first_export();
    rounded_pad_compatibility_uses_exact_right_angles();
    auto document = control(); const auto before = stable(pattern::write_lib(document));
    ConversionReport report; pattern::AscOutputContext context; context.diagnostics.report = &report;
    const auto output = pattern::write_asc(document, context);
    check(output.find(u"(Source \"DipTrace-ComLibrary\" 24)") != std::u16string::npos);
    check(output.find(u"Native O") != std::u16string::npos && output.find(u"Line !O!!next") != std::u16string::npos);
    check(output.find(u"(PadPoints_New") == std::u16string::npos && output.find(u"(CategoryTypeType") != std::u16string::npos);
    check(output.find(u"(ShapePoints 0\n") != std::u16string::npos);
    check(output.find(u"(Category \"Empty category\" 81 0\n") != std::u16string::npos);
    check(output.find(u"(Type \"Empty type\" 201 0\n") != std::u16string::npos);
    for (const auto name : {"monospaced-font", "drawing-pad-reference", "asc-text-sanitization", "asc-text-encoding"})
        check(std::any_of(report.notices.begin(), report.notices.end(), [&](const auto& notice) { return notice.rule == name && notice.format == "asc"; }));
    check(stable(pattern::write_lib(document)) == before);
    auto restored = pattern::read_asc(output); restored.validate();
    check(restored.schema() == document.schema());
    const auto imported = restored.root().child("Library").child("Patterns").child("Pattern");
    const auto imported_pad = imported.child("Pads").child("Pad");
    const auto imported_text = imported.child("Shapes").child("Shape");
    check(imported_pad.number("X") == 0 && imported_pad.number("Y") == 0);
    check(imported_pad.integer("DisableTopMask") == 3 && imported_pad.text("Name") == u"Signal");
    check(imported_text.number("TextAngle") == .31 && imported_text.number("FontSize") == 2.5 && !imported_text.boolean("FontMono"));
    check(!imported_text.target("Pad") && imported_text.target("Group") == imported_pad.target("Group"));
    check(imported.child("Dimensions").child("Dimension").target("Attachment1") == imported_pad);
    check(imported_text.child("TextLine").child("pt").text("Text") == u"Line !O!!next");
    check(pattern::write_asc(restored) == output);
    auto cycle = output;
    for (int i = 0; i < 3; ++i) { auto next = pattern::read_asc(cycle); cycle = pattern::write_asc(next); check(cycle == output); }
    auto reordered = pattern::read_asc(categories_last(output));
    check(pattern::write_asc(reordered) == output);
    auto invalid = output; invalid.replace(invalid.find(u"DipTrace-ComLibrary"), 19, u"Unknown");
    rejects<UnsupportedFileError>([&] { (void)pattern::read_asc(invalid); });
    invalid = output; invalid.replace(invalid.find(u" 24)"), 4, u" 99)");
    rejects<UnsupportedFileError>([&] { (void)pattern::read_asc(invalid); });
    invalid = output; invalid.replace(invalid.find(u"(Size 1)"), 8, u"(Size 2)");
    pattern::AscInputContext incoming; ConversionReport failures; incoming.diagnostics.report = &failures;
    rejects<asc::Error>([&] { (void)pattern::read_asc(invalid, incoming); });
    check(failures.notices.size() == 1 && failures.notices.front().severity == Severity::error);
    asc::Reader reader(output, asc::Dialect::library); reader.begin(u"Source"); check(reader.text() == u"DipTrace-ComLibrary" && reader.integer() == 24); reader.end();
    reader.begin(u"Library"); skip(reader); check(!reader.begin()); reader.finish();
    report.clear(); context.encoding = pattern::AscEncoding::unicode;
    const auto unicode = pattern::write_asc(document, context); check(unicode.find(u"Native \u03a9") != std::u16string::npos);
    check(std::none_of(report.notices.begin(), report.notices.end(), [](const auto& notice) { return notice.rule == "asc-text-encoding"; }));
    context.target_application = "4.3.0.5"; (void)pattern::write_asc(document, context);
    check(std::any_of(report.notices.begin(), report.notices.end(), [](const auto& notice) { return notice.rule == "fractional-font-size"; }));
    context.version = 25;
    rejects<UnsupportedFileError>([&] { (void)pattern::write_asc(document, context); });
    context.version.reset(); context.target_application = "0.0";
    rejects<UnsupportedFileError>([&] { (void)pattern::write_asc(document, context); });
    context.target_application.reset();
    auto p = document.root().child("Library").child("Patterns").child("Pattern"); p.set("Spacing1", 123456.78905);
    check(pattern::write_asc(document, context).find(u"(Spacing1 123456.789)") != std::u16string::npos);
    p.set("Spacing1", 1'000'000'000'000.0001);
    check(pattern::write_asc(document, context).find(u"(Spacing1 1000000000000.0001)") != std::u16string::npos);
    check(pattern::asc_write_versions().size() == 1 && pattern::asc_write_versions()[0] == 24 && pattern::asc_application_versions().size() == 4);
    check(pattern::asc_read_versions().size() == 1 && pattern::asc_read_versions()[0] == 24);
}
void unavailable_hole_group() {
    auto document = pattern::new_library();
    auto footprint = add(document, document.root().child("Library").child("Patterns"), "Pattern",
                         pattern::new_pattern(u"Group selector"));
    auto hole = add(document, footprint.child("Holes"), "Hole", {"LibraryHole",
        {{"Enabled", false}, {"Locked", false}, {"X", 12.}, {"Y", -3.}, {"Diam", 0.}, {"HoleDiam", 0.}}, {}});
    const UnresolvedReference group_zero{{{"Index", std::int64_t{0}}}};
    hole.set("Group", group_zero);
    ConversionReport report;
    pattern::AscOutputContext ascii;
    pattern::LibOutputContext binary;
    ascii.diagnostics.report = binary.diagnostics.report = &report;
    const auto verify_group = [&](const Document& saved, const Value& expected, Severity severity) {
        const auto reopened = saved.root().child("Library").child("Patterns").child("Pattern").child("Holes").child("Hole");
        check(!reopened.boolean("Enabled") && reopened.number("X") == 12. && reopened.number("Y") == -3.);
        check(reopened.get("Group") == expected);
        check(std::any_of(report.notices.begin(), report.notices.end(), [&](const auto& notice) {
            return notice.rule == "unresolved-local-reference" && notice.severity == severity;
        }));
        report.clear();
    };
    verify_group(pattern::read_asc(pattern::write_asc(document, ascii)), group_zero, Severity::info);
    for (const auto version : pattern::lib_write_versions()) {
        binary.version = version;
        verify_group(pattern::read_lib(pattern::write_lib(document, binary)), group_zero, Severity::info);
    }

    (void)add(document, footprint.child("Pattern_Groups"), "pt", pattern::new_group());
    verify_group(pattern::read_asc(pattern::write_asc(document, ascii)), Null{}, Severity::warning);
    verify_group(pattern::read_lib(pattern::write_lib(document, binary)), Null{}, Severity::warning);
    hole.set("Group", UnresolvedReference{{{"Index", std::int64_t{1'000'001}}}});
    verify_group(pattern::read_lib(pattern::write_lib(document, binary)), Null{}, Severity::warning);
}
void explicit_pattern_group_position() {
    auto document = pattern::new_library();
    auto footprint = add(document, document.root().child("Library").child("Patterns"), "Pattern",
                         pattern::new_pattern(u"Positioned group"));
    footprint.update({{"OriginX", 2.}, {"OriginY", 4.}});
    auto group = add(document, footprint.child("Pattern_Groups"), "pt", pattern::new_group());
    group.set("Position", Tuple{17., -8.});
    for (const auto x : {-12., 8.}) {
        auto hole = add(document, footprint.child("Holes"), "Hole", {"LibraryHole",
            {{"Enabled", true}, {"Locked", false}, {"X", x}, {"Y", 2.}, {"Diam", 3.}, {"HoleDiam", 1.}}, {}});
        hole.set("Group", group);
    }

    const auto verify_position = [&](const Document& saved) {
        const auto pattern = saved.root().child("Library").child("Patterns").child("Pattern");
        const auto positioned_group = pattern.child("Pattern_Groups").child("pt");
        check(positioned_group.has("Position"));
        check(std::abs(positioned_group.number("X") - pattern.number("OriginX") - 15.) < .0001);
        check(std::abs(positioned_group.number("Y") - pattern.number("OriginY") + 12.) < .0001);
        for (const auto& hole : pattern.child("Holes").children("Hole")) check(hole.target("Group") == positioned_group);
    };
    const auto ascii = pattern::read_asc(pattern::write_asc(document));
    verify_position(ascii);
    const auto xml = pattern::read_libxml(pattern::write_libxml(ascii));
    verify_position(xml);
    for (const auto version : pattern::lib_write_versions()) {
        pattern::LibOutputContext binary;
        binary.version = version;
        const auto native = pattern::read_lib(pattern::write_lib(xml, binary));
        verify_position(native);
        verify_position(pattern::read_asc(pattern::write_asc(native)));
    }
}
void write(const char* path, std::span<const std::uint8_t> bytes) {
    std::ofstream file(path, std::ios::binary); file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("could not write controlled output");
}
}
int main(int argc, char** argv) {
    try {
        if (argc == 4 && std::string_view(argv[1]) == "--write-control") {
            auto document = control();
            write(argv[2], wire::encode_windows_1252(pattern::write_asc(document), false));
            write(argv[3], pattern::write_lib(document)); return 0;
        }
        if (argc == 4 && std::string_view(argv[1]) == "--convert-lib") {
            std::ifstream input(argv[2], std::ios::binary); if (!input) throw std::runtime_error("could not open control input");
            const std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
            auto document = pattern::read_lib(data); write(argv[3], wire::encode_windows_1252(pattern::write_asc(document), false)); return 0;
        }
        if (argc == 4 && (std::string_view(argv[1]) == "--convert-asc" || std::string_view(argv[1]) == "--cycle-asc")) {
            std::ifstream input(argv[2], std::ios::binary); if (!input) throw std::runtime_error("could not open ASC input");
            const std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
            auto document = pattern::read_asc(wire::decode_windows_1252(data));
            if (std::string_view(argv[1]) == "--convert-asc") write(argv[3], pattern::write_lib(document));
            else write(argv[3], wire::encode_windows_1252(pattern::write_asc(document), false));
            return 0;
        }
        if (argc != 1) throw std::invalid_argument("unknown ASC test option");
        verify(); unavailable_hole_group(); explicit_pattern_group_position();
        std::cout << checks << " pattern ASC checks passed\n"; return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
