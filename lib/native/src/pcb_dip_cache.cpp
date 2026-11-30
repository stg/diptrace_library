#include "pcb_dip_input.hpp"
#include "pcb_import_frame.hpp"

#include <diptrace/detail/binary_footprint_input.hpp>
#include <diptrace/detail/catalogue_codec.hpp>
#include <diptrace/detail/symbol_model.hpp>
#include <algorithm>
#include <functional>
#include <numbers>
#include <unordered_map>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

std::optional<Node> saved_pad(std::span<const std::optional<Node>> pads, std::int64_t index) {
    return index >= 0 && static_cast<std::uint64_t>(index) < pads.size() ? pads[static_cast<std::size_t>(index)] : std::nullopt;
}

void skip_old_groups(wire::Reader& input, unsigned collections) {
    constexpr std::size_t integer_bytes = 3;
    for (auto count = input.count("obsolete cached groups"); count; --count) {
        (void)input.boolean();
        (void)input.integer();
        for (unsigned i = 0; i != collections; ++i)
            (void)input.take(static_cast<std::size_t>(input.count("obsolete group members")) * integer_bytes);
    }
}

void cache_user_fields(wire::Reader& input, LibraryImport& rows, Node owner, bool symbol) {
    const auto collection = rows.append(symbol ? "ComponentUserFields" : "UserFields", owner, "UserFields");
    for (auto count = input.count("cached user fields"); count; --count) {
        auto name = input.text(), value = input.text();
        const std::int64_t kind = input.integer();
        if (symbol) (void)rows.append("ComponentUserField", collection, "UserField", {{"Name", std::move(name)},
            {"Value", std::move(value)}, {"Type", kind}, {"Show", std::int64_t{0}}, {"Align", std::int64_t{0}},
            {"Horz", std::int64_t{0}}, {"Vert", std::int64_t{0}}, {"X", 0.}, {"Y", 0.}, {"Angle", 0.}});
        else (void)rows.append("UserField", collection, "UserField",
            {{"Name", std::move(name)}, {"Value", std::move(value)}, {"Type", kind}});
    }
}
} // namespace

DipCacheDirectory DipInput::begin_cache(const DipPreamble& head, const Diagnostics& diagnostics) {
    DipCacheDirectory directory{rows_.append("DesignCacheLinks", head.board, "DesignCache_Links"), {}};
    if (version_ <= 38) {
        initialize_project_library_settings(rows_, head.board, "Board");
        return directory;
    }
    read_project_library_settings(input_, rows_, head.board, "Board");
    const auto offset = input_.position();
    const auto last_active = integer();
    const auto saved_count = input_.count("cache links");
    if (last_active < -1 || last_active >= saved_count)
        throw wire::ReadError(offset, "design cache prefix must be -1 or an available link position");
    for (std::int64_t i = 0; i <= last_active; ++i) directory.active_keys.push_back(integer());
    constexpr std::size_t integer_bytes = 3;
    const auto unused_count = saved_count - directory.active_keys.size();
    (void)input_.take(unused_count * integer_bytes);
    if (unused_count && diagnostics.report) diagnostics.report->notices.push_back({"cache-selection-capacity", "dip",
        "Removed unused library-selection capacity rows.", {},
        "All owned definitions and active selection order remain. Capacity is generated on output.",
        Severity::info, Operation::import_, diagnostics.file, diagnostics.label});

    const auto cache = rows_.append("CacheLibrary", head.board, "CacheLib");
    (void)read_categories(input_, rows_.assembler(), cache);
    read_cache_subfolders(input_, rows_, cache);
    directory.slots = rows_.append("Slots", cache, "Slots");
    directory.saved_slots = input_.count("cache slots");
    return directory;
}

void DipInput::modernize_legacy_cache(const DipPreamble& head, const DipCacheDirectory& directory,
                                      std::span<const DipPlacement> placements, const Diagnostics& diagnostics) {
    if (version_ >= 39) return;
    struct Selection { Node component, pattern; std::size_t position; };
    std::unordered_map<std::u16string, std::size_t> by_name;
    std::vector<Selection> selected;
    for (std::size_t i = 0; i != placements.size(); ++i) {
        const auto& placement = placements[i];
        if (!placement.component || !placement.pattern || rows_.integer("PcbPattern", *placement.pattern, "Type") >= 14) continue;
        const Selection current{*placement.component, *placement.pattern, i};
        auto name = std::get<std::u16string>(rows_.get("PcbComponent", current.component, "Name"));
        if (name.empty()) {
            selected.push_back(current);
            continue;
        }
        const auto [entry, inserted] = by_name.try_emplace(std::move(name), selected.size());
        if (inserted) selected.push_back(current);
        else selected[entry->second] = current;
    }
    if (selected.empty()) return;

    const auto cache = rows_.append("CacheLibrary", head.board, "CacheLib");
    (void)rows_.append("Categories", cache, "Categories");
    (void)rows_.append("Subfolders", cache, "Subfolders");
    const auto slots = rows_.append("Slots", cache, "Slots");
    auto& assembly = rows_.assembler();
    const std::array types{
        assembly.copy_type("PcbPattern", "Pattern"),
        assembly.copy_type("PcbPads", "LibraryPads"),
        assembly.copy_type("PcbPad", "LibraryPad", {}, {"HideLayer", "BlindLayer", "CustomSpokes", "TeardropParams"}),
        assembly.copy_type("PcbPatternDrawings", "LibraryPatternDrawings"),
        assembly.copy_type("PcbPatternDrawing", "LibraryPatternDrawing"),
        assembly.copy_type("PcbHoles", "LibraryHoles"),
        assembly.copy_type("Hole", "LibraryHole"),
        assembly.copy_type("PcbPatternDimensions", "LibraryDimensions"),
        assembly.copy_type("PcbPatternDimension", "LibraryDimension"),
    };
    std::vector<std::pair<std::size_t, Node>> order;
    order.reserve(selected.size());
    for (const auto [component, pattern, position] : selected) {
        const auto slot = rows_.append("LibrarySlot", slots, "Slot", {{"LibPath", rows_.get("PcbComponent", component, "LibPath")},
            {"VariablePath", rows_.get("PcbComponent", component, "LibPath_Variable")}});
        order.emplace_back(position, slot);
        const auto definition = rows_.append("LibraryDefinition", slot, "Definition");
        const auto designator = std::get<std::u16string>(rows_.get("PcbComponent", component, "RefDes"));
        auto name = std::get<std::u16string>(rows_.get("PcbComponent", component, "Name"));
        if (name.empty()) name = std::get<std::u16string>(rows_.get("PcbPattern", pattern, "Name"));
        const auto symbol = rows_.append("CachedPart", definition, "Part", {{"Name", std::move(name)},
            {"RefDes", library_refdes_prefix(designator)}, {"Value", rows_.get("PcbComponent", component, "Value")},
            {"Enabled", false}, {"PartType", std::int64_t{0}}, {"PartName", u""}, {"ShowNumbers", std::int64_t{0}},
            {"Type", std::int64_t{0}}, {"Number1", std::int64_t{0}}, {"Number2", std::int64_t{0}}, {"LockProperties", false},
            {"Width", 0.}, {"Height", 0.}, {"Origin_X", 0.}, {"Origin_Y", 0.}, {"ModelType", std::int64_t{0}},
            {"ModelString", u""}, {"SubfolderIndex", std::int64_t{0}}, {"Component_CategoryName", u""},
            {"Component_CategoryIndex", std::int64_t{0}}, {"Manufacturer", u""}, {"Datasheet", u""},
            {"Verification", Tuple(7, Value{false})}});
        (void)rows_.append("LibraryPins", symbol, "Pins");
        (void)rows_.append("LibrarySymbolDrawings", symbol, "Shapes");
        (void)rows_.append("ComponentUserFields", symbol, "UserFields");
        (void)rows_.append("PcbLocalGroups", symbol, "Groups");
        (void)rows_.append("ModelBody", symbol, "ModelBody");
        (void)rows_.append("Classifications", symbol, "Component_CategoryTypes");
        (void)rows_.append("Suppliers", symbol, "Suppliers", {{"PartNumber", u""}, {"Manufacturer", u""},
            {"Pattern", u""}, {"Supplier", u""}, {"Currency", u""}});

        const auto footprint = assembly.copy_subtree(pattern, definition, "Pattern", types);
        const pcb_placement_frame::PhysicalRows geometry(rows_, footprint);
        if (rows_.boolean("PcbComponent", component, "BottomSide"))
            pcb_placement_frame::transform_footprint(rows_, footprint, geometry, {}, true, true,
                pcb_placement_frame::FootprintDomain::cached);
        if (!geometry.pads.empty()) rows_.resolve(slot, "PinDefinition", definition);
        (void)rows_.append("PcbLocalGroups", footprint, "Pattern_Groups");
        (void)rows_.append("UserFields", footprint, "UserFields");
        (void)rows_.append("LibraryInternalConnections", footprint, "InternalConnections");
    }
    // The most recently used component is first in the active selection list.
    std::ranges::sort(order, std::greater{}, &std::pair<std::size_t, Node>::first);
    for (const auto& [position, slot] : order) {
        (void)position;
        const auto link = rows_.append("DesignCacheLink", directory.links, "Link");
        rows_.resolve(link, "Slot", slot);
    }
    if (diagnostics.report) diagnostics.report->notices.push_back({"legacy-pcb-library-cache", "dip",
        "Rebuilt the footprint cache from placed components.", {}, "The original file did not supply a schematic symbol library.",
        Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
}

void DipInput::bind_cache_links(const DipCacheDirectory& directory, std::span<const LibraryImport::Node> slots) {
    for (const auto key : directory.active_keys) {
        const auto link = rows_.append("DesignCacheLink", directory.links, "Link");
        if (key >= 0 && static_cast<std::uint64_t>(key) < slots.size())
            rows_.resolve(link, "Slot", slots[static_cast<std::size_t>(key)]);
        else rows_.update("DesignCacheLink", link, {{"Slot", UnresolvedReference{{{"Index", key}}}}});
    }
}

std::vector<DipCachedDefinition> DipInput::cache_definitions(const DipCacheDirectory& directory) {
    if (!directory.slots) return {};
    std::vector<DipCachedDefinition> definitions;
    std::vector<Node> slots;
    slots.reserve(directory.saved_slots);
    for (auto remaining = directory.saved_slots; remaining; --remaining) {
        const auto slot = rows_.append("LibrarySlot", *directory.slots, "Slot", {{"LibPath", u""}});
        slots.push_back(slot);
        const auto first = definitions.size();
        for (auto variants = input_.count("cache slot variants"); variants; --variants)
            definitions.push_back(cached_definition(slot));
        if (first == definitions.size()) continue;
        const auto& primary = definitions[first].pads;
        if (std::ranges::none_of(primary, [](const auto& pad) { return pad.has_value(); })) continue;
        rows_.resolve(slot, "PinDefinition", definitions[first].definition);
        for (std::size_t i = first; i != definitions.size(); ++i) {
            const auto symbol = definitions[i].symbol;
            if (rows_.integer("CachedPart", symbol, "PartType") != 0) continue;
            for (const auto pin : rows_.children(*rows_.child(symbol, "Pins"), "Pin")) {
                if (!rows_.boolean("LibraryPin", pin, "Enabled")) continue;
                const auto index = rows_.integer("LibraryPin", pin, "Pad");
                if (index < 0) continue;
                if (const auto pad = saved_pad(primary, index)) rows_.resolve(pin, "Pad", *pad);
                else rows_.update("LibraryPin", pin, {{"Pad", UnresolvedReference{{{"Index", index}}}}});
            }
        }
    }
    for (const auto slot : slots) rows_.update("LibrarySlot", slot, {{"LibPath", text()}});
    bind_cache_links(directory, slots);
    return definitions;
}

DipCachedDefinition DipInput::cached_definition(Node slot) {
    const auto definition = rows_.append("LibraryDefinition", slot, "Definition");
    const auto symbol = rows_.append("CachedPart", definition, "Part",
        {{"Enabled", input_.boolean()}, {"PartType", integer()}, {"PartName", text()}, {"ShowNumbers", integer()},
         {"Type", integer()}, {"Number1", integer()}, {"Number2", integer()}, {"Width", input_.number()},
         {"Height", input_.number()}, {"Name", text()}, {"RefDes", text()}, {"Value", text()}, {"LockProperties", input_.boolean()},
         {"Origin_X", 0.}, {"Origin_Y", 0.}, {"ModelType", std::int64_t{0}}, {"ModelString", u""},
         {"SubfolderIndex", std::int64_t{-1}}, {"Verification", Tuple(7, Value{false})},
         {"Component_CategoryName", u""}, {"Component_CategoryIndex", std::int64_t{-1}}});
    std::vector<std::pair<std::int64_t, std::int64_t>> connections;
    for (auto count = input_.count("cached internal connections"); count; --count)
        connections.push_back({integer(), integer()});
    const auto pattern = rows_.append("Pattern", definition, "Pattern", {{"Type", integer()},
        {"VariableParameter1", input_.boolean()}, {"VariableParameter2", input_.boolean()},
        {"VariableParameter3", input_.boolean()}, {"VariableParameter4", input_.boolean()},
        {"Number1", integer()}, {"Number2", integer()}, {"Spacing1", input_.number()}, {"Spacing2", input_.number()},
        {"VariableParameter5", input_.boolean()}, {"Spacing3", input_.number()}, {"LockProperties", input_.boolean()},
        {"PatternOrientation", integer()}, {"Width", input_.number()}, {"Height", input_.number()},
        {"PadWidth", input_.number()}, {"PadHeight", input_.number()}, {"PadShape", integer()},
        {"SurfacePad", input_.boolean()}, {"PadHole", input_.number()}, {"PadHoleH", input_.number()},
        {"PadHoleType", integer()}, {"Name", text()}, {"OriginX", input_.number()}, {"OriginY", input_.number()},
        {"Pattern_CategoryName", u""}, {"Pattern_CategoryIndex", std::int64_t{-1}}});
    rows_.update("CachedPart", symbol, {{"Origin_X", input_.number()}, {"Origin_Y", input_.number()}});
    const auto points = rows_.append("Points", pattern, "PadPoints");
    for (auto count = input_.count("cached default pad points"); count; --count)
        (void)rows_.append("Point", points, "pt", {{"X", input_.number()}, {"Y", input_.number()}});
    auto pads = cached_pads(pattern);
    const auto internal = rows_.append("LibraryInternalConnections", pattern, "InternalConnections");
    for (const auto& [first, second] : connections) {
        const auto a = saved_pad(pads, first), b = saved_pad(pads, second);
        if (!a || !b) throw wire::ReadError(input_.position(), "unresolved cached internal connection pad");
        const auto pair = rows_.append("PcbInternalConnectionDefinition", internal, "IntCon");
        rows_.resolve(pair, "Pad1", *a);
        rows_.resolve(pair, "Pad2", *b);
    }
    const geometry::Point size{rows_.number("Pattern", pattern, "Width"), rows_.number("Pattern", pattern, "Height")};
    auto drawings = footprint_drawings(pattern, size, false, true);
    auto holes = footprint_holes(pattern, true);
    auto dimensions = footprint_dimensions(pattern, true);
    skip_old_groups(input_, 3);
    cache_user_fields(input_, rows_, pattern, false);
    placed_model(pattern);
    rows_.update("Model3D", *rows_.child(pattern, "Model3D"), {{"Units", integer()}});
    rows_.update("Pattern", pattern, {{"Mounting", integer()}, {"Pattern_CategoryName", text()}, {"Pattern_CategoryIndex", integer()}});
    read_classifications(input_, rows_, pattern, "Pattern_CategoryTypes", true);
    read_possible_names(input_, rows_, pattern, true);

    cached_pins(symbol);
    cached_symbol_drawings(symbol);
    skip_old_groups(input_, 2);
    cache_user_fields(input_, rows_, symbol, true);
    rows_.update("CachedPart", symbol, {{"ModelType", integer()}, {"ModelString", text()}});
    const auto body = rows_.append("ModelBody", symbol, "ModelBody");
    for (auto count = input_.count("cached model lines"); count; --count)
        (void)rows_.append("ModelLine", body, "Line", {{"Text", text()}});
    const auto folder = integer();
    Tuple verification(7, Value{false});
    const auto flags = input_.count("cached verification flags");
    for (std::uint32_t i = 0; i < flags; ++i) {
        const auto value = input_.boolean();
        if (i < verification.size()) verification[i] = value;
    }
    rows_.update("CachedPart", symbol, {{"SubfolderIndex", folder}, {"Verification", std::move(verification)},
        {"Datasheet", text()}, {"Manufacturer", text()}, {"Component_CategoryName", text()}, {"Component_CategoryIndex", integer()}});
    read_classifications(input_, rows_, symbol, "Component_CategoryTypes", true);
    return {definition, symbol, pattern, std::move(pads), std::move(holes), std::move(drawings), std::move(dimensions)};
}

std::vector<std::optional<Node>> DipInput::cached_pads(Node pattern) {
    const auto pads = rows_.append("LibraryPads", pattern, "Pads");
    const auto count = input_.count("cached pads");
    std::vector<std::optional<Node>> result(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto inverted = input_.boolean();
        const auto marker = integer();
        const auto x = input_.number(), y = input_.number();
        auto label = text(), name = text();
        auto& pad = result[i];
        if (i > 0 && i + 1 < count && marker == i) pad = rows_.append("LibraryPad", pads, "Pad",
            {{"StringNumber", std::move(label)}, {"Name", std::move(name)}, {"X", x}, {"Y", y},
             {"PadAngle", inverted ? std::numbers::pi / 2. : 0.}});
        (void)read_binary_pad_geometry(input_, rows_, pad, "LibraryPad", false, false);
        const auto locked = input_.boolean(), sided = input_.boolean();
        pad_mask_states(pad, "LibraryPad", false);
        const auto swell = input_.number(), shrink = input_.number();
        if (pad) rows_.update("LibraryPad", *pad, {{"Locked", locked}, {"Sided", sided},
            {"CustomSwell_New", swell}, {"CustomShrink_New", shrink}});
    }
    return result;
}

void DipInput::cached_pins(Node symbol) {
    const auto pins = rows_.append("LibraryPins", symbol, "Pins");
    for (auto count = input_.count("cached symbol pins"); count; --count)
        (void)rows_.append("LibraryPin", pins, "Pin", {{"Enabled", input_.boolean()}, {"Type", integer()},
            {"Orientation", integer()}, {"Pad", integer()}, {"X", input_.number()}, {"Y", input_.number()},
            {"Length", input_.number()}, {"Name", text()}, {"StringNumber", text()}, {"ShowName", input_.boolean()},
            {"PinNumXShift", input_.number()}, {"PinNumYShift", input_.number()}, {"PinNameXShift", input_.number()},
            {"PinNameYShift", input_.number()}, {"ElectricType", integer()}, {"Locked", input_.boolean()},
            {"ModelSig", text()}, {"NameFontSize", integer()}, {"NameFontWidth", input_.number()}, {"NameFontScale", input_.number()},
            {"PinNameRotate", std::int64_t{0}}, {"PinNumRotate", std::int64_t{0}}});
}

void DipInput::cached_symbol_drawings(Node symbol) {
    const auto collection = rows_.append("LibrarySymbolDrawings", symbol, "Shapes");
    const bool legacy = version_ < 47;
    std::vector<geometry::Point> coordinates;
    for (auto count = input_.count("cached symbol drawings"); count; --count) {
        const auto enabled = input_.boolean();
        const auto orientation = integer();
        auto type = integer();
        const auto size = integer(), ink = color(), font_type = integer();
        auto font = text(), line = text();
        const auto pen = input_.number();
        coordinates.clear();
        for (auto points = input_.count("cached symbol drawing points"); points; --points)
            coordinates.push_back({input_.number(), input_.number()});
        if (legacy) expand_legacy_symbol_drawing(type, coordinates, orientation);
        const auto drawing = rows_.append("LibrarySymbolDrawing", collection, "Shape", {{"Enabled", enabled},
            {"Type", type}, {"FontSize", size}, {"FontColor", ink}, {"FontType", font_type}, {"FontName", std::move(font)},
            {"PenWidth", pen}, {"Locked", input_.boolean()}, {"VectorFont", input_.boolean()}, {"FontWidth", input_.number()},
            {"FontScale", input_.number()}, {"ShowPart", false}, {"MarkingGenerated", false},
            {"TextAngle", legacy ? static_cast<double>(orientation) * std::numbers::pi / 2. : 0.},
            {"TextHorz", std::int64_t{-1}}, {"TextVert", std::int64_t{-1}}, {"TextAlign", std::int64_t{-1}}, {"LineSpacing", 1.2}});
        const auto points = rows_.append("Points", drawing, "Points_New");
        for (const auto point : coordinates)
            (void)rows_.append("Point", points, "pt", {{"X", point.x}, {"Y", point.y}});
        const auto lines = rows_.append("TextLines", drawing, "TextLine");
        if (legacy) (void)rows_.append("TextLine", lines, "pt", {{"Text", std::move(line)}});
    }
}

} // namespace diptrace::detail
