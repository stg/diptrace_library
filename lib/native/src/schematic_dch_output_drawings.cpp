#include "schematic_dch_encoder.hpp"
#include "schematic_dch_revisions.hpp"
#include "binary_footprint_output.hpp"

#include <algorithm>
#include <numbers>

namespace diptrace::detail {

void DchEncoder::project_captions(const Record& design) {
    static const text::Layout default_layout;
    auto style = marking_style_;
    const auto settings = design.child("Settings");
    if (!options_.marking_style && !settings.boolean("UsePartFontColor")) style.font_color = 0;
    const SchematicMarkingLayout layout(design, style, options_.marking_style.has_value(),
        options_.text_layout ? *options_.text_layout : default_layout, user_fields_);
    const auto wire_number = +[](double value) { return wire::number_ticks(value) / 10'000.; };
    const bool detailed_fonts = version_ >= detailed_fonts_since;
    const SchematicMarkingPrecision precision{wire_number, detailed_fonts ? wire_number : round_integral, detailed_fonts};
    bool has_family = false;
    for (const auto& part : records_.children(design, "Components", "Part")) {
        const auto originals = schematic_children(part, "Shapes", "Shape");
        auto plan = layout.project(part, originals, precision);
        if (options_.compact_inactive) {
            auto generated = plan.captions.begin();
            for (std::size_t i = 0; i < originals.size(); ++i) {
                if (generated != plan.captions.end() && generated->slot == i) {
                    ++generated;
                    continue;
                }
                if (!originals[i].boolean("Enabled") || std::ranges::binary_search(plan.hidden, i))
                    records_.omit_projected_drawing(originals[i]);
            }
        }
        has_family |= std::ranges::any_of(plan.captions, [](const auto& caption) { return !caption.style.font_name.empty(); });
        if (!plan.captions.empty() || !plan.hidden.empty()) captions_.emplace(part, std::move(plan));
    }
    if (!has_family && layout.family_override() && !layout.family_override()->empty())
        notices_.add("global-marking-font", "DCH stores the font family on individual drawings.", settings,
            "Visible generated markings can represent this font family.");
}

std::vector<DchEncoder::SymbolDrawing> DchEncoder::symbol_drawing_rows(const Record& part, bool placed) const {
    const auto originals = schematic_children(part, "Shapes", "Shape");
    const auto found = placed ? captions_.find(part) : captions_.end();
    std::vector<SymbolDrawing> rows;
    if (found == captions_.end()) {
        rows.reserve(originals.size());
        for (const auto& row : originals)
            if (!placed || !options_.compact_inactive || !records_.omits(row)) rows.push_back({row, nullptr, false});
        return rows;
    }
    const auto& plan = found->second;
    rows.reserve(originals.size());
    auto caption = plan.captions.begin();
    for (std::size_t i = 0; i < originals.size() || caption != plan.captions.end(); ++i) {
        const auto* projected = caption != plan.captions.end() && caption->slot == i ? &*caption++ : nullptr;
        if (i >= originals.size()) rows.push_back({{}, projected, false});
        else if (projected || !options_.compact_inactive || !records_.omits(originals[i]))
            rows.push_back({originals[i], projected, std::ranges::binary_search(plan.hidden, i)});
    }
    return rows;
}

std::vector<Record> DchEncoder::cache_definitions(const Record& schematic) {
    std::vector<Record> definitions;
    if (schematic.child_count("CacheLib"))
        for (const auto& slot : schematic_children(schematic.child("CacheLib"), "Slots", "Slot"))
            for (auto& definition : slot.children("Definition")) definitions.push_back(std::move(definition));
    return definitions;
}

void DchEncoder::marking(const Record& part, std::string_view field, bool placed) {
    const auto values = std::get<Tuple>(part.get(field));
    const auto integer_count = values.size() - (placed ? 3u : 0u);
    for (std::size_t i = 0; i != integer_count; ++i) integer(std::get<std::int64_t>(values[i]));
    if (placed) {
        out_.number(std::get<double>(values[integer_count]));
        out_.number(std::get<double>(values[integer_count + 1]));
        out_.number(static_cast<double>(quarter_turns(std::get<double>(values.back()), 2. * std::numbers::pi))
                    * std::numbers::pi / 2.);
    }
}

void DchEncoder::drawing_text(const Record& drawing, bool schematic_angle) {
    const auto angle = drawing.number("TextAngle");
    out_.number(schematic_angle ? static_cast<double>(quarter_turns(angle, 2. * std::numbers::pi)) * std::numbers::pi / 2. : angle);
    integers(drawing, {"TextHorz", "TextVert", "TextAlign"});
    out_.number(drawing.number("LineSpacing"));
    const auto lines = records_.children(drawing, "TextLine", "pt");
    if (lines.size() == 1 && !schematic_angle && drawing.integer("Type") != 7
            && text_or_empty(lines.front(), "Text").empty()) {
        count(0);
        return;
    }
    count(lines.size());
    for (const auto& line : lines) out_.text(text_or_empty(line, "Text"));
}

void DchEncoder::local_groups(const Record& owner, std::string_view collection) {
    const auto groups = records_.children(owner, collection, "pt");
    count(groups.size());
    for (const auto& group : groups) {
        out_.boolean(group.boolean("Enabled"));
        integer(group.integer("Id"));
        numbers(group, {"X", "Y"});
    }
}

void DchEncoder::footprint_extensions(const Record& pattern) {
    flags(pattern, {"OriginCross", "OriginCircle"});
    integers(pattern, {"OriginCommon", "OriginCourtyard"});
    texts(pattern, {"Name_Description", "Name_Unique", "RecoveryCode"});
    flags(pattern, {"RecoveryCode_Generator", "RecoveryCode_Model"});
    out_.text(pattern.text("Pattern_Manufacturer"));
    numbers(pattern, {"PadCorner", "PadShape_X", "PadShape_Y"});
    write_binary_pad_terminals(out_, pattern);
    integers(pattern, {"TopMask_State", "BotMask_State", "TopPaste_State", "BotPaste_State"});
    numbers(pattern, {"CustomSwell_New", "CustomShrink_New", "PadMask_Percent", "PadMask_EdgeGap",
        "PadMask_SegmentGap", "PadMask_SegmentSide"});
    write_binary_paste_segments(out_, pattern);

    const auto group_count = pattern.child_count("Pattern_Groups") ? pattern.child("Pattern_Groups").child_count("pt") : 0;
    const auto group = [&](const Record& row) { integer(ordinal_key(row, "GroupRef", "Group", group_count)); };
    for (const auto& pad : records_.children(pattern, "Pads", "Pad")) {
        group(pad);
        numbers(pad, {"PadCorner", "PadAngle", "PadShape_X", "PadShape_Y"});
        write_binary_pad_terminals(out_, pad);
        numbers(pad, {"PadMask_Percent", "PadMask_EdgeGap", "PadMask_SegmentGap", "PadMask_SegmentSide"});
        write_binary_paste_segments(out_, pad);
    }
    for (const auto& shape : records_.children(pattern, "Shapes", "Shape")) {
        for (const auto& point : records_.children(shape, "Points_New", "pt")) numbers(point, {"X", "Y"});
        drawing_text(shape, false);
        out_.boolean(shape.boolean("AllLayers"));
        group(shape);
    }
    for (const auto& hole : records_.children(pattern, "Holes", "Hole")) group(hole);
    for (const auto& dimension : records_.children(pattern, "Dimensions", "Dimension")) group(dimension);
    local_groups(pattern, "Pattern_Groups");
    const auto model = pattern.child("Model3D");
    numbers(model, {"IPC_XOff", "IPC_YOff", "AutoHeight"});
    colors(model, {"AutoColor"});
    integer(model.integer("Type"));
}

void DchEncoder::symbol_extensions(const Record& part, bool placed) {
    const auto groups = part.child_count("Groups") ? part.child("Groups").child_count("pt") : 0;
    for (const auto& pin : records_.children(part, "Pins", "Pin"))
        integer(placed ? pin.integer("Group") : ordinal_key(pin, "GroupRef", "Group", groups));
    for (const auto& shape : symbol_drawing_rows(part, placed)) {
        const auto& row = shape.source;
        if (const auto* caption = shape.caption) {
            const auto decorated = shape.existing_decoration();
            out_.number(caption->angle);
            integer(caption->horizontal);
            integer(caption->vertical);
            integer(decorated ? row.integer("TextAlign") : -1);
            out_.number(decorated ? row.number("LineSpacing") : 1.);
            count(1);
            out_.text(caption->text);
            integer(decorated ? ordinal_key(row, "GroupRef", "Group", groups) : -1);
            out_.boolean(caption->show_part);
            out_.boolean(true);
            continue;
        }
        drawing_text(row, true);
        integer(ordinal_key(row, "GroupRef", "Group", groups));
        if (placed) {
            const auto show = row.get("ShowPart", false);
            out_.boolean(!std::holds_alternative<Null>(show) && std::get<bool>(show));
            out_.boolean(row.boolean("MarkingGenerated"));
        } else if (options_.diagnostics.report && (optional_boolean(row, "ShowPart", false) || row.boolean("MarkingGenerated"))) {
            notices_.add("cached-drawing-flags", "DCH omits cached symbol drawing flags.", row,
                         "The drawing itself remains in the output.");
        }
    }
    if (!placed) local_groups(part, "Groups");
}

void DchEncoder::drawing_extensions(const Record& schematic) {
    for (const auto field : {"ShowRefDes_Global", "ShowName_Global", "ShowValue_Global",
                              "ShowManufacturer_Global", "ShowDatasheet_Global"}) marking(schematic, field, false);
    count(user_fields_.size());
    for (const auto& row : user_fields_) {
        out_.text(row.choice.name);
        out_.text(row.choice.key);
        integer(row.choice.show);
        integer(row.choice.align);
    }
    for (const auto& part : records_.children(schematic, "Components", "Part")) {
        out_.boolean(part.boolean("CustomMarkingFont"));
        rounded_integer(part.number("MarkingFontSize"));
        out_.boolean(part.boolean("MarkingFontAll"));
        for (const auto field : {"ShowRefDes", "ShowName", "ShowValue", "ShowManufacturer", "ShowDatasheet"})
            marking(part, field, true);
        for (const auto& field : records_.children(part, "UserFields", "UserField")) {
            integers(field, {"Show", "Align", "Horz", "Vert"});
            numbers(field, {"X", "Y"});
            out_.number(static_cast<double>(quarter_turns(field.number("Angle"), 2. * std::numbers::pi)) * std::numbers::pi / 2.);
        }
        footprint_extensions(records_.footprint(part));
        symbol_extensions(part, true);
    }
    for (const auto& shape : records_.children(schematic, "Shapes", "Shape")) drawing_text(shape, true);
    for (const auto& table : records_.children(schematic, "Tables", "Table")) {
        out_.number(table.number("DefLineSpacing"));
        for (const auto& cell : records_.children(table, "Cells", "Cell")) out_.number(cell.number("LineSpacing"));
    }
    for (const auto& page : records_.children(schematic, "Pages", "Page"))
        for (const auto& title : records_.children(page, "TitleBlocks", "TitleBlock"))
            for (const auto& field : records_.children(title, "Contents", "Content")) out_.number(field.number("LineSpacing"));
    for (const auto& definition : cache_definitions(schematic)) {
        footprint_extensions(definition.child("Pattern"));
        symbol_extensions(definition.child("Part"), false);
    }
}

} // namespace diptrace::detail
