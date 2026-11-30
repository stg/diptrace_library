#include <diptrace/font_service.hpp>
#include <diptrace/unicode.hpp>

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace diptrace::text;
unsigned checks = 0;
void check(bool valid) { ++checks; if (!valid) throw std::runtime_error("font service check failed: " + std::to_string(checks)); }
template<class Error, class Action> void rejects(Action action) {
    bool rejected = false; try { action(); } catch (const Error&) { rejected = true; } check(rejected);
}
void configuration() {
    FontService empty({});
    bool identified = false;
    try { (void)empty.measure(u"ABC", u"Sample \u03a9", 12); }
    catch (const std::runtime_error& failure) {
        identified = std::string_view(failure.what()).ends_with(diptrace::unicode::to_utf8(u"Sample \u03a9"));
    }
    check(identified);
    rejects<std::runtime_error>([&] { (void)empty.measure(u"ABC", u"", 12); });
    rejects<std::invalid_argument>([] { FontService invalid({}, {.dpi = 0}); });
    rejects<std::invalid_argument>([] { FontService invalid({}, {.hinting = static_cast<FontHinting>(99)}); });
    rejects<std::invalid_argument>([] { FontService invalid({{u"Bad", {}}}); });
    rejects<std::invalid_argument>([] { FontService invalid({{u"Alias", "unused.ttf"}, {u"Alias", "unused.ttf"}}); });
    FontService missing({{u"Missing", "absent-font-test-input.ttf"}});
    rejects<std::runtime_error>([&] { (void)missing.measure(u"ABC", u"Missing", 12); });
    check(missing.cache_usage().faces == 0);
}
void actual_font(const std::filesystem::path& path, bool unicode_companion) {
    FontServiceOptions options; options.cached_faces = 1;
    auto fonts = std::make_shared<FontService>(std::vector<FontFile>{{u"First", path}, {u"Second", path}}, options);
    const auto first = fonts->measure(u"AV", u"First", 20);
    check(first.width > 0 && first.height > 0);
    const auto empty = fonts->measure(u"", u"First", 20);
    check(empty.width == 0 && empty.height == 0);
    const auto spaced = fonts->measure(u"AV ", u"First", 20);
    check(spaced.width > first.width && spaced.height == first.height);
    const auto bigger = fonts->measure(u"AV", u"First", 40);
    check(std::abs(bigger.width - 2 * first.width) < .2);
    for (unsigned i = 0; i < 50; ++i) {
        const auto again = fonts->measure(u"AV", u"First", 20);
        check(again.width == first.width && again.height == first.height);
    }
    check(fonts->cache_usage().faces == 1 && fonts->cache_usage().font_bytes > 0);
    const auto second = fonts->measure(u"AV", u"Second", 20);
    check(second.width == first.width && second.height == first.height && fonts->cache_usage().faces == 1);
    const auto unicode = fonts->measure(u"Ω\U0001f60a", u"First", 20);
    check(std::isfinite(unicode.width) && unicode.width > 0);
    const std::array<std::u16string_view, 2> lines{u"First row", u"Second row"};
    Drawing drawing; drawing.lines = lines; drawing.style.vector = false; drawing.style.family = u"First";
    const auto bounds = Layout(fonts).bounds(drawing, DrawingKind::footprint);
    check(bounds.width() > 0 && bounds.height() > 0);
    fonts->clear_cache(); check(fonts->cache_usage().faces == 0 && fonts->cache_usage().font_bytes == 0);
    options.cached_font_bytes = 0;
    FontService transient({{u"Face", path}}, options);
    check(transient.measure(u"AV", u"Face", 20).width == first.width);
    check(transient.cache_usage().faces == 0 && transient.cache_usage().font_bytes == 0);
    if (unicode_companion) {
        FontService unicode_path({{u"Unicode path", path.parent_path() / u8"Unicode測定.ttf"}});
        const auto measured = unicode_path.measure(u"AV", u"Unicode path", 20);
        check(measured.width == first.width && measured.height == first.height);
    }
    for (const auto size : {0., -1., std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN(), 1e20})
        rejects<std::invalid_argument>([&] { (void)fonts->measure(u"ABC", u"First", size); });
    for (const auto mode : {FontHinting::normal, FontHinting::monochrome, FontHinting::light}) {
        FontService measured({{u"Face", path}}, {.hinting = mode});
        const auto sample = measured.measure(u"WAV", u"Face", 24);
        check(sample.width > 0 && sample.height > 0);
        const auto again = measured.measure(u"WAV", u"Face", 24);
        check(sample.width == again.width && sample.height == again.height);
    }
}
}
int main(int argc, char** argv) {
    try {
        configuration();
        if ((argc == 3 || argc == 4) && std::string_view(argv[1]) == "--font") {
            if (argc == 4 && std::string_view(argv[3]) != "--unicode-companion") throw std::invalid_argument("unknown font test option");
            actual_font(std::filesystem::path(argv[2]), argc == 4);
        }
        else if (argc != 1) throw std::invalid_argument("expected --font FILE");
        std::cout << checks << " font service checks passed\n"; return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
