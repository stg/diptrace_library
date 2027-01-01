#include <diptrace/detail/text_model.hpp>
#include <diptrace/model.hpp>

#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <numbers>
#include <stdexcept>

namespace {
using namespace diptrace;
using namespace diptrace::text;
unsigned checks = 0;
void check(bool valid) { ++checks; if (!valid) throw std::runtime_error("text check failed: " + std::to_string(checks)); }
void near(double actual, double expected, double tolerance = 1e-12) { check(std::abs(actual - expected) <= tolerance); }
template<class Error, class Action> void rejects(Action action) {
    bool rejected = false; try { action(); } catch (const Error&) { rejected = true; } check(rejected);
}
void profiles() {
    check(detail::user_field_label_key(u"D\u00C9 S\u0130GN\r\n") == u"d\u00E9s\u0130gn\n");
    check(detail::user_field_label_key(u"\U00010400 \u03A9") == u"\U00010428\u03C9");
    const std::array advances{Advance{u'A', 3}, Advance{u'I', 0}, Advance{u'~', .25}};
    const VectorFont font(advances, 2, 1);
    near(font.measure(u"A", 1, .2).width, 3);
    near(font.measure(u"AI", 1, .2).width, 3.2);
    near(font.measure(u"A").height, 2);
    near(font.measure(u"?", 1, .2).width, .6);
    near(font.measure(u"", 1, .2).width, -.2);
    near(font.measure(u"~A~").width, 3);
    near(font.measure(u"~~").width, .25);
    near(font.measure(u"~~~A").width, 3.25);
    near(font.measure(u"A", 0).width, 1.5);
    near(font.measure(u"\U0001f60a", 1, .2).width, 1.4);
    near(font.measure(u"A", 1, 0, true).width, .606);
    near(font.measure(u"A", 1, 0, true).height, 1.618);
    near(builtin_vector_font().measure(u"I").width, 0);
    near(builtin_vector_font(VectorProfile::current).measure(u"A").height, 1.618 * 1.095);
    check(visible_text(u"~~A~B~~~C~") == u"~AB~C");
    rejects<std::invalid_argument>([] { const Advance bad[]{{u'B', 1}, {u'A', 1}}; VectorFont value(bad); });
    rejects<std::invalid_argument>([] { const Advance bad[]{{u'A', 1}, {u'A', 2}}; VectorFont value(bad); });
    rejects<std::invalid_argument>([&] { (void)font.measure(u"A", std::numeric_limits<double>::infinity()); });
    rejects<std::overflow_error>([&] { (void)builtin_vector_font().measure(u"A", std::numeric_limits<double>::max()); });
}
void boxes() {
    const std::array advances{Advance{u'A', 3}};
    const VectorFont font(advances, 2, 1);
    Layout layout({}, font);
    const std::array<std::u16string_view, 2> lines{u"A", u"AA"};
    Drawing drawing; drawing.anchor = {3, 4}; drawing.lines = lines; drawing.style = {1.3, .5, 1};
    drawing.horizontal = drawing.vertical = -1;
    const auto full = layout.bounds(drawing, DrawingKind::footprint);
    near(full.left, 3); near(full.top, 4); near(full.right, 10.5); near(full.bottom, 4 + 2.5 + 2 / 2.45 + .5);
    const auto symbol = layout.bounds(drawing, DrawingKind::symbol);
    check(full == symbol);
    check(layout.legacy_pattern_bounds(drawing) == geometry::Bounds{3, 4, 6.5, 6.5});
    drawing.angle = std::numbers::pi / 2;
    check(layout.legacy_pattern_bounds(drawing) == geometry::Bounds{3, .5, 5.5, 4});
    drawing.angle = std::numbers::pi / 4; // half even -> zero quarter turns
    check(layout.legacy_pattern_bounds(drawing) == geometry::Bounds{3, 4, 6.5, 6.5});
    for (const auto angle : {0., std::numbers::pi / 2, std::numbers::pi, -std::numbers::pi / 2, 2 * std::numbers::pi}) {
        const auto envelope = aligned_box({0, 0}, {4, 2}, 0, 0, angle);
        check(envelope.center() == geometry::Point{0, 0});
        check(envelope.width() == (angle == std::numbers::pi / 2 || angle == -std::numbers::pi / 2 ? 2 : 4));
    }
    drawing.lines = {}; drawing.angle = .123;
    check(layout.bounds(drawing, DrawingKind::footprint) == geometry::Bounds{3, 4, 3, 4});
    drawing.lines = lines; drawing.style.scale = -1; drawing.angle = 0;
    near(layout.bounds(drawing, DrawingKind::footprint).width(), 0);
    drawing.style.vector = false;
    rejects<std::runtime_error>([&] { (void)layout.bounds(drawing, DrawingKind::footprint); });
    rejects<std::invalid_argument>([&] { (void)layout.legacy_pattern_bounds(drawing); });
    rejects<std::invalid_argument>([&] { (void)layout.pin_name(u"A", drawing.style); });
    rejects<std::invalid_argument>([] { Layout invalid({}, builtin_vector_font(), 0); });
}
class MeasuringFixture : public SystemFontMetrics {
public:
    struct Call { std::u16string value, family; double size; };
    mutable std::vector<Call> calls;
    bool invalid = false;
    Metrics measure(std::u16string_view value, std::u16string_view family, double size) const override {
        calls.push_back({std::u16string(value), std::u16string(family), size});
        return {invalid ? -1. : static_cast<double>(value.size()) * 10, value.empty() ? 0. : 20.};
    }
};
void system_layout() {
    auto service = std::make_shared<MeasuringFixture>();
    Layout layout(service);
    std::array<std::u16string_view, 3> lines{u"~ABC", u"", u" "};
    Drawing drawing; drawing.anchor = {3, 4}; drawing.lines = lines; drawing.style.vector = false;
    drawing.style.family = u"Example family"; drawing.horizontal = drawing.vertical = -1;
    auto bounds = layout.bounds(drawing, DrawingKind::footprint);
    near(bounds.width(), 3); near(bounds.height(), 2 + 4 / 2.1);
    check(service->calls.size() == 5);
    for (const auto& call : service->calls) check(call.family == u"Example family" && call.size == 17);
    check(service->calls[0].value == u"ABC" && service->calls.back().value == u"~ABC");
    lines[0] = u"  "; bounds = layout.bounds(drawing, DrawingKind::footprint); near(bounds.height(), 0);
    lines[2] = u""; bounds = layout.bounds(drawing, DrawingKind::symbol); near(bounds.height(), 4 / 2.1);
    drawing.style.size = .3; (void)layout.bounds(drawing, DrawingKind::footprint);
    check(service->calls.back().size == 2); // 2.5 -> even
    service->invalid = true;
    rejects<std::runtime_error>([&] { (void)layout.bounds(drawing, DrawingKind::symbol); });
    service->invalid = false;
    const auto previous = service->calls.size();
    drawing.style.vector = true;
    const auto earlier = layout.bounds(drawing, DrawingKind::footprint);
    const auto current = layout.with_default_vector(VectorProfile::current);
    check(current.bounds(drawing, DrawingKind::footprint).height() > earlier.height());
    check(previous == service->calls.size());
    const Layout explicit_vector(service, builtin_vector_font(VectorProfile::earlier));
    check(explicit_vector.with_default_vector(VectorProfile::current).bounds(drawing, DrawingKind::footprint) == earlier);
    drawing.style.vector = false;
    check(current.bounds(drawing, DrawingKind::footprint) == layout.bounds(drawing, DrawingKind::footprint));
}
void record_layout() {
    auto number = [](std::string name) { return FieldDefinition{std::move(name), FieldKind::number, true}; };
    auto integer = [](std::string name) { return FieldDefinition{std::move(name), FieldKind::integer, true}; };
    const auto schema = std::make_shared<Schema>(std::vector<RecordDefinition>{
        {"Drawing", {integer("Type"), {"VectorFont", FieldKind::boolean, true}, number("FontSize"), number("FontWidth"),
            number("FontScale"), number("LineSpacing"), number("TextAngle"), integer("TextHorz"), integer("TextVert")},
            {{"Points_New", {"Points"}, 1, 1}, {"TextLine", {"Lines"}, 1, 1}}, {}, {}},
        {"Point", {number("X"), number("Y")}, {}, {}, {}}, {"Line", {{"Text", FieldKind::text, true}}, {}, {}, {}},
        {"Points", {}, {{"pt", {"Point"}, 0, std::nullopt}}, {}, {}},
        {"Lines", {}, {{"pt", {"Line"}, 0, std::nullopt}}, {}, {}}});
    Document document(schema, {"Drawing", {{"Type", std::int64_t{7}}, {"VectorFont", true}, {"FontSize", 2.},
        {"FontWidth", -2.}, {"FontScale", 1.}, {"LineSpacing", 0.}, {"TextAngle", 0.}, {"TextHorz", std::int64_t{-1}},
        {"TextVert", std::int64_t{-1}}}, {{"Points_New", {"Points", {}, {{"pt", {"Point", {{"X", 3.}, {"Y", 4.}}, {}}}}}},
        {"TextLine", {"Lines", {}, {{"pt", {"Line", {{"Text", u"ABC"}}, {}}}}}}}});
    auto shape = document.root();
    const auto first = *detail::footprint_text_bounds(shape);
    shape.child("TextLine").child("pt").set("Text", u"ABCABC");
    const auto edited = *detail::footprint_text_bounds(shape);
    check(edited.width() > first.width() && edited.height() == first.height());
    check(shape.child("Points_New").child("pt").number("X") == 3);
    check(shape.number("TextAngle") == 0);
    auto clone = document.clone();
    check(*detail::footprint_text_bounds(clone.root()) == edited);
    shape.set("Type", std::int64_t{2});
    rejects<std::invalid_argument>([&] { (void)detail::footprint_text_bounds(shape); });
    shape.set("Type", std::int64_t{7}); shape.child("Points_New").child("pt").erase();
    rejects<std::invalid_argument>([&] { (void)detail::footprint_text_bounds(shape); });
}
std::u16string input_text() {
    std::size_t length; if (!(std::cin >> length)) throw std::runtime_error("missing probe string length");
    std::u16string value; value.reserve(length);
    while (length--) { unsigned code; if (!(std::cin >> code) || code > 65535) throw std::runtime_error("invalid probe code unit"); value.push_back(static_cast<char16_t>(code)); }
    return value;
}
void probe() {
    std::cin.imbue(std::locale::classic()); std::cout.imbue(std::locale::classic()); std::cout << std::setprecision(17);
    char command;
    while (std::cin >> command) {
        if (command == 'V') {
            int profile, mono; double size, spacing;
            if (!(std::cin >> profile >> size >> spacing >> mono)) throw std::runtime_error("invalid vector probe");
            const auto value = input_text();
            const auto measured = builtin_vector_font(profile ? VectorProfile::current : VectorProfile::earlier).measure(value, size, spacing, mono != 0);
            std::cout << measured.width << ' ' << measured.height << '\n';
        } else if (command == 'B') {
            int profile, kind, legacy, mono; Drawing drawing; std::size_t count;
            if (!(std::cin >> profile >> kind >> legacy >> drawing.anchor.x >> drawing.anchor.y >> drawing.style.size >> drawing.style.width
                >> drawing.style.scale >> mono >> drawing.angle >> drawing.line_spacing >> drawing.horizontal >> drawing.vertical >> count))
                throw std::runtime_error("invalid box probe");
            drawing.style.monospaced = mono != 0;
            std::vector<std::u16string> strings; strings.reserve(count);
            while (count--) strings.push_back(input_text());
            std::vector<std::u16string_view> lines;
            for (const auto& line : strings) lines.push_back(line);
            drawing.lines = lines;
            const Layout layout({}, builtin_vector_font(profile ? VectorProfile::current : VectorProfile::earlier));
            const auto bounds = legacy ? layout.legacy_pattern_bounds(drawing) : layout.bounds(drawing, kind ? DrawingKind::symbol : DrawingKind::footprint);
            std::cout << bounds.left << ' ' << bounds.top << ' ' << bounds.right << ' ' << bounds.bottom << '\n';
        } else throw std::runtime_error("unknown text probe");
    }
}
}
int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--probe") { probe(); return 0; }
        profiles(); boxes(); system_layout(); record_layout();
        std::cout << checks << " text checks passed\n"; return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
