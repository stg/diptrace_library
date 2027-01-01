#include "pcb_dip_encoder.hpp"
#include "pcb_dip_wire.hpp"

#include <diptrace/detail/numeric.hpp>

#include <algorithm>

namespace diptrace::detail {
namespace {
Record child(const Record& owner, std::string_view kind) {
    return owner.valid() && owner.child_count(kind) ? owner.child(kind) : Record{};
}

double grid_size(const Record& display, double fallback) {
    return display.valid() ? optional_number(display, "GridSize", fallback) : fallback;
}
} // namespace

bool equal_pcb_drc_profiles(const Record& current, const Record& previous, const PcbOutputOrder& order) {
    if (!current.valid() || !previous.valid()) return false;
    const auto uniform = optional_boolean(current, "AllLayers", false);
    if (uniform != optional_boolean(previous, "AllLayers", false)
            || current.get("Name", std::u16string{}) != previous.get("Name", std::u16string{})
            || optional_number(current, "SilkClearance", 0.) != optional_number(previous, "SilkClearance", 0.)) return false;
    if (std::ranges::any_of(pcb_drc_check_flags, [&](auto field) {
            return optional_boolean(current, field, false) != optional_boolean(previous, field, false);
        })) return false;
    const auto same_rows = [&](std::string_view collection, std::string_view kind, std::span<const std::string_view> names) {
        const auto active = order.layer_rows(current, collection, kind, uniform);
        const auto saved = order.layer_rows(previous, collection, kind, uniform);
        return std::ranges::equal(active, saved, [&](const Record& left, const Record& right) {
            for (const auto name : names)
                if (optional_number(left, name, -1.) != optional_number(right, name, -1.)) return false;
            if (kind == "LayClearance") {
                const auto a = child(left, "ClearanceDetails"), b = child(right, "ClearanceDetails");
                for (const auto& column : drc_clearance_columns) for (const auto field : column)
                    if (!field.empty() && (a.valid() ? optional_number(a, field, -1.) : -1.)
                            != (b.valid() ? optional_number(b, field, -1.) : -1.)) return false;
            }
            return true;
        });
    };
    try {
        return same_rows("LayClearances", "LayClearance", pcb_drc_same_net_fields)
            && same_rows("LaySizes", "LaySize", pcb_drc_size_fields);
    } catch (const ReferenceError&) {
        return false;
    }
}

Record DipEncoder::last_drc_profile() const {
    const auto previous = child(board_, "LastDRC");
    return previous.valid() ? previous : child(board_, "DRC");
}

void DipEncoder::settings() {
    display_settings();
    routing_settings();
    initial_checks();
}

void DipEncoder::display_settings() {
    const auto settings = child(board_, "Settings"), sheet = child(board_, "SheetSettings");
    if (settings.valid() && (settings.has("GridSnap") || settings.has("AssemblyWidth")
            || settings.has("CompOutlineWidth") || settings.has("CourtyardWidth")))
        notices_.add("application-preferences", "DIP omits application grid snap and display stroke preferences.", settings,
            "The destination uses its application preferences.");
    if (optional_boolean(board_, "Selected", false))
        notices_.add("board-selection", "DIP omits board selection state.", board_, "The outline is retained.", Severity::info);
    const auto grid = grid_size(settings, options_.grid_size);
    out_.number(grid);
    flags(settings, {"GridEnabled"}, true);
    numbers(settings, {"YGridSize"}, grid);
    flags(settings, {"YGridIdentical", "OriginEnabled"}, true);
    if (settings.valid() && settings.has("AxisColor")) color(settings, "AxisColor");
    else out_.color(0x808080);
    flags(sheet, {"DisplayTitles", "DisplaySheet"});
    flags(settings, {"FlipTextAuto"}, true);
    flags(settings, {"AssyPads", "AssySilk", "AssyPatBorders"});
    out_.boolean(false);
    flags(settings, {"AssyBoardOutline"});
    integers(settings, {"JumperLayer", "LayerDisplayMode"});
    flags(settings, {"EditInactiveLayer"});
    numbers(settings, {"SilkLineWidth", "TableLineWidth", "TitlesLineWidth", "BoardOutlineWidth"}, options_.line_width);
    const auto stored = root_.text("Units");
    for (const auto& [unit, name] : {std::pair{LengthUnit::mm, u"mm"}, {LengthUnit::mil, u"mil"}, {LengthUnit::inch, u"inch"}})
        out_.boolean(options_.units ? *options_.units == unit : stored == name);
}

void DipEncoder::drc_profile(const Record& profile) {
    texts(profile, {"Name"});
    flags(profile, {"CheckClearance", "CheckSize", "CheckJumpers", "CheckCopperPours",
        "CheckClassToClass", "CheckSilk", "CheckLength", "AllLayers"});
    const bool uniform = profile.valid() && optional_boolean(profile, "AllLayers", false);
    const auto clearances = order_.layer_rows(profile, "LayClearances", "LayClearance", uniform);
    count(clearances.size());
    for (const auto& row : clearances) {
        const auto details = child(row, "ClearanceDetails");
        for (const auto& columns : drc_clearance_columns) for (const auto field : columns)
            out_.number(field.empty() || !details.valid() ? -1. : optional_number(details, field, -1.));
    }
    const auto sizes = order_.layer_rows(profile, "LaySizes", "LaySize", uniform);
    count(sizes.size());
    for (const auto& row : sizes)
        numbers(row, {"MinTrace", "MinDrill", "MinRing", "MaxRing", "MaxPlatedHole", "MaxNonPlatedHole"}, -1.);
}

void DipEncoder::routing_settings() {
    const auto routing = child(child(board_, "Settings"), "Routing");
    integers(routing, {"Router"});
    Record default_rule;
    if (!order_.classes().empty()) {
        const auto& current = order_.classes().front();
        const auto rows = order_.class_layer_rows(current);
        if (!rows.empty()) default_rule = rows.front();
    }
    // Keep the routing fallbacks consistent with the first emitted class rule.
    numbers(default_rule, {"Width", "Clearance"}, order_.classes().empty() ? 0. : -1.);
    numbers(routing, {"PadClearance", "BoardClearance", "ViaSize"});
    integers(routing, {"ViaApply"});
    numbers(routing, {"FanoutLength", "ViaHole"});
    const auto profile = child(board_, "DRC");
    drc_profile(profile);
    flags(profile, {"ShowList"});
    flags(child(board_, "ConnectivityCheck"), {"Traces", "Shapes", "CopperPours"}, true);
}

void DipEncoder::initial_checks() {
    const auto profile = child(board_, "DRC");
    integers(profile, {"RealTimeMode"});
    flags(profile, {"DRCDone"});
    const auto checks = pcb_children(board_, "DesignErrors", "DesignError");
    count(checks.size());
    for (const auto& check : checks) {
        flags(check, {"Enabled"}, true);
        numbers(check, {"X", "Y", "Value", "Rule"});
        integers(check, {"Type"});
        const std::array ends{pcb_check_output(check, true, order_, notices_, PcbCheckEncoding::binary),
                              pcb_check_output(check, false, order_, notices_, PcbCheckEncoding::binary)};
        for (const auto& end : ends) integer(end.type);
        for (const auto& end : ends) for (std::size_t i = 0; i < 3; ++i) integer(end.keys[i]);
        for (const auto& end : ends) integer(end.keys[3]);

        const auto mask = pcb_check_layer_mask(check, order_.layers().size(), notices_);
        count(mask.size());
        for (const bool present : mask) out_.boolean(present);
    }
}

void DipEncoder::check_qualifications() {
    for (const auto& check : pcb_children(board_, "DesignErrors", "DesignError")) {
        integers(check, {"RuleType", "RuleLay"}, -1);
        if (check.has("UnresolvedRuleLay")) {
            const auto index = check.integer("RuleLay");
            if (index >= 0 && static_cast<std::uint64_t>(index) < order_.layers().size())
                throw ReferenceError("DIP check rule layer would resolve to a different layer");
            notices_.add("unresolved-design-error-layer", "Retained the unavailable rule layer.", check,
                "Assign another layer to repair the saved choice.");
        }
        for (const std::string side : {"1", "2"}) {
            const auto name = "NetClass" + side;
            const auto selected = check.get(name);
            if (std::holds_alternative<UnresolvedReference>(selected)) {
                const auto index = check.integer("ObjectNetClass" + side);
                if (index >= 0 && static_cast<std::uint64_t>(index) < order_.classes().size())
                    throw ReferenceError("DIP check class selection would resolve to a different class");
                integer(index);
                notices_.add("unresolved-design-error-class", "Retained the unavailable check class.", check,
                    "Assign a class to repair the saved choice.");
            } else integer(order_.class_number(check.target(name)));
        }
    }
}

void DipEncoder::mask_settings() {
    const auto settings = child(board_, "Settings");
    if (!settings.valid() || !settings.has("SolderMaskSwell") || !settings.has("PasteMaskShrink"))
        notices_.add("pcb-mask-offset-defaults", "DIP supplies zero for absent global solder-mask or paste offsets.",
            settings.valid() ? settings : board_, "Explicit offsets take precedence.", Severity::info);
    numbers(settings, {"SolderMaskSwell", "PasteMaskShrink"});
    for (const auto& profile : {child(board_, "DRC"), last_drc_profile()}) {
        flags(profile, {"CheckKeepouts", "CheckSameNet", "CheckSameComponentPads"});
        const bool uniform = profile.valid() && optional_boolean(profile, "AllLayers", false);
        for (const auto& row : order_.layer_rows(profile, "LayClearances", "LayClearance", uniform))
            numbers(row, {"SameTraceToTrace", "SameSmdToVia", "SameSmdToPad", "SameSmdToSmd"});
    }
}

void DipEncoder::grid_settings() {
    const auto size = grid_size(child(board_, "Settings"), options_.grid_size);
    const auto divisor = size >= .000001 ? std::clamp(round_integral(1000. / size), 1., 100'000.) : 100'000.;
    out_.number(size * divisor);
    integer(static_cast<std::int64_t>(divisor));
    for (const auto& component : board_.child("Components").children("Component"))
        numbers(component, {"PlacementClearance"}, -1.);
}

void DipEncoder::display_extensions() {
    const auto display = child(board_, "Settings");
    const auto panel = child(display, "LayerPanel");
    const std::initializer_list<std::string_view> choices{"TopAssy", "TopMask", "TopPaste", "BotAssy", "BotMask", "BotPaste", "Board",
        "TopTerminals", "BotTerminals", "TopCourtyard", "BotCourtyard", "TopOutline", "BotOutline",
        "TopDimensions", "BotDimensions"};
    if (!panel.valid() || std::ranges::any_of(choices, [&](auto name) { return !panel.has(name); }))
        notices_.add("pcb-layer-visibility-defaults", "DIP marks unspecified built-in display layers visible.",
            panel.valid() ? panel : (display.valid() ? display : board_),
            "Explicit visibility settings take precedence.", Severity::info);
    flags(panel, choices, true);
    const auto layers = pcb_children(board_, "NonSignals", "NonSignal");
    std::size_t supplied = 0;
    for (const auto& layer : layers) if (layer.has("Visible")) {
        if (layer.ordinal() != supplied)
            throw ReferenceError("DIP custom-layer visibility requires choices for preceding layers");
        ++supplied;
    }
    count(supplied);
    for (std::size_t i = 0; i < supplied; ++i) flags(layers[i], {"Visible"});
    for (const auto& profile : {child(board_, "DRC"), last_drc_profile()}) {
        flags(profile, {"CheckCourtyard"});
        numbers(profile, {"SilkClearance"});
    }
    flags(display, {"ShowCompFiducials"}, true);
}

} // namespace diptrace::detail
