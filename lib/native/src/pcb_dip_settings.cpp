#include "pcb_dip_input.hpp"
#include "pcb_dip_wire.hpp"

#include <algorithm>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;
} // namespace

DipSettings DipInput::settings(const DipPreamble& head, const DipBoardLayout& layout, LengthUnit fallback) {
    const auto display = display_settings(head, layout, fallback);
    routing_settings(head, display);
    const auto checks = drc_settings(head, "DRC");
    rows_.update("PcbDesignRules", checks.rules, {{"ShowList", input_.boolean()}});
    (void)rows_.append("PcbConnectivityCheck", head.board, "ConnectivityCheck",
        {{"Traces", input_.boolean()}, {"Shapes", input_.boolean()}, {"CopperPours", input_.boolean()}});
    return {display, checks, check_results(head, checks.rules)};
}

Node DipInput::display_settings(const DipPreamble& head, const DipBoardLayout& layout, LengthUnit fallback) {
    const auto grid_size = input_.number();
    const auto display = rows_.append("PcbSettings", head.board, "Settings",
        {{"GridEnabled", input_.boolean()}, {"YGridSize", input_.number()}, {"YGridIdentical", input_.boolean()},
         {"OriginEnabled", input_.boolean()}, {"AxisColor", color()}});
    if (version_ <= 45) rows_.update("PcbSettings", display, {{"GridSize", grid_size}});
    rows_.update("PcbSheetSettings", layout.sheet, {{"DisplayTitles", input_.boolean()}, {"DisplaySheet", input_.boolean()}});
    rows_.update("PcbSettings", display,
        {{"FlipTextAuto", input_.boolean()}, {"AssyPads", input_.boolean()}, {"AssySilk", input_.boolean()},
         {"AssyPatBorders", input_.boolean()}});
    (void)input_.boolean();
    rows_.update("PcbSettings", display,
        {{"AssyBoardOutline", input_.boolean()}, {"JumperLayer", integer()}, {"LayerDisplayMode", integer()},
         {"EditInactiveLayer", input_.boolean()}, {"SilkLineWidth", input_.number()}, {"TableLineWidth", input_.number()},
         {"TitlesLineWidth", input_.number()}, {"BoardOutlineWidth", input_.number()}});
    auto current = fallback;
    for (const auto unit : {LengthUnit::mm, LengthUnit::mil, LengthUnit::inch})
        if (input_.boolean()) current = unit;
    const auto name = unit_name(current);
    rows_.update("PcbDocument", head.document, {{"Units", std::u16string(name.begin(), name.end())}});
    return display;
}

void DipInput::routing_settings(const DipPreamble& head, Node display) {
    const auto router = integer();
    const auto width = input_.number(), clearance = input_.number();
    (void)rows_.append("PcbRoutingSettings", display, "Routing",
        {{"Router", router}, {"PadClearance", input_.number()}, {"BoardClearance", input_.number()},
         {"ViaSize", input_.number()}, {"ViaApply", integer()}, {"FanoutLength", input_.number()}, {"ViaHole", input_.number()}});
    const auto fill = [&](Node rule, const char* field, double value) {
        if (rows_.number("PcbClassLayerProperty", rule, field) <= 0.)
            rows_.update("PcbClassLayerProperty", rule, {{field, value}});
    };
    for (std::size_t i = 0; i < head.classes.size(); ++i) {
        const auto net_class = head.classes[i].net_class;
        const auto properties = rows_.child(net_class, "LayProperties");
        if (!properties) continue;
        const auto rules = rows_.children(*properties, "LayProperty");
        if (i == 0 && !rules.empty()) {
            fill(rules.front(), "Width", width);
            fill(rules.front(), "Clearance", clearance);
        }
        if (rows_.integer("PcbNetClass", net_class, "Type") != 1) continue;
        for (const auto rule : rules) for (const auto& [field, value] : {std::pair{"Width", width},
                {"Clearance", clearance}, {"DifClearance", clearance}})
            fill(rule, field, value);
    }
}

DipDrcSettings DipInput::drc_settings(const DipPreamble& head, std::string_view kind) {
    const auto rules = rows_.append("PcbDesignRules", head.board, kind, {{"Name", text()}, {"CheckClearance", input_.boolean()},
        {"CheckSize", input_.boolean()}, {"CheckJumpers", input_.boolean()}, {"CheckCopperPours", input_.boolean()},
        {"CheckClassToClass", input_.boolean()}, {"CheckSilk", input_.boolean()}, {"CheckLength", input_.boolean()},
        {"AllLayers", input_.boolean()}});
    if (version_ < 45) rows_.update("PcbDesignRules", rules,
        {{"CheckKeepouts", false}, {"CheckSameNet", false}, {"CheckSameComponentPads", true}});
    if (version_ < 47) rows_.update("PcbDesignRules", rules,
        {{"CheckCourtyard", false}, {"SilkClearance", rows_.boolean("PcbDesignRules", rules, "CheckSilk") ? 0. : .45}});
    const auto uniform = rows_.boolean("PcbDesignRules", rules, "AllLayers");
    const auto read_count = [&](std::string_view label) {
        const auto count = input_.count(label);
        if (!uniform && count > head.layers.size())
            throw wire::ReadError(input_.position(), "design-rule rows exceed the copper stack");
        return count;
    };
    const auto clearances = rows_.append("PcbDrcLayerClearances", rules, "LayClearances");
    const auto clearance_rows = read_count("DRC clearance layers");
    std::vector<NamedValue> details;
    details.reserve(27);
    for (std::uint32_t i = 0; i < clearance_rows; ++i) {
        if (uniform && i != 0) {
            (void)input_.take(6 * 7 * wire::number_bytes);
            continue;
        }
        const auto row = rows_.append("PcbDrcLayerClearance", clearances, "LayClearance");
        if (!uniform) rows_.resolve(row, "Layer", head.layers[i].layer);
        if (version_ < 45) rows_.update("PcbDrcLayerClearance", row,
            {{"SameTraceToTrace", 0.}, {"SameSmdToVia", 0.}, {"SameSmdToPad", 0.}, {"SameSmdToSmd", 0.}});
        details.clear();
        for (const auto& line : drc_clearance_columns) for (const auto name : line) {
            const auto value = input_.number();
            if (!name.empty()) details.push_back({std::string(name), value});
        }
        (void)rows_.append("PcbDrcClearanceDetails", row, "ClearanceDetails", details);
    }
    const auto sizes = rows_.append("PcbDrcLayerSizes", rules, "LaySizes");
    const auto size_rows = read_count("DRC size layers");
    for (std::uint32_t i = 0; i < size_rows; ++i) {
        if (uniform && i != 0) {
            (void)input_.take(6 * wire::number_bytes);
            continue;
        }
        const auto row = rows_.append("PcbDrcLayerSize", sizes, "LaySize",
            {{"MinTrace", input_.number()}, {"MinDrill", input_.number()}, {"MinRing", input_.number()},
             {"MaxRing", input_.number()}, {"MaxPlatedHole", input_.number()}, {"MaxNonPlatedHole", input_.number()}});
        if (!uniform) rows_.resolve(row, "Layer", head.layers[i].layer);
    }
    return {rules, clearance_rows, size_rows};
}

void DipInput::pad_mask_states(std::optional<Node> pad, std::string_view type, bool extended) {
    const auto read = [&] { return extended ? integer() : std::int64_t{input_.boolean() ? 2 : 0}; };
    const auto top_mask = read(), bottom_mask = read(), top_paste = read(), bottom_paste = read();
    if (pad && (extended || version_ < 45)) rows_.update(type, *pad, {{"DisableTopMask", top_mask},
        {"DisableBottomMask", bottom_mask}, {"DisableTopPaste", top_paste}, {"DisableBottomPaste", bottom_paste}});
}

void DipInput::same_net_rules(const DipDrcSettings& profile) {
    rows_.update("PcbDesignRules", profile.rules, {{"CheckKeepouts", input_.boolean()},
        {"CheckSameNet", input_.boolean()}, {"CheckSameComponentPads", input_.boolean()}});
    const auto rows = rows_.children(*rows_.child(profile.rules, "LayClearances"), "LayClearance");
    for (const auto row : rows) rows_.update("PcbDrcLayerClearance", row,
        {{"SameTraceToTrace", input_.number()}, {"SameSmdToVia", input_.number()},
         {"SameSmdToPad", input_.number()}, {"SameSmdToSmd", input_.number()}});
    // A uniform profile stores its shared rule once in the current model.
    (void)input_.take((profile.clearance_rows - rows.size()) * 4 * wire::number_bytes);
}

void DipInput::mask_extensions(const DipSettings& settings, const DipPairRouting& routing,
    std::span<const DipPlacement> placements, std::span<const DipCachedDefinition> definitions) {
    if (version_ < 45) return;
    rows_.update("PcbSettings", settings.display,
        {{"SolderMaskSwell", input_.number()}, {"PasteMaskShrink", input_.number()}});
    same_net_rules(settings.checks);
    same_net_rules(routing.last_checks.value());
    for (const auto& placement : placements) for (const auto& slot : placement.pads)
        pad_mask_states(slot ? std::optional{slot->pad} : std::nullopt, "PcbPad", true);
    for (const auto& definition : definitions) for (const auto pad : definition.pads)
        pad_mask_states(pad, "LibraryPad", true);
}

void DipInput::grid_and_clearance(const DipSettings& settings, std::span<const DipPlacement> placements) {
    if (version_ < 46) return;
    const auto numerator = input_.number();
    const auto divisor = std::max<std::int32_t>(1, input_.integer());
    rows_.update("PcbSettings", settings.display, {{"GridSize", numerator / divisor}});
    for (const auto& placement : placements) {
        const auto clearance = input_.number();
        if (placement.component) rows_.update("PcbComponent", *placement.component, {{"PlacementClearance", clearance}});
    }
}

std::vector<DipCheckSlot> DipInput::check_results(const DipPreamble& head, Node drc) {
    const auto errors = rows_.append("PcbDesignErrors", head.board, "DesignErrors");
    std::vector<DipCheckSlot> slots;
    if (version_ <= 34) {
        rows_.update("PcbDesignRules", drc, {{"RealTimeMode", std::int64_t{0}}, {"DRCDone", false}});
        return slots;
    }
    rows_.update("PcbDesignRules", drc, {{"RealTimeMode", integer()}, {"DRCDone", input_.boolean()}});
    for (auto count = input_.count("design errors"); count; --count) {
        const auto enabled = input_.boolean();
        const auto x = input_.number(), y = input_.number(), value = input_.number(), rule = input_.number();
        const auto type = integer(), first = pcb_check_from_file(integer()), second = pcb_check_from_file(integer());
        std::array<DipCheckTarget, 2> ends;
        for (auto& end : ends) {
            end.object = integer();
            end.member = integer();
            end.point = integer();
        }
        for (auto& end : ends) end.extended = integer();
        std::optional<Node> error, mask;
        if (enabled) {
            error = rows_.append("PcbDesignError", errors, "DesignError", {{"Enabled", true},
                {"X", x}, {"Y", y}, {"Value", value}, {"Rule", rule}, {"Type", type}, {"RuleType", std::int64_t{-1}},
                {"ObjectType1", first}, {"ObjectType2", second}});
            mask = rows_.append("PcbErrorLayers", *error, "Layers");
        }
        const auto flags = input_.count("error layer flags");
        for (std::uint32_t i = 0; i < flags; ++i) {
            if (!input_.boolean() || !mask) continue;
            const auto layer = rows_.append("PcbErrorLayer", *mask, "Layer");
            if (i < head.layers.size()) rows_.resolve(layer, "Layer", head.layers[i].layer);
            else rows_.update("PcbErrorLayer", layer, {{"Layer", UnresolvedReference{{{"Index", std::int64_t{i}}}}}});
        }
        slots.push_back({error, ends});
    }
    return slots;
}

} // namespace diptrace::detail
