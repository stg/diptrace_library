#include "schematic_dch_input.hpp"
#include "schematic_dch_revisions.hpp"

#include <algorithm>
#include <numbers>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

bool empty_drawing_boundary_pad(LibraryImport& rows, Node pad) {
    const auto position = rows.integer("Pad", pad, "Number_New");
    if ((position != -1 && position != 0) || rows.integer("Pad", pad, "PadShape_New") != 0
            || rows.integer("Pad", pad, "PadHoleType") != 0 || rows.boolean("Pad", pad, "Sided")
            || rows.boolean("Pad", pad, "SurfacePad"))
        return false;
    auto& assembler = rows.assembler();
    const auto group_field = rows.field("Pad", "GroupRef");
    if (assembler.target_ordinal(pad, group_field)) return false;
    const auto group = assembler.get(pad, group_field);
    if (!std::holds_alternative<Null>(group) && group != Value{std::int64_t{-1}})
        return false;
    for (const auto name : {"Name", "StringNumber"})
        if (!std::get<std::u16string>(rows.get("Pad", pad, name)).empty()) return false;
    const auto angle = rows.number("Pad", pad, "PadAngle");
    if (angle != 0. && angle != std::numbers::pi / 2.) return false;
    for (const auto field : {"X", "Y", "PadShape_X", "PadShape_Y", "PadCorner"})
        if (rows.number("Pad", pad, field) != 0.) return false;
    const auto size = rows.number("Pad", pad, "PadWidth_New");
    if ((size != -1. && size != 0.) || rows.number("Pad", pad, "PadHeight_New") != size
            || rows.number("Pad", pad, "PadHole") != size || rows.number("Pad", pad, "PadHoleH") != size)
        return false;
    if (!rows.children(pad, "PadTerminal").empty()) return false;
    return std::ranges::all_of(rows.children(pad), [&](Node child) { return rows.children(child).empty(); });
}
}

void DchInput::recent_extensions(const DchPreamble& head, Node settings_record, Node simulator,
        const DchTopology& topology, std::span<const DchCachedDefinition> definitions) {
    for (std::size_t i = 0; i != topology.nets.size(); ++i)
        rows_.update("Net", topology.nets[i].object, {{"HiddenId", version_ >= net_identity_since
            ? integer() : static_cast<std::int64_t>(i)}});
    if (version_ >= pattern_pad_links_since) {
        const auto link_pads = [&](Node pattern) {
            const auto pads = rows_.children(*rows_.child(pattern, "Pads"), "Pad");
            std::optional<bool> empty_boundary;
            for (const auto shape : rows_.children(*rows_.child(pattern, "Shapes"), "Shape")) {
                const auto start = input_.position();
                const auto slot = integer();
                // Revision 48 text imports can save zero for an unassigned
                // drawing. A blank opening slot has no physical pad to bind.
                if (version_ == pattern_pad_links_since && pads.size() > 1 && (slot == 0 || (compatibility_ && slot == -1))) {
                    if (!empty_boundary) empty_boundary = empty_drawing_boundary_pad(rows_, pads.front());
                    if (*empty_boundary) {
                        compatibility_field(DchCompatibilityField::drawing_boundary_pad, start);
                        continue;
                    }
                }
                if (slot >= 0 && static_cast<std::uint64_t>(slot) < pads.size())
                    rows_.resolve(shape, "Pad", pads[static_cast<std::size_t>(slot)]);
                else if (slot != -1)
                    rows_.update("PatternDrawing", shape, {{"Pad", UnresolvedReference{{{"Index", slot}}}}});
            }
        };
        for (const auto part : rows_.children(head.components, "Part")) link_pads(*rows_.child(part, "Pattern"));
        for (const auto& definition : definitions) link_pads(definition.footprint.pattern);
    }
    if (version_ >= net_font_size_since) {
        const auto size = integer();
        if (version_ < detailed_fonts_since) rows_.update("Settings", settings_record, {{"NetNameFontSize", size}});
    }
    advanced_simulation(simulator);
    for (const auto shape : rows_.children(*rows_.child(head.schematic, "Shapes"), "Shape"))
        rows_.update("SheetDrawing", shape, {{"PictureFlipped", version_ >= picture_flip_since && input_.boolean()}});
    recent_fonts(head, settings_record, definitions);
}

void DchInput::recent_fonts(const DchPreamble& head, Node settings_record, std::span<const DchCachedDefinition> definitions) {
    const bool precise = version_ >= detailed_fonts_since;
    const auto font = [&](Node owner, std::string_view type, std::string_view size, std::string_view mono = {}) {
        if (!mono.empty()) {
            const auto monospaced = precise && input_.boolean();
            if (precise) rows_.update(type, owner, {{std::string(mono), monospaced}, {std::string(size), input_.number()}});
            else rows_.update(type, owner, {{std::string(mono), monospaced}});
        } else if (precise) rows_.update(type, owner, {{std::string(size), input_.number()}});
    };
    const auto symbol_fonts = [&](Node part, std::string_view pin_type) {
        for (const auto pin : rows_.children(*rows_.child(part, "Pins"), "Pin"))
            font(pin, pin_type, "NameFontSize", "NameFontMono");
        for (const auto shape : rows_.children(*rows_.child(part, "Shapes"), "Shape"))
            font(shape, "SymbolDrawing", "FontSize", "FontMono");
    };
    const auto footprint_fonts = [&](Node pattern) {
        for (const auto shape : rows_.children(*rows_.child(pattern, "Shapes"), "Shape"))
            font(shape, "PatternDrawing", "FontSize", "FontMono");
        for (const auto dimension : rows_.children(*rows_.child(pattern, "Dimensions"), "Dimension"))
            font(dimension, "Dimension", "FontSize", "FontMono");
    };
    for (const auto part : rows_.children(head.components, "Part")) {
        font(part, "Part", "MarkingFontSize");
        symbol_fonts(part, "Pin");
        footprint_fonts(*rows_.child(part, "Pattern"));
    }
    for (const auto shape : rows_.children(*rows_.child(head.schematic, "Shapes"), "Shape"))
        font(shape, "SheetDrawing", "FontSize", "FontMono");
    for (const auto table : rows_.children(*rows_.child(head.schematic, "Tables"), "Table")) {
        font(table, "Table", "DefFontSize", "DefFontMono");
        for (const auto cell : rows_.children(*rows_.child(table, "Cells"), "Cell"))
            font(cell, "Cell", "FontSize", "FontMono");
    }
    font(settings_record, "Settings", "PartFontSize", "PartFontMono");
    for (const auto name : {"PinNumberFont", "BusConnectionFont", "NetNameFontSize"})
        font(settings_record, "Settings", name);
    for (const auto page : head.pages) {
        font(page, "Page", "ZoneFontSize");
        for (const auto title : rows_.children(*rows_.child(page, "TitleBlocks"), "TitleBlock"))
            for (const auto content : rows_.children(*rows_.child(title, "Contents"), "Content"))
                font(content, "TitleField", "FontSize", "FontMono");
    }
    for (const auto& definition : definitions) {
        symbol_fonts(definition.symbol, "CachedPin");
        footprint_fonts(definition.footprint.pattern);
    }
}

} // namespace diptrace::detail
