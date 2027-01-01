#include "pcb_dip_input.hpp"
#include "pcb_import.hpp"

#include <diptrace/detail/catalogue_codec.hpp>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

// Only the framing belongs to ordinary document import. Numeric encodings
// occupy fixed widths, while boolean slots still require validation.
void discard_session_fields(wire::Reader& input, std::size_t integers, std::size_t lengths, std::size_t flags) {
    constexpr std::size_t integer_bytes = 3;
    (void)input.take(integers * integer_bytes + lengths * wire::number_bytes);
    for (; flags; --flags) (void)input.boolean();
}

void discard_trace_preview(wire::Reader& input) {
    for (auto count = input.count("routing-session points"); count; --count)
        discard_session_fields(input, 9, 6, 4);
}

void discard_pair_preview(wire::Reader& input) {
    discard_session_fields(input, 6, 0, 0);
    for (auto count = input.count("routing-session center points"); count; --count) {
        discard_session_fields(input, 9, 2, 2);
        for (int side = 0; side < 2; ++side)
            for (auto points = input.count("routing-session side points"); points; --points)
                discard_session_fields(input, 3, 4, 2);
    }
}

void discard_routing_session(wire::Reader& input) {
    discard_session_fields(input, 0, 0, 3);
    discard_session_fields(input, 5, 0, 0);
    for (int selection = 0; selection < 2; ++selection)
        discard_session_fields(input, input.count("routing-session selections"), 0, 0);
    for (auto routes = input.count("routing-session routes"); routes; --routes) {
        discard_session_fields(input, 11, 3, 0);
        discard_trace_preview(input);
        discard_session_fields(input, 8, 2, 0);
        discard_trace_preview(input);
        for (auto history = input.count("routing-session trace history"); history; --history) {
            discard_session_fields(input, 1, 0, 1);
            discard_session_fields(input, 8, 0, 0);
            discard_trace_preview(input);
        }
    }
    discard_session_fields(input, 4, 2, 0);
    for (int side = 0; side < 2; ++side) discard_pair_preview(input);
    for (int side = 0; side < 2; ++side) discard_session_fields(input, 3, 4, 2);
    for (auto history = input.count("routing-session pair history"); history; --history) {
        discard_pair_preview(input);
        discard_session_fields(input, 1, 0, 2);
    }
}
} // namespace

void DipInput::placement_metadata(std::span<const DipPlacement> placements, std::span<const DipPourSlot> pours) {
    for (const auto& placement : placements) {
        const auto units = version_ > 35 ? integer() : -1;
        if (placement.pattern) rows_.update("Model3D", *rows_.child(*placement.pattern, "Model3D"), {{"Units", units}});
    }
    for (const auto& slot : pours) {
        const auto mode = version_ > 36 ? integer() : 0;
        if (slot.pour) rows_.update("PcbCopperPour", *slot.pour, {{"RatlineMode", mode}});
    }

    if (version_ <= 37) {
        for (const auto& placement : placements) {
            if (!placement.component) continue;
            const auto component = *placement.component, pattern = *placement.pattern;
            rows_.update("PcbComponent", component,
                {{"Datasheet", u""}, {"Manufacturer", u""}, {"Component_CategoryName", u""},
                 {"Component_CategoryIndex", std::int64_t{-1}}});
            rows_.update("PcbPattern", pattern,
                {{"Mounting", std::int64_t{-1}}, {"Pattern_CategoryName", u""}, {"Pattern_CategoryIndex", std::int64_t{-1}}});
            (void)rows_.append("Classifications", component, "Component_CategoryTypes");
            (void)rows_.append("Classifications", pattern, "Pattern_CategoryTypes");
            (void)rows_.append("PossibleNames", pattern, "PossibleNames");
        }
        return;
    }

    for (const auto& placement : placements) {
        const auto mounting = integer();
        auto datasheet = text();
        auto manufacturer = text();
        auto pattern_category = text();
        const auto pattern_key = integer();
        read_classifications(input_, rows_, placement.pattern, "Pattern_CategoryTypes", true);
        auto component_category = text();
        const auto component_key = integer();
        read_classifications(input_, rows_, placement.component, "Component_CategoryTypes", true);
        read_possible_names(input_, rows_, placement.pattern, true);
        if (!placement.component) continue;
        rows_.update("PcbComponent", *placement.component,
            {{"Datasheet", std::move(datasheet)}, {"Manufacturer", std::move(manufacturer)},
             {"Component_CategoryName", std::move(component_category)}, {"Component_CategoryIndex", component_key}});
        rows_.update("PcbPattern", *placement.pattern,
            {{"Mounting", mounting}, {"Pattern_CategoryName", std::move(pattern_category)}, {"Pattern_CategoryIndex", pattern_key}});
    }
}

void DipInput::panel_settings(Node board) {
    const auto panel = rows_.append("PcbPanel", board, "Panel");
    if (version_ >= 50) {
        rows_.update("PcbPanel", panel, {{"Type", integer()}, {"TabWidth", input_.number()}, {"TabRadius", input_.number()},
            {"TabStep", input_.number()}, {"HoleDiam", input_.number()}, {"HoleStep", input_.number()},
            {"HoleInset", input_.number()}, {"HoleKeepout", input_.number()}, {"TabsDone", input_.boolean()}});
    } else rows_.update("PcbPanel", panel, {{"Type", std::int64_t{0}}, {"TabWidth", 13.5}, {"TabRadius", 3.6},
        {"TabStep", 225.}, {"HoleDiam", 2.4}, {"HoleStep", 3.6}, {"HoleInset", 0.}, {"HoleKeepout", 3.}, {"TabsDone", false}});
    for (const auto name : {"HorzTabsX", "VertTabsY"}) {
        const auto positions = rows_.append("PcbPanelTabPositions", panel, name);
        if (version_ >= 50) for (auto count = input_.count("panel tab positions"); count; --count)
            (void)rows_.append("PcbPanelTabPosition", positions, "Item", {{"Position", input_.number()}});
    }
    if (version_ >= 50) rows_.update("PcbPanel", panel,
        {{"CombinedRadius", input_.number()}, {"KeepMaterial", input_.boolean()}, {"BorderTabs", integer()}});
    else rows_.update("PcbPanel", panel, {{"CombinedRadius", 3.6}, {"KeepMaterial", false}, {"BorderTabs", std::int64_t{0}}});
    if (version_ < 53) rows_.update("PcbPanel", panel, {{"PanelizeSingle", false}});
    if (version_ < 55) {
        const auto dx = rows_.number("Board", board, "PanelDX"), dy = rows_.number("Board", board, "PanelDY");
        rows_.update("PcbPanel", panel, {{"LeftGap", dx}, {"RightGap", dx}, {"TopGap", dy}, {"BottomGap", dy}});
    }
}

void DipInput::project_extensions(const DipPreamble& head, DipBoardLayout& layout,
    std::span<const DipPlacement> placements, std::span<const DipCachedDefinition> definitions, const Diagnostics& diagnostics) {
    const auto board = head.board;
    const auto collection = rows_.append("PcbAssemblyVariants", board, "AssemblyVariants");
    const bool supplied = version_ >= 50;
    std::vector<Node> variants, components;
    std::size_t missing_variants = 0, missing_components = 0, discarded_rasters = 0;
    if (supplied) {
        for (auto count = input_.count("assembly variants"); count; --count)
            variants.push_back(rows_.append("PcbAssemblyVariant", collection, "AssemblyVariant", {{"Name", text()}}));
        for (const auto& placement : placements) {
            std::optional<Node> excludes;
            if (placement.component) {
                components.push_back(*placement.component);
                excludes = rows_.append("PcbAssemblyExclusions", *placement.component, "AssemblyExclude");
            }
            for (auto count = input_.count("component assembly exclusions"); count; --count) {
                const auto index = integer();
                if (!excludes) continue;
                const auto member = rows_.append("PcbAssemblyExclusion", *excludes, "Item");
                bind_pcb_position(rows_, member, "PcbAssemblyExclusion", "Variant", variants, index, missing_variants);
            }
        }
    }

    for (auto& slot : layout.tables) {
        const auto members = slot.table ? std::optional{rows_.append("PcbTableComponentRows", *slot.table, "RowComponents")} : std::nullopt;
        if (supplied) for (auto count = input_.count("table component rows"); count; --count) {
            const auto row = members ? std::optional{rows_.append("PcbTableComponentRow", *members, "Row")} : std::nullopt;
            for (auto items = input_.count("components in table row"); items; --items) {
                const auto index = integer();
                if (!row) continue;
                const auto member = rows_.append("PcbTableRowComponent", *row, "Item");
                bind_pcb_position(rows_, member, "PcbTableRowComponent", "Component", components, index, missing_components);
            }
        }
        const auto update = slot.table ? std::optional{rows_.append("PcbTableUpdate", *slot.table, "AutoUpdate")} : std::nullopt;
        if (supplied) {
            auto variant = integer();
            const auto row_type = integer();
            const auto x = input_.number(), y = input_.number();
            const auto header = input_.boolean(), numbered = input_.boolean(), total = input_.boolean();
            const auto mirror = input_.boolean(), origin = input_.boolean();
            auto assembly = text(), separator = text();
            if (update) {
                if (variant == 0 && variants.empty()) variant = -1;
                bind_pcb_position(rows_, *update, "PcbTableUpdate", "Variant", variants, variant, missing_variants);
                rows_.update("PcbTableUpdate", *update, {{"RowType", row_type}, {"PickOffX", x}, {"PickOffY", y},
                    {"Header", header}, {"BomRowNumber", numbered}, {"BomTotal", total}, {"PickMirror", mirror},
                    {"PickOrigin", origin}, {"AssemblyName", std::move(assembly)}, {"Separator", std::move(separator)}});
            }
        } else if (update) rows_.update("PcbTableUpdate", *update,
            {{"RowType", std::int64_t{0}}, {"PickOffX", 0.}, {"PickOffY", 0.}, {"Header", false}, {"BomRowNumber", false},
             {"BomTotal", false}, {"PickMirror", false}, {"PickOrigin", false}, {"AssemblyName", u""}, {"Separator", u"."}});
        const auto columns = update ? std::optional{rows_.append("PcbTableUpdateColumns", *update, "Columns")} : std::nullopt;
        slot.documentation_columns = supplied ? input_.count("documentation table columns") : 0;
        for (auto count = slot.documentation_columns; count; --count) {
            const auto type = integer(), alignment = integer();
            const auto width = input_.number();
            auto name = text();
            if (columns) (void)rows_.append("PcbTableUpdateColumn", *columns, "Column",
                {{"Type", type}, {"TextAlign", alignment}, {"Width", width}, {"Name", std::move(name)}});
        }
    }

    if (supplied) for (const auto& slot : layout.drawings) {
        const auto raster = input_.boolean();
        auto filename = text();
        const auto raster_slot = integer();
        const auto transparent = input_.number();
        if (!slot.drawing) continue;
        if (raster_slot >= 0) ++discarded_rasters;
        rows_.update("PcbBoardDrawing", *slot.drawing, {{"PictureRaster", raster}, {"Picture_File", std::move(filename)},
            {"PictureTransparent", transparent}});
    }
    rows_.update("Board", board, {{"CompRotate", !supplied || input_.boolean()}});
    panel_settings(board);
    const auto keep_pins = [&](std::optional<Node> pattern) {
        const auto keep = supplied && input_.boolean();
        if (pattern) rows_.update("Model3D", *rows_.child(*pattern, "Model3D"), {{"KeepPins", keep}});
    };
    for (const auto& placement : placements) keep_pins(placement.pattern);
    for (const auto& definition : definitions) keep_pins(definition.pattern);

    if (!diagnostics.report) return;
    const auto notice = [&](std::size_t count, const char* rule, const char* message, const char* recovery, Severity severity) {
        if (count) diagnostics.report->notices.push_back({rule, "dip", message, {}, recovery, severity,
            Operation::import_, diagnostics.file, diagnostics.label});
    };
    notice(missing_variants, "unresolved-assembly-variant", "Assembly selections refer to unavailable named variants.",
        "Assign a current variant or clear the selection.", Severity::warning);
    notice(missing_components, "unresolved-table-component", "Table rows refer to unavailable components.",
        "Assign a current component or clear the selection.", Severity::warning);
    notice(discarded_rasters, "picture-raster-cache", "Discarded raster cache indices.",
        "The literal picture source remains available.", Severity::info);
}

void DipInput::suppliers(const DipBoardLayout& layout, std::span<const DipPlacement> placements,
                        std::span<const DipCachedDefinition> definitions) {
    if (version_ < 51) return;
    for (const auto& slot : placements) read_design_supplier(input_, rows_, slot.component, true);
    for (const auto& definition : definitions) read_design_supplier(input_, rows_, definition.symbol, false);
    if (version_ < 52) return;
    for (const auto& slot : layout.tables) {
        auto supplier = text();
        if (slot.table) rows_.update("PcbTable", *slot.table, {{"Supplier", std::move(supplier)}});
    }
    for (const auto& slot : placements) {
        const auto primary = input_.boolean();
        if (slot.component) rows_.update("Suppliers", *rows_.child(*slot.component, "Suppliers"), {{"MainSupplier", primary}});
    }
}

void DipInput::resource_paths(const DipPreamble& head, const DipBoardLayout& layout,
    std::span<const DipPlacement> placements, const DipCacheDirectory& cache, const Diagnostics& diagnostics) {
    const bool supplied = version_ >= 53;
    bool completed_legacy_path = false;
    const auto path = [&](std::optional<Node> owner, std::string_view type, std::string_view literal, const char* variable) {
        if (supplied) {
            auto value = text();
            if (owner) rows_.update(type, *owner, {{variable, std::move(value)}});
        } else if (owner) {
            auto value = rows_.get(type, *owner, literal);
            completed_legacy_path |= !std::get<std::u16string>(value).empty();
            rows_.update(type, *owner, {{variable, std::move(value)}});
        }
    };
    path(head.board, "Board", "RelSchem", "RelSchem_Variable");
    for (const auto& slot : placements) {
        path(slot.component, "PcbComponent", "LibPath", "LibPath_Variable");
        path(slot.pattern ? rows_.child(*slot.pattern, "Model3D") : std::nullopt,
            "Model3D", "Model3DFile", "Model3DFile_Variable");
    }
    for (const auto& slot : layout.drawings) path(slot.drawing, "PcbBoardDrawing", "Picture_File", "Picture_File_Variable");
    if (supplied || (version_ >= 39 && rows_.integer("Board", head.board, "ProjectLibs_Type") == 2))
        for (const auto& [kind, name] : {std::pair{"ProjectLibs_Folders", "Folder"}, {"ProjectLibs_Libs", "Lib"}})
            if (const auto owner = rows_.child(head.board, kind))
                for (const auto row : rows_.children(*owner, name)) path(row, "LibraryPath", "Path", "VariablePath");
    if (cache.slots) for (const auto slot : rows_.children(*cache.slots, "Slot")) {
        const auto variants = rows_.children(slot, "Definition");
        if (supplied || !variants.empty()) path(slot, "LibrarySlot", "LibPath", "VariablePath");
        if (!supplied) continue;
        if (variants.empty()) rows_.update("LibrarySlot", slot, {{"Model3DFile_Variable", text()}});
        else {
            const auto model = *rows_.child(*rows_.child(variants.front(), "Pattern"), "Model3D");
            rows_.update("Model3D", model, {{"Model3DFile_Variable", text()}});
        }
    }
    if (!supplied) {
        if (completed_legacy_path && diagnostics.report) diagnostics.report->notices.push_back({"legacy-literal-paths", "dip",
            "Initialized current variable paths from stored literal paths.", {}, "The literal paths remain available.",
            Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
        return;
    }

    rows_.update("Board", head.board, {{"ProjectDir", text()}});
    rows_.update("PcbPanel", *rows_.child(head.board, "Panel"), {{"PanelizeSingle", input_.boolean()}});
    if (!input_.boolean()) return;
    discard_routing_session(input_);
    if (diagnostics.report) diagnostics.report->notices.push_back({"interactive-routing-session", "dip",
        "Cleared transient interactive routing state during document import.", {}, "Committed board routing remains available.",
        Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
}

void DipInput::column_titles(const DipBoardLayout& layout) {
    if (version_ < 54) return;
    for (const auto& slot : layout.tables) {
        std::vector<Node> columns;
        if (slot.table) {
            const auto update = *rows_.child(*slot.table, "AutoUpdate");
            columns = rows_.children(*rows_.child(update, "Columns"), "Column");
        }
        for (std::uint32_t i = 0; i < slot.documentation_columns; ++i) {
            auto title = text();
            if (slot.table) rows_.update("PcbTableUpdateColumn", columns[i], {{"Title", std::move(title)}});
        }
    }
}

void DipInput::shield_groups(const DipPreamble& head, std::span<const DipPlacement> placements,
    std::span<const DipNetSlot> nets, const DipPairRouting& routing, std::span<const DipPourSlot> pours,
    std::span<const DipCachedDefinition> definitions) {
    const auto shield = [&](std::optional<Node> owner, std::string_view type) {
        const auto group = integer();
        if (owner) rows_.update(type, *owner, {{"ShieldGroup", group}});
    };
    const auto points = [&](std::optional<Node> owner, std::size_t count, std::string_view kind, std::string_view type) {
        if (owner) for (const auto point : rows_.children(*owner, kind)) shield(point, type);
        else for (; count; --count) (void)integer();
    };
    const auto centers = [&](const DipPairSlot& pair) {
        for (const auto& segment : pair.segments) for (const auto& center : segment.centers) {
            const auto positive = integer(), negative = integer();
            if (center.center) rows_.update("PcbPairCenter", *center.center,
                {{"PosShieldGroup", positive}, {"NegShieldGroup", negative}});
            points(center.sides[0].points, center.sides[0].count, "PosPoint", "PcbPairSidePoint");
            points(center.sides[1].points, center.sides[1].count, "NegPoint", "PcbPairSidePoint");
        }
    };
    for (const auto& slot : placements) {
        shield(slot.component, "PcbComponent");
        for (const auto& pad : slot.pads) shield(pad ? std::optional{pad->pad} : std::nullopt, "PcbPad");
        for (const auto& drawing : slot.drawings) shield(drawing.drawing, "PcbPatternDrawing");
    }
    for (const auto& net : nets) for (const auto& trace : net.traces)
        points(trace.points, trace.point_count, "Point", "PcbTracePoint");
    for (const auto& pair : routing.current) {
        centers(pair);
        for (std::size_t side = 0; side < pair.separate.size(); ++side) {
            for (const auto& member : pair.separate[side])
                points(member.route.points, member.route.point_count, "Point", "PcbTracePoint");
            points({}, pair.discarded_route_points[side], "Point", "PcbTracePoint");
        }
    }
    for (const auto& pair : routing.removed) centers(pair);
    for (const auto& pour : pours) shield(pour.pour, "PcbCopperPour");
    shield(head.board, "Board");
    for (const auto& definition : definitions)
        for (const auto& drawing : definition.drawings) shield(drawing.drawing, "LibraryPatternDrawing");
}

void DipInput::font_properties(const DipPreamble& head, const DipBoardLayout& layout,
    std::span<const DipPlacement> placements, std::span<const DipBoardDimension> dimensions,
    std::span<const DipCachedDefinition> definitions) {
    const auto font = [&](std::optional<Node> owner, std::string_view type, const char* size = "FontSize",
                          const char* mono = "FontMono") {
        const bool monospaced = mono && input_.boolean();
        const auto height = input_.number();
        if (owner) {
            if (mono) rows_.update(type, *owner, {{mono, monospaced}, {size, height}});
            else rows_.update(type, *owner, {{size, height}});
        }
    };
    for (const auto& slot : placements) {
        font(slot.component, "PcbComponent", "MarkingFontSize", nullptr);
        for (const auto& drawing : slot.drawings) font(drawing.drawing, "PcbPatternDrawing");
        for (const auto& dimension : slot.dimensions) font(dimension.dimension, "PcbPatternDimension");
    }
    for (const auto& drawing : layout.drawings) font(drawing.drawing, "PcbBoardDrawing");
    for (const auto& dimension : dimensions) font(dimension.measure.dimension, "PcbDimension");
    for (const auto& slot : layout.tables) {
        font(slot.table, "PcbTable", "DefFontSize", "DefFontMono");
        if (slot.table) for (const auto cell : rows_.children(*rows_.child(*slot.table, "Cells"), "Cell")) font(cell, "Cell");
        else for (auto remaining = std::uint64_t{slot.columns} * slot.rows; remaining; --remaining) font({}, "Cell");
    }
    font(head.board, "Board", "CompFontSize", "CompFontMono");
    font(rows_.child(layout.sheet, "BorderZones"), "PcbBorderZones", "FontSize", nullptr);
    for (const auto title : rows_.children(*rows_.child(layout.sheet, "TitleBlocks"), "TitleBlock"))
        for (const auto field : rows_.children(*rows_.child(title, "Contents"), "Content")) font(field, "TitleField");
    for (const auto& definition : definitions) {
        for (const auto pin : rows_.children(*rows_.child(definition.symbol, "Pins"), "Pin"))
            font(pin, "LibraryPin", "NameFontSize", "NameFontMono");
        for (const auto drawing : rows_.children(*rows_.child(definition.symbol, "Shapes"), "Shape"))
            font(drawing, "LibrarySymbolDrawing");
        for (const auto& drawing : definition.drawings) font(drawing.drawing, "LibraryPatternDrawing");
        for (const auto& dimension : definition.dimensions) font(dimension.dimension, "LibraryDimension");
    }
}

void DipInput::recent_extensions(const DipPreamble& head, const DipBoardLayout& layout, std::span<const DipPlacement> placements,
    std::span<const DipNetSlot> nets, const DipPairRouting& routing, std::span<const DipPourSlot> pours,
    std::span<const DipBoardDimension> dimensions, std::span<const DipCachedDefinition> definitions) {
    if (version_ >= 55) rows_.update("PcbPanel", *rows_.child(head.board, "Panel"), {{"LeftGap", input_.number()},
        {"RightGap", input_.number()}, {"TopGap", input_.number()}, {"BottomGap", input_.number()}});
    if (version_ >= 56) for (const auto& net : nets) {
        const auto hidden = integer();
        if (net.net) rows_.update("PcbNet", *net.net, {{"HiddenId", hidden}});
    }
    if (version_ >= 57) shield_groups(head, placements, nets, routing, pours, definitions);
    if (version_ >= 58) for (const auto& pour : pours) {
        const auto group = integer();
        if (pour.pour) rows_.update("PcbCopperPour", *pour.pour, {{"TraceShieldGroup", group}});
    }
    if (version_ >= 59) for (const auto& drawing : layout.drawings) {
        const auto flipped = input_.boolean();
        if (drawing.drawing) rows_.update("PcbBoardDrawing", *drawing.drawing, {{"PictureFlipped", flipped}});
    }
    rows_.update("Board", head.board, {{"SchemNetClasses", version_ >= 60 && input_.boolean()}});
    if (version_ >= 61) font_properties(head, layout, placements, dimensions, definitions);
    if (version_ >= 62) for (const auto& net : nets) {
        const auto loops = input_.boolean();
        if (net.net) rows_.update("PcbNet", *net.net, {{"AllowLoops", loops}});
    }
}

void DipInput::require_end() const {
    if (input_.remaining()) throw wire::ReadError(input_.position(), "unread PCB binary content after the last section");
}

} // namespace diptrace::detail
