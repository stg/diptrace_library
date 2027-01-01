#include "schematic_dch_input.hpp"

#include <diptrace/detail/binary_footprint_input.hpp>

#include <cmath>
#include <numbers>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

double restore_wire_angle(double radians) {
    // Restore near-integral angles from the four-place wire value. Full
    // turns are part of the angle until the destination applies its policy.
    const auto degrees = radians * 180. / std::numbers::pi;
    if (std::abs(degrees - std::trunc(degrees)) < .001)
        return std::round(degrees) * std::numbers::pi / 180.;
    return radians;
}
}

Tuple DchInput::marking_values(unsigned integers, bool placed) {
    Tuple values;
    values.reserve(integers + (placed ? 3 : 0));
    for (unsigned i = 0; i != integers; ++i) values.emplace_back(integer());
    if (placed) {
        values.emplace_back(input_.number());
        values.emplace_back(input_.number());
        values.emplace_back(restore_wire_angle(input_.number()));
    }
    return values;
}

void DchInput::drawing_text_properties(std::string_view type, Node shape) {
    rows_.update(type, shape, {{"TextAngle", restore_wire_angle(input_.number())},
        {"TextHorz", integer()}, {"TextVert", integer()}, {"TextAlign", integer()}, {"LineSpacing", input_.number()}});
    const auto lines = *rows_.child(shape, "TextLine");
    const auto start = input_.position();
    const auto count = input_.count("drawing text lines");
    const auto geometric = [&] { return type == "PatternDrawing" && rows_.integer(type, shape, "Type") != 7; };
    if (compatibility_ && count == 0 && geometric()) compatibility_field(DchCompatibilityField::geometric_empty_line, start);
    for (auto remaining = count; remaining; --remaining) {
        auto line = text();
        // Binary geometric footprints may save a single empty compatibility line.
        if (count == 1 && line.empty() && geometric()) {
            compatibility_field(DchCompatibilityField::geometric_empty_line, start);
            continue;
        }
        (void)rows_.append("TextLine", lines, "pt", {{"Text", std::move(line)}});
    }
}

Node DchInput::drawing_groups(Node owner, std::string_view collection) {
    const auto groups = rows_.append("LocalGroups", owner, collection);
    for (auto count = input_.count("drawing groups"); count; --count)
        (void)rows_.append("LocalGroup", groups, "pt", {{"Enabled", input_.boolean()}, {"Id", integer()},
            {"X", input_.number()}, {"Y", input_.number()}});
    return groups;
}

void DchInput::extended_footprint(const DchFootprint& footprint, bool placed, DchFootprintOffsets* layout) {
    const auto pattern = footprint.pattern;
    const auto cross = input_.boolean(), circle = input_.boolean();
    const auto common = integer();
    rows_.update("Pattern", pattern, {{"OriginCross", cross}, {"OriginCircle", circle}, {"OriginCommon", common == 2 ? 1 : common},
        {"OriginCourtyard", integer()}, {"Name_Description", text()}, {"Name_Unique", text()}, {"RecoveryCode", text()},
        {"RecoveryCode_Generator", input_.boolean()}, {"RecoveryCode_Model", input_.boolean()}, {"Pattern_Manufacturer", text()},
        {"PadCorner", input_.number()}, {"PadShape_X", input_.number()}, {"PadShape_Y", input_.number()}});
    read_binary_pad_terminals(input_, rows_, pattern, restore_wire_angle);
    rows_.update("Pattern", pattern, {{"TopMask_State", integer()}, {"BotMask_State", integer()},
        {"TopPaste_State", integer()}, {"BotPaste_State", integer()}, {"CustomSwell_New", input_.number()},
        {"CustomShrink_New", input_.number()}, {"PadMask_Percent", input_.number()}, {"PadMask_EdgeGap", input_.number()},
        {"PadMask_SegmentGap", input_.number()}, {"PadMask_SegmentSide", input_.number()}});
    read_binary_paste_segments(input_, rows_, pattern);

    struct GroupMember { Node source; std::string_view type; std::int64_t position; };
    std::vector<GroupMember> memberships;
    const auto read_group = [&](Node member, std::string_view type, bool eligible) {
        const auto position = integer();
        if (eligible && position >= 0) memberships.push_back({member, type, position});
        return position;
    };
    const auto pads = rows_.children(*rows_.child(pattern, "Pads"), "Pad");
    for (std::size_t i = 0; i != pads.size(); ++i) {
        const auto pad = pads[i];
        const bool interior = i > 0 && i + 1 < pads.size();
        const auto group_start = input_.position();
        const auto group = read_group(pad, "Pad", interior);
        // Placed ASC omits the boundary slots. A DCH saved from that ASC can
        // rebuild those slots with group zero, where it selects no group.
        if (placed && !interior && (group == 0 || group == -1))
            compatibility_field(DchCompatibilityField::boundary_pad_group, group_start);
        rows_.update("Pad", pad, {{"GroupRef", placed && !interior && group == 0 ? -1 : group},
            {"PadCorner", input_.number()},
            {"PadAngle", restore_wire_angle(input_.number())}, {"PadShape_X", input_.number()}, {"PadShape_Y", input_.number()}});
        read_binary_pad_terminals(input_, rows_, pad, restore_wire_angle);
        rows_.update("Pad", pad, {{"PadMask_Percent", input_.number()}, {"PadMask_EdgeGap", input_.number()},
            {"PadMask_SegmentGap", input_.number()}, {"PadMask_SegmentSide", input_.number()}});
        read_binary_paste_segments(input_, rows_, pad);
    }
    const auto drawings = rows_.children(*rows_.child(pattern, "Shapes"), "Shape");
    if (drawings.size() != footprint.drawing_vertices.size())
        throw std::logic_error("missing footprint drawing point counts");
    for (std::size_t i = 0; i != drawings.size(); ++i) {
        const auto drawing = drawings[i];
        const auto points = *rows_.child(drawing, "Points_New");
        if (layout) layout->drawings.at(i).physical_points = input_.position();
        for (auto count = footprint.drawing_vertices[i]; count; --count)
            (void)rows_.append("Point", points, "pt", {{"X", input_.number()}, {"Y", input_.number()}});
        drawing_text_properties("PatternDrawing", drawing);
        rows_.update("PatternDrawing", drawing, {{"AllLayers", input_.boolean()},
            {"GroupRef", read_group(drawing, "PatternDrawing", i > 0 && i + 1 < drawings.size())}});
    }
    const auto holes = rows_.children(*rows_.child(pattern, "Holes"), "Hole");
    for (std::size_t i = 0; i != holes.size(); ++i)
        rows_.update("Hole", holes[i], {{"GroupRef", read_group(holes[i], "Hole", i > 0 && i + 1 < holes.size())}});
    for (const auto dimension : rows_.children(*rows_.child(pattern, "Dimensions"), "Dimension"))
        rows_.update("Dimension", dimension, {{"GroupRef", read_group(dimension, "Dimension", true)}});
    bind_footprint_dimensions(footprint);
    const auto group_collection = drawing_groups(pattern, "Pattern_Groups");
    if (!memberships.empty()) {
        const auto groups = rows_.children(group_collection, "pt");
        for (const auto& member : memberships)
            if (static_cast<std::uint64_t>(member.position) < groups.size())
                rows_.resolve(member.source, "GroupRef", groups[static_cast<std::size_t>(member.position)]);
            else
                rows_.update(member.type, member.source, {{"GroupRef", UnresolvedReference{{{"Index", member.position}}}}});
    }
    const auto model = *rows_.child(pattern, "Model3D");
    rows_.update("Model3D", model, {{"IPC_XOff", input_.number()}, {"IPC_YOff", input_.number()},
        {"AutoHeight", input_.number()}, {"AutoColor", std::int64_t{input_.color()}}, {"Type", integer()}});
}

void DchInput::extended_symbol(Node symbol, bool placed) {
    // Cached pins and drawings bind these choices against their own Groups
    // before the transaction publishes. A placed drawing has no such owner.
    for (const auto pin : rows_.children(*rows_.child(symbol, "Pins"), "Pin"))
        rows_.update(placed ? "Pin" : "CachedPin", pin, {{placed ? "Group" : "GroupRef", integer()}});
    for (const auto drawing : rows_.children(*rows_.child(symbol, "Shapes"), "Shape")) {
        drawing_text_properties("SymbolDrawing", drawing);
        rows_.update("SymbolDrawing", drawing, {{"GroupRef", integer()}});
        if (placed)
            rows_.update("SymbolDrawing", drawing, {{"ShowPart", input_.boolean()}, {"MarkingGenerated", input_.boolean()}});
    }
    if (!placed) (void)drawing_groups(symbol, "Groups");
}

void DchInput::drawing_extensions(const DchPreamble& head, std::span<const DchFootprint> placed,
        std::span<const DchCachedDefinition> definitions) {
    if (version_ < drawing_extensions_since) return;
    rows_.update("Schematic", head.schematic, {
        {"ShowRefDes_Global", marking_values(3, false)}, {"ShowName_Global", marking_values(3, false)},
        {"ShowValue_Global", marking_values(2, false)}, {"ShowManufacturer_Global", marking_values(2, false)},
        {"ShowDatasheet_Global", marking_values(2, false)}});
    const auto global_fields = rows_.append("GlobalUserFields", head.schematic, "ShowUserfield_Global");
    for (auto count = input_.count("global user-field labels"); count; --count)
        (void)rows_.append("GlobalUserField", global_fields, "pt",
            {{"Name", text()}, {"Value", text()}, {"Show", integer()}, {"Align", integer()}});

    const auto parts = rows_.children(head.components, "Part");
    if (parts.size() != placed.size()) throw std::logic_error("missing placed footprint counts");
    for (std::size_t i = 0; i != parts.size(); ++i) {
        const auto part = parts[i];
        rows_.update("Part", part, {{"CustomMarkingFont", input_.boolean()}, {"MarkingFontSize", integer()},
            {"MarkingFontAll", input_.boolean()}, {"ShowRefDes", marking_values(5, true)}, {"ShowName", marking_values(5, true)},
            {"ShowValue", marking_values(4, true)}, {"ShowManufacturer", marking_values(4, true)},
            {"ShowDatasheet", marking_values(4, true)}});
        for (const auto field : rows_.children(*rows_.child(part, "UserFields"), "UserField"))
            rows_.update("ComponentUserField", field, {{"Show", integer()}, {"Align", integer()}, {"Horz", integer()},
                {"Vert", integer()}, {"X", input_.number()}, {"Y", input_.number()}, {"Angle", restore_wire_angle(input_.number())}});
        extended_footprint(placed[i], true, footprint_layouts_ ? &footprint_layouts_->placed.at(i) : nullptr);
        extended_symbol(part, true);
    }
    for (const auto shape : rows_.children(*rows_.child(head.schematic, "Shapes"), "Shape"))
        drawing_text_properties("SheetDrawing", shape);
    for (const auto table : rows_.children(*rows_.child(head.schematic, "Tables"), "Table")) {
        rows_.update("Table", table, {{"DefLineSpacing", input_.number()}});
        for (const auto cell : rows_.children(*rows_.child(table, "Cells"), "Cell"))
            rows_.update("Cell", cell, {{"LineSpacing", input_.number()}});
    }
    for (const auto page : head.pages)
        for (const auto title : rows_.children(*rows_.child(page, "TitleBlocks"), "TitleBlock"))
            for (const auto field : rows_.children(*rows_.child(title, "Contents"), "Content"))
                rows_.update("TitleField", field, {{"LineSpacing", input_.number()}});
    for (std::size_t i = 0; i != definitions.size(); ++i) {
        const auto& definition = definitions[i];
        extended_footprint(definition.footprint, false, footprint_layouts_ ? &footprint_layouts_->cached.at(i) : nullptr);
        extended_symbol(definition.symbol, false);
    }
}

} // namespace diptrace::detail
