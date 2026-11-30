#include "../src/pcb_dip_input.hpp"
#include "../src/pcb_dip_encoder.hpp"
#include <diptrace/detail/binary_header.hpp>
#include <diptrace/pcb.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>

namespace {
using namespace diptrace;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

struct Control {
    int revision;
    std::u16string copper_name, linked_schematic;
    std::vector<std::uint8_t> bytes;
    std::size_t initial_end, placement_end, electrical_end, layout_end, copper_end, dimensions_end, settings_end,
        metadata_end, cache_directory_end, cache_end, pair_end, routing_end, viewport_end, stack_end, lengths_end,
        meanders_end, masks_end, grid_end, placements_extended_end, drawings_end, rotations_end, teardrops_end, project_end,
        suppliers_end, paths_end, titles_end, recent_end;
};

void write_placement(wire::Writer& out, const auto& text, int revision, bool enabled, bool missing_component = false) {
    out.boolean(enabled); out.boolean(true);
    for (const int value : {0, 1, 2, 1, 54, 41, 2}) out.integer(value);
    out.boolean(true);
    for (const int value : {4, 5, 6, 7}) out.integer(value);
    for (double value : {1., 2., 3., 4.}) out.number(value);
    out.boolean(true); out.integer(1); out.boolean(true); out.integer(81);
    out.number(3.); out.number(4.); out.boolean(false); out.boolean(true);
    out.integer(1); text(u"Note"); text(u"Controlled"); out.integer(0);
    out.integer(1); out.integer(2); out.number(.5);
    out.boolean(true); text(u"Parts"); out.integer(9);
    out.integer(1); out.number(-1.); out.number(-2.);
    for (const bool value : {false, true, false, true}) out.boolean(value);
    for (double value : {100., 200., 10., 20.}) out.number(value);
    out.boolean(false); out.number(30.); out.boolean(true); out.boolean(false);
    out.integer(4); out.integer(1); text(u"Footprint");
    for (double value : {20., 10., 1.5, 1., .5, .4}) out.number(value);
    out.integer(2);
    if (revision > 31) { out.integer(2); out.integer(19); out.integer(81); }
    text(u"Part"); text(u"U1"); text(u"Value"); text(u"U");
    out.integer(5);
    for (const int pad : {-1, 5, 6, -1, -1}) {
        out.boolean(true); out.integer(pad); out.integer(missing_component && pad == 6 ? -1 : 82);
        out.number(11.); out.number(12.); text(u"5"); text(u"Pin");
        for (double value : {1.5, 1., .5, .4}) out.number(value);
        out.integer(2); out.boolean(true); out.integer(3); out.boolean(false);
        out.integer(1); out.number(.5); out.number(-.5);
        out.boolean(false);
        out.integer(1); out.integer(0); out.integer(1); out.integer(1);
        out.integer(1); out.integer(1); out.integer(2); out.integer(3); out.number(.25);
        for (const bool value : {true, true, false, false, true}) out.boolean(value);
        out.number(.2); out.number(.3); out.boolean(true);
    }
    out.integer(1); out.integer(7);
    for (double value : {-.25, -.25, .25, .25, 0., 0.}) out.number(value);
    out.boolean(true); out.integer(3); text(u"Silk"); text(u"Vector");
    out.boolean(true); out.integer(5); out.number(1.); out.number(-1.);
    out.integer(1); out.integer(2); out.number(.3);
    out.integer(1); out.number(9.); out.number(9.);
    out.integer(1); out.boolean(true);
    for (double value : {1., 2., 3., 1.}) out.number(value);
    out.boolean(false);
    out.integer(1); out.boolean(true); out.boolean(false);
    for (const int value : {2, 0, 0, 1, 1, -1, 0, 0, 0, 3}) out.integer(value);
    for (double value : {1., 2., 3., 4., 5., 6., 1.}) out.number(value);
    out.integer(0); out.boolean(true); text(u"Vector");
    out.integer(5); out.number(1.); out.number(-1.);
    out.boolean(true); out.number(0.); out.integer(0); out.integer(0); text(u"Length");
    text(u"housing.step");
    for (double value : {1., 2., 3., 4., 5., 6., 1., 1., 1.}) out.number(value);
    out.boolean(false); out.boolean(true);
}

void write_electrical(wire::Writer& out, const auto& text, int revision, bool missing_component) {
    out.integer(3);
    for (int i = 0; i != 3; ++i) {
        out.boolean(i != 2);
        for (double value : {11., 12., 23., 24.}) out.number(value);
        for (int value : {i == 1 ? 75 : 41, 41, 5, 6}) out.integer(value);
        if (revision > 33) out.boolean(true);
    }
    out.integer(2);
    for (const bool enabled : {true, false}) {
        out.boolean(enabled); out.boolean(false);
        for (int value : {1, 0, -1, enabled ? 82 : 83, 4}) out.integer(value);
        out.number(.8); out.number(.4); text(u"Plane net");
        out.number(3.); out.number(2.); out.boolean(true);
        for (bool value : {true, false, true, true}) out.boolean(value);
        out.color(0x567abc); out.integer(1);
        out.integer(1); out.integer(41); out.integer(5);
        out.integer(1);
        for (int value : {41, missing_component ? 6 : 5, -1, 123, 321, -1}) out.integer(value);
        for (bool value : {false, false, false, revision >= 41 || !missing_component, true}) out.boolean(value);
        out.integer(enabled ? 54 : 4); out.integer(35);
        out.integer(2);
        for (int i = 0; i != 2; ++i) {
            out.number(10.+i); out.number(20.); out.integer(i); out.integer(1);
            out.number(.9); out.number(3.); out.boolean(true);
            out.integer(1); out.boolean(i == 1); out.integer(i == 1 ? 1 : -1);
            out.number(0.); out.integer(-1); out.integer(-1); out.boolean(i == 1);
        }
    }
}

void write_cell(wire::Writer& out, const auto& text, std::u16string_view content) {
    out.boolean(true); out.integer(5); out.integer(1); out.integer(2); out.color(0x121022);
    text(content); text(u"Vector");
    for (const double value : {1., 2., 8., 9.}) out.number(value);
    out.boolean(true); out.number(-1.); out.number(1.);
}

void write_layout(wire::Writer& out, const auto& text, int revision, bool positional_signal) {
    out.integer(3);
    for (int i = 0; i != 3; ++i) {
        out.boolean(i != 2); out.boolean(true); out.integer(3); out.boolean(false);
        for (const int value : {3, 1, i == 0 ? 7 : 3, 5, 2, 54}) out.integer(value);
        for (const int value : {0x152342, 0x152343, 0x152344}) out.color(value);
        out.number(.3);
        out.integer(2); out.number(7.); out.number(8.); out.number(i == 0 ? 1. : 7.); out.number(2.);
        text(u"Drawing"); text(u"Vector");
        out.boolean(true); out.integer(82); out.boolean(true);
        out.number(-1.); out.number(1.);
        out.integer(17+i); out.boolean(false);
    }
    out.integer(2);
    for (const bool enabled : {true, false}) {
        out.boolean(enabled); out.boolean(true); out.boolean(false); out.integer(enabled ? 54 : 78);
        out.number(12.); out.number(15.);
    }
    for (const double value : {90., 80., 3., 4., 5., 6.}) out.number(value);
    for (int i = 0; i != 6; ++i) {
        text(i == 0 ? u"Title" : u"");
        out.number(20.); out.number(15.);
        out.integer(i == 0 ? 2 : 0); out.integer(i == 0 ? 1 : 0);
        if (i != 0) {
            out.integer(0);
            continue;
        }
        out.number(10.); out.number(10.); out.number(15.);
        for (const int select : {0, 19}) {
            out.integer(select);
            for (const bool edge : {true, false, true, false}) out.boolean(edge);
        }
        out.integer(1); write_cell(out, text, u"Title text\n \n");
    }
    out.boolean(true); out.integer(2); out.integer(4); out.integer(1);
    text(u"Vector"); out.integer(4); out.boolean(true);
    out.number(7.); out.number(8.); out.number(.3);
    out.integer(2);
    for (const bool enabled : {true, false}) {
        out.boolean(enabled); out.boolean(false);
        for (const int value : {positional_signal ? 0 : 4, 0, 5, 0, 54}) out.integer(value);
        out.color(0x456789);
        for (const double value : {7., 8., 10., 12., 24., 20.}) out.number(value);
        text(u"Vector"); text(u"Inventory");
        out.integer(2); out.number(7.); out.number(7.);
        out.integer(1); out.number(8.);
        write_cell(out, text, u"Reference  \n \n");
        write_cell(out, text, u"Value");
        out.boolean(true); out.boolean(true); out.number(-1.); out.number(1.);
        out.boolean(false); out.boolean(true);
        if (revision > 32) out.integer(positional_signal ? 0 : 51);
    }
}

void write_pours(wire::Writer& out, int revision) {
    out.integer(4);
    for (int i = 0; i != 4; ++i) {
        const bool geometry = i != 2;
        out.boolean(i != 3); out.boolean(true); out.boolean(i == 0);
        out.number(.3); out.number(.5); out.number(2.5);
        out.integer(54); out.integer(1); out.integer(82);
        out.integer(2); out.number(1.); out.number(2.); out.number(3.); out.number(4.);
        out.integer(geometry ? 1 : 0);
        if (geometry) {
            for (const double value : {1., 2., 3., 4.}) out.number(value);
            if (revision > 33) out.integer(3);
        }
        out.integer(geometry ? 1 : 0);
        if (geometry) {
            out.integer(3);
            for (const double value : {1., 2., 3., 4., 5., 6.}) out.number(value);
            if (revision > 33) out.integer(9);
        }
        out.integer(1); out.integer(2); out.number(.6); out.number(.8);
        out.integer(geometry ? 1 : 0);
        if (geometry) {
            for (const double value : {2., 3., 6., 7., .25}) out.number(value);
            if (revision > 33) out.integer(3);
        }
        for (const bool flag : {true, false, true, true}) out.boolean(flag);
        out.number(.7);
        out.boolean(true); out.boolean(false); out.boolean(true);
        out.integer(51+i);
        out.boolean(true); out.boolean(false); out.integer(2); out.number(.9); out.boolean(true);
        if (revision > 33) {
            out.boolean(i != 1);
            out.integer(i + 1);
        }
    }
}

void write_board_dimensions(wire::Writer& out, const auto& text, int revision) {
    out.integer(2);
    for (const bool enabled : {true, false}) {
        out.boolean(enabled); out.boolean(true); out.boolean(false);
        for (const int value : {2, 6, 0, 0, 1, -1, 0, 0, 0, 15}) out.integer(value);
        for (const double value : {1., 2., 3., 4., 5., 6., 1.}) out.number(value);
        out.integer(0); out.boolean(true); text(u"Vector");
        out.integer(5); out.number(1.); out.number(-1.);
        out.boolean(true); out.number(0.); out.integer(0); out.integer(0); text(u"Board width");
        out.integer(54); out.boolean(true);
        if (revision > 32) out.integer(51);
    }
}

void write_drc_profile(wire::Writer& out, const auto& text, std::u16string_view name, bool uniform) {
    text(name);
    for (const bool flag : {true, false, true, true, true, false, true, uniform}) out.boolean(flag);
    out.integer(2);
    for (const int base : {0, 50})
        for (int value = 1; value <= 42; ++value) out.number(base + value);
    out.integer(2);
    for (const int base : {0, 10})
        for (int value = 1; value <= 6; ++value) out.number(base + value);
}

void write_settings(wire::Writer& out, const auto& text, int revision) {
    out.number(2.5); out.boolean(true); out.number(3.5);
    out.boolean(false); out.boolean(true); out.color(0x142333);
    for (const bool flag : {true, false, true, true, false, false, false, true}) out.boolean(flag);
    out.integer(2); out.integer(3); out.boolean(true);
    for (const double value : {.2, .3, .4, .5}) out.number(value);
    out.boolean(revision >= 38); out.boolean(false); out.boolean(revision >= 38);
    out.integer(7);
    for (const double value : {.75, .9, .6, .7, .8}) out.number(value);
    out.integer(2); out.number(5.); out.number(.4);
    write_drc_profile(out, text, u"Check profile", revision < 38);
    out.boolean(true);
    out.boolean(true); out.boolean(false); out.boolean(true);
    if (revision <= 34) return;
    out.integer(2); out.boolean(true); out.integer(2);
    for (const bool enabled : {true, false}) {
        out.boolean(enabled);
        for (const double value : {1., 2., .2, .7}) out.number(value);
        for (const int value : {1, 200, 4, 35, 8, 1, 41, 5, 2, -1, 7}) out.integer(value);
        out.integer(3); out.boolean(false); out.boolean(true); out.boolean(true);
    }
}

void write_metadata(wire::Writer& out, const auto& text, int revision) {
    if (revision > 35) for (int units : {2, 7}) out.integer(units);
    if (revision > 36) for (int mode : {1, 0, 2, 3}) out.integer(mode);
    if (revision < 38) return;
    for (int mounting : {1, 2}) {
        out.integer(mounting); text(u"Data sheet"); text(u"Manufacturer Ω");
        text(u"SMD"); out.integer(4);
        out.integer(1); text(u"Passives"); text(u"Large"); out.integer(6); out.integer(9);
        text(u"Resistors"); out.integer(5);
        out.integer(1); text(u"Chip"); text(u"Low loss"); out.integer(7); out.integer(2);
        out.integer(2); text(u"R0805"); text(u"R2012");
    }
}

void write_cached_definition(wire::Writer& out, const auto& text, bool primary, int revision) {
    out.boolean(true); out.integer(0); text(primary ? u"A" : u"B");
    for (const int value : {1, 0, 2, 1}) out.integer(value);
    out.number(10.); out.number(20.); text(u"Template"); text(u"U"); text(u"Value"); out.boolean(false);
    out.integer(primary ? 1 : 0);
    if (primary) { out.integer(1); out.integer(3); }
    out.integer(1);
    for (int i = 0; i < 4; ++i) out.boolean(false);
    out.integer(2); out.integer(1); out.number(1.); out.number(2.);
    out.boolean(false); out.number(0.); out.boolean(false); out.integer(1);
    for (const double value : {6., 8., 1., 2.}) out.number(value);
    out.integer(2); out.boolean(true); out.number(.3); out.number(0.);
    out.integer(1); text(u"Package");
    for (const double value : {1., 2., 3., 4.}) out.number(value);
    out.integer(1); out.number(2.); out.number(3.);
    out.integer(primary ? 5 : 2);
    for (int i = 0; i < (primary ? 5 : 2); ++i) {
        out.boolean(i == 1); out.integer(i == 2 ? -1 : i); out.number(i); out.number(0.);
        text(i == 3 ? u"B" : u"A"); text(u"Pad");
        for (double value : {1., 1.5, .3, 0.}) out.number(value);
        out.integer(0); out.boolean(true); out.integer(2); out.boolean(true); out.integer(0);
        for (const bool value : {false, false, true, false, false, true}) out.boolean(value);
        out.number(.1); out.number(.2);
    }
    const auto modern = primary && revision >= 47;
    out.integer(modern ? 3 : 0);
    if (modern) for (const int kind : {0, 7, 0}) {
        out.integer(kind);
        for (int i = 0; i < 6; ++i) out.number(0.);
        out.boolean(false); out.integer(5); text(u"Earlier line"); text(u"Vector");
        out.boolean(true); out.integer(5); out.number(1.); out.number(-1.);
        out.integer(1); out.integer(2); out.number(.3);
        out.integer(1); out.number(9.); out.number(9.);
    }
    for (int i = 0; i < 3; ++i) out.integer(0); // Holes, dimensions and obsolete groups.
    out.integer(1); text(u"Package field"); text(u"Package text"); out.integer(1);
    text(u"model.step");
    for (int i = 0; i < 9; ++i) out.number(i < 6 ? 0. : 1.);
    out.boolean(false); out.boolean(true); out.integer(2);
    out.integer(1); text(u"Packages"); out.integer(3); out.integer(0);
    out.integer(1); text(u"Alias");
    out.integer(primary ? 2 : 1);
    for (int i = 0; i < (primary ? 2 : 1); ++i) {
        out.boolean(true); out.integer(0); out.integer(1); out.integer(i == 0 ? 3 : 0);
        for (const double value : {2., 3., 4.}) out.number(value);
        text(u"Pin"); text(u"B"); out.boolean(true);
        for (int shift = 0; shift < 4; ++shift) out.number(0.);
        out.integer(1); out.boolean(false); text(u"sig"); out.integer(5); out.number(-1.); out.number(1.);
    }
    out.integer(modern ? 1 : 0);
    if (modern) {
        out.boolean(true); out.integer(0); out.integer(7); out.integer(4); out.color(0x9988cc); out.integer(0);
        text(u"Vector"); text(u"Earlier line"); out.number(.3); out.integer(1); out.number(2.); out.number(4.);
        out.boolean(true); out.boolean(true); out.number(-1.); out.number(1.);
    }
    out.integer(0); // Obsolete groups.
    out.integer(1); text(u"Note"); text(u"Symbol text"); out.integer(0);
    out.integer(2); text(u"model"); out.integer(1); text(u"line");
    out.integer(-1); out.integer(1); out.boolean(true);
    text(u"Data sheet"); text(u"Manufacturer"); text(u"Switches"); out.integer(9); out.integer(0);
}

void write_pair_geometry(wire::Writer& out, const auto& text) {
    for (int i = 0; i < 2; ++i) {
        out.number(10.+i); out.number(20.+i);
        for (int layer = 0; layer < 2; ++layer) {
            out.number(3.+layer); out.number(.4); out.number(20.);
        }
    }
    out.integer(1);
    out.boolean(false); text(u"Deleted pair");
    for (const int key : {42, 82, 83, 1}) out.integer(key);
    out.boolean(true); out.color(0x332211);
    out.integer(1);
    for (const int key : {41, 5, 100, 7}) out.integer(key);
    out.integer(1);
    for (const int key : {35, -1, 0, -1, -1, -1}) out.integer(key);
    out.integer(1); out.number(1.); out.number(2.);
    for (const int key : {1, -1, 0, 2, 0, 1, -1, -1, 0}) out.integer(key);
    out.boolean(false); out.boolean(true); out.boolean(false);
    out.integer(1); out.number(3.); out.number(4.); out.boolean(true);
    out.integer(0);
    for (int i = 0; i < 4; ++i) {
        out.integer(i % 2 ? -1 : 0);
        out.number(i % 2 ? 5. : -100000.); out.number(7.);
    }
    for (int i = 0; i < 2; ++i) for (const int key : {3, 1, 0, 1}) out.integer(key);
}

void write_routing_modes(wire::Writer& out, const auto& text, bool missing_component) {
    write_drc_profile(out, text, u"Last used", true);
    out.boolean(false); out.integer(3);
    out.integer(1); out.integer(1); out.boolean(true); // One discarded positive side point.
    out.integer(1); // Separate trace of a discarded pair, with one point.
    for (int i = 0; i < 8; ++i) out.integer(-1);
    out.boolean(false);
    out.integer(-1); out.integer(-1); out.integer(93); out.integer(1);
    out.number(4.); out.number(9.); out.integer(1); out.integer(0);
    out.number(.9); out.number(0.); out.boolean(false); out.integer(-1);
    out.boolean(false); out.integer(-1); out.number(0.); out.integer(0); out.integer(0);
    out.boolean(false); out.boolean(true);
    out.integer(0);
    for (int i = 0; i < 2; ++i) {
        out.integer(99); out.integer(0); out.integer(missing_component ? 0 : -1);
        out.integer(4); out.boolean(true); out.integer(-1); out.boolean(false);
    }
}

void write_placed_extensions(wire::Writer& out, const auto& text, bool enabled) {
    out.number(10.125); out.number(20.25); out.number(1.875);
    out.boolean(true); out.boolean(false); out.integer(2); out.integer(1); out.integer(3);
    text(u"Description"); text(u"Unique name"); text(u"Recover");
    out.boolean(true); out.boolean(false); out.boolean(true); out.integer(7); out.boolean(false);
    for (int i = 0; i < 14; ++i) {
        for (const int value : {i, 2, 3, 4}) out.integer(value);
        for (const double value : {.125, -.25, 1.0625}) out.number(value);
    }
    for (const double value : {12., .5, 1.5}) out.number(value);
    out.integer(1); out.integer(2);
    for (const double value : {1., 2., .125, 3., 4., 5.}) out.number(value);
    out.integer(0);
    for (const int value : {0, 1, 2, 0}) out.integer(value);
    for (const double value : {.25, .5, 50., .125, .375, 3.}) out.number(value);
    out.integer(1);
    for (double value : {1., 2., 3., 4.}) out.number(value);
    out.integer(0);
    for (int i = 0; i < 5; ++i) {
        out.integer(i); out.integer(200); // The saved group number is a derived cache.
        for (const double value : {11., .25, .5, .75}) out.number(value);
        out.integer(0);
        for (const double value : {55., .15, .25, 2.}) out.number(value);
        out.integer(0); out.integer(0);
    }
    out.number(8.25); out.number(8.5);
    out.number(.75); out.integer(1); out.integer(2); out.integer(1); out.number(1.375);
    out.integer(2); text(u"First"); text(u"Second"); out.boolean(true); out.integer(3); out.boolean(false);
    out.integer(4); out.integer(5);
    out.number(.5); out.number(.75); out.number(6.); out.color(0x556677); out.integer(5);
    out.integer(1); out.integer(enabled ? 5 : 300); out.integer(enabled ? 6 : 301);
    out.integer(1); out.boolean(true); out.integer(2); out.integer(enabled ? 6 : 301); out.integer(enabled ? 5 : 300);
    out.integer(1); out.integer(5); out.integer(6);
}

void write_current_text(wire::Writer& out, const auto& text, std::u16string_view line) {
    out.number(.625); out.integer(2); out.integer(1); out.integer(3); out.number(1.375);
    out.integer(1); text(line);
}

void write_drawing_extensions(wire::Writer& out, const auto& text) {
    for (const int slot : {0, 1, 2}) {
        write_current_text(out, text, u"Board text");
        out.boolean(slot == 0); out.number(6.25); out.number(1.5); out.boolean(true);
        out.number(slot == 1 ? 0. : 3.5); out.number(slot == 1 ? 0. : 2.5); out.integer(slot == 1 ? 0 : 1);
        if (slot != 1) { out.integer(2); out.number(.125); out.number(.25); out.number(4.); out.number(5.); }
    }
    for (const double spacing : {1.125, 1.25, 1.5, 7., 8., 9., 1.75}) out.number(spacing);
    for (const bool primary : {true, false}) {
        out.boolean(true); out.boolean(false); out.integer(2); out.integer(3);
        text(u"Definition"); text(u"Package name"); text(u""); out.boolean(true); out.boolean(false); text(u"Maker");
        for (int i = 0; i < 3; ++i) out.number(1.);
        for (int i = 0; i < 5; ++i) out.integer(0);
        for (int i = 0; i < 6; ++i) out.number(1.);
        out.integer(0); out.integer(0);
        for (int pad = 0; pad < (primary ? 5 : 2); ++pad) {
            out.integer(pad == 1 ? 1 : 0);
            for (int i = 0; i < 4; ++i) out.number(.25);
            out.integer(0);
            for (int i = 0; i < 4; ++i) out.number(1.);
            out.integer(0); out.integer(0);
        }
        if (primary) for (int slot = 0; slot < 3; ++slot) {
            out.number(6.25); out.number(1.5); write_current_text(out, text, u"Cached footprint text");
            out.boolean(true); out.integer(1);
        }
        out.integer(primary ? 2 : 0);
        if (primary) for (const bool enabled : {false, true}) {
            out.boolean(enabled); out.integer(11); out.number(3.5); out.number(5.5);
        }
        out.number(.25); out.number(.5); out.number(7.); out.color(0x992233); out.integer(4);
        if (primary) {
            out.integer(0); out.integer(0);
            write_current_text(out, text, u"Cached symbol text"); out.integer(0);
            out.integer(1); out.boolean(true); out.integer(41); out.number(1.5); out.number(2.5);
        } else { out.integer(9); out.integer(0); }
    }
    for (int i = 0; i < 15; ++i) out.boolean(i % 2 == 0);
    out.integer(2); out.boolean(true); out.boolean(false);
    out.boolean(true); out.number(.45); out.boolean(false); out.number(.75); out.boolean(true);
}

void write_teardrops(wire::Writer& out) {
    const auto settings = [&](int mode) {
        for (const int value : {mode, 0, 1, 2}) out.integer(value);
        for (const double value : {20., 25., 30., 35., 40., 45.}) out.number(value);
    };
    for (int i = 0; i < 10; ++i) settings(i);
    for (const bool enabled : {true, false}) {
        settings(enabled ? 2 : 4);
        out.integer(4);
        for (const int selection : {1, -1, 99, 1}) out.integer(selection);
        out.integer(2);
        for (const int layer : {0, 1}) {
            out.integer(enabled ? layer : 17); out.number(.5); out.number(.75);
            out.integer(3);
            for (const double value : {0., 0., 1.25, 2.5, 3.75, 4.}) out.number(value);
        }
    }
}

void write_project_extensions(wire::Writer& out, const auto& text, bool named) {
    out.integer(named ? 2 : 0);
    if (named) { text(u"Production"); text(u"Prototype"); }
    out.integer(named ? 2 : 0);
    if (named) { out.integer(0); out.integer(9); }
    out.integer(1); out.integer(38); // Inactive component exclusion.
    for (const bool enabled : {true, false}) {
        out.integer(1); out.integer(3); out.integer(0); out.integer(-1); out.integer(12);
        out.integer(enabled ? (named ? 1 : 0) : 12); out.integer(3);
        out.number(.125); out.number(-.375);
        for (const bool flag : {true, false, true, false, true}) out.boolean(flag);
        text(u"Production list"); text(u",");
        out.integer(1); out.integer(2); out.integer(3); out.number(20.5); text(u"Footprint");
    }
    for (const int slot : {0, 1, 2}) {
        out.boolean(slot == 0); text(slot == 0 ? u"images/mark.png" : u""); out.integer(slot == 0 ? 3 : -1); out.number(7.25);
    }
    out.boolean(false);
    out.integer(3);
    for (const double value : {13.625, 3.4, 15., 2.5, 4.5, .5, 1.5}) out.number(value);
    out.boolean(true);
    out.integer(2); out.number(3.25); out.number(4.5);
    out.integer(1); out.number(7.25);
    out.number(3.125); out.boolean(true); out.integer(1);
    for (const bool keep : {true, false, false, true}) out.boolean(keep);
}

void write_suppliers(wire::Writer& out, const auto& text, int revision) {
    for (int slot = 0; slot < 4; ++slot) {
        text(slot < 2 ? u"Installed part" : u"Catalogue part");
        text(u"Maker"); text(u"Footprint"); text(u"Supplier"); text(u"catalog:42"); text(u"EUR");
        if (slot < 2) {
            out.integer(slot == 0 ? 2 : 1);
            out.integer(10); out.number(1.25);
            if (slot == 0) { out.integer(50); out.number(.75); }
        }
    }
    if (revision >= 52) {
        text(u"Table vendor"); text(u"Unused vendor"); out.boolean(true); out.boolean(false);
    }
}

void write_routing_session(wire::Writer& out, bool malformed) {
    const auto values = [&](int integers, int numbers, int flags) {
        for (int i = 0; i < integers; ++i) out.integer(i + 7);
        for (int i = 0; i < numbers; ++i) out.number(i + .25);
        for (int i = 0; i < flags; ++i) out.boolean(i % 2 == 0);
    };
    const auto points = [&] { out.integer(1); values(9, 6, 4); };
    const auto segment = [&] {
        values(6, 0, 0); out.integer(1); values(9, 2, 2);
        for (int side = 0; side < 2; ++side) { out.integer(1); values(3, 4, 2); }
    };
    if (malformed) {
        constexpr std::array invalid{std::uint8_t{2}};
        out.bytes(invalid);
        return;
    }
    values(0, 0, 3); values(5, 0, 0);
    for (int selection = 0; selection < 2; ++selection) { out.integer(1); values(1, 0, 0); }
    out.integer(1); values(11, 3, 0); points(); values(8, 2, 0); points();
    out.integer(1); values(1, 0, 1); values(8, 0, 0); points();
    values(4, 2, 0); segment(); segment();
    for (int side = 0; side < 2; ++side) values(3, 4, 2);
    out.integer(1); segment(); values(1, 0, 2);
}

void write_recent(wire::Writer& out, int revision) {
    if (revision >= 55) for (const double gap : {1.25, 2.5, 3.75, 4.125}) out.number(gap);
    if (revision >= 56) { out.integer(73); out.integer(88); }
    if (revision >= 57) {
        int marker = 20;
        const auto shields = [&](int count) { for (int i = 0; i < count; ++i) out.integer(marker++); };
        for (int placement = 0; placement < 2; ++placement) shields(7); // Component, five pads and one drawing.
        for (int net = 0; net < 2; ++net) shields(2);
        shields(4); // Inactive pair: center, positive point and separate point.
        shields(4); // Pours.
        shields(1); // Board.
        shields(3); // Cached footprint drawings with both boundaries.
    }
    if (revision >= 58) for (const int group : {91, 92, 93, 94}) out.integer(group);
    if (revision >= 59) for (const bool flag : {true, false, true}) out.boolean(flag);
    if (revision >= 60) out.boolean(true);
    if (revision >= 61) {
        int index = 0;
        const auto font = [&](bool optional_mono = true) {
            if (optional_mono) out.boolean(index % 2 == 0);
            out.number(5.125 + index++ / 8.);
        };
        for (int placement = 0; placement < 2; ++placement) { font(false); font(); font(); }
        for (int i = 0; i < 5; ++i) font(); // Three board drawings and two dimensions.
        for (int table = 0; table < 2; ++table) { font(); font(); font(); }
        font(); font(false); font(); // Board, border zones and title content.
        for (int i = 0; i < 7; ++i) font(); // Two cached pins, symbol, three shapes, then secondary pin.
    }
    if (revision >= 62) { out.boolean(true); out.boolean(false); }
}

void write_stack(wire::Writer& out, const auto& text) {
    text(u"Two layers"); out.integer(2);
    out.integer(1); text(u"Copper"); out.integer(1); out.boolean(false);
    for (double value : {.12, 0., .24}) out.number(value);
    out.integer(-1); text(u"Insulation"); out.integer(2); out.boolean(true);
    for (double value : {3.9, 4.6, 0.}) out.number(value);
    for (int i = 0; i < 10; ++i) out.number(i * .1);
    out.boolean(true); out.boolean(false);
}

void write_length_rules(wire::Writer& out, const auto& text) {
    const auto policy = [&](std::u16string_view name, int net_class, double length) {
        text(name); out.number(4.5); out.number(.5);
        out.boolean(false); out.boolean(false); out.integer(net_class); out.integer(net_class >= 0 ? 1 : 0);
        out.integer(2);
        for (int key : {82, 41, 5, 41, 6}) out.integer(key);
        out.number(length); out.boolean(true);
        for (int key : {82, 41, 5, 99, 8}) out.integer(key);
        out.number(length); out.boolean(false); // Removed pad invalidates the row.
    };
    policy(u"Working", 1, 8.);
    out.integer(4);
    policy(u"Older class results", 1, 4.);
    policy(u"Inactive class results", 0, 5.);
    policy(u"Explicit", -1, 6.);
    policy(u"Current class results", 1, 7.);
    for (double value : {10., 20., 11., 21.}) out.number(value);
    out.boolean(true); out.boolean(false);
    for (int value : {1, 2, 3, 4}) out.integer(value);
}

void write_meanders(wire::Writer& out) {
    for (int net = 0; net < 2; ++net) {
        out.number(4. + net);
        for (int point = 0; point < 2; ++point) { out.integer(2 + point); out.number(.125 * point); }
    }
    out.integer(3); out.number(.25); out.boolean(true); // Discarded pair side point.
    out.integer(4); out.number(.5);                     // Discarded separate trace point.
}

Control board_prefix(int revision, bool missing_component, bool positional_signal, bool early_end, bool malformed_session) {
    wire::Writer out;
    const std::u16string name = revision < 38 ? u"Layer \u20ac" : u"Layer \u03a9";
    const std::u16string linked = u"Assembly.dch";
    const auto text = [&](std::u16string_view value) {
        if (revision >= 38) out.text(value);
        else {
            const auto encoded = wire::encode_windows_1252(value);
            out.integer(static_cast<std::int32_t>(encoded.size()));
            out.bytes(encoded);
        }
    };
    if (revision == 31) {
        constexpr std::string_view signature = "DTBOARD2.2";
        const auto length = static_cast<std::uint8_t>(signature.size());
        out.bytes({&length, 1});
        out.bytes({reinterpret_cast<const std::uint8_t*>(signature.data()), signature.size()});
    } else detail::write_binary_header(out, Format::dip, revision);
    out.number(1.25);
    out.integer(24);
    out.integer(-13);
    text(linked);
    out.boolean(true);
    for (int i = 0; i != 4; ++i) out.number(99.);
    out.integer(2);
    out.number(1.); out.number(2.); out.boolean(false);
    out.number(3.); out.number(4.); out.boolean(true);
    out.boolean(true);
    out.integer(2); out.integer(3);
    out.number(6.); out.number(9.);
    if (revision > 31) {
        out.boolean(true);
        for (double rail : {1., 2., 3., 4.}) out.number(rail);
    }
    out.boolean(true); out.boolean(false); out.boolean(true);
    out.integer(2);
    out.boolean(true); out.integer(71); out.color(0x123456);
    text(name);
    out.integer(1); out.integer(2); out.integer(82);
    out.number(.25); out.boolean(true);
    out.boolean(true); out.integer(81); out.color(0x234567);
    text(u"Bottom");
    out.integer(0); out.integer(0); out.integer(-1);
    out.number(0.); out.boolean(false);
    out.integer(2);
    for (int value : {1, 3, 5, 7}) out.integer(value);
    out.integer(5); text(u"Vector");
    out.number(11.); out.number(12.); out.boolean(true);
    out.number(-2.); out.number(1.25);
    for (bool flag : {true, false, true, false, true}) out.boolean(flag);
    text(u"Key"); text(u"Value");
    out.boolean(true);
    if (revision > 32) {
        out.integer(1); text(u"Assembly notes"); out.color(0x654321); out.integer(positional_signal ? -1 : 51); out.integer(1);
        out.integer(1); text(u"Child"); out.integer(93);
        out.integer(1); out.integer(19); text(u"Power block");
    }
    out.integer(2);
    text(u"Through"); out.boolean(true); out.number(1.5); out.number(.5); out.integer(-1); out.integer(-1);
    text(u"Bounded"); out.boolean(false); out.number(1.2); out.number(.4); out.integer(90); out.integer(96);
    out.integer(2);
    for (const bool uniform : {true, false}) {
        text(uniform ? u"Default" : u"Special"); out.integer(uniform ? 0 : 1);
        for (const bool value : {uniform, !uniform, uniform, true}) out.boolean(value);
        out.integer(2);
        for (const auto base : {0, 30})
            for (int value = 1; value <= 25; ++value)
                out.number(!uniform && base == 0 && (value == 1 || value == 4 || value == 5) ? -1. : base + value);
        out.number(uniform ? 0. : 2.); out.number(uniform ? 0. : 6.);
        out.integer(1); out.integer(uniform ? 0 : 1);
        for (const bool value : {true, false, true, uniform}) out.boolean(value);
        out.integer(7); out.integer(8);
        out.number(9.); out.number(10.); out.number(11.);
        out.integer(2); out.boolean(true); out.boolean(false);
        out.integer(uniform ? 18 : 19);
    }
    out.boolean(true); out.integer(2);
    out.integer(2);
    out.boolean(true); out.integer(2); out.number(-1.); out.number(55.);
    out.boolean(true); out.integer(1); out.number(74.); // Duplicate side is not authoritative.
    out.integer(2);
    out.boolean(false); out.integer(2); out.number(.25); out.number(-1.);
    out.boolean(true); out.integer(1); out.number(0.);
    out.integer(2); // Placed-component count.
    const auto initial_end = out.data().size();
    write_placement(out, text, revision, true, missing_component);
    write_placement(out, text, revision, false);
    const auto placement_end = out.data().size();
    write_electrical(out, text, revision, missing_component);
    const auto electrical_end = out.data().size();
    write_layout(out, text, revision, positional_signal);
    const auto layout_end = out.data().size();
    write_pours(out, revision);
    const auto copper_end = out.data().size();
    write_board_dimensions(out, text, revision);
    const auto dimensions_end = out.data().size();
    write_settings(out, text, revision);
    const auto settings_end = out.data().size();
    write_metadata(out, text, revision);
    const auto metadata_end = out.data().size();
    if (revision >= 39) {
        text(u"Workbench"); out.integer(2); out.integer(1);
        out.integer(1); text(u"Local catalogue");
        out.integer(1); text(u"Switches.eli"); out.boolean(true);
        out.integer(1); out.integer(3);  // Two used positions and one spare.
        out.integer(0); out.integer(44); out.integer(-1);
        out.integer(1); text(u"Switches"); out.integer(4);
        out.integer(1); text(u"Power"); out.integer(7);
        out.integer(1); text(u"Rocker"); out.integer(9);
        out.integer(1); text(u"Panel");
        out.integer(2);
    }
    const auto cache_directory_end = out.data().size();
    if (revision >= 39) {
        out.integer(2);
        write_cached_definition(out, text, true, revision);
        write_cached_definition(out, text, false, revision);
        out.integer(0);
        text(u"Switches.eli"); text(u"");
    }
    const auto cache_end = out.data().size();
    if (revision >= 40) {
        write_pair_geometry(out, text);
        if (!early_end) out.integer(0);
    }
    const auto pair_end = out.data().size();
    if (revision >= 41) write_routing_modes(out, text, missing_component);
    const auto routing_end = out.data().size();
    if (revision >= 42) { out.number(24.125); out.number(-8.75); }
    const auto viewport_end = out.data().size();
    if (revision >= 43) write_stack(out, text);
    const auto stack_end = out.data().size();
    if (revision >= 43) write_length_rules(out, text);
    const auto lengths_end = out.data().size();
    if (revision >= 44) write_meanders(out);
    const auto meanders_end = out.data().size();
    if (revision >= 45) {
        out.number(.125); out.number(.375);
        for (const auto base : {0, 10}) {
            out.boolean(base == 0); out.boolean(true); out.boolean(base != 0);
            for (const auto delta : {0, 20})
                for (const auto index : {1, 2, 3, 4}) out.number(base + delta + index);
        }
        for (const auto pad_count : {5, 5, 5, 2})
            for (int index = 0; index < pad_count; ++index) {
                out.integer(index % 3); out.integer(2); out.integer(0); out.integer(1);
            }
    }
    const auto masks_end = out.data().size();
    if (revision >= 46) {
        out.number(revision == 46 ? .6 : .9625); out.integer(revision == 46 ? 0 : 7);
        out.number(revision == 46 ? 0. : .75); out.number(7.);
    }
    const auto grid_end = out.data().size();
    if (revision >= 47) {
        for (int i = 0; i < 24; ++i) out.integer(i);
        out.integer(1); text(u"Part Id"); text(u"obsolete cached key");
        for (const int value : {1, 2, 3, 4}) out.integer(value);
        write_placed_extensions(out, text, true);
        write_placed_extensions(out, text, false);
    }
    const auto placements_extended_end = out.data().size();
    if (revision >= 47) write_drawing_extensions(out, text);
    const auto drawings_end = out.data().size();
    if (revision >= 48) for (const int angle : {1, 3, 2, 1, 3, 2}) out.integer(angle);
    const auto rotations_end = out.data().size();
    if (revision >= 49) write_teardrops(out);
    const auto teardrops_end = out.data().size();
    if (revision >= 50) write_project_extensions(out, text, revision != 50);
    const auto project_end = out.data().size();
    if (revision >= 51) write_suppliers(out, text, revision);
    const auto suppliers_end = out.data().size();
    if (revision >= 53) {
        text(u"${PROJECT}/Assembly.dch");
        for (const auto value : {u"${PROJECT}/Footprints.eli", u"${PROJECT}/model.step", u"", u"",
                u"${PROJECT}/images/mark.png", u"", u"", u"${PROJECT}/catalogue", u"${PROJECT}/Switches.eli",
                u"${LIBRARY}/Switches.eli", u"${MODEL}/cached.step", u"", u"${MODEL}/slot.step", u"Board project"}) text(value);
        out.boolean(true);
        out.boolean(revision == 53);
        if (revision == 53) write_routing_session(out, malformed_session);
    }
    const auto paths_end = out.data().size();
    if (revision >= 54) { text(u"Description"); text(u"Inactive table column"); }
    const auto titles_end = out.data().size();
    write_recent(out, revision);
    const auto recent_end = out.data().size();
    if (!early_end) out.integer(91); // First bytes of the next parser stage.
    return {revision, name, linked, std::move(out).finish(), initial_end, placement_end, electrical_end, layout_end,
        copper_end, dimensions_end, settings_end, metadata_end, cache_directory_end, cache_end,
        pair_end, routing_end, viewport_end, stack_end, lengths_end, meanders_end, masks_end, grid_end,
        placements_extended_end, drawings_end, rotations_end, teardrops_end, project_end, suppliers_end, paths_end, titles_end, recent_end};
}

void check_placement_frame_grid() {
    const auto control = board_prefix(62, false, false, false, false);
    const auto document = pcb::read_dip(std::span<const std::uint8_t>{control.bytes}.first(control.recent_end));
    auto component = document.root().child("Board").child("Components").child("Component");
    component.update({{"X", 0.}, {"Y", 0.}});
    auto pattern = component.child("Pattern");
    pattern.update({{"OriginX", 0.}, {"OriginY", 0.}});
    const auto pads = pattern.child("Pads");
    auto left = pads.child("Pad");
    auto right = pads.child("Pad", 1);
    for (auto pad : {left, right})
        pad.update({{"Y", 0.}, {"PadShape_New", std::int64_t{1}}, {"PadWidth_New", .2}, {"PadHeight_New", .2},
                    {"PadAngle", 0.}, {"PadShape_X", 0.}, {"PadShape_Y", 0.}, {"PadCorner", 0.}});
    left.set("X", -100.999951);
    right.set("X", 100.000051);

    const Diagnostics diagnostics{};
    const detail::ExportNotices notices{diagnostics, "dip"};
    const auto first = detail::pcb_placement_output(component, true, notices);
    require(first.shift.x == 0. && first.shift.y == 0. && wire::number_ticks(first.dimensions.x) == 2'012'001,
        "DIP placement width describes receiving pad geometry when endpoints round in opposite directions");
    require(left.number("X") == -100.999951 && right.number("X") == 100.000051,
        "calculating binary dimensions does not change the editable pad positions");
    left.set("X", -101.);
    right.set("X", 100.0001);
    const auto second = detail::pcb_placement_output(component, true, notices);
    require(wire::number_ticks(second.dimensions.x) == wire::number_ticks(first.dimensions.x),
        "the compatibility width stays fixed after pad coordinates reach the binary grid");
}

void check_output_sections() {
    const auto control = board_prefix(62, false, false, false, false);
    const auto bytes = std::span<const std::uint8_t>{control.bytes}.first(control.recent_end);
    const auto document = pcb::read_dip(bytes);
    const auto board = document.root().child("Board");
    const auto classes = board.child("NetClasses");
    const auto primary = classes.child("NetClass");
    auto special = classes.child("NetClass", 1);
    auto edited = board;
    edited.set("DefaultClass", special);
    const auto properties = special.child("LayProperties");
    const auto top_width = properties.child("LayProperty").number("Width");
    auto bottom = properties.child("LayProperty", 1);
    bottom.move_to(properties, "LayProperty", 0);
    special.set("Name", u"Edited routing class");
    require(board.child("Settings").child("Routing").number("TraceWidth") == top_width,
        "routing width follows the physical first copper layer after a rule reorder");
    auto component = board.child("Components").child("Component");
    component.set("X", 100.000125);
    auto registry = board.child("Userfields_Global");
    auto category = registry.child("UserField");
    category.set("Name", u"Assembly Code");
    category.update({{"SilkShow", std::int64_t{2}}, {"AssyShow", std::int64_t{2}}});
    auto fields = component.child_count("UserFields") ? component.child("UserFields")
        : component.add("UserFields", {"PcbUserFields", {}, {}});
    const auto field_count = fields.child_count("UserField");
    (void)fields.add("UserField", {"PcbUserField", {{"Name", u"assemblyCODE"}, {"Value", u"AB7"}, {"Type", std::int64_t{0}}}, {}});
    const auto unnamed = fields.add("UserField", {"PcbUserField",
        {{"Name", u"  "}, {"Value", u"AB8"}, {"Type", std::int64_t{0}}}, {}});
    for (const auto& row : fields.children("UserField")) {
        auto field = row;
        field.update({{"SilkShow", std::int64_t{2}}, {"AssyShow", std::int64_t{2}}});
    }
    for (const auto* label : {"RefDes", "Name", "Value", "Pattern", "Manufacturer", "Datasheet"})
        for (const auto* side : {"_SilkShow", "_AssyShow"}) component.set(std::string(label) + side, std::int64_t{2});
    component.update({{"Value_SilkShow", std::int64_t{1}}, {"Value_SilkAlign", std::int64_t{8}},
        {"Value_SilkX", 12.}, {"Value_SilkY", 13.}, {"Value_SilkAngle", .375}, {"Value_SilkHorz", std::int64_t{-1}}});
    auto block = board.child("HierarchySheets").child("HSheet").child("UpdateIds").child("UId");
    block.set("Id", 1009);
    const auto original_pad = component.child("Pattern").child("Pads").child("Pad");
    auto missing_width = component.child("Pattern").child("Pads").child("Pad", 1);
    missing_width.set("PadWidth_New", Null{});
    auto dimension = board.child("Dimensions").child("Dimension");
    const auto hole = component.child("Pattern").child("Holes").child("Hole");
    dimension.update({{"Attachment2", hole}, {"Anchor2", std::int64_t{0}}});
    const auto pours = board.child("CopperPours");
    const auto outer_fill = pours.child("CopperPour").child("Fill");
    auto region = outer_fill.child("Regions").child("Region");
    region.set("Number", std::int64_t{13});
    auto unavailable = pours.child("CopperPour", 1);
    unavailable.child("Fill").erase();
    unavailable.set("Poured", true);
    auto table = board.child("Tables").child("Table");
    table.set("DefLineSpacing", 1.625);
    auto authored_check = board.child("DesignErrors").child("DesignError");
    authored_check.update({{"NetClass1", special}, {"NetClass2", primary}});
    const auto source_slot = board.child("CacheLib").child("Slots").child("Slot");
    auto pin_definition = source_slot.child("Definition");
    pin_definition.move_to(source_slot, "Definition", 1);
    auto cache_pad = pin_definition.child("Pattern").child("Pads").child("Pad", 1);
    cache_pad.update({{"StringNumber", u"Edited pad"}, {"DisableTopMask", std::int64_t{2}}});
    auto cache_drawing = pin_definition.child("Pattern").child("Shapes").child("Shape");
    cache_drawing.set("ShieldGroup", std::int64_t{151});
    auto cache_pin = pin_definition.child("Part").child("Pins").child("Pin");
    cache_pin.update({{"NameFontSize", 6.375}, {"NameFontMono", true}});
    auto missing_cache_pin = pin_definition.child("Part").child("Pins").child("Pin", 1);
    missing_cache_pin.set("Pad", UnresolvedReference{{{"Index", std::int64_t{2}}}});
    const auto world = [](const Record& part, const Record& pad) {
        const auto angle = part.number("Angle");
        const auto cosine = std::cos(angle), sine = std::sin(angle);
        const auto x = pad.number("X"), y = pad.number("Y");
        return geometry::Point{part.number("X") + x*cosine + y*sine, part.number("Y") + y*cosine - x*sine};
    };
    const auto before = world(component, original_pad);

    require(pcb::dip_write_versions().front() == 54 && pcb::dip_write_versions().back() == pcb::dip_default_write_version()
        && pcb::dip_default_write_version() == 62, "PCB output queries agree with the current default revision");
    for (const auto revision : pcb::dip_write_versions()) {
        const auto target = revision < 62 ? std::optional{revision} : std::nullopt;
        ConversionReport report;
        const auto output = pcb::write_dip(document, {.version = target, .diagnostics = Diagnostics{&report}});
        const auto header = detail::require_binary_header(output, Format::dip);
        require(header.version == revision, "native DIP output uses the declared target revision");

        wire::Reader raw(output);
        (void)raw.take(header.body_offset);
        require(raw.number() == 1.25 && raw.integer() == 24 && raw.integer() == -9
            && raw.text() == u"Assembly.dch" && raw.boolean(), "output viewport and outline data");
        for (const auto bound : {1., 2., 3., 4.})
            require(raw.number() == bound, "output regenerates the outline's compatibility bounds");

        detail::DipInput reopened(output);
        const auto head = reopened.preamble();
        require(head.component_count == 1 && head.layers[0].key == 0 && head.layers[0].net == 0
            && head.layers[1].key == 1 && head.classes[0].saved_layer_count == 2
            && head.classes[1].saved_layer_count == 1, "output plans current positions and collapses uniform layer copies");
        auto placements = reopened.placements(head);
        require(placements.size() == 1 && placements[0].pads.size() == 4
            && !placements[0].pads.front() && !placements[0].pads.back()
            && placements[0].drawings.size() == 4 && placements[0].holes.size() == 3,
            "placed geometry arrays have inactive boundaries");
        auto nets = reopened.electrical(head, placements);
        require(nets.size() == 1 && nets.front().key == 0
            && nets.front().saved_members == std::vector<detail::DipPadKey>{{0, 1}},
            "output assigns saved keys to live nets, components and their first placed pad");
        const auto& trace = nets.front().traces.front();
        require(trace.key == 0 && trace.group == 0 && trace.ends[0].kind == 0
            && trace.ends[0].object == 0 && trace.ends[0].member == 1 && trace.ends[1].kind == -1,
            "base route endpoints and group use current identities");
        auto layout = reopened.board_layout(head, placements, nets);
        const auto copper = reopened.copper_pours(head, layout, nets);
        auto dimensions = reopened.board_dimensions(head);
        require(dimensions.size() == 1 && dimensions[0].measure.ends[1].mode == 2
            && dimensions[0].measure.ends[1].subobject == 1,
            "references to placed mounting holes use a saved boundary offset");
        const auto settings = reopened.settings(head, layout);
        require(!settings.results.empty() && settings.results[0].targets[1].member == 1,
            "saved check selectors use placed pad boundary offsets");
        reopened.placement_metadata(placements, copper);
        const auto directory = reopened.begin_cache(head);
        const auto cache_definitions = reopened.cache_definitions(directory);
        require(cache_definitions.front().pads.size() == 5 && !cache_definitions.front().pads[2]
            && cache_definitions.front().pads[3], "DIP reserves the unavailable pin's key ahead of the live pad");
        auto routing = reopened.initial_pairs(head, settings, nets);
        reopened.routing_extensions(head, routing, nets, placements);
        reopened.fractional_viewport(head);
        reopened.layer_stack(head, settings, placements);
        const auto lengths = reopened.length_rules(head, layout, placements, nets, {});
        reopened.meanders(nets, routing);
        reopened.mask_extensions(settings, routing, placements, cache_definitions);
        reopened.grid_and_clearance(settings, placements);
        reopened.global_markings(head);
        for (const auto& placed : placements) {
            reopened.placed_geometry(placed);
            reopened.placed_internal_connections(placed);
        }
        reopened.board_drawing_extensions(layout);
        reopened.cached_geometry(cache_definitions, {});
        reopened.display_extensions(head, settings, routing, {});
        reopened.cached_pin_rotations(cache_definitions);
        reopened.teardrops(head, placements, nets, {});
        reopened.project_extensions(head, layout, placements, cache_definitions, {});
        reopened.suppliers(layout, placements, cache_definitions);
        reopened.resource_paths(head, layout, placements, directory, {});
        reopened.column_titles(layout);
        reopened.recent_extensions(head, layout, placements, nets, routing, copper, dimensions, cache_definitions);
        reopened.require_end();
        reopened.normalize_traces(nets, routing, {});
        reopened.bind_differential_routes(head, placements, nets, routing, {});
        reopened.bind_trace_endpoints(placements, nets, routing);
        reopened.bind_dimensions(head, layout, placements, nets, copper, dimensions, cache_definitions);
        reopened.bind_design_checks(head, layout, placements, nets, copper, routing, lengths, settings);
        reopened.bind_route_groups(layout, nets, routing);
        const auto partial = reopened.rows().finish();
        const auto projected = partial.root().child("Board");
        const auto first = projected.child("NetClasses").child("NetClass");
        require(first.text("Name") == u"Edited routing class" && projected.target("DefaultClass") == first,
            "selected default class occupies output slot zero");
        const auto layer_rows = first.child("LayProperties").children("LayProperty");
        require(layer_rows[0].target("Layer") == projected.child("Layers").child("Layer")
            && layer_rows[1].number("Width") == 31.,
            "per-layer rule output follows layer identity instead of rule insertion order");
        const auto net = projected.child("Nets").child("Net");
        require(net.target("Class") == first,
            "net class follows reordered output classes");
        const auto placed = projected.child("Components").child("Component");
        const auto placed_fields = placed.child("UserFields");
        const auto global_fields = projected.child("Userfields_Global").children("UserField");
        const auto untitled = std::ranges::find_if(global_fields, [](const Record& field) { return field.text("Value") == u"untitled"; });
        require(global_fields.front().text("Name") == u"Assembly Code" && global_fields.front().integer("AssyAlign") == 4
            && std::ranges::count_if(global_fields, [](const Record& field) { return field.text("Value") == u"assemblycode"; }) == 1
            && untitled != global_fields.end() && untitled->integer("SilkShow") == 2 && untitled->integer("SilkAlign") == 7
            && placed_fields.child("UserField", field_count).text("Name") == u"assemblyCODE"
            && placed_fields.child("UserField", field_count + 1).text("Name") == u"Untitled"
            && placed_fields.child("UserField", field_count + 1).text("Value") == u"AB8",
            "DIP preserves authored marking categories and supplies missing custom-field defaults");
        const auto pattern = placed.child("Pattern");
        const auto pads = pattern.child("Pads");
        const auto pad = pads.child("Pad");
        const auto caption = pattern.child("Shapes").child("Shape", 1);
        const auto caption_anchor = caption.child("Points_New").child("pt");
        require(caption.boolean("MarkingGenerated") && caption.integer("TextShow") == 3
            && caption.integer("Layer") == 0 && caption.integer("TextHorz") == -1 && caption.number("TextAngle") == .375
            && caption.child("TextLine").child("pt").text("Text") == placed.text("Value")
            && caption_anchor.number("X") == placed.number("Value_SilkX") && caption_anchor.number("Y") == placed.number("Value_SilkY")
            && caption.number("FontSize") == (revision >= 61 ? 5.125 : 5.)
            && (revision < 57 || caption.integer("ShieldGroup") == -1),
            "generated marking participates in matching geometry, font and shield sections");
        const auto stack = projected.child("LayerStackItems");
        const auto working = projected.child("MainLengthRule");
        const auto length_row = working.child("Rules").child("Rule");
        const auto route = net.child("Traces").child("Trace");
        const auto route_point = route.child("Points").child("Point", 1);
        const auto route_start = route.child("Points").child("Point");
        require(partial.root().number("Xpos") == 24.125 && partial.root().number("Ypos") == -8.75
            && stack.child("LayerStackItem").target("Layer") == projected.child("Layers").child("Layer", 1)
            && stack.child("LayerStackItem", 1).child("Material").number("Constant") == 4.6
            && pad.number("SignalDelay") == .1 && net.boolean("Highlighted")
            && working.target("Class") == first && working.boolean("AnyError")
            && length_row.target("Net") == net && length_row.target("Pad2") == pads.child("Pad", 1)
            && length_row.number("Length") == 8.
            && first.child("LengthResults").child("Rules").child("Rule").number("Length") == 7.
            && !route_start.has("PhaseFwd") && route_start.number("PhaseBack") == 7. && route_start.boolean("PairNecked")
            && route_point.integer("Meander") == 3 && route_point.number("MeanderAngle") == .125,
            "viewport, material stack, pad delay, length measurements and meanders reopen");
        const auto polygon = net.child("Teardrops").child("Teardrop", 1);
        require(pad.child("TeardropParams").integer("PadVia") == 1
            && net.child("TeardropParams").number("TJuncLength") == 45.
            && route.child("ConnectedTeardrops").child("Item").target("Teardrop") == polygon
            && polygon.target("Layer") == stack.child("LayerStackItem").target("Layer"),
            "teardrop settings and supplied polygon memberships reopen");
        require(pattern.number("OriginX") == 0. && pattern.number("OriginY") == 0.
            && std::holds_alternative<Null>(pads.child("Pad", 1).get("PadWidth_New"))
            && placed.child("HierarchyPath").child_count("Item") == 1
            && placed.child("HierarchyPath").child("Item").integer("Id") == 1009
            && placed.child("HierarchyPath").child("Item").target("Block") ==
                projected.child("HierarchySheets").child("HSheet").child("UpdateIds").child("UId"),
            "reopening consumes only the duplicated component identity and unavailable geometry sentinel");
        const auto after = world(placed, pad);
        require(std::hypot(after.x - before.x, after.y - before.y) < .00015, "DIP saves rebased pad geometry in place");
        require(placed.child("InternalConnections").child("IntCon").target("Pad") == pad &&
            placed.child("IntConRecords").child("Item").target("Pad2") == pads.child("Pad", 1),
            "placed pad topology and policy follow current pad identities");
        require(std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "binary-footprint-frame" && notice.severity == Severity::info;
        }), "projected footprint frame reports its compensated change");
        require(placed.text("Manufacturer") == u"Manufacturer Ω" && pattern.child("Model3D").integer("Units") == 2
            && pattern.child("PossibleNames").child("PossibleName").text("Name") == u"R0805",
            "placement and footprint metadata retains names, classification and model units");
        const auto slots = projected.child("CacheLib").child("Slots");
        const auto slot = slots.child("Slot");
        const auto saved_primary = slot.child("Definition"), saved_secondary = slot.child("Definition", 1);
        const auto saved_pattern = saved_primary.child("Pattern");
        const auto saved_pad = saved_pattern.child("Pads").child("Pad", 1);
        const auto pins = saved_primary.child("Part").child("Pins");
        const auto cached_pin = pins.child("Pin");
        const auto secondary_pin = saved_secondary.child("Part").child("Pins").child("Pin");
        const auto drawing = saved_pattern.child("Shapes").child("Shape");
        const auto links = projected.child("DesignCache_Links");
        require(slot.target("PinDefinition") == saved_primary && slot.text("LibPath") == u"Switches.eli"
            && slots.child("Slot", 1).child_count("Definition") == 0
            && cached_pin.target("Pad") == saved_pad && secondary_pin.target("Pad") == saved_pad
            && saved_pad.text("StringNumber") == u"Edited pad" && saved_pad.integer("DisableTopMask") == 2
            && std::holds_alternative<UnresolvedReference>(pins.child("Pin", 1).get("Pad"))
            && pins.child("Pin", 1).integer("Number") == 2
            && secondary_pin.integer("UnresolvedGroupId") == 9 && cached_pin.number("PinNameRotate") == 1.
            && drawing.target("Group") == saved_pattern.child("Pattern_Groups").child("pt")
            && drawing.child("TextLine").child("pt").text("Text") == u"Cached footprint text"
            && links.child("Link").target("Slot") == slot && links.child("Link", 1).integer("SlotIndex") == 44,
            "cache slot order, boundary arrays, physical pin choices, groups and rotations survive output");
        const auto cached_model = saved_pattern.child("Model3D");
        require(cached_model.text("Model3DFile_Variable") == u"${MODEL}/cached.step"
            && !cached_model.boolean("KeepPins")
            && saved_secondary.child("Pattern").child("Model3D").boolean("KeepPins")
            && slots.child("Slot", 1).text("Model3DFile_Variable") == u"${MODEL}/slot.step"
            && saved_primary.child("Part").child("Suppliers").text("SourceLocator") == u"catalog:42",
            "cached paths, supplier data and model settings follow the saved variant order");
        const auto board_drawing = projected.child("Shapes").child("Shape");
        const auto projected_table = projected.child("Tables").child("Table");
        const auto assembly_variants = projected.child("AssemblyVariants");
        const auto update = projected_table.child("AutoUpdate");
        const auto members = projected_table.child("RowComponents").child("Row");
        const auto supplier = placed.child("Suppliers");
        require(projected.text("ProjectDir") == u"Board project" && projected.child("Panel").boolean("PanelizeSingle")
            && projected.child("Panel").child("HorzTabsX").child("Item", 1).number("Position") == 4.5
            && board_drawing.text("Picture_File") == u"images/mark.png"
            && update.target("Variant") == assembly_variants.child("AssemblyVariant", 1)
            && update.child("Columns").child("Column").text("Title") == u"Description"
            && members.child("Item").target("Component") == placed
            && members.child("Item", 2).integer("UnresolvedComponentIndex") == 12
            && supplier.child("Prices").child("Quote", 1).number("Price") == .75 && supplier.boolean("MainSupplier"),
            "project choices, live and unavailable table selectors, and placed supplier prices reopen");
        const auto sheet = projected.child("SheetSettings");
        const auto title = sheet.child("TitleBlocks").child("TitleBlock");
        const auto content = title.child("Contents").child("Content");
        require(board_drawing.child("PictureVector").number("Width") == 3.5
            && board_drawing.child("TextLine").child("pt").text("Text") == u"Board text"
            && projected_table.number("DefLineSpacing") == 1.625 && projected_table.integer("DocUnits") == 2
            && projected_table.target("Group") == board_drawing.target("Group")
            && projected_table.child("Cells").child("Cell").text("Text") == u"Reference  ",
            "board graphics, styled table cells and line spacing reopen with their identities");
        require(sheet.number("SheetWidth") == 90. && content.text("Text") == u"Title text\n \n"
            && content.number("LineSpacing") == 1.75
            && title.child("Cells").child("Cell").target("Field") == content
            && title.child("Cells").child("Cell", 1).integer("FieldId") == 19,
            "title grid retains its verbatim content, bindings and unavailable field");
        const auto projected_pours = projected.child("CopperPours");
        const auto fill = projected_pours.child("CopperPour").child("Fill");
        const auto line = fill.child("Lines").child("Line");
        const auto unfilled = projected_pours.child("CopperPour", 1);
        require(line.integer("RegionId") == 13 && line.target("Region")
            && projected_pours.child("CopperPour").number("MinimumArea") == 6.25
            && !unfilled.boolean("Poured") && !unfilled.child("Fill").child("Lines").child_count("Line")
            && projected_pours.child("CopperPour", 2).child("Fill").child_count("Regions") == 1
            && !projected_pours.child("CopperPour", 2).child("Fill").child("Regions").child_count("Region"),
            "DIP projects live pour labels and unfilled geometry when fill is unavailable");
        const auto panel = projected.child("Panel");
        require(panel.number("LeftGap") == (revision >= 55 ? 1.25 : board.number("PanelDX"))
            && (revision >= 56 ? net.integer("HiddenId") == 73 : !net.has("HiddenId"))
            && (revision >= 57 ? pad.integer("ShieldGroup") == 22 && drawing.integer("ShieldGroup") == 151
                && route_start.integer("ShieldGroup") == 34 : !pad.has("ShieldGroup") && !drawing.has("ShieldGroup"))
            && (revision >= 58 ? projected_pours.child("CopperPour").integer("TraceShieldGroup") == 91
                : !projected_pours.child("CopperPour").has("TraceShieldGroup"))
            && std::get<bool>(board_drawing.get("PictureFlipped", false)) == (revision >= 59)
            && projected.boolean("SchemNetClasses") == (revision >= 60)
            && placed.number("MarkingFontSize") == (revision >= 61 ? 5.125 : 5.)
            && projected_table.number("DefFontSize") == 6.5 - (revision >= 61 ? 0. : .5)
            && cached_pin.number("NameFontSize") == (revision >= 61 ? 6.375 : 6.)
            && std::get<bool>(cached_pin.get("NameFontMono", false)) == (revision >= 61)
            && std::get<bool>(net.get("AllowLoops", false)) == (revision >= 62),
            "DIP late revisions gate panel gaps, net keys, shield groups, pictures, fonts and loop choices");
        const auto reported = [&](std::string_view rule) {
            return std::ranges::any_of(report.notices, [&](const auto& notice) {
                return notice.rule == rule && notice.severity == Severity::warning;
            });
        };
        require(reported("panel-side-gaps") == (revision < 55) && reported("persistent-net-id") == (revision < 56)
            && reported("shield-groups") == (revision < 57) && reported("pour-trace-shield") == (revision < 58)
            && reported("picture-flipped") == (revision < 59) && reported("schematic-net-classes") == (revision < 60)
            && reported("fractional-font-size") == (revision < 61) && reported("monospaced-font") == (revision < 61)
            && reported("net-loop-policy") == (revision < 62), "old DIP output reports meaning removed by each gate");
        require(projected.child("Dimensions").child("Dimension").target("Attachment2") == pattern.child("Holes").child("Hole"),
            "board dimension reopens with an attachment to the actual placed hole");
        const auto check = projected.child("DesignErrors").child("DesignError");
        const auto display = projected.child("Settings"), last_drc = projected.child("LastDRC");
        require(display.number("GridSize") == .1375 && placed.number("PlacementClearance") == .75
            && display.number("SolderMaskSwell") == .125 && display.number("PasteMaskShrink") == .375
            && last_drc.text("Name") == u"Last used" && last_drc.boolean("CheckSameComponentPads")
            && last_drc.child("LayClearances").child("LayClearance").number("SameSmdToPad") == 13.
            && projected.child("NonSignals").child("NonSignal").boolean("Visible")
            && display.child("Routing").number("TraceWidth") == top_width
            && check.integer("ObjectType1") == 24
            && std::holds_alternative<UnresolvedReference>(check.get("Target1"))
            && check.target("Target2") == pad && check.number("Value") == authored_check.number("Value")
            && check.child("Layers").child("Layer", 1).integer("Index") == 2,
            "settings and calculated checks reopen with measurements, layers and current or unavailable targets");
        require(std::ranges::any_of(report.notices, [](const auto& notice) {
            return notice.rule == "pour-fill-unavailable" && notice.severity == Severity::info;
        }), "unavailable fill conversion is informational");
        const auto cells = projected.child("ClassClearances").children("Cell");
        const auto clearances = cells[1].child("LayerClearances").children("LayerClearance");
        require(cells.size() == 3 && cells[0].number("Clearance") == 0.
            && clearances[0].number("Clearance") == .25
            && std::holds_alternative<Null>(clearances[1].get("Clearance"))
            && std::holds_alternative<Null>(cells[2].get("Clearance")),
            "symmetric clearance rows follow the saved class order and retain explicit unset cells");
    }
    require(primary.ordinal() == 0 && bottom.ordinal() == 0 && board.target("DefaultClass") == special
        && original_pad.number("X") == 11. && component.number("X") == 100.000125 && unavailable.boolean("Poured")
        && pin_definition.ordinal() == 1 && source_slot.target("PinDefinition") == pin_definition
        && unnamed.text("Name") == u"  " && registry.child_count("UserField") == 1
        && component.child("Pattern").child("Shapes").child_count("Shape") == 1,
        "DIP projection leaves the edited board unchanged");
    missing_width.set("DisableBottomPaste", std::int64_t{2});
    detail::DipEncoder masks(document);
    masks.placed_masks();
    const auto mask_bytes = std::move(masks).finish();
    wire::Reader mask_stream(mask_bytes);
    for (const auto value : {0, 0, 0, 0, 1, 2, 0, 1, 2, 2, 0, 2, 0, 0, 0, 0})
        require(mask_stream.integer() == value, "mask states use the same order as the base placed-pad array");
    require(mask_stream.remaining() == 0, "the mask section has exactly one row per saved pad");
    detail::DipEncoder checks(document);
    checks.check_qualifications();
    const auto check_bytes = std::move(checks).finish();
    wire::Reader check_stream(check_bytes);
    require(check_stream.integer() == authored_check.integer("RuleType")
        && check_stream.integer() == authored_check.integer("RuleLay")
        && check_stream.integer() == 0 && check_stream.integer() == 1,
        "check class qualifiers follow the default-first output order");
    special.set("CheckLength", false);
    ConversionReport obsolete_report;
    detail::DipEncoder lengths(document, {.diagnostics = Diagnostics{&obsolete_report}});
    lengths.length_rules();
    require(special.child("LengthResults").child("Rules").child("Rule").number("Length") == 7.
        && std::ranges::any_of(obsolete_report.notices, [](const auto& notice) {
            return notice.rule == "obsolete-class-length-results" && notice.severity == Severity::info;
        }), "saving a class with its length checks disabled leaves the prior result intact and reports its omission");
    special.set("CheckLength", true);
    auto step = component.child("HierarchyPath").child("Item");
    step.set("Block", UnresolvedReference{{{"Id", std::int64_t{1008}}}});
    detail::DipEncoder unresolved(document);
    unresolved.prefix();
    unresolved.placed_components();
    const auto unresolved_bytes = std::move(unresolved).finish();
    detail::DipInput reopened(unresolved_bytes);
    const auto unresolved_head = reopened.preamble();
    ConversionReport unresolved_report;
    (void)reopened.placements(unresolved_head, Diagnostics{&unresolved_report});
    require(unresolved_report.notices.size() == 1 && unresolved_report.notices.front().rule == "unresolved-hierarchy-block",
        "same-format output retains the unavailable hierarchy ID for repair");
    ConversionReport failed;
    try {
        (void)pcb::write_dip(document, {.version = 53, .diagnostics = Diagnostics{&failed}});
        throw std::runtime_error("unsupported DIP output revision accepted");
    } catch (const UnsupportedFileError& error) {
        require(error.reason == "version" && error.version == FormatVersion{53} && failed.notices.size() == 1
            && failed.notices.front().rule == "export-failed" && failed.notices.front().severity == Severity::error,
            "DIP output reports structured version failure");
    }

    edited.set("RelSchem", u"Fixture project/Assembly.dch");
    auto display = board.child("Settings");
    display.remove("GridSize");
    auto shape = board.child("Shapes").child("Shape");
    shape.update({{"Picture_File", u""}, {"Picture_File_Variable", u""}, {"BitmapIndex", std::int64_t{0}}});
    pcb::DipOutputContext context;
    context.units = LengthUnit::inch;
    context.project_dir = u"Fixture project";
    context.grid_size = .625;
    context.path_variables = PathVariables{};
    context.legacy_picture_files = {u"images/label.png"};
    const auto context_result = pcb::read_dip(pcb::write_dip(document, context));
    const auto output_board = context_result.root().child("Board");
    require(context_result.root().text("Units") == u"inch" && output_board.text("ProjectDir") == u"Fixture project"
        && output_board.text("RelSchem_Variable") == u"%projectdir%/Assembly.dch"
        && output_board.child("Settings").number("GridSize") == .625 && !display.has("GridSize")
        && output_board.child("Shapes").child("Shape").text("Picture_File") == u"images/label.png"
        && shape.integer("BitmapIndex") == 0 && shape.text("Picture_File").empty(),
        "the public C++ read/write flow applies output options without modifying the document");
}

void read_control(int revision, bool missing_component = false, bool positional_signal = false, bool early_end = false,
                  bool malformed_session = false) {
    const auto control = board_prefix(revision, missing_component, positional_signal, early_end, malformed_session);
    detail::DipInput input(control.bytes);
    const auto head = input.preamble();
    require(input.version() == revision && input.cursor().position() == control.initial_end
        && head.component_count == 2, "component boundary");
    require(head.layers.size() == 2 && head.layers.front().key == 71 && head.layers.front().net == 82
        && head.classes.size() == 2 && head.classes.front().saved_layer_count == 2
        && head.legacy_picture_count == 2 && head.legacy_markings == std::array<std::int64_t, 4>{1, 3, 5, 7},
        "adapter-local deferred values");
    auto placements = input.placements(head);
    require(input.cursor().position() == control.placement_end, "post-placement boundary");
    const auto& saved = placements.front();
    require(placements.size() == 2 && saved.component && saved.key == 41 && saved.pads.size() == 5
        && !saved.pads[0] && saved.pads[1]->key == 5 && saved.pads[1]->net == 82 && saved.pads[2]->key == 6
        && !saved.pads[3] && !saved.pads[4] && !placements.back().component && placements.back().pads.size() == 5
        && !placements.back().drawings[0].drawing && placements.back().drawings[0].saved_vertices == 1,
        "saved positions remain independent of current identities");
    require(saved.dimensions[0].dimension && saved.dimensions[0].ends[0].subobject == 1
        && saved.legacy_markings.has_value() == (revision < 47), "deferred placement and dimension settings");
    auto nets = input.electrical(head, placements);
    require(input.cursor().position() == control.electrical_end, "post-net boundary");
    require(nets.size() == 2 && nets.front().key == 82 && !nets.back().net
        && nets.back().traces.size() == 1 && !nets.back().traces.front().trace
        && nets.front().traces.front().point_count == 2 && nets.front().traces.front().key == 35,
        "base nets preserve only live model rows and consume saved slots");
    require(nets.front().saved_members.size() == (revision >= 41 ? 1u : 0u), "defer membership to the authoritative endpoint modes");
    auto layout = input.board_layout(head, placements, nets);
    require(input.cursor().position() == control.layout_end, "post-table boundary");
    require(layout.groups.size() == 1 && layout.drawings.size() == 3 && layout.drawings.front().drawing
        && !layout.drawings[1].drawing && !layout.drawings[2].drawing && layout.tables.size() == 2
        && !layout.tables[1].table && layout.tables[1].columns == 2 && layout.tables[1].rows == 1,
        "unusable and disabled slots remain decoder positions only");
    const auto pours = input.copper_pours(head, layout, nets);
    require(input.cursor().position() == control.copper_end && pours.size() == 4
        && pours.front().key == 51 && pours[2].pour && !pours[3].pour, "post-pour boundary and active slots");
    auto dimensions = input.board_dimensions(head);
    require(input.cursor().position() == control.dimensions_end && dimensions.size() == 2 && !dimensions[1].measure.dimension
        && dimensions[0].measure.ends[0].mode == 6 && dimensions[0].measure.ends[0].point == 1,
        "post-dimension boundary and deferred target selection");
    const auto settings = input.settings(head, layout, LengthUnit::mil);
    require(input.cursor().position() == control.settings_end
        && settings.checks.clearance_rows == 2 && settings.checks.size_rows == 2,
        "post-settings boundary and saved DRC row counts");
    if (revision > 34) require(settings.results.size() == 2 && settings.results[0].error && !settings.results[1].error
        && settings.results[0].targets[1].extended == 7, "initial DRC result selectors");
    input.placement_metadata(placements, pours);
    require(input.cursor().position() == control.metadata_end, "placement metadata boundary includes disabled slots");
    ConversionReport report;
    const auto directory = input.begin_cache(head, Diagnostics{&report});
    require(input.cursor().position() == control.cache_directory_end, "exact cache directory boundary");
    const auto definitions = input.cache_definitions(directory);
    require(input.cursor().position() == control.cache_end, "exact cache definition boundary");
    if (revision >= 39) {
        require(directory.slots && directory.saved_slots == 2 && directory.active_keys == std::vector<std::int64_t>{0, 44}
            && report.notices.size() == 1 && report.notices.front().rule == "cache-selection-capacity"
            && report.notices.front().severity == Severity::info, "keep active selections and report discarded capacity");
        require(definitions.size() == 2 && definitions[0].pads.size() == 5 && !definitions[0].pads[2]
            && definitions[1].pads.size() == 2 && !definitions[1].pads[0], "sparse cached pad positions");
    } else {
        require(!directory.slots && directory.active_keys.empty() && report.notices.empty() && definitions.empty(),
            "earlier revisions have no cache directory");
        auto& rows = input.rows();
        require(rows.get("Board", head.board, "ProjectLibs_Name") == Value{u"Project Libraries"}
            && rows.integer("Board", head.board, "ProjectLibs_Type") == 2
            && rows.integer("Board", head.board, "ProjectLibs_Content") == 0
            && !rows.boolean("Board", head.board, "ProjectLibs_Sorted")
            && rows.child(head.board, "ProjectLibs_Folders") && rows.child(head.board, "ProjectLibs_Libs"),
            "earlier revisions initialize the current project library settings");
    }
    auto pair_routing = input.initial_pairs(head, settings, nets);
    require(input.cursor().position() == control.pair_end, "differential geometry boundary");
    if (revision >= 40) require(pair_routing.current.size() == 1 && !pair_routing.current.front().pair
        && pair_routing.current.front().segments[0].centers[0].sides[0].count == 1
        && nets.front().traces.front().pair_points.size() == 1, "discarded differential geometry still supplies extension counts");
    input.routing_extensions(head, pair_routing, nets, placements);
    require(input.cursor().position() == control.routing_end && pair_routing.last_checks.has_value() == (revision >= 41),
        "routing extension boundary and saved DRC profile");
    if (revision >= 41) require(nets.front().traces.front().pair_points[0].side == 4, "late differential subpoint selector");
    input.fractional_viewport(head);
    require(input.cursor().position() == control.viewport_end, "fractional viewport boundary");
    input.layer_stack(head, settings, placements);
    require(input.cursor().position() == control.stack_end, "layer stack boundary and saved pads");
    ConversionReport length_report;
    const auto length_scopes = input.length_rules(head, layout, placements, nets, Diagnostics{&length_report});
    require(input.cursor().position() == control.lengths_end, "length policy boundary");
    if (revision >= 43) require(length_scopes.size() == 4 && !length_scopes[0].owner && !length_scopes[1].owner
        && length_scopes[3].owner && length_scopes[3].connections.size() == 2 && !length_scopes[3].connections[1]
        && length_report.notices.size() == 2, "discarded policy and connection slots retain only selectors for current results");
    input.meanders(nets, pair_routing);
    require(input.cursor().position() == control.meanders_end, "meander boundary includes discarded routes");
    input.mask_extensions(settings, pair_routing, placements, definitions);
    require(input.cursor().position() == control.masks_end, "mask and DRC extension boundary includes discarded slots");
    input.grid_and_clearance(settings, placements);
    require(input.cursor().position() == control.grid_end, "fine grid and placement clearance boundary includes discarded slots");
    input.global_markings(head);
    for (const auto& slot : placements) {
        input.placed_geometry(slot);
        input.placed_internal_connections(slot);
    }
    require(input.cursor().position() == control.placements_extended_end, "placed-geometry extension boundary includes inactive slots");
    input.board_drawing_extensions(layout);
    ConversionReport drawing_report;
    input.cached_geometry(definitions, Diagnostics{&drawing_report});
    input.display_extensions(head, settings, pair_routing, Diagnostics{&drawing_report});
    require(input.cursor().position() == control.drawings_end, "drawing extension boundary includes discarded drawings and tables");
    input.cached_pin_rotations(definitions);
    require(input.cursor().position() == control.rotations_end, "cached pin rotation boundary");
    ConversionReport teardrop_report;
    input.teardrops(head, placements, nets, Diagnostics{&teardrop_report});
    require(input.cursor().position() == control.teardrops_end, "teardrop boundary includes inactive nets and pad placeholders");
    ConversionReport project_report;
    input.project_extensions(head, layout, placements, definitions, Diagnostics{&project_report});
    require(input.cursor().position() == control.project_end, "project extension boundary includes inactive placements, tables and shapes");
    input.suppliers(layout, placements, definitions);
    require(input.cursor().position() == control.suppliers_end, "supplier extensions preserve saved slot order");
    ConversionReport path_report;
    try {
        input.resource_paths(head, layout, placements, directory, Diagnostics{&path_report});
    } catch (const wire::ReadError& error) {
        if (malformed_session && std::string_view(error.what()).find("invalid binary boolean") != std::string_view::npos) return;
        throw;
    }
    require(!malformed_session && input.cursor().position() == control.paths_end, "resource paths and transient routing boundary");
    input.column_titles(layout);
    require(input.cursor().position() == control.titles_end, "documentation column titles include saved inactive table rows");
    input.recent_extensions(head, layout, placements, nets, pair_routing, pours, dimensions, definitions);
    require(input.cursor().position() == control.recent_end, "last extensions stop at the end of the PCB body");
    if (!early_end) {
        try {
            input.require_end();
            throw std::runtime_error("PCB body accepted trailing data");
        } catch (const wire::ReadError& error) {
            require(error.offset() == control.recent_end, "trailing PCB data reports the exact offset");
        }
        require(input.cursor().integer() == 91, "last fields consume no part of the trailing sentinel");
    }
    input.require_end();
    require(nets.front().saved_members.empty() && nets.front().traces.front().ends[1].kind == -1,
        "membership binding consumes saved selectors and frees a missing endpoint");
    input.bind_dimensions(head, layout, placements, nets, pours, dimensions, definitions);
    ConversionReport check_report;
    input.bind_design_checks(head, layout, placements, nets, pours, pair_routing, length_scopes, settings,
        Diagnostics{&check_report});
    input.bind_route_groups(layout, nets, pair_routing);
    auto document = input.rows().finish();
    const auto root = document.root();
    auto board = root.child("Board");
    const auto display = board.child("Settings");
    const auto grid = revision < 46 ? 2.5 : revision == 46 ? .6 : .1375;
    require(std::abs(display.number("GridSize") - grid) < 1e-12,
        "fine grid replaces coarse X only and tolerates a zero divisor");
    const auto placed_clearance = board.child("Components").child("Component");
    require(revision < 46 ? !placed_clearance.has("PlacementClearance")
        : placed_clearance.number("PlacementClearance") == (revision == 46 ? 0. : .75),
        "absent and explicit placement clearance remain distinct");
    if (revision >= 45) {
        const auto current = board.child("DRC"), last = board.child("LastDRC");
        const auto current_rows = current.child("LayClearances"), last_rows = last.child("LayClearances");
        require(display.number("SolderMaskSwell") == .125 && display.number("PasteMaskShrink") == .375
            && current.boolean("CheckKeepouts") && current.boolean("CheckSameNet") && !current.boolean("CheckSameComponentPads")
            && !last.boolean("CheckKeepouts") && last.boolean("CheckSameComponentPads")
            && current_rows.child("LayClearance", 1).number("SameSmdToPad") == 23.
            && last_rows.child_count() == 1 && last_rows.child("LayClearance").number("SameSmdToPad") == 13.,
            "current rules keep layer identity and the last used uniform rules use their first saved row");
    }
    const auto route_point = board.child("Nets").child("Net").child("Traces").child("Trace").child("Points").child("Point");
    require((revision < 40 ? route_point.number("PhaseFwd") == 0. : !route_point.has("PhaseFwd"))
        && route_point.number("PhaseBack") == (revision < 40 ? 0. : 7.), "phase lengths retain absence for the wire sentinel");
    if (revision >= 41) require(board.child("LastDRC").text("Name") == u"Last used" && route_point.boolean("PairNecked"),
        "last-used rules and ordinary trace necking are editable");
    require(board.integer("DesignCache_Count") == (revision >= 39 ? 1 : -1), "count follows retained selections");
    if (revision >= 39) {
        require(board.text("ProjectLibs_Name") == u"Workbench" && board.integer("ProjectLibs_Type") == 2
            && board.integer("ProjectLibs_Content") == 1 && board.boolean("ProjectLibs_Sorted")
            && board.child("ProjectLibs_Folders").child("Folder").text("Path") == u"Local catalogue"
            && board.child("ProjectLibs_Libs").child("Lib").text("Path") == u"Switches.eli", "project catalogue settings");
        const auto cache = board.child("CacheLib");
        require(cache.child("Categories").child("Category").child("Type").child("Subtype").integer("Index") == 9
            && cache.child("Subfolders").child("Folder").text("Name") == u"Panel", "declared catalogue keys and folders");
        auto slots = cache.child("Slots");
        auto first = slots.child("Slot");
        auto primary = first.child("Definition");
        const auto secondary = first.child("Definition", 1);
        const auto physical = primary.child("Pattern"), part = primary.child("Part");
        auto pads = physical.child("Pads");
        auto pad = pads.child("Pad", 1);
        const auto primary_pins = part.child("Pins");
        const auto secondary_pin = secondary.child("Part").child("Pins").child("Pin");
        const auto connected_pin = primary_pins.child("Pin"), missing_pin = primary_pins.child("Pin", 1);
        if (revision >= 61) require(connected_pin.number("NameFontSize") == 7.625 && connected_pin.boolean("NameFontMono"),
            "cached pin typography uses the authoritative fractional field");
        const auto pair = physical.child("InternalConnections").child("IntCon");
        if (revision >= 51) {
            const auto supplier = part.child("Suppliers");
            require(supplier.text("PartNumber") == u"Catalogue part" && supplier.text("SourceLocator") == u"catalog:42"
                && !supplier.child_count("Prices") && !supplier.has("MainSupplier"), "cached supplier facts have no placed pricing");
        }
        require(first.text("VariablePath") == (revision >= 53 ? u"${LIBRARY}/Switches.eli" : u"Switches.eli"),
            "populated slot has the current variable path");
        if (revision >= 53) require(physical.child("Model3D").text("Model3DFile_Variable") == u"${MODEL}/cached.step"
            && slots.child("Slot", 1).text("Model3DFile_Variable") == u"${MODEL}/slot.step",
            "current variable model paths have the correct populated or empty slot owner");
        if (revision >= 45) require(pad.integer("DisableTopMask") == 0 && pad.integer("DisableBottomPaste") == 1,
            "cached masks use full integer states in saved pad order");
        if (revision >= 47) {
            const auto pattern_group = physical.child("Pattern_Groups").child("pt");
            const auto symbol_group = part.child("Groups").child("pt");
            const auto pattern_drawing = physical.child("Shapes").child("Shape");
            const auto symbol_drawing = part.child("Shapes").child("Shape");
            require(pads.child("Pad").target("Group") == pattern_group && pattern_group.integer("Id") == 0
                && physical.child("Pattern_Groups").child_count() == 1 && pad.get("Group") == Value{Null{}}
                && pattern_drawing.target("Group") == pattern_group && connected_pin.target("Group") == symbol_group
                && symbol_drawing.target("Group") == symbol_group && secondary_pin.integer("UnresolvedGroupId") == 9,
                "cached groups follow retained identities and retain unresolved selectors only without compaction");
            require(pattern_drawing.child("Points_New").child("pt").number("X") == 6.25
                && pattern_drawing.child("TextLine").child("pt").text("Text") == u"Cached footprint text"
                && symbol_drawing.child("TextLine").child("pt").text("Text") == u"Cached symbol text"
                && connected_pin.number("PinNameRotate") == (revision >= 48 ? 1. : 0.)
                && secondary_pin.number("PinNumRotate") == (revision >= 48 ? 2. : 0.), "cached geometry and pin text directions");
        }
        require(first.text("LibPath") == u"Switches.eli" && secondary.integer("Index") == 1
            && part.text("Datasheet") == u"Data sheet" && part.child("ModelBody").child("Line").text("Text") == u"line"
            && first.target("PinDefinition") == primary && physical.child("Model3D").integer("Units") == 2 && pads.child_count("Pad") == 2
            && connected_pin.target("Pad") == pad && secondary_pin.target("Pad") == pad
            && connected_pin.integer("Number") == 2 && missing_pin.integer("Number") == 0
            && std::holds_alternative<UnresolvedReference>(missing_pin.get("Pad"))
            && pair.target("Pad2") == pad && pair.integer("Y") == 2, "editable multipart cached footprint and pin mapping");
        primary.move_to(first, "Definition", 1);
        require(primary.integer("Index") == 1 && first.target("PinDefinition") == primary && secondary_pin.target("Pad") == pad
            && missing_pin.integer("Number") == 0, "rearranging symbol sections preserves the selected physical domain");
        primary_pins.child("Pin", 1).set("Number", std::int64_t{-1});
        pad.move_to(pads, "Pad", 0);
        require(connected_pin.integer("Number") == 1 && secondary_pin.integer("Number") == 1 && pair.integer("Y") == 1,
            "pad reorder projects current reference positions in every variant");
        auto links = board.child("DesignCache_Links");
        const auto live = links.child("Link");
        auto unavailable = links.child("Link", 1);
        require(live.target("Slot") == first && live.integer("SlotIndex") == 0 && unavailable.integer("SlotIndex") == 44
            && std::holds_alternative<UnresolvedReference>(unavailable.get("Slot")), "retained available and unavailable choices");
        // Clear the unavailable choice before changing its selection domain.
        unavailable.erase();
        first.move_to(slots, "Slot", 1);
        require(live.target("Slot") == first && live.integer("SlotIndex") == 1
            && board.integer("DesignCache_Count") == 0, "reordering slots and deleting selections update their numeric views");
    } else require(!board.child_count("CacheLib") && !board.child("DesignCache_Links").child_count("Link"),
        "earlier boards have no cached definitions or selections");
    const auto layer = board.child("Layers").child("Layer");
    require(root.number("Scale") == 125. && root.number("Xpos") == (revision >= 42 ? 24.125 : 24.)
        && board.text("RelSchem") == control.linked_schematic
        && board.child("Points").child("pt", 1).boolean("Arc") && board.child("Points").child("pt", 1).number("Y") == 4.,
        "editable viewport and outline");
    require(layer.text("Name") == control.copper_name, "copper layer text follows the revision's encoding");
    require(layer.integer("Color") == 0x123456 && layer.integer("Number") == 0 && layer.number("HoleRing") == .25,
        "copper layer settings");
    require(layer.target("Net") == board.child("Nets").child("Net") && layer.integer("NetNumber") == 0,
        "copper layer selection follows the resolved net");
    require(board.boolean("RailShow") == (revision > 31) && board.number("RailBottom") == (revision > 31 ? 4. : 0.)
        && board.boolean("LockNetStructure") && board.boolean("AssyObjPads"), "versioned board settings");
    const auto sheets = board.child("HierarchySheets");
    if (revision > 32) {
        const auto sheet = sheets.child("HSheet");
        require(head.non_signals.size() == 1 && head.non_signals.front().first == (positional_signal ? -1 : 51)
            && board.child("NonSignals").child("NonSignal").integer("Side") == 1
            && sheet.integer("Number") == 93 && sheet.child("UpdateIds").child("UId").integer("Id") == 19,
            "non-signal layer and linked hierarchy keys");
    } else require(head.non_signals.empty() && sheets.child_count() == 0, "legacy absent hierarchy");

    const auto layers = board.child("Layers"), bottom = layers.child("Layer", 1);
    const auto styles = board.child("ViaStyles");
    const auto through = styles.child("ViaStyle");
    auto bounded = styles.child("ViaStyle", 1);
    const auto components = board.child("Components");
    const auto placed = components.child("Component"), footprint = placed.child("Pattern");
    require(footprint.child("Model3D").integer("Units") == (revision > 35 ? 2 : -1)
        && board.child("CopperPours").child("CopperPour").integer("RatlineMode") == (revision > 36 ? 1 : 0),
        "model units and pour display mode follow their respective revision gates");
    const auto component_types = placed.child("Component_CategoryTypes");
    const auto footprint_types = footprint.child("Pattern_CategoryTypes");
    const auto suggested = footprint.child("PossibleNames");
    if (revision >= 38) {
        require(placed.text("Datasheet") == u"Data sheet" && placed.text("Manufacturer") == u"Manufacturer Ω"
            && placed.text("Component_CategoryName") == u"Resistors" && placed.integer("Component_CategoryIndex") == 5
            && component_types.child("CategoryType").text("SubType") == u"Low loss"
            && footprint.integer("Mounting") == 1 && footprint.integer("Pattern_CategoryIndex") == 4
            && footprint_types.child("CategoryType").integer("SubTypeIndex") == 9
            && suggested.child_count() == 2 && suggested.child("PossibleName", 1).text("Name") == u"R2012",
            "active placement retains editable catalogue metadata");
    } else require(placed.text("Datasheet").empty() && placed.integer("Component_CategoryIndex") == -1
        && footprint.integer("Mounting") == -1 && component_types.child_count() == 0
        && footprint_types.child_count() == 0 && suggested.child_count() == 0, "legacy placement metadata defaults");
    require(components.child_count() == 1 && placed.text("RefDes") == u"U1" && placed.number("X") == 100.
        && placed.number("Angle") > 1.57 && placed.target("Layer") == bottom && placed.target("Via") == bounded,
        "editable placement with live layer and style targets");
    require(footprint.text("Name") == u"Footprint" && footprint.number("Width") == (revision < 47 ? 10. : 10.125)
        && footprint.number("Height") == (revision < 47 ? 20. : 20.25)
        && footprint.child("Model3D").child("Rotate").number("Z") == 6. && footprint.child("Holes").child_count() == 1
        && footprint.child("Dimensions").child("Dimension").text("PointerText") == u"Length",
        "footprint parameters, dimensions, holes and model transform");
    const auto pad = footprint.child("Pads").child("Pad");
    require(footprint.child("Pads").child_count() == 2 && pad.text("StringNumber") == u"5" && pad.integer("Index") == 0
        && pad.number("PadWidth_New") == 1.5 && pad.integer("DisableTopMask") == (revision >= 45 ? 1 : 2)
        && pad.child("BlindLayer").child("Item").target("Layer") == bottom
        && pad.child("CustomSpokes").child("CustomSpoke").number("Width") == .25, "pad geometry and layer overrides");
    const auto drawing = footprint.child("Shapes").child("Shape");
    if (revision < 47) require(drawing.child("Points_New").child("pt").number("X") == 2.5
        && drawing.child("Points_New").child("pt").number("Y") == 5.
        && drawing.child("TextLine").child("pt").text("Text") == u"Silk"
        && board.integer("Name_Global_SilkShow") == 1 && board.integer("Name_Global_SilkAlign") == 4
        && board.integer("Pattern_Global_SilkShow") == 1 && board.integer("Pattern_Global_SilkAlign") == 7
        && board.integer("RefDes_Global_SilkShow") == 2 && board.integer("Name_Global_AssyShow") == 2,
        "legacy mirrored text and global caption categories become current named settings");
    else {
        const auto registry = board.child("Userfields_Global");
        auto field = registry.child("UserField");
        require(field.text("Value") == u"partid" && field.integer("AssyAlign") == 4, "global marking fields retain current meaning");
        field.set("Name", u"New Name");
        require(field.text("Value") == u"newname" && board.integer("Datasheet_Global_AssyAlign") == 23,
            "renaming recomputes the registry key");
        require(drawing.child("Points_New").child("pt").number("X") == 8.25
            && drawing.child("TextLine").child("pt", 1).text("Text") == u"Second"
            && drawing.number("LineSpacing") == 1.375 && drawing.integer("Group") == 3
            && placed.number("Angle") == 1.875 && footprint.integer("OriginCommon") == 1
            && footprint.child("PadTerminal").number("Angle") == .125
            && pad.number("PadAngle") == .25 && pad.integer("Group") == 1
            && footprint.child("Model3D").integer("AutoColor") == 0x556677,
            "authoritative placement geometry, text and pad construction");
        const auto pair = placed.child("IntConRecords").child("Item");
        const auto policy = placed.child("InternalConnections").child("IntCon");
        require(pair.target("Pad1") == pad && pair.integer("Y") == 2
            && policy.target("Pad") == pad && policy.boolean("ConnectAll"), "pad pair and saved group policy bind current pad identities");
    }
    require(through.boolean("Through") && std::holds_alternative<Null>(through.get("Span"))
        && through.get("ToLayer") == Value{bottom} && !bounded.boolean("Through")
        && bounded.get("Span") == Value{Tuple{layer, bottom}}, "stored versus full-stack via span");
    const auto classes = board.child("NetClasses");
    const auto primary = classes.child("NetClass"), special = classes.child("NetClass", 1);
    auto net = board.child("Nets").child("Net");
    const auto group = board.child("Groups").child("Group");
    const auto shape = board.child("Shapes").child("Shape");
    require(shape.target("Group") == group && shape.target("LayerTarget") == bottom
        && shape.target("Net") == net && placed.target("Group") == group,
        "board drawings and placements resolve group, layer and net identities");
    if (revision < 47) require(shape.child("Points").child_count() == 1
        && shape.child("Points").child("pt").number("X") == 1. && shape.number("PictureWidth") == 6.
        && shape.integer("BitmapIndex") == 2 && shape.number("TextAngle") == 0., "legacy picture geometry and source");
    else {
        const auto picture = shape.child("PictureVector");
        require(shape.child("Points").child_count() == 2 && shape.integer("BitmapIndex") == -1
            && shape.child("TextLine").child("pt").text("Text") == u"Board text" && shape.boolean("Inverted")
            && picture.number("Width") == 3.5 && picture.child("Polygons").child("Polygon").child("Points").child("Item").number("X") == .125,
            "modern board drawing retains authored text and vector artwork");
        require(board.child("NonSignals").child("NonSignal").boolean("Visible")
            && display.child("LayerPanel").boolean("TopPaste") && !display.child("LayerPanel").boolean("TopMask")
            && board.child("DRC").boolean("CheckCourtyard") && board.child("LastDRC").number("SilkClearance") == .75
            && display.boolean("ShowCompFiducials") && drawing_report.notices.size() == 3, "layer panel and distinct current rule settings");
    }
    const auto sheet = board.child("SheetSettings");
    require(sheet.number("SheetWidth") == 90. && sheet.child("BorderZones").integer("VertZones") == 4,
        "current PCB sheet properties");
    require(root.text("Units") == (revision >= 38 ? u"inch" : u"mil") && display.boolean("GridEnabled")
        && display.number("YGridSize") == 3.5 && sheet.boolean("DisplayTitles") && !sheet.boolean("DisplaySheet"),
        "saved display choices override caller unit fallback");
    const auto titles = sheet.child("TitleBlocks");
    const auto title = titles.child("TitleBlock"), contents = title.child("Contents").child("Content");
    const auto title_cells = title.child("Cells");
    require(titles.child_count() == 6 && title_cells.child("Cell").target("Field") == contents
        && title_cells.child("Cell").integer("FieldId") == 0
        && title_cells.child("Cell", 1).integer("FieldId") == 19
        && std::holds_alternative<UnresolvedReference>(title_cells.child("Cell", 1).get("Field"))
        && title_cells.child("Cell", 1).integer("Column") == 1 && contents.text("Text") == u"Title text\n \n",
        "title fields preserve supplied text and explicit unavailable selections");
    const auto table = board.child("Tables").child("Table"), table_cells = table.child("Cells");
    const auto panel = board.child("Panel"), update = table.child("AutoUpdate");
    if (revision >= 51) {
        const auto supplier = placed.child("Suppliers");
        const auto price = supplier.child("Prices").child("Quote", 1);
        require(supplier.text("PartNumber") == u"Installed part" && supplier.text("Currency") == u"EUR"
            && price.integer("Quantity") == 50 && price.number("Price") == .75
            && (revision >= 52 ? supplier.boolean("MainSupplier") : !supplier.has("MainSupplier")),
            "placed prices and preferred supplier have separate revision gates");
    } else require(!placed.child_count("Suppliers"), "earlier input leaves supplier data absent");
    require(table.text("Supplier") == (revision >= 52 ? u"Table vendor" : u""), "table supplier revision gate");
    if (revision >= 53) {
        require(board.text("RelSchem_Variable") == u"${PROJECT}/Assembly.dch" && board.text("ProjectDir") == u"Board project"
            && panel.boolean("PanelizeSingle") && placed.text("LibPath_Variable") == u"${PROJECT}/Footprints.eli"
            && shape.text("Picture_File_Variable") == u"${PROJECT}/images/mark.png", "resource paths retain variable expressions as provided");
        require(revision == 53 ? path_report.notices.size() == 1 && path_report.notices[0].rule == "interactive-routing-session"
                              : path_report.notices.empty(), "transient routing produces only an import notice");
    } else require(board.text("RelSchem_Variable") == board.text("RelSchem") && path_report.notices.size() == 1
        && path_report.notices[0].rule == "legacy-literal-paths", "legacy paths initialize the current form from the literal");
    if (revision >= 54) require(update.child("Columns").child("Column").text("Title") == u"Description",
        "documentation title follows the current table column");
    require(board.boolean("CompRotate") == (revision < 50) && panel.number("TabWidth") == (revision < 50 ? 13.5 : 13.625)
        && panel.number("LeftGap") == (revision < 55 ? 6. : 1.25) && panel.number("BottomGap") == (revision < 55 ? 9. : 4.125),
        "older board settings give way to explicit panel properties");
    if (revision >= 56) require(net.integer("HiddenId") == 73, "net stored hidden key");
    if (revision >= 57) require(placed.integer("ShieldGroup") == 20 && pad.integer("ShieldGroup") == 22
        && route_point.integer("ShieldGroup") == 34 && board.integer("ShieldGroup") == 46, "shielding retains per-owner groups");
    if (revision >= 58) require(board.child("CopperPours").child("CopperPour").integer("TraceShieldGroup") == 91,
        "pour copper and trace shield groups are independent");
    if (revision >= 59) require(shape.boolean("PictureFlipped"), "picture flip state");
    require(board.boolean("SchemNetClasses") == (revision >= 60), "schematic net-class update choice");
    if (revision >= 61) {
        require(placed.number("MarkingFontSize") == 5.125 && shape.number("FontSize") == 5.875
            && table.number("DefFontSize") == 6.5 && table_cells.child("Cell", 1).number("FontSize") == 6.75
            && board.number("CompFontSize") == 7.25 && !board.boolean("CompFontMono"),
            "full-precision fonts replace compatibility sizes in each owner domain");
    }
    if (revision >= 62) require(net.boolean("AllowLoops"), "net loop setting follows the final revision gate");
    if (revision < 50) require(!update.target("Variant") && update.integer("AssemblyVariant") == 0
        && update.text("Separator") == u"." && project_report.notices.empty(), "earlier table defaults need no synthetic assembly variant");
    else {
        const auto variants = board.child("AssemblyVariants");
        const auto members = table.child("RowComponents").child("Row");
        const auto source = members.child("Item"), missing = members.child("Item", 2);
        require(source.target("Component") == placed && source.integer("ComponentIndex") == 0
            && !members.child("Item", 1).target("Component") && missing.integer("UnresolvedComponentIndex") == 12
            && update.number("PickOffY") == -.375 && update.child("Columns").child("Column").text("Name") == u"Footprint",
            "table component links and generated-table choices retain their meanings");
        require(panel.child("HorzTabsX").child("Item", 1).number("Position") == 4.5
            && panel.child("VertTabsY").child("Item").number("Position") == 7.25
            && footprint.child("Model3D").boolean("KeepPins") && shape.boolean("PictureRaster")
            && shape.text("Picture_File") == u"images/mark.png" && !shape.has("RasterIndex"), "explicit model and picture settings");
        if (revision == 50) require(!update.target("Variant") && update.integer("AssemblyVariant") == 0
            && !variants.child_count() && project_report.notices.size() == 2, "an unnamed assembly list keeps only the default table choice");
        else {
            const auto prototype = variants.child("AssemblyVariant", 1);
            auto production = variants.child("AssemblyVariant");
            const auto excluded = placed.child("AssemblyExclude");
            require(update.target("Variant") == prototype && excluded.child("Item").target("Variant") == production
                && excluded.child("Item", 1).integer("UnresolvedIndex") == 9 && project_report.notices.size() == 3,
                "assembly choices and unavailable selectors keep separate identities");
            auto unresolved = excluded.child("Item", 1);
            unresolved.set("Variant", Null{});
            production.move_to(variants, "AssemblyVariant", 1);
            require(update.integer("AssemblyVariant") == 0 && excluded.child("Item").integer("Index") == 1,
                "reordered variants project new indices to table and exclusions");
        }
        auto edited_table = table;
        try {
            edited_table.set("Enabled", false);
            throw std::runtime_error("disabled a table with live row links");
        } catch (const ReferenceError&) {}
        require(table.boolean("Enabled") && source.target("Component") == placed, "invalid source changes are atomic");
    }
    if (revision >= 47) require(table.number("DefLineSpacing") == 1.125 && contents.number("LineSpacing") == 1.75
        && table_cells.child("Cell", 1).number("LineSpacing") == 1.5, "retained table and title fields take the at-save spacing");
    require(table.target("Group") == group && table_cells.child("Cell").text("Text") == u"Reference  "
        && table_cells.child("Cell", 1).integer("Column") == 1 && table.number("DefFontSize") == (revision < 61 ? 5. : 6.5)
        && table.integer("Layer") == (revision > 32 && !positional_signal ? 4 : 0),
        "table content, grid and unavailable active-layer fallback");
    if (revision > 32) require(table.target("NonSignalLayer") == board.child("NonSignals").child("NonSignal"),
        "custom layers bind by saved key");
    const auto board_pours = board.child("CopperPours");
    const auto pour = board_pours.child("CopperPour"), other_pour = board_pours.child("CopperPour", 1);
    const auto fill = pour.child("Fill"), other_fill = other_pour.child("Fill");
    auto line = fill.child("Lines").child("Line");
    const auto spoke = fill.child("SpokeLine").child("Line"), polygon = fill.child("Polygons").child("Poly");
    require(board_pours.child_count() == 3 && pour.target("Group") == group && pour.target("Net") == net
        && pour.target("Layer") == bottom && pour.number("MinimumArea") == 6.25
        && pour.integer("Priority") == (revision > 33 ? 1 : 0) && spoke.number("Width") == .25
        && polygon.child("Points").child_count() == 3 && other_fill.child("Lines").child_count() == 1
        && !other_pour.boolean("Poured") && other_fill.child_count("Regions") == 0,
        "supplied fill geometry and pour status remain independent");
    if (revision >= 38) {
        const auto regions = fill.child("Regions");
        auto first_region = regions.child("Region");
        const auto second_region = regions.child("Region", 1);
        auto empty_regions = board_pours.child("CopperPour", 2).child("Fill").child("Regions");
        require(regions.child_count() == 2 && line.target("Region") == first_region
            && spoke.target("Region") == first_region && polygon.target("Region") == second_region
            && line.integer("RegionId") == 3 && polygon.integer("RegionId") == 9 && empty_regions.child_count() == 0,
            "available classifications preserve shared nonconsecutive labels and can be empty");
        first_region.set("Number", std::int64_t{4});
        require(line.integer("RegionId") == 4 && spoke.integer("RegionId") == 4, "fill members follow renamed regions");
        try {
            first_region.set("Number", std::int64_t{9});
            throw std::runtime_error("duplicate pour region label accepted");
        } catch (const std::invalid_argument&) {}
        const auto foreign = empty_regions.add("Region", {"PcbPourRegion", {{"Number", std::int64_t{4}}}, {}});
        try {
            line.set("Region", foreign);
            throw std::runtime_error("foreign fill region accepted");
        } catch (const ReferenceError&) {}
        require(line.target("Region") == first_region && line.integer("RegionId") == 4, "invalid region edits are atomic");
    } else require(fill.child_count("Regions") == 0 && line.integer("RegionId") == -1, "old region labels are unavailable");
    const auto board_dimension = board.child("Dimensions").child("Dimension");
    require(board.child("Dimensions").child_count() == 1 && board_dimension.target("Group") == group
        && board_dimension.text("PointerText") == u"Board width" && board_dimension.boolean("PanelExclude")
        && board_dimension.target("Attachment1") == board.child("Points").child("pt", 1)
        && board_dimension.integer("Connected1") == 6 && board_dimension.integer("Point1") == 1
        && board_dimension.integer("Layer") == (revision > 32 ? 15 : 13), "board dimension body, group and custom layer");
    auto outline_target = board_dimension.target("Attachment1").value();
    const auto outline_points = board.child("Points");
    outline_target.move_to(outline_points, "pt", 0);
    require(board_dimension.target("Attachment1") == outline_target && board_dimension.integer("Point1") == 0,
        "outline dimension follows a reordering through identity");
    try {
        board.set("Enabled", false);
        throw std::runtime_error("disabled a board with a live outline dimension");
    } catch (const ReferenceError&) {}
    require(board.boolean("Enabled") && board_dimension.target("Attachment1") == outline_target,
        "rejected board enable edit keeps its attachment");
    outline_target.move_to(outline_points, "pt", 1);
    const auto other_pad = footprint.child("Pads").child("Pad", 1);
    const auto member = net.child("Pads").child("Item");
    const auto listed = missing_component ? other_pad : pad;
    const auto unlisted = missing_component ? pad : other_pad;
    require(net.target("Class") == special && net.integer("NetClass") == 1 && member.target("Pad") == listed
        && member.integer("ComponentIndex") == 0 && listed.get("Net") == Value{net} && !listed.target("DirectNet")
        && unlisted.get("Net") == Value{net} && unlisted.target("DirectNet") == net,
        "one assignment per pad and identity-based net class and members");
    const auto ratlines = board.child("Ratlines");
    const auto ratline = ratlines.child("Ratline");
    require(ratlines.child_count() == 1 && ratline.target("Pad1") == pad && ratline.target("Pad2") == other_pad
        && ratline.integer("PadIndex2") == 1 && ratline.boolean("Hidden") == (revision > 33),
        "ratlines retain available pad identities and supplied geometry");
    const auto point = net.child("Traces").child("Trace").child("Points").child("Point", 1);
    require(point.target("Layer") == bottom && point.target("Via") == bounded && point.number("Width") == .9
        && point.boolean("Arc") && point.boolean("Selected"), "trace point geometry and selections");
    const auto stack = board.child("LayerStackItems");
    if (revision >= 43) {
        const auto conductor = stack.child("LayerStackItem"), dielectric = stack.child("LayerStackItem", 1);
        require(conductor.target("Layer") == bottom && conductor.integer("Lay") == 1
            && conductor.child("Material").integer("Type") == 0 && dielectric.child("Material").integer("Type") == 2
            && dielectric.child("Material").number("Constant") == 4.6 && pad.number("SignalDelay") == .1
            && display.boolean("StackLength") && net.boolean("Highlighted") && table.integer("DocUnits") == 2,
            "stack materials, pad delays and length display metadata");
        auto working = board.child("MainLengthRule");
        auto measured = working.child("Rules").child("Rule");
        require(working.target("Class") == special && measured.target("Net") == net && measured.target("Pad2") == other_pad
            && measured.number("Length") == 8. && working.boolean("AnyError"), "working rules retain targets and measured length");
        measured.set("Error", false);
        require(!working.boolean("AnyError"), "the result aggregate follows current individual errors");
        const auto class_rows = special.child("LengthResults").child("Rules");
        require(!primary.child_count("LengthResults") && class_rows.child_count("Rule") == 1
            && class_rows.child("Rule").number("Length") == 7.
            && board.child("LengthRules").child("LengthRule").text("Name") == u"Explicit", "last active class result wins");
        try {
            measured.set("Net", Null{});
            throw std::runtime_error("length rule lost its net with live pads");
        } catch (const ReferenceError&) {}
        require(measured.target("Net") == net, "invalid length edits leave their targets intact");
        auto directly_assigned = unlisted;
        try {
            directly_assigned.set("DirectNet", Null{});
            throw std::runtime_error("length connection lost its directly assigned pad net");
        } catch (const ReferenceError&) {}
        auto listed_assignment = member;
        try {
            listed_assignment.erase();
            throw std::runtime_error("length connection lost its listed pad net");
        } catch (const ReferenceError&) {}
        try {
            net.set("Class", primary);
            throw std::runtime_error("length result lost its owning class");
        } catch (const ReferenceError&) {}
        require(listed_assignment.target("Pad") == listed && directly_assigned.target("DirectNet") == net
            && net.target("Class") == special, "length bindings protect the pad and class authorities");
    } else require(stack.child_count("LayerStackItem") == 5 && board.text("LayerStackName") == u"2 Layers Default Stackup"
        && stack.child("LayerStackItem", 1).target("Layer") == layer && !board.child_count("MainLengthRule"),
        "older boards get the current default material stack");
    if (revision >= 44) require(net.number("MeanderGap") == 4. && point.integer("Meander") == 3
        && point.number("MeanderAngle") == .125, "saved meander geometry settings");
    auto listed_pad = listed;
    try {
        listed_pad.set("DirectNet", net);
        throw std::runtime_error("second assignment accepted for a listed pad");
    } catch (const ReferenceError&) {}
    try {
        net.set("Enabled", false);
        throw std::runtime_error("referenced net could be disabled");
    } catch (const ReferenceError&) {}
    require(!listed.target("DirectNet") && net.boolean("Enabled"), "net edit failures preserve assignments");
    require(board.target("DefaultClass") == primary && primary.child("LayProperties").child_count() == 1,
        "default rule identity and one uniform layer property");
    const auto uniform = primary.child("LayProperties").child("LayProperty");
    require(!uniform.target("Layer") && uniform.integer("Lay") == -1, "uniform property has no layer");
    const auto per_layer = special.child("LayProperties").child("LayProperty", 1);
    require(per_layer.target("Layer") == bottom && per_layer.integer("Lay") == 1 && per_layer.text("LayerName") == u"Bottom"
        && per_layer.number("Width") == 31. && per_layer.child("ClearanceDetails").number("PadToSmd") == 49.,
        "layer rule and symmetric clearance details");
    const auto differential = special.child("LayProperties").child("LayProperty");
    auto routing = display.child("Routing");
    require(routing.number("TraceWidth") == .75 && routing.number("TraceClearance") == .9
        && uniform.number("Width") == .75 && differential.number("Width") == .75
        && differential.number("Clearance") == .9 && differential.number("DifClearance") == .9,
        "routing values modernize the class and differential inheritance");
    try {
        routing.update({{"TraceWidth", .8}, {"Router", u"invalid"}});
        throw std::runtime_error("invalid combined routing edit accepted");
    } catch (const std::invalid_argument&) {}
    require(routing.number("TraceWidth") == .75 && uniform.number("Width") == .75, "routing alias edits are atomic");
    routing.set("TraceWidth", .8);
    require(uniform.number("Width") == .8 && routing.number("TraceWidth") == .8, "routing projection is writable");
    board.set("DefaultClass", special);
    require(routing.number("TraceWidth") == .75, "routing follows the selected default class");
    board.set("DefaultClass", primary);

    const auto check = board.child("DRC"), clearances_by_layer = check.child("LayClearances");
    const auto sizes_by_layer = check.child("LaySizes");
    require(check.boolean("ShowList") && !check.boolean("CheckSilk")
        && clearances_by_layer.child_count() == (revision < 38 ? 1 : 2)
        && sizes_by_layer.child_count() == (revision < 38 ? 1 : 2)
        && clearances_by_layer.child("LayClearance").child("ClearanceDetails").number("DrillToBoard") == 42.,
        "DRC tables retain the meaningful clearance matrix and layer rows");
    if (revision < 38) require(!sizes_by_layer.child("LaySize").target("Layer"), "one uniform DRC rule row");
    else require(sizes_by_layer.child("LaySize", 1).target("Layer") == bottom
        && sizes_by_layer.child("LaySize", 1).number("MaxNonPlatedHole") == 16., "per-layer DRC size rule links");
    if (revision < 47) require(check.number("SilkClearance") == .45 && !check.boolean("CheckCourtyard"),
        "verified older silk check defaults");
    if (revision < 45) require(check.boolean("CheckSameComponentPads")
        && clearances_by_layer.child("LayClearance").number("SameSmdToVia") == 0., "verified older same-net defaults");
    if (revision > 34) {
        const auto results = board.child("DesignErrors");
        const auto error = results.child("DesignError"), mask = error.child("Layers");
        require(check.boolean("DRCDone") && results.child_count() == 1 && error.integer("ObjectType1") == 24
            && std::holds_alternative<UnresolvedReference>(error.get("Target1"))
            && error.integer("Point1") == 1 && error.target("Target2") == pad
            && error.integer("SubObject2") == 0 && error.integer("Point2") == -1
            && mask.child("Layer").target("Layer") == bottom && mask.child("Layer", 1).integer("Index") == 2
            && std::holds_alternative<UnresolvedReference>(mask.child("Layer", 1).get("Layer")),
            "recorded DRC result preserves current domains and available or unavailable layers");
        require(std::ranges::any_of(check_report.notices, [](const auto& notice) {
            return notice.rule == "paused-design-error-targets" && notice.severity == Severity::info;
        }), "paused route selectors are expected unavailable data");
    } else require(board.child("DesignErrors").child_count() == 0, "older boards have no recorded DRC results");
    require(net.child("Traces").child("Trace").target("Group") == group,
        "saved route group binds to its current board group identity");
    if ((revision == 37 || revision == 39) && !missing_component && !positional_signal) {
        const auto bytes = std::span<const std::uint8_t>{control.bytes}.first(control.recent_end);
        ConversionReport report;
        const auto design = pcb::read_dip(bytes, {.diagnostics = Diagnostics{&report}});
        const auto legacy = design.root().child("Board").child("Components").child("Component");
        const auto value_anchor = geometry::transform({12., -1.}, {}, -90.5 * std::numbers::pi / 180.);
        require(legacy.integer("Name_SilkShow") == 2 && legacy.integer("Value_SilkShow") == 1
            && legacy.integer("Value_SilkAlign") == 8 && legacy.integer("Value_SilkVert") == -1
            && std::abs(legacy.number("Value_SilkX") - value_anchor.x) < 1e-10
            && std::abs(legacy.number("Value_SilkY") - value_anchor.y) < 1e-10,
            "legacy placed marking overrides resolve to editable anchors in local axes");
        const auto user = legacy.child("UserFields").child("UserField");
        require(revision == 37 ? user.integer("SilkShow") == 1 : legacy.integer("Manufacturer_SilkShow") == 1,
            "legacy placed marking codes select the revision's custom field or the manufacturer");
        require(std::ranges::any_of(report.notices, [](const auto& notice) { return notice.rule == "legacy-marking-settings"; }),
            "the public PCB reader reports legacy caption modernization");
        if (revision == 37) {
            const auto imported_board = design.root().child("Board");
            const auto cache_slot = imported_board.child("CacheLib").child("Slots").child("Slot");
            const auto definition = cache_slot.child("Definition");
            const auto symbol = definition.child("Part");
            const auto cached = definition.child("Pattern");
            const auto placed = legacy.child("Pattern");
            const auto original_pad = placed.child("Pads").child("Pad");
            const auto cached_pad = cached.child("Pads").child("Pad");
            require(cache_slot.text("LibPath") == legacy.text("LibPath")
                && cache_slot.text("VariablePath") == legacy.text("LibPath_Variable")
                && cache_slot.target("PinDefinition") == definition
                && imported_board.child("DesignCache_Links").child("Link").target("Slot") == cache_slot,
                "legacy cache restores the paths and active definition identities");
            require(!symbol.boolean("Enabled") && symbol.text("Name") == legacy.text("Name")
                && symbol.text("RefDes") == u"U" && !symbol.child("Pins").child_count("Pin"),
                "legacy cache initializes an empty schematic symbol with the component's name and prefix");
            require(cached.text("Name") == placed.text("Name") && original_pad != cached_pad
                && cached_pad.text("StringNumber") == original_pad.text("StringNumber")
                && cached_pad.number("X") == -original_pad.number("X") && cached_pad.number("Y") == original_pad.number("Y"),
                "legacy cache uses its own footprint and mirrors bottom-side pad coordinates");
        }
    }
    if (revision == 62 && !missing_component && !positional_signal) {
        const auto bytes = std::span<const std::uint8_t>{control.bytes}.first(control.recent_end);
        ConversionReport public_report;
        const auto imported = pcb::read_dip(bytes, {Diagnostics{&public_report}, LengthUnit::mil});
        const auto loaded = imported.root().child("Board");
        const auto loaded_error = loaded.child("DesignErrors").child("DesignError");
        require(loaded_error.integer("ObjectType1") == 24 && loaded_error.target("Target2") &&
            loaded.child("Dimensions").child("Dimension").target("Attachment1") == loaded.child("Points").child("pt", 1),
            "public PCB reader publishes current board attachments and stored checks");
        require(pcb::schema() && pcb::dip_read_versions().front() == 31 && pcb::dip_read_versions().back() == 62,
            "public PCB reader exposes its version catalogue and schema");
        try {
            (void)pcb::read_dip(bytes.first(bytes.size() - 1), {Diagnostics{&public_report}});
            throw std::runtime_error("public PCB reader accepted a truncated file");
        } catch (const wire::ReadError&) {}
        require(public_report.notices.back().severity == Severity::error
            && public_report.notices.back().rule == "import-failed", "public PCB reader reports a truncated input");
    }
    require(special.child("AllowedVias").child("ViaStyle").target("Via") == bounded
        && !special.child("RouteLayers").child("Item", 1).boolean("Enabled"), "resolved routing policies");
    if (revision < 43) require(primary.number("LengthDelta") == 7.62 && primary.number("FixedLength") == -1.
        && special.number("LengthDelta") == 4. && special.number("FixedLength") == 4., "earlier length settings");
    else require(special.number("LengthDelta") == 11. && special.number("FixedLength") == 21.,
        "versioned class length settings follow the final extension");
    if (revision < 40) require(special.number("Phase") == 6. && per_layer.number("Neck_Width") == -1.,
        "earlier differential pair defaults");
    else require(special.number("Phase") == 11. && per_layer.number("Neck_Width") == 4.,
        "differential settings are read for the correct class and layer");

    auto matrix = board.child("ClassClearances");
    const auto first_cell = matrix.child("Cell"), pair = matrix.child("Cell", 1), final_cell = matrix.child("Cell", 2);
    require(board.boolean("ClassToClass") && matrix.child_count() == 3 && pair.target("Class1") == special
        && pair.target("Class2") == primary && std::holds_alternative<Null>(first_cell.get("Clearance"))
        && final_cell.number("Clearance") == 0., "one cell per unordered class pair and explicit unset value");
    const auto clearances = pair.child("LayerClearances");
    require(clearances.child("LayerClearance").number("Clearance") == .25
        && clearances.child("LayerClearance", 1).target("Layer") == bottom
        && std::holds_alternative<Null>(clearances.child("LayerClearance", 1).get("Clearance")), "per-layer nullable clearances");
    try {
        (void)matrix.add("Cell", {"PcbClassClearance", {{"Class1", primary}, {"Class2", special}}, {}});
        throw std::runtime_error("duplicate unordered clearance accepted");
    } catch (const ReferenceError&) {}
    try {
        bounded.set("SpanFrom", Null{});
        throw std::runtime_error("half a via span accepted");
    } catch (const ReferenceError&) {}
    auto copper = layers;
    if (revision > 34) {
        try {
            (void)copper.add("Layer", {"PcbCopperLayer", {{"Name", u"New"}}, {}});
            throw std::runtime_error("copper stack changed with an unresolved layer selection");
        } catch (const ReferenceError&) {}
        require(copper.child_count() == 2, "unresolved check layer rejects a stack change atomically");
        auto unavailable = board.child("DesignErrors").child("DesignError").child("Layers").child("Layer", 1);
        unavailable.erase();
    }
    const auto added = copper.add("Layer", {"PcbCopperLayer", {{"Name", u"New"}}, {}});
    require(through.get("ToLayer") == Value{added} && bounded.get("ToLayer") == Value{bottom},
        "full stack expands without changing bounded spans");
    auto top = layer;
    try {
        top.move_to(copper, "Layer", 1);
        throw std::runtime_error("copper layer move inverted a via span");
    } catch (const ReferenceError&) {}
    require(layer.ordinal() == 0 && bounded.get("Span") == Value{Tuple{layer, bottom}}, "failed edits leave bound identities intact");
    if (revision >= 49) {
        const auto polygons = net.child("Teardrops");
        auto polygon = polygons.child("Teardrop", 1);
        const auto members = net.child("Traces").child("Trace").child("ConnectedTeardrops");
        auto member = members.child("Item");
        require(pad.child("TeardropParams").integer("PadVia") == 1
            && net.child("TeardropParams").number("TJuncLength") == 45., "placed and net teardrop settings are independent");
        require(polygons.child_count() == 2 && members.child_count() == 2 && member.target("Teardrop") == polygon
            && members.child("Item", 1).target("Teardrop") == polygon && polygon.target("Layer") == bottom
            && polygon.child("Points").child("pt", 1).number("X") == 1.25 && teardrop_report.notices.size() == 1,
            "teardrop geometry and live duplicates survive selector compaction");
        polygon.move_to(polygons, "Teardrop", 0);
        require(member.integer("Index") == 0 && polygon.integer("Id") == 0 && polygon.integer("Lay") == 1,
            "saved teardrop ordinals follow current identities");
        auto other = board.child("Nets").add("Net", {"PcbNet", {{"Name", u"Other"}, {"Enabled", true}},
            {{"Pads", {"PcbNetMembers", {}, {}}}, {"Traces", {"PcbTraces", {}, {}}}, {"Teardrops", {"PcbTeardrops", {}, {}}}}});
        auto collection = other.child("Teardrops");
        const auto foreign = collection.add("Teardrop", {"PcbTeardrop", {{"Layer", bottom}}, {}});
        try {
            member.set("Teardrop", foreign);
            throw std::runtime_error("accepted a teardrop from a different net");
        } catch (const ReferenceError&) {}
        try {
            polygon.move_to(collection, "Teardrop");
            throw std::runtime_error("moved a referenced polygon between nets");
        } catch (const ReferenceError&) {}
        try {
            polygon.erase();
            throw std::runtime_error("removed a referenced teardrop");
        } catch (const ReferenceError&) {}
        require(member.target("Teardrop") == polygon && polygon.parent() == polygons,
            "invalid teardrop edits leave live references and ownership intact");
    } else require(!net.child_count("Teardrops") && !pad.child_count("TeardropParams") && teardrop_report.notices.empty(),
        "earlier boards omit supplied teardrops and parameters");
}
void check_differential_output(const Document& document, const Record& active) {
    auto board = document.root().child("Board");
    auto removed = board.add("RemovedDifferentialPairs", {"PcbRemovedDifferentialPairs", {}, {}});
    auto saved_pair = removed.add("RemovedDifferentialPair", {"PcbRemovedDifferentialPair",
        {{"Enabled", false}, {"Name", u"Restorable"}, {"PosNet", *active.target("PosNet")},
         {"NegNet", *active.target("NegNet")}}, {}});
    auto segments = saved_pair.add("Segments", {"PcbPairSegments", {}, {}});
    const auto saved_segment = segments.add("Segment", {"PcbPairSegment", {}, {{"CenterPoints", {"PcbPairCenters", {}, {}}}}});
    auto saved_centers = saved_segment.child("CenterPoints");
    auto saved_center = saved_centers.add("CenterPoint", {"PcbPairCenter", {{"X", 27.}, {"Y", 14.}}, {}});
    auto sides = saved_center.add("NegPoints", {"PcbNegativePoints", {}, {}});
    (void)sides.add("NegPoint", {"PcbPairSidePoint", {{"X", 27.}, {"Y", 15.}, {"Arc", true}, {"MeanderAngle", .375}}, {}});
    (void)saved_centers.add("CenterPoint", {"PcbPairCenter", {{"X", 28.}, {"Y", 14.}}, {}});
    ConversionReport report;
    detail::DipEncoder encoder(document, {.diagnostics = Diagnostics{&report}});
    encoder.prefix();
    encoder.placed_components();
    encoder.electrical();
    encoder.base_board();
    encoder.settings();
    encoder.placement_metadata();
    encoder.library_cache();
    encoder.initial_pairs();
    encoder.routing_extensions();
    encoder.meanders();
    const auto bytes = std::move(encoder).finish();

    detail::DipInput reader(bytes);
    const auto head = reader.preamble();
    auto placements = reader.placements(head);
    auto nets = reader.electrical(head, placements);
    const auto layout = reader.board_layout(head, placements, nets);
    const auto pours = reader.copper_pours(head, layout, nets);
    (void)reader.board_dimensions(head);
    const auto settings = reader.settings(head, layout);
    reader.placement_metadata(placements, pours);
    (void)reader.cache_definitions(reader.begin_cache(head));
    auto routing = reader.initial_pairs(head, settings, nets);
    reader.routing_extensions(head, routing, nets, placements);
    reader.meanders(nets, routing);
    reader.require_end();
    reader.normalize_traces(nets, routing, {});
    reader.bind_differential_routes(head, placements, nets, routing, {});
    reader.bind_trace_endpoints(placements, nets, routing);
    const auto result = reader.rows().finish().root().child("Board");

    const auto target = result.child("DifferentialPairs").child("DifferentialPair");
    const auto positive = result.child("Nets").child("Net"), negative = result.child("Nets").child("Net", 1);
    const auto route = positive.child("Traces").child("Trace");
    const auto segment = target.child("Segments").child("Segment");
    const auto center = segment.child("CenterPoints").child("CenterPoint");
    const auto saved_pads = result.child("Components").child("Component").child("Pattern").child("Pads");
    const auto pad_row = target.child("PadPoints").child("PadPoint");
    const auto first = route.child("Points").child("Point");
    const auto peer = target.child("PosSeparateTraces").child("PosTrace");
    require(target.target("PosNet") == positive && target.target("NegNet") == negative
        && segment.target("Start") == pad_row && segment.target("End") == center
        && pad_row.target("PosPad") == saved_pads.child("Pad") && pad_row.target("NegPad") == saved_pads.child("Pad", 1)
        && route.target("Target2") == saved_pads.child("Pad") && segment.target("PosTrace") == route
        && first.target("PairTarget") == center.child("PosPoints").child("PosPoint")
        && center.target("PosStartPoint") == first && center.integer("UnresolvedPosEndPointIndex") == 91
        && peer.target("NetTrace") == route && std::get<Record>(route.get("SeparateTrace")) == peer,
        "native output reopens active pairs, range scopes and separate-route peers");
    const auto restorable = result.child("RemovedDifferentialPairs").child("RemovedDifferentialPair");
    const auto centers = restorable.child("Segments").child("Segment").child("CenterPoints");
    const auto side = centers.child("CenterPoint").child("NegPoints").child("NegPoint");
    require(!restorable.boolean("Enabled") && restorable.text("Name") == u"Restorable"
        && restorable.target("NegNet") == negative && centers.child("CenterPoint", 1).number("X") == 28.
        && side.number("Y") == 15. && side.boolean("Arc") && side.number("MeanderAngle") == .375,
        "native output retains restorable pair geometry and supplied side tuning");
    require(std::ranges::any_of(report.notices, [](const auto& notice) { return notice.rule == "unresolved-pair-range"; }),
        "an unavailable saved pair range is reported on export");
}

void check_trace_normalization(int revision) {
    wire::Writer header;
    detail::write_binary_header(header, Format::dip, revision);
    detail::DipInput input(header.data());
    auto& rows = input.rows();
    const auto root = rows.append("PcbDocument", {}, {}, {{"Units", u"mm"}});
    const auto board = rows.append("Board", root, "Board");
    detail::DipPreamble head{root, board, {}, {}, 0, {}};
    const auto components = rows.append("PcbComponents", board, "Components");
    const auto nets = rows.append("PcbNets", board, "Nets");
    detail::DipNetSlot net;
    net.net = rows.append("PcbNet", nets, "Net", {{"Name", u"Route"}, {"Enabled", true}});
    net.key = 7;
    net.members = rows.append("PcbNetMembers", *net.net, "Pads");
    const auto traces = rows.append("PcbTraces", *net.net, "Traces");
    const auto other_net = rows.append("PcbNet", nets, "Net", {{"Name", u"Other"}, {"Enabled", true}});
    (void)rows.append("PcbNetMembers", other_net, "Pads");
    (void)rows.append("PcbTraces", other_net, "Traces");
    detail::DipPlacement placement;
    placement.key = 2;
    placement.component = rows.append("PcbComponent", components, "Component",
        {{"Enabled", true}, {"X", 0.}, {"Y", 0.}, {"Angle", 0.}, {"BottomSide", false}});
    placement.pattern = rows.append("PcbPattern", *placement.component, "Pattern", {{"Width", 0.}, {"Height", 0.}});
    const auto pads = rows.append("PcbPads", *placement.pattern, "Pads");
    const auto pad_node = rows.append("PcbPad", pads, "Pad", {{"Sided", false}});
    placement.pads.emplace_back(detail::DipPadSlot{pad_node, 9, net.key});
    rows.resolve(pad_node, "DirectNet", *net.net);
    constexpr detail::DipRouteEnd free{-1, -1, -1, -1}, pad{0, 2, 9, -1};
    const auto target = [&](std::int64_t key) { return detail::DipRouteEnd{1, net.key, key, 0}; };
    const auto add = [&](std::int64_t key, std::array<detail::DipRouteEnd, 2> ends, std::initializer_list<double> x) {
        const auto trace = rows.append("PcbTrace", traces, "Trace");
        const auto points = rows.append("PcbTracePoints", trace, "Points");
        for (const auto position : x) (void)rows.append("PcbTracePoint", points, "Point", {{"X", position}, {"Y", 2.}});
        net.traces.push_back({trace, points, ends, key, -1, static_cast<std::uint32_t>(x.size())});
        return trace;
    };
    (void)add(21, {{{7, -1, -1, -1}, pad}}, {4., 4.0009});
    const auto invalid = add(22, {target(23), pad}, {6.});
    (void)add(23, {target(22), pad}, {4., 4.0009});
    const auto survivor = add(24, {target(22), pad}, {3., 8.});
    (void)add(25, {free, pad}, {4., 4.0009});
    (void)add(26, {target(25), pad}, {3., 8.});
    (void)add(27, {free, pad}, {4., 4.001});
    (void)add(28, {pad, pad}, {4., 4.0009});

    const auto polygons = rows.append("PcbTeardrops", *net.net, "Teardrops");
    for (const double x : {1., 3.})
        net.teardrops.emplace_back(rows.append("PcbTeardrop", polygons, "Teardrop", {{"DrawX", x}}));
    const auto attach = [&](auto trace, std::initializer_list<std::size_t> indices) {
        const auto members = rows.append("PcbTraceTeardrops", trace, "ConnectedTeardrops");
        for (const auto index : indices) {
            const auto item = rows.append("PcbTraceTeardrop", members, "Item");
            rows.resolve(item, "Teardrop", *net.teardrops[index]);
        }
    };
    attach(invalid, {0});
    attach(survivor, {0, 1});
    detail::DipPairRouting pairs;
    ConversionReport report;
    input.normalize_traces({&net, 1}, pairs, Diagnostics{&report});
    require(!net.traces[0].trace && !net.traces[1].trace && !net.traces[2].trace && net.traces[3].ends[0].kind == -1
        && net.traces[4].trace && net.traces[5].trace && net.traces[6].trace && net.traces[7].trace,
        "cleanup reaches a fixed point and retains in-use, exact-cutoff and closed paths");
    require(!net.teardrops[0] && net.teardrops[1] && report.notices.size() == 2, "only stale polygon slots and links are discarded");
    input.normalize_traces({&net, 1}, pairs, Diagnostics{&report});
    require(report.notices.size() == 2, "the normalized route graph is stable");
    const auto neg_pad = rows.append("PcbPad", pads, "Pad", {{"X", .5}, {"Sided", false}});
    placement.pads.emplace_back(detail::DipPadSlot{neg_pad, 13, 8});
    rows.resolve(neg_pad, "DirectNet", other_net);
    const auto pair_rows = rows.append("PcbDifferentialPairs", board, "DifferentialPairs");
    const auto pair_node = rows.append("PcbDifferentialPair", pair_rows, "DifferentialPair");
    rows.resolve(pair_node, "PosNet", *net.net);
    rows.resolve(pair_node, "NegNet", other_net);
    detail::DipPairSlot pair{pair_node, {net.key, 8}, 39, {}, {}, {}};
    (void)rows.append("PcbPairedPads", pair_node, "PadPoints");
    if (revision == 40) {
        // The historical trigger revisits populated automatic rows.
        pair.pads.push_back({detail::DipPadKey{2, 13}, {2, 9}});
        const auto classes = rows.append("PcbNetClasses", board, "NetClasses");
        const auto net_class = rows.append("PcbNetClass", classes, "NetClass",
            {{"Name", u"Automatic pair"}, {"MaxUncoupledLength", 0.}});
        const auto rules = rows.append("PcbClassLayerProperties", net_class, "LayProperties");
        (void)rows.append("PcbClassLayerProperty", rules, "LayProperty",
            {{"Width", .05}, {"Clearance", .05}, {"DifClearance", .05}});
        head.classes.push_back({net_class, 1});
        pair.class_index = 0;
        rows.resolve(pair_node, "Class", net_class);
    } else pair.pads.push_back({detail::DipPadKey{2, 9}, {2, 13}});
    const auto segments = rows.append("PcbPairSegments", pair_node, "Segments");
    const auto segment = rows.append("PcbPairSegment", segments, "Segment");
    const auto centers = rows.append("PcbPairCenters", segment, "CenterPoints");
    const auto center = rows.append("PcbPairCenter", centers, "CenterPoint", {{"X", 3.}, {"Y", 2.}, {"Type", std::int64_t{0}}});
    const auto side_points = rows.append("PcbPositivePoints", center, "PosPoints");
    (void)rows.append("PcbPairSidePoint", side_points, "PosPoint", {{"X", 3.}, {"Y", 2.}});
    detail::DipPairSegment pair_segment{segment, {24, -1}, {{{-1, 0}, {0, 0}}}, {}};
    pair_segment.centers.push_back({center, {{{side_points, 1, {0, 91}}, {{}, 0, {-1, -1}}}}});
    pair.segments.push_back(std::move(pair_segment));
    const auto peers = rows.append("PcbPositiveTraces", pair_node, "PosSeparateTraces");
    const auto peer_trace = rows.append("PcbSeparateTrace", peers, "PosTrace");
    const auto peer_points = rows.append("PcbTracePoints", peer_trace, "Points");
    (void)rows.append("PcbTracePoint", peer_points, "Point", {{"X", 3.}, {"Y", 2.}});
    (void)rows.append("PcbTracePoint", peer_points, "Point", {{"X", 8.}, {"Y", 2.}});
    pair.separate[0].push_back({{peer_trace, peer_points, {free, free}, 4, -1, 2}, 24});
    pairs.current.push_back(std::move(pair));
    net.traces[3].pair_points.push_back({rows.children(*net.traces[3].points, "Point").front(), 0, 0, 0});
    input.bind_differential_routes(head, {&placement, 1}, {&net, 1}, pairs, Diagnostics{&report});
    require(report.notices.size() == (revision == 40 ? 4u : 3u)
        && report.notices[2].rule == "unresolved-pair-range",
        "an unavailable center index stays explicit");
    if (revision == 40) require(report.notices.back().rule == "automatic-pair-members",
        "the historical trigger repairs and reports a populated pair");
    input.bind_trace_endpoints({&placement, 1}, {&net, 1}, pairs);
    const auto document = rows.finish();
    const auto current = document.root().child("Board").child("Nets").child("Net");
    const auto route = current.child("Traces").child("Trace");
    const auto members = route.child("ConnectedTeardrops");
    require(current.child("Traces").child_count() == 5 && route.child("Points").child("Point", 1).number("X") == 8.
        && members.child_count() == 1 && members.child("Item").integer("Index") == 0
        && members.child("Item").target("Teardrop") == current.child("Teardrops").child("Teardrop"),
        "final model retains route geometry and renumbers only current identities");
    const auto peer = current.child("Traces").child("Trace", 2);
    auto short_route = current.child("Traces").child("Trace", 1);
    const auto junction = short_route.child("Points").child("Point");
    auto placed_pad = route.target("Target2").value();
    require(route.text("Connected1") == u"Free" && route.text("Connected2") == u"Pad"
        && route.integer("SubObject2") == 1 && peer.target("Target1") == junction && peer.integer("SubObject1") == 1,
        "current endpoints use actual pad and point identities");
    const auto active_pair = document.root().child("Board").child("DifferentialPairs").child("DifferentialPair");
    auto coupled = active_pair.child("Segments").child("Segment");
    auto middle = coupled.child("CenterPoints").child("CenterPoint");
    auto first_point = route.child("Points").child("Point");
    require(coupled.target("Start") == active_pair.child("PadPoints").child("PadPoint")
        && coupled.target("Start")->target("PosPad") == placed_pad && coupled.target("End") == middle
        && middle.target("PosStartPoint") == first_point && middle.integer("PosTrace_EndPoint") == 91
        && middle.integer("UnresolvedPosEndPointIndex") == 91
        && first_point.target("PairTarget") == middle.child("PosPoints").child("PosPoint")
        && std::get<Record>(route.get("SeparateTrace")).target("NetTrace") == route,
        "pads, segment ends, ranges, point membership and peer use current identities");
    if (revision == 62) check_differential_output(document, active_pair);
    try {
        coupled.set("PosTrace", short_route);
        throw std::runtime_error("reassigned a trace with dependent center points");
    } catch (const ReferenceError&) {}
    try {
        middle.set("Type", std::int64_t{2});
        throw std::runtime_error("changed a center to connection while its side point is in use");
    } catch (const ReferenceError&) {}
    require(coupled.target("PosTrace") == route && middle.integer("Type") == 0,
        "rejected differential edits leave their routes and center type unchanged");
    middle.remove("Type");
    require(!middle.has("Type") && first_point.target("PairTarget") == middle.child("PosPoints").child("PosPoint"),
        "clearing an optional center type keeps a valid side membership");
    first_point.set("PairTarget", Null{});
    middle.set("PosStartPoint", Null{});
    try {
        coupled.set("PosTrace", short_route);
        throw std::runtime_error("changed the owning trace of an unresolved center range");
    } catch (const ReferenceError&) {}
    require(coupled.target("PosTrace") == route && middle.integer("UnresolvedPosEndPointIndex") == 91,
        "an unavailable selector guards its owning scope");
    const auto last_point = route.child("Points").child("Point", 1);
    middle.set("PosEndPoint", last_point);
    require(!middle.has("UnresolvedPosEndPointIndex") && middle.target("PosEndPoint") == last_point
        && middle.integer("PosTrace_EndPoint") == 1, "assigning a range point clears the unavailable index");
    short_route.move_to(current.child("Traces"), "Trace", 0);
    require(peer.target("Target1") == junction && peer.integer("SubObject1") == 0,
        "reordering a route projects a fresh index without changing the target");
    const auto other = current.parent()->child("Net", 1);
    try {
        short_route.move_to(other.child("Traces"), "Trace");
        throw std::runtime_error("moved a route with endpoints to another net");
    } catch (const ReferenceError&) {}
    try {
        placed_pad.set("DirectNet", other);
        throw std::runtime_error("changed an attached route pad to another net");
    } catch (const ReferenceError&) {}
    require(short_route.parent() == current.child("Traces") && placed_pad.target("DirectNet") == current,
        "route endpoints preflight net edits atomically");
}
} // namespace

void check_authoring() {
    auto document = pcb::new_document();
    auto board = document.root().child("Board");
    require(board.child("Layers").child_count("Layer") == 2, "new PCB has two copper layers");
    auto component = board.child("Components").add("Component", pcb::new_component(u"Connector", u"J1"));
    auto footprint = component.child("Pattern");
    auto pad = footprint.child("Pads").add("Pad", pcb::new_pad(u"1", u"Signal", 3., 6.));
    pad.update({{"PadWidth_New", 3.}, {"PadHeight_New", 3.}, {"SurfacePad", true}});
    auto net = board.child("Nets").add("Net", pcb::new_net(u"Clock"));
    pad.set("DirectNet", net);
    net.set("Name", u"Clock output");
    require(std::get<Record>(pad.get("Net")) == net && component.integer("HiddenId") == -1,
        "authored pad references the renamed net and the placement has no schematic ID");
    document.validate();

    const auto check_saved = [](const Document& saved) {
        saved.validate();
        const auto saved_board = saved.root().child("Board");
        const auto placed = saved_board.child("Components").child("Component");
        require(placed.text("RefDes") == u"J1" && saved_board.child("Nets").child("Net").text("Name") == u"Clock output",
            "PCB format retained the authored placement and net");
        const auto saved_pad = placed.child("Pattern").child("Pads").child("Pad");
        require(saved_pad.text("StringNumber") == u"1" && std::get<Record>(saved_pad.get("Net")).text("Name") == u"Clock output",
            "PCB format retained the authored pad and its net assignment");
    };
    check_saved(pcb::read_dip(pcb::write_dip(document)));
    check_saved(pcb::read_asc(pcb::write_asc(document)));
    check_saved(pcb::read_dipxml(pcb::write_dipxml(document)));
}

void check_legacy_cache_selection_order() {
    wire::Writer header;
    detail::write_binary_header(header, Format::dip, 37);
    detail::DipInput input(header.data());
    auto& rows = input.rows();
    const auto document = rows.append("PcbDocument", {}, {}, {{"Units", u"mm"}});
    const auto board = rows.append("Board", document, "Board");
    const auto components = rows.append("PcbComponents", board, "Components");
    (void)rows.append("PcbNets", board, "Nets");
    const detail::DipPreamble head{document, board, {}, {}, 0, {}};
    std::vector<detail::DipPlacement> placements;
    const auto place = [&](std::u16string name, std::u16string reference, std::u16string footprint_name,
                           std::u16string value, std::int64_t type) {
        const auto component = rows.append_tree(pcb::new_component(std::move(name), std::move(reference)), components, "Component");
        rows.update("PcbComponent", component, {{"Value", std::move(value)}, {"BottomSide", false},
            {"LibPath", u"Parts.eli"}, {"LibPath_Variable", u"%projectdir%/Parts.eli"}});
        const auto pattern = *rows.child(component, "Pattern");
        rows.update("PcbPattern", pattern, {{"Name", std::move(footprint_name)}, {"Type", type},
            {"Pattern_CategoryName", u""}, {"Pattern_CategoryIndex", std::int64_t{-1}}});
        detail::DipPlacement placement;
        placement.component = component;
        placement.pattern = pattern;
        placements.push_back(std::move(placement));
    };
    place(u"Amplifier", u"R1", u"First footprint", u"First value", 0);
    place(u"", u"C1", u"Capacitor footprint", u"Other value", 0);
    place(u"Amplifier", u"U3", u"Latest footprint", u"Latest value", 0);
    place(u"", u"C2", u"Capacitor footprint", u"Another value", 0);
    place(u"Via", u"Via1", u"Via", u"", 16);
    const auto cache = input.begin_cache(head);
    input.modernize_legacy_cache(head, cache, placements, {});
    const auto imported = rows.finish();
    const auto saved = imported.root().child("Board");
    const auto entries = saved.child("CacheLib").child("Slots");
    require(entries.child_count("Slot") == 3, "named components share a slot and unnamed components have separate slots");
    const auto first = entries.child("Slot"), second = entries.child("Slot", 1);
    const auto third = entries.child("Slot", 2);
    const auto definition = first.child("Definition");
    require(definition.child("Part").text("Name") == u"Amplifier" && definition.child("Part").text("RefDes") == u"U"
        && definition.child("Part").integer("Component_CategoryIndex") == 0
        && definition.child("Part").text("Value") == u"Latest value" && definition.child("Pattern").text("Name") == u"Latest footprint"
        && second.child("Definition").child("Part").text("Name") == u"Capacitor footprint"
        && second.child("Definition").child("Part").text("Value") == u"Other value"
        && third.child("Definition").child("Part").text("Name") == u"Capacitor footprint"
        && third.child("Definition").child("Part").text("Value") == u"Another value",
        "named slots use the latest matching placement and unnamed slots use their own footprint name and value");
    const auto active = saved.child("DesignCache_Links");
    require(active.child("Link").target("Slot") == third && active.child("Link", 1).target("Slot") == first
        && active.child("Link", 2).target("Slot") == second,
        "active cache selections follow most recent use");
}

int main() {
    try {
        check_authoring();
        check_legacy_cache_selection_order();
        check_placement_frame_grid();
        check_output_sections();
        check_trace_normalization(62);
        check_trace_normalization(40);
        for (const int revision : {31, 37, 38, 40, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54,
                                   55, 56, 57, 58, 59, 60, 61, 62}) {
            try { read_control(revision); }
            catch (const std::exception& error) {
                throw std::runtime_error("PCB revision " + std::to_string(revision) + ": " + error.what());
            }
        }
        read_control(37, true);
        read_control(40, false, false, true);
        read_control(53, false, false, false, true);
        read_control(62, true);
        read_control(62, false, true);
        wire::Writer unsupported;
        detail::write_binary_header(unsupported, Format::dip, 63);
        try { (void)detail::DipInput(unsupported.data()); }
        catch (const UnsupportedFileError& error) {
            require(error.reason == "version" && error.family == "pcb", "structured version failure");
            std::cout << "Native PCB controls through the last binary section passed.\n";
            return 0;
        }
        throw std::runtime_error("unsupported PCB version accepted");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
