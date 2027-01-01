#include "pcb_dip_input.hpp"
#include "pcb_cached_group.hpp"
#include "pcb_graphic_geometry.hpp"
#include "pcb_markings.hpp"
#include "pcb_import_placement.hpp"
#include <diptrace/detail/numeric.hpp>

#include <diptrace/detail/binary_footprint_input.hpp>

#include <algorithm>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

void marking(wire::Reader& input, LibraryImport& rows, std::optional<Node> owner,
             std::string_view type, const std::string& prefix) {
    const auto show = input.integer(), align = input.integer(), horizontal = input.integer(), vertical = input.integer();
    const auto x = input.number(), y = input.number(), angle = input.number();
    if (owner) rows.update(type, *owner, {{prefix + "Show", std::int64_t{show}}, {prefix + "Align", std::int64_t{align}},
        {prefix + "Horz", std::int64_t{horizontal}}, {prefix + "Vert", std::int64_t{vertical}},
        {prefix + "X", x}, {prefix + "Y", y}, {prefix + "Angle", restore_stored_degree_angle(angle)}});
}

struct LocalGroupChoice {
    Node node;
    std::string_view type;
    std::int64_t key;
};

struct LocalGroupChanges { std::size_t compacted = 0, unavailable = 0, empty_symbol_groups = 0; };

void import_notice(const Diagnostics& diagnostics, const char* rule, const char* text, const char* recovery,
                   Severity severity = Severity::info) {
    if (diagnostics.report) diagnostics.report->notices.push_back({rule, "dip", text, {}, recovery,
        severity, Operation::import_, diagnostics.file, diagnostics.label});
}

void bind_local_groups(wire::Reader& input, LibraryImport& rows, Node owner, std::string_view kind,
                       std::span<const LocalGroupChoice> choices, LocalGroupChanges& changes) {
    const auto collection = rows.append("PcbLocalGroups", owner, kind);
    const auto count = input.count("cached drawing groups");
    std::vector<std::optional<Node>> saved;
    bool compacted = false;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto enabled = input.boolean();
        (void)input.integer(); // The selection domain uses saved positions.
        const auto x = input.number(), y = input.number();
        if (enabled) saved.push_back(rows.append("PcbLocalGroup", collection, "pt", {{"Enabled", true}, {"X", x}, {"Y", y}}));
        else {
            saved.push_back(std::nullopt);
            compacted = true;
        }
    }
    for (const auto& choice : choices) {
        const auto key = static_cast<std::size_t>(choice.key);
        if (key < saved.size() && saved[key]) rows.resolve(choice.node, "Group", *saved[key]);
        else if (!compacted) {
            rows.update(choice.type, choice.node, {{"Group", UnresolvedReference{{{"Index", choice.key}}}}});
            if (empty_cached_symbol_group(kind == "Groups", count, choice.key)) ++changes.empty_symbol_groups;
            else ++changes.unavailable;
        }
    }
    if (compacted) ++changes.compacted;
}
} // namespace

void DipInput::global_markings(const DipPreamble& head) {
    if (version_ < 47) {
        struct Choice { std::int64_t show = 2, alignment = 7; };
        std::array<Choice, pcb_marking_labels.size()> labels;
        const auto fields = rows_.append("PcbGlobalUserFields", head.board, "Userfields_Global");
        // The old pair of selectable captions predates separate settings for
        // every category and layer. Only the silkscreen choices were stored.
        constexpr std::array categories{"", "Name", "RefDes", "Value", "", "Pattern", "Manufacturer", "Datasheet"};
        for (std::size_t index = 0; index < 2; ++index) {
            const auto category = head.legacy_markings[2*index];
            const auto alignment = legacy_global_marking_edge(head.legacy_markings[2*index + 1]);
            if (category == 0) continue;
            if (category == 4) {
                const auto name = rows_.get("Board", head.board, "UserField" + std::to_string(index + 1));
                (void)rows_.append("PcbGlobalUserField", fields, "UserField", {{"Name", name},
                    {"SilkShow", std::int64_t{1}}, {"SilkAlign", alignment}, {"AssyShow", std::int64_t{0}},
                    {"AssyAlign", std::int64_t{0}}});
                continue;
            }
            if (category < 0 || static_cast<std::size_t>(category) >= categories.size())
                throw wire::ReadError(input_.position(), "unknown legacy global marking category");
            const std::string_view name = categories[static_cast<std::size_t>(category)];
            const auto found = std::ranges::find(pcb_marking_labels, name, [](const char* label) { return std::string_view(label); });
            labels[static_cast<std::size_t>(found - pcb_marking_labels.begin())] = {1, alignment};
        }
        for (std::size_t index = 0; index < labels.size(); ++index) {
            const auto silk = pcb_marking_prefix(pcb_marking_labels[index], "_Global_", "Silk");
            const auto assy = pcb_marking_prefix(pcb_marking_labels[index], "_Global_", "Assy");
            const auto [show, align] = labels[index];
            rows_.update("Board", head.board, {{silk + "Show", show}, {silk + "Align", align},
                {assy + "Show", std::int64_t{2}}, {assy + "Align", std::int64_t{7}}});
        }
        return;
    }
    for (const auto label : pcb_marking_labels) for (const auto side : pcb_marking_sides) {
        const auto prefix = pcb_marking_prefix(label, "_Global_", side);
        rows_.update("Board", head.board, {{prefix + "Show", integer()}, {prefix + "Align", integer()}});
    }
    const auto fields = rows_.append("PcbGlobalUserFields", head.board, "Userfields_Global");
    for (auto count = input_.count("global component fields"); count; --count) {
        auto name = text();
        (void)text(); // Derived from the current name.
        (void)rows_.append("PcbGlobalUserField", fields, "UserField", {{"Name", std::move(name)},
            {"SilkShow", integer()}, {"SilkAlign", integer()}, {"AssyShow", integer()}, {"AssyAlign", integer()}});
    }
}

void DipInput::pad_shape_extensions(std::optional<Node> pad, std::string_view type) {
    const auto corner = input_.number(), angle = input_.number(), x = input_.number(), y = input_.number();
    if (pad) rows_.update(type, *pad, {{"PadCorner", corner}, {"PadAngle", angle}, {"PadShape_X", x}, {"PadShape_Y", y}});
    read_binary_pad_terminals(input_, rows_, pad);
    const auto percent = input_.number(), edge = input_.number(), gap = input_.number(), side = input_.number();
    if (pad) rows_.update(type, *pad, {{"PadMask_Percent", percent}, {"PadMask_EdgeGap", edge},
        {"PadMask_SegmentGap", gap}, {"PadMask_SegmentSide", side}});
    read_binary_paste_segments(input_, rows_, pad, false);
}

void DipInput::default_pad_extensions(std::optional<Node> pattern, std::string_view type) {
    const auto corner = input_.number(), x = input_.number(), y = input_.number();
    if (pattern) rows_.update(type, *pattern, {{"PadCorner", corner}, {"PadShape_X", x}, {"PadShape_Y", y}});
    read_binary_pad_terminals(input_, rows_, pattern);
    const auto top_mask = integer(), bottom_mask = integer(), top_paste = integer(), bottom_paste = integer();
    const auto swell = input_.number(), shrink = input_.number();
    const auto percent = input_.number(), edge = input_.number(), gap = input_.number(), side = input_.number();
    if (pattern) rows_.update(type, *pattern, {{"TopMask_State", top_mask}, {"BotMask_State", bottom_mask},
        {"TopPaste_State", top_paste}, {"BotPaste_State", bottom_paste}, {"CustomSwell_New", swell}, {"CustomShrink_New", shrink},
        {"PadMask_Percent", percent}, {"PadMask_EdgeGap", edge}, {"PadMask_SegmentGap", gap}, {"PadMask_SegmentSide", side}});
    read_binary_paste_segments(input_, rows_, pattern, false);
}

void DipInput::drawing_text_extensions(std::optional<Node> drawing, std::string_view type) {
    const auto angle = input_.number();
    const auto horizontal = integer(), vertical = integer(), align = integer();
    const auto spacing = input_.number();
    if (drawing) rows_.update(type, *drawing, {{"TextAngle", angle}, {"TextHorz", horizontal}, {"TextVert", vertical},
        {"TextAlign", align}, {"LineSpacing", spacing}});
    const auto lines = drawing ? rows_.child(*drawing, "TextLine") : std::nullopt;
    const auto count = input_.count("drawing text lines");
    const bool possible_padding = count == 1 && drawing && type == "PcbBoardDrawing"
        && pcb_board_geometric_drawing(rows_.integer(type, *drawing, "Type"));
    for (auto remaining = count; remaining; --remaining) {
        auto line = text();
        if (possible_padding && line.empty()) ++empty_geometric_lines_;
        else if (lines) (void)rows_.append("TextLine", *lines, "pt", {{"Text", std::move(line)}});
    }
}

void DipInput::footprint_drawing_extensions(const DipDrawingSlot& saved, std::string_view type) {
    const auto points = saved.drawing ? rows_.child(*saved.drawing, "Points_New") : std::nullopt;
    for (auto count = saved.saved_vertices; count; --count) {
        const auto x = input_.number(), y = input_.number();
        if (points) (void)rows_.append("Point", *points, "pt", {{"X", x}, {"Y", y}});
    }
    drawing_text_extensions(saved.drawing, type);
    const auto all_layers = input_.boolean();
    if (saved.drawing) rows_.update(type, *saved.drawing, {{"AllLayers", all_layers}});
}

void DipInput::model_extensions(std::optional<Node> pattern) {
    const auto x = input_.number(), y = input_.number(), height = input_.number();
    const auto coating = color(), type = integer();
    if (pattern) rows_.update("Model3D", *rows_.child(*pattern, "Model3D"),
        {{"IPC_XOff", x}, {"IPC_YOff", y}, {"AutoHeight", height}, {"AutoColor", coating}, {"Type", type}});
}

void DipInput::placed_geometry(const DipPlacement& slot) {
    if (version_ < 47) {
        if (slot.component) rows_.update("PcbComponent", *slot.component, {{"ShowFiducial", std::int64_t{0}}});
        return;
    }
    const auto width = input_.number(), height = input_.number(), angle = input_.number();
    const auto cross = input_.boolean(), circle = input_.boolean();
    const auto origin = integer(), courtyard = integer(), fiducial = integer();
    auto description = text(), unique = text(), recovery = text();
    const auto generator = input_.boolean(), model = input_.boolean(), custom_font = input_.boolean();
    const auto font_size = integer();
    const auto same_font = input_.boolean();
    if (slot.component) {
        rows_.update("PcbPattern", *slot.pattern, {{"Width", width}, {"Height", height}, {"OriginCross", cross},
            {"OriginCircle", circle}, {"OriginCommon", origin == 2 ? 1 : origin}, {"OriginCourtyard", courtyard},
            {"Name_Description", std::move(description)}, {"Name_Unique", std::move(unique)}, {"RecoveryCode", std::move(recovery)},
            {"RecoveryCode_Generator", generator}, {"RecoveryCode_Model", model}});
        rows_.update("PcbComponent", *slot.component, {{"Angle", restore_stored_degree_angle(angle)}, {"ShowFiducial", fiducial},
            {"CustomMarkingFont", custom_font}, {"MarkingFontSize", font_size}, {"MarkingFontAll", same_font}});
    }
    for (const auto label : pcb_marking_labels) for (const auto side : pcb_marking_sides)
        marking(input_, rows_, slot.component, "PcbComponent", pcb_marking_prefix(label, "_", side));
    const auto fields = slot.component ? rows_.children(*rows_.child(*slot.component, "UserFields"), "UserField") : std::vector<Node>{};
    for (std::size_t i = 0; i < slot.user_fields; ++i) for (const auto side : pcb_marking_sides)
        marking(input_, rows_, slot.component ? std::optional{fields[i]} : std::nullopt, "PcbUserField", std::string(side));
    default_pad_extensions(slot.pattern, "PcbPattern");
    for (const auto& saved : slot.pads) {
        const auto group = integer();
        (void)integer(); // Pad membership is derived from labels and authored pairs.
        const auto pad = saved ? std::optional{saved->pad} : std::nullopt;
        if (pad) rows_.update("PcbPad", *pad, {{"Group", group}});
        pad_shape_extensions(pad, "PcbPad");
    }
    for (const auto& saved : slot.drawings) {
        footprint_drawing_extensions(saved, "PcbPatternDrawing");
        const auto group = integer();
        const auto generated = input_.boolean();
        if (saved.drawing) rows_.update("PcbPatternDrawing", *saved.drawing,
            {{"Group", group}, {"MarkingGenerated", generated}});
    }
    for (const auto hole : slot.holes) {
        const auto group = integer();
        if (hole) rows_.update("Hole", *hole, {{"Group", group}});
    }
    for (const auto& saved : slot.dimensions) {
        const auto group = integer();
        if (saved.dimension) rows_.update("PcbPatternDimension", *saved.dimension, {{"Group", group}});
    }
    model_extensions(slot.pattern);
}

void DipInput::board_drawing_extensions(const DipBoardLayout& layout) {
    if (version_ < 47) return;
    for (const auto& slot : layout.drawings) {
        drawing_text_extensions(slot.drawing, "PcbBoardDrawing");
        const auto inverted = input_.boolean();
        const auto width = input_.number(), height = input_.number();
        const auto proportions = input_.boolean();
        const auto vector_width = input_.number(), vector_height = input_.number();
        const auto count = input_.count("vector picture polygons");
        std::optional<Node> polygons;
        if (slot.drawing) {
            rows_.update("PcbBoardDrawing", *slot.drawing, {{"Inverted", inverted}, {"PictureWidth", width},
                {"PictureHeight", height}, {"PictureProportions", proportions}});
            if (count || vector_width != 0. || vector_height != 0.) {
                const auto picture = rows_.append("PcbVectorPicture", *slot.drawing, "PictureVector",
                    {{"Width", vector_width}, {"Height", vector_height}});
                polygons = rows_.append("PcbVectorPolygons", picture, "Polygons");
            }
        }
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto polygon = polygons ? std::optional{rows_.append("PcbVectorPolygon", *polygons, "Polygon")} : std::nullopt;
            const auto points = polygon ? std::optional{rows_.append("PcbVectorPoints", *polygon, "Points")} : std::nullopt;
            for (auto remaining = input_.count("vector picture points"); remaining; --remaining) {
                const auto x = input_.number(), y = input_.number();
                if (points) (void)rows_.append("PcbVectorPoint", *points, "Item", {{"X", x}, {"Y", y}});
            }
        }
    }
    for (const auto& slot : layout.tables) {
        const auto spacing = input_.number();
        if (slot.table) {
            rows_.update("PcbTable", *slot.table, {{"DefLineSpacing", spacing}});
            for (const auto cell : rows_.children(*rows_.child(*slot.table, "Cells"), "Cell"))
                rows_.update("Cell", cell, {{"LineSpacing", input_.number()}});
        } else (void)input_.take(static_cast<std::size_t>(slot.columns) * slot.rows * wire::number_bytes);
    }
    for (const auto title : rows_.children(*rows_.child(layout.sheet, "TitleBlocks"), "TitleBlock"))
        for (const auto field : rows_.children(*rows_.child(title, "Contents"), "Content"))
            rows_.update("TitleField", field, {{"LineSpacing", input_.number()}});
}

void DipInput::cached_geometry(std::span<const DipCachedDefinition> definitions, const Diagnostics& diagnostics) {
    if (version_ < 47) return;
    LocalGroupChanges changes;
    std::vector<LocalGroupChoice> choices;
    const auto select = [&](std::optional<Node> record, std::string_view type) {
        const auto key = integer();
        if (record && key >= 0) choices.push_back({*record, type, key});
    };
    for (const auto& definition : definitions) {
        const auto pattern = definition.pattern, symbol = definition.symbol;
        rows_.update("Pattern", pattern, {{"OriginCross", input_.boolean()}, {"OriginCircle", input_.boolean()},
            {"OriginCommon", integer()}, {"OriginCourtyard", integer()}, {"Name_Description", text()}, {"Name_Unique", text()},
            {"RecoveryCode", text()}, {"RecoveryCode_Generator", input_.boolean()}, {"RecoveryCode_Model", input_.boolean()},
            {"Pattern_Manufacturer", text()}});
        default_pad_extensions(pattern, "Pattern");
        choices.clear();
        for (const auto pad : definition.pads) {
            select(pad, "LibraryPad");
            pad_shape_extensions(pad, "LibraryPad");
        }
        for (const auto& drawing : definition.drawings) {
            footprint_drawing_extensions(drawing, "LibraryPatternDrawing");
            select(drawing.drawing, "LibraryPatternDrawing");
        }
        for (const auto hole : definition.holes) select(hole, "LibraryHole");
        for (const auto& dimension : definition.dimensions) select(dimension.dimension, "LibraryDimension");
        bind_local_groups(input_, rows_, pattern, "Pattern_Groups", choices, changes);
        model_extensions(pattern);

        choices.clear();
        for (const auto pin : rows_.children(*rows_.child(symbol, "Pins"), "Pin")) select(pin, "LibraryPin");
        for (const auto drawing : rows_.children(*rows_.child(symbol, "Shapes"), "Shape")) {
            drawing_text_extensions(drawing, "LibrarySymbolDrawing");
            select(drawing, "LibrarySymbolDrawing");
        }
        bind_local_groups(input_, rows_, symbol, "Groups", choices, changes);
    }
    if (changes.compacted) import_notice(diagnostics, "local-group-normalization",
        "Removed inactive cached groups and cleared unavailable selections.", "Current local group identities are retained.");
    if (changes.empty_symbol_groups) import_notice(diagnostics, "empty-cached-symbol-group",
        "Retained group zero for symbols with no groups.", "No group assignment is required.");
    if (changes.unavailable) import_notice(diagnostics, "unresolved-local-group", "Cached drawing group selections are unavailable.",
        "Assign a current local group to repair the selection.", Severity::warning);
}

void DipInput::display_extensions(const DipPreamble& head, const DipSettings& settings, const DipPairRouting& routes,
                                  const Diagnostics& diagnostics) {
    if (version_ < 47) {
        rows_.update("PcbSettings", settings.display, {{"ShowCompFiducials", true}});
        return;
    }
    const auto panel = rows_.append("PcbLayerPanel", settings.display, "LayerPanel");
    for (const auto name : {"TopAssy", "TopMask", "TopPaste", "BotAssy", "BotMask", "BotPaste", "Board",
            "TopTerminals", "BotTerminals", "TopCourtyard", "BotCourtyard", "TopOutline", "BotOutline", "TopDimensions", "BotDimensions"})
        rows_.update("PcbLayerPanel", panel, {{name, input_.boolean()}});
    const auto count = input_.count("non-signal display choices");
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto visible = input_.boolean();
        if (i < head.non_signals.size()) rows_.update("PcbNonSignalLayer", head.non_signals[i].second, {{"Visible", visible}});
    }
    if (count > head.non_signals.size()) import_notice(diagnostics, "non-signal-display-capacity",
        "Discarded display entries without a current custom layer.", "Visibility of every current layer is retained.");
    for (const auto profile : {settings.checks.rules, routes.last_checks.value().rules})
        rows_.update("PcbDesignRules", profile, {{"CheckCourtyard", input_.boolean()}, {"SilkClearance", input_.number()}});
    rows_.update("PcbSettings", settings.display, {{"ShowCompFiducials", input_.boolean()}});
}

void DipInput::cached_pin_rotations(std::span<const DipCachedDefinition> definitions) {
    if (version_ < 48) return;
    for (const auto& definition : definitions)
        for (const auto pin : rows_.children(*rows_.child(definition.symbol, "Pins"), "Pin"))
            rows_.update("LibraryPin", pin, {{"PinNameRotate", integer()}, {"PinNumRotate", integer()}});
}

void DipInput::placed_internal_connections(const DipPlacement& slot) {
    std::vector<Node> pads;
    std::map<std::int64_t, std::size_t> positions;
    std::optional<PcbInternalConnectionImport> connections;
    if (slot.component) {
        for (const auto& saved : slot.pads) if (saved) {
            if (version_ >= 47) positions.emplace(saved->key, pads.size());
            pads.push_back(saved->pad);
        }
        connections.emplace(rows_, *slot.component, pads);
    }
    const auto pad_position = [&](std::int64_t key) {
        const auto found = positions.find(key);
        if (found == positions.end()) throw wire::ReadError(input_.position(), "unresolved PCB internal connection pad");
        return found->second;
    };

    if (version_ >= 47) {
        for (auto count = input_.count("internal connection definitions"); count; --count) {
            const auto first_key = integer(), second_key = integer();
            if (connections) connections->add_pair(pad_position(first_key), pad_position(second_key));
        }
        for (auto count = input_.count("internal connection policies"); count; --count) {
            const auto connect_all = input_.boolean();
            std::vector<std::size_t> members;
            for (auto remaining = input_.count("internal connection pads"); remaining; --remaining) {
                const auto key = integer();
                if (connections) members.push_back(pad_position(key));
            }
            for (auto remaining = input_.count("internal connection ratlines"); remaining; --remaining) {
                (void)integer();
                (void)integer();
            }
            if (connections) switch (connections->apply_policy(std::move(members), connect_all)) {
            case PcbInternalConnectionImport::PolicyResult::applied: break;
            case PcbInternalConnectionImport::PolicyResult::inconsistent_members:
                throw wire::ReadError(input_.position(), "saved PCB connection policy disagrees with current pad connectivity");
            case PcbInternalConnectionImport::PolicyResult::conflicting_flags:
                throw wire::ReadError(input_.position(), "saved PCB connection group has contradictory policies");
            }
        }
    }
    if (connections) connections->finish();
}

} // namespace diptrace::detail
