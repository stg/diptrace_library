#include <diptrace/design_geometry.hpp>
#include <diptrace/pattern.hpp>
#include <diptrace/schematic.hpp>
#include <diptrace/unit_view.hpp>

#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace diptrace::geometry;
constexpr auto pi = std::numbers::pi_v<double>;
unsigned checks = 0;
void check(bool valid) {
    ++checks;
    if (!valid) throw std::runtime_error("geometry check failed: " + std::to_string(checks));
}
void near(double actual, double expected, double tolerance = 1e-12) { check(std::abs(actual - expected) <= tolerance); }
template<class Error, class Action> void rejects(Action action) {
    bool rejected = false;
    try { action(); } catch (const Error&) { rejected = true; }
    check(rejected);
}

void primitive_geometry() {
    check(!point_bounds({}));
    const std::array points{Point{-1, 3}, Point{5, -2}, Point{2, 4}};
    check(point_bounds(points) == Bounds{-1, -2, 5, 4});
    check(hole_bounds({10, 20}, 4) == Bounds{8, 18, 12, 22});
    check(transform({3, 4}, {10, 20}, pi / 2) == Point{14, 17});
    check(transform({3, 4}, {}, pi) == Point{-3, -4});
    check(transform({3, 4}, {}, -pi / 2) == Point{-4, 3});
    check(transform({3, 4}, {}, 2 * pi) == Point{3, 4});
    const auto result = transform({3, 4}, {}, .3);
    near(result.x, 3 * std::cos(.3) + 4 * std::sin(.3));
    near(result.y, 4 * std::cos(.3) - 3 * std::sin(.3));
    check(stable_midpoint(-1., std::nextafter(1., 2.)) == 0.);
    const auto tiny = std::numeric_limits<double>::denorm_min();
    check(stable_midpoint(tiny, tiny) == tiny);
    const auto maximum = std::numeric_limits<double>::max();
    check(stable_midpoint(maximum, maximum) == maximum && stable_midpoint(-maximum, maximum) == 0);
    rejects<std::invalid_argument>([] { (void)hole_bounds({0, 0}, -1); });
    rejects<std::invalid_argument>([] { (void)rotation(std::numeric_limits<double>::infinity()); });
    rejects<std::invalid_argument>([] { const Point points[]{{0, 0}, {std::numeric_limits<double>::quiet_NaN(), 0}}; (void)point_bounds(points); });
    rejects<std::overflow_error>([&] { (void)Bounds{maximum, 0, maximum, 1}.translated({maximum, 0}); });
}

void editable_geometry() {
    using namespace diptrace;
    const auto ellipse = ellipse_points({-2, -1}, {2, 1}, 4, true);
    check(ellipse == std::vector<Point>{{2, 0}, {0, 1}, {-2, 0}, {0, -1}, {2, 0}});
    rejects<std::invalid_argument>([] { (void)ellipse_points({0, 0}, {1, 1}, 2); });

    auto library = pattern::new_library();
    auto footprint = library.root().child("Library").child("Patterns").add("Pattern", pattern::new_pattern());
    check(!pattern_bounds(footprint));
    auto pad = footprint.child("Pads").add("Pad", pattern::new_pad(u"1", {}, 6, 0));
    pad.update({{"PadWidth_New", 6.}, {"PadHeight_New", 3.}});
    check(pattern_bounds(footprint) == Bounds{3, -1.5, 9, 1.5});
    check(pattern_bounds(UnitRecord{footprint, LengthUnit::mm}) == Bounds{1, -.5, 3, .5});
    pad.set("X", 0.);
    check(pattern_bounds(footprint) == Bounds{-3, -1.5, 3, 1.5});

    auto schematic = diptrace::schematic::new_schematic();
    auto body = schematic.root().child("Schematic");
    auto symbol = body.child("Components").add("Part", diptrace::schematic::new_part(body.child("Pages").child("Page")));
    check(!symbol_bounds(symbol));
    auto pin = symbol.child("Pins").add("Pin", diptrace::schematic::new_pin());
    pin.update({{"X", 3.}, {"Y", -6.}});
    check(symbol_bounds(symbol) == Bounds{3, -6, 3, -6});
    check(symbol_bounds(UnitRecord{symbol, LengthUnit::mm}) == Bounds{1, -2, 1, -2});
    rejects<std::invalid_argument>([&] { (void)symbol_bounds(footprint); });
}

void copper_envelopes() {
    Pad pad; pad.width = 4; pad.height = 2; pad.angle = pi / 4;
    auto bounds = *pad_bounds(pad);
    near(bounds.right, std::sqrt(2.5)); near(bounds.bottom, std::sqrt(2.5));
    check(bounds.center() == Point{0, 0});
    pad.shape = 1; bounds = *pad_bounds(pad); near(bounds.right, 1 + std::sqrt(.5));
    pad.shape = 2; pad.corner = 25; bounds = *pad_bounds(pad); near(bounds.right, std::sqrt(2.) + .5);
    pad.shape = 4; pad.width = 2; pad.height = 4; pad.angle = pi / 2;
    check(pad_bounds(pad) == Bounds{-2, -1, 2, 1});
    const std::array polygon{Point{0, 0}, Point{2, 0}, Point{1, 1}};
    pad.shape = 3; pad.polygon = polygon; pad.position = {10, 20}; pad.copper_offset = {3, 4};
    check(pad_bounds(pad) == Bounds{14, 15, 15, 17});
    pad.surface = true; check(pad_bounds(pad) == Bounds{10, 18, 11, 20});
    pad.shape = 20; pad.position = {0, 0}; pad.surface = false; pad.angle = .3;
    check(pad_bounds(pad) == Bounds{-1, -2, 1, 2});
    pad.shape = 5; check(!pad_bounds(pad));
    pad.shape = 3; pad.polygon = {}; check(!pad_bounds(pad));
    for (const auto shape : {0, 1, 2}) {
        Pad circle; circle.shape = shape; circle.width = circle.height = 1.2345678901234567; circle.corner = 50;
        for (unsigned i = 0; i != 360; ++i) {
            circle.angle = i * pi / 180;
            const auto bounds = *pad_bounds(circle);
            check(bounds.width() == circle.width && bounds.height() == circle.height && bounds.center() == Point{0, 0});
        }
    }
    pad.shape = 2; pad.width = -1; rejects<std::invalid_argument>([&] { (void)pad_bounds(pad); });
}

void arcs_and_stability() {
    check(circular_arc_bounds({1, 0}, {0, 1}, {-1, 0}) == Bounds{-1, 0, 1, 1});
    check(circular_arc_bounds({1, 0}, {-1, 0}, {1, 0}) == Bounds{-1, -1, 1, 1});
    check(circular_arc_bounds({-2, 1}, {0, 1}, {3, 1}) == Bounds{-2, 1, 3, 1});
    // Integer points on x*x+y*y=25*25 describe the long arc. Normalization
    // should not perturb that exact circle before calculating its center.
    check(circular_arc_bounds({7, 24}, {-25, 0}, {15, 20}) == Bounds{-25, -25, 25, 25});
    check(circular_arc_bounds({7+3.25, 24-2.5}, {-25+3.25, -2.5}, {15+3.25, 20-2.5})
        == Bounds{-25+3.25, -25-2.5, 25+3.25, 25-2.5});
    const auto forward = circular_arc_bounds({1, 2}, {2, -1}, {-1, 2});
    const auto backward = circular_arc_bounds({-1, 2}, {2, -1}, {1, 2});
    near(forward.left, backward.left); near(forward.top, backward.top);
    near(forward.right, backward.right); near(forward.bottom, backward.bottom);
    const std::array arc{Point{1, 0}, Point{0, 1}, Point{-1, 0}};
    check(drawing_bounds(6, arc) == Bounds{-1, 0, 1, 1});
    check(!drawing_bounds(7, arc) && !drawing_bounds(0, arc));
    rejects<std::invalid_argument>([&] { (void)drawing_bounds(6, std::span(arc).first(2)); });

    std::mt19937_64 random(0x20261118);
    const auto unit = [&] { return std::generate_canonical<double, 53>(random); };
    for (unsigned i = 0; i != 300; ++i) {
        const Point center{unit() * 100 - 50, unit() * 100 - 50};
        const auto radius = .1 + unit() * 20, start = unit() * 2 * pi, sweep = .05 + unit() * 6.1;
        const auto at = [&](double fraction) { const auto angle = start + sweep * fraction; return Point{center.x + radius * std::cos(angle), center.y + radius * std::sin(angle)}; };
        const auto bounds = circular_arc_bounds(at(0), at(.47), at(1));
        const auto reverse = circular_arc_bounds(at(1), at(.47), at(0));
        near(bounds.left, reverse.left, 1e-9); near(bounds.top, reverse.top, 1e-9);
        near(bounds.right, reverse.right, 1e-9); near(bounds.bottom, reverse.bottom, 1e-9);
        for (unsigned sample = 0; sample <= 40; ++sample) {
            const auto point = at(sample / 40.);
            check(point.x >= bounds.left - 1e-9 && point.x <= bounds.right + 1e-9
                && point.y >= bounds.top - 1e-9 && point.y <= bounds.bottom + 1e-9);
        }
    }

    Pad pad; pad.shape = 2; pad.width = 4; pad.height = 2; pad.angle = .3; pad.corner = 75; pad.position = {4.125, -3.75};
    std::array points{Point{7, 1}, Point{8, 2}, Point{9, 1}};
    const auto envelope = [&] { return pad_bounds(pad)->united(*drawing_bounds(6, points)); };
    const auto initial = envelope();
    for (unsigned cycle = 0; cycle != 1'000; ++cycle) {
        const auto center = envelope().center();
        pad.position.x -= center.x; pad.position.y -= center.y;
        for (auto& point : points) { point.x -= center.x; point.y -= center.y; }
        const auto current = envelope();
        near(current.center().x, 0, 1e-12); near(current.center().y, 0, 1e-12);
        near(current.width(), initial.width(), 1e-12); near(current.height(), initial.height(), 1e-12);
    }
    check(pad.corner == 75);
}

int probe() {
    std::cin.imbue(std::locale::classic()); std::cout.imbue(std::locale::classic());
    std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
    char kind;
    while (std::cin >> kind) {
        std::optional<Bounds> result;
        if (kind == 'P') {
            Pad pad; unsigned surface, count;
            std::cin >> pad.shape >> pad.position.x >> pad.position.y >> pad.width >> pad.height >> pad.angle >> pad.corner
                >> surface >> pad.copper_offset.x >> pad.copper_offset.y >> count;
            std::vector<Point> points(count);
            for (auto& point : points) std::cin >> point.x >> point.y;
            pad.surface = surface != 0; pad.polygon = points; result = pad_bounds(pad);
        } else if (kind == 'A') {
            Point a, b, c; std::cin >> a.x >> a.y >> b.x >> b.y >> c.x >> c.y; result = circular_arc_bounds(a, b, c);
        } else throw std::invalid_argument("unknown geometry probe operation");
        if (!std::cin) throw std::invalid_argument("incomplete geometry probe input");
        if (result) std::cout << result->left << ' ' << result->top << ' ' << result->right << ' ' << result->bottom << '\n';
        else std::cout << "none\n";
    }
    return 0;
}
}
int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--probe") return probe();
        primitive_geometry(); editable_geometry(); copper_envelopes(); arcs_and_stability();
        std::cout << checks << " geometry checks passed\n"; return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
