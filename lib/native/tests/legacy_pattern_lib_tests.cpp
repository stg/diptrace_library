#include <diptrace/pattern.hpp>
#include <diptrace/wire.hpp>

#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>

namespace {
using namespace diptrace;
unsigned checks = 0;
void check(bool value) { ++checks; if (!value) throw std::runtime_error("legacy LIB check failed: " + std::to_string(checks)); }
template<class Error, class Action> void rejects(Action action) {
    bool caught = false; try { action(); } catch (const Error&) { caught = true; } check(caught);
}
// A fictional authored control using the older documented field order. This
// builder is test data creation, not an output adapter or retained source data.
std::vector<std::uint8_t> control(int version, int orientation = 0, bool rotated = false,
        double width = 2, double height = 4, double translation = 0) {
    wire::Writer out;
    const auto text = [&](std::u16string_view value, bool long_length = false) {
        if (version >= 18) { out.text(value); return; }
        std::vector<std::uint8_t> bytes;
        for (const auto unit : value) {
            if (unit == 0x20ac) bytes.push_back(0x80);
            else if (unit <= 255) bytes.push_back(static_cast<std::uint8_t>(unit));
            else throw std::logic_error("control encoder only uses ASCII/Latin-1/Euro");
        }
        if (long_length) out.integer(static_cast<std::int32_t>(bytes.size()));
        else { if (bytes.size() > 255) throw std::logic_error("short control text exceeds its range");
               const auto length = static_cast<std::uint8_t>(bytes.size()); out.bytes(std::span(&length, 1)); }
        out.bytes(bytes);
    };
    const auto numbers = [&](std::initializer_list<double> values) { for (const auto value : values) out.number(value); };
    const std::uint8_t signature[]{6, 'D', 'T', 'C', 'L', 'I', 'B'};
    out.bytes(signature); out.integer(version); out.integer(1); text(u"Legacy \u20ac"); text(u"Import control");
    if (version >= 18) out.integer(0); // Empty catalogue.
    for (int i = 0; i < 4; ++i) out.boolean(false);
    numbers({width, height, 0, 0}); out.boolean(false); out.number(0); out.boolean(false);
    for (const auto value : {0, 1, 1, 0}) out.integer(value);
    numbers({2, 4}); out.integer(2); out.boolean(true); numbers({1, 1}); out.integer(0); out.integer(0);
    out.integer(3); // Two boundaries and one occupied pad.
    for (int slot = 0; slot < 3; ++slot) {
        out.integer(slot == 1 ? 1 : -1); numbers({0, 0}); out.boolean(slot == 1 && rotated);
        text(slot == 1 ? u"1" : u""); text(slot == 1 ? u"Pad \u20ac" : u"");
        numbers({2, 4, 1, 1}); out.integer(0); out.boolean(true); out.integer(2); out.boolean(true);
        out.integer(0); out.boolean(false); out.boolean(false);
        for (int i = 0; i < 4; ++i) {
            if (version >= 19) out.integer(i == 1 ? 2 : 0); else out.boolean(i == 1);
        }
        numbers({0, 0});
    }
    out.integer(4);
    for (const auto kind : {0, 3, 7, 0}) {
        out.integer(kind);
        const auto half = kind == 7 ? .25 : .5;
        numbers({translation - half, translation - half, translation + half, translation + half, 0, 0});
        out.boolean(false); out.integer(0); text(kind == 7 ? u"Label \u20ac" : u""); text(u"Arial");
        out.boolean(true); out.integer(6); numbers({1, .1}); out.integer(kind == 7 ? orientation : 0);
        out.integer(0); out.number(.3); out.integer(0);
    }
    out.integer(2);
    for (int i = 0; i < 2; ++i) { out.boolean(false); numbers({0, 0, 0, 0}); out.boolean(false); }
    out.integer(0); // Dimensions.
    text(u"Footprint \u20ac"); text(u"U"); text(u"Value"); numbers({0, 0});
    out.integer(1); out.boolean(true); out.integer(91); // Obsolete group member lists.
    out.integer(2); out.integer(0); out.integer(1);
    out.integer(1); out.integer(2); out.integer(0); out.integer(0);
    out.integer(1); text(u"Vendor"); text(u"Acme"); out.integer(1);
    text(u"models/Part\u20ac.step", true);
    numbers({1, 2, 3, .1, .2, .3, 1, 1, 1}); out.boolean(false); out.boolean(true); out.integer(0);
    if (version >= 18) { out.integer(1); text(u""); text(u""); out.integer(-1); out.integer(0); out.integer(0); }
    out.integer(2); out.boolean(true); out.boolean(false);
    return std::move(out).finish();
}
void text_primitives() {
    std::array<std::uint8_t, 256> bytes{};
    for (std::size_t i = 0; i < bytes.size(); ++i) bytes[i] = static_cast<std::uint8_t>(i);
    const auto text = wire::decode_windows_1252(bytes);
    check(text.size() == 256 && text[0x80] == 0x20ac && text[0x81] == 0x81 && text[0x9f] == 0x178);
    for (std::size_t i = 0; i < 256; ++i) if (i < 0x80 || i >= 0xa0) check(text[i] == i);
    wire::Writer negative; negative.integer(-1); wire::Reader input(negative.data());
    rejects<wire::ReadError>([&] { (void)input.ansi_bytes(3); });
    wire::Reader invalid(bytes); rejects<std::invalid_argument>([&] { (void)invalid.ansi_bytes(2); });
    check(invalid.position() == 0);
    const std::uint8_t truncated[]{2, 'a'}; wire::Reader short_input(truncated);
    rejects<wire::ReadError>([&] { (void)short_input.ansi_bytes(); });
}
void read_and_modernize() {
    for (const auto version : {17, 18, 19}) for (int orientation = 0; orientation < 4; ++orientation) {
        const auto bytes = control(version, orientation); const auto before = bytes;
        auto document = pattern::read_lib(bytes); document.validate();
        auto library = document.root().child("Library"), p = library.child("Patterns").child("Pattern");
        check(bytes == before && library.text("Name") == u"Legacy \u20ac");
        auto pad = p.child("Pads").child("Pad"), ellipse = p.child("Shapes").child("Shape"), text = p.child("Shapes").child("Shape", 1);
        check(pad.text("Name") == u"Pad \u20ac" && pad.integer("DisableBottomMask") == 2 && !pad.boolean("Standard"));
        check(p.integer("Mounting") == 1 && p.child("Pattern_Groups").child_count() == 0);
        check(ellipse.integer("Type") == 8 && ellipse.child("Points_New").child_count() == 31);
        check(ellipse.child("Points_New").child("pt").number("X") == ellipse.child("Points_New").child("pt", 30).number("X"));
        const std::array<double, 4> xs{-.5, -.5, .5, .5}, ys{-1, 1, 1, -1};
        check(text.child("Points_New").child("pt").number("X") == xs[orientation] && text.child("Points_New").child("pt").number("Y") == ys[orientation]);
        check(text.integer("TextHorz") == -1 && text.integer("TextVert") == -1 && text.number("TextAngle") == orientation * std::numbers::pi / 2);
        check(p.child("Model3D").text("Model3DFile_Variable") == u"models/Part\u20ac.step" && p.child("Model3D").child("Offset").number("X") == 1);
        check(std::get<Tuple>(p.get("Verification")) == Tuple({true, false, false, false}));
        auto output = pattern::write_lib(document);
        auto restored = pattern::read_lib(output); restored.validate();
        check(restored.root().child("Library").child("Patterns").child("Pattern").child("Shapes").child("Shape").integer("Type") == 8);
    }
    auto rotated = pattern::read_lib(control(17, 0, true));
    check(rotated.root().child("Library").child("Patterns").child("Pattern").child("Pads").child("Pad").number("PadAngle") == std::numbers::pi / 2);
    for (const auto shift : {0., 10., -10.}) for (const auto height : {1.2999, 1.3, 1.3001}) {
        auto document = pattern::read_lib(control(18, 0, false, 1, height, shift));
        check(document.root().child("Library").child("Patterns").child("Pattern").child("Shapes").child("Shape").integer("Type") == (height > 1.3 ? 8 : 3));
    }
    pattern::LibInputContext custom;
    custom.ansi_decoder = [](std::span<const std::uint8_t> bytes) { return std::u16string(bytes.begin(), bytes.end()); };
    auto custom_document = pattern::read_lib(control(17), custom);
    check(custom_document.root().child("Library").text("Name") == u"Legacy \x80");
    auto unicode = pattern::read_lib(control(18), custom);
    check(unicode.root().child("Library").text("Name") == u"Legacy \u20ac");
    const auto bytes = control(17);
    for (std::size_t length = 0; length < bytes.size(); ++length)
        rejects<std::exception>([&] { (void)pattern::read_lib(std::span(bytes).first(length)); });
}
}
int main(int argc, char** argv) {
    try {
        if (argc == 4 && std::string_view(argv[1]) == "--write-control") {
            const auto version = std::stoi(argv[2]);
            if (version < 17 || version > 19) throw std::invalid_argument("control revision must be 17, 18 or 19");
            const auto data = control(version);
            std::ofstream output(argv[3], std::ios::binary);
            output.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
            if (!output) throw std::runtime_error("could not write generated control");
            return 0;
        }
        if (argc != 1) throw std::invalid_argument("unknown legacy test option");
        text_primitives(); read_and_modernize(); std::cout << checks << " legacy LIB checks passed\n"; return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
