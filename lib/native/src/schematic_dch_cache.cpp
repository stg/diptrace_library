#include "schematic_dch_input.hpp"
#include "schematic_symbol_import.hpp"

#include <diptrace/detail/catalogue_codec.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <unordered_set>

namespace diptrace::detail {
namespace {
using Node = LibraryImport::Node;

constexpr int model_units_since = 31;
constexpr int classifications_since = 32;
constexpr int page_identity_since = 33;
constexpr int cache_since = 34;
constexpr std::size_t binary_integer_bytes = 3;
constexpr std::size_t verification_size = 7;

int symbol_quarter(double degrees) {
    auto fraction = std::fmod(degrees, 360.);
    if (fraction < 0.) fraction += 360.;
    fraction /= 90.;
    const auto low = static_cast<int>(fraction);
    const auto remainder = fraction - low;
    return (low + (remainder > .5 || (remainder == .5 && low % 2))) % 4;
}

geometry::Point library_coordinates(double x, double y, int quarter) {
    switch (quarter) {
    case 1: return {-y, x};
    case 2: return {-x, -y};
    case 3: return {y, -x};
    default: return {x, y};
    }
}

void copy_fields(LibraryImport& rows, std::vector<NamedValue>& target, std::string_view type,
                 Node source, std::initializer_list<std::string_view> names) {
    for (const auto name : names) target.push_back({std::string(name), rows.get(type, source, name)});
}

void unrotate_drawing(LibraryImport& rows, Node drawing, int quarter) {
    constexpr auto tau = 2. * std::numbers::pi;
    auto angle = std::fmod(rows.number("SymbolDrawing", drawing, "TextAngle") + ((4 - quarter) % 4) * tau / 4., tau);
    if (angle < 0.) angle += tau;
    rows.update("SymbolDrawing", drawing, {{"ShowPart", false}, {"TextAngle", angle}});
    if (!quarter) return;
    const auto points = rows.children(*rows.child(drawing, "Points_New"), "pt");
    const auto position = [&](Node point) {
        return library_coordinates(rows.number("Point", point, "X"), rows.number("Point", point, "Y"), quarter);
    };
    const auto kind = rows.integer("SymbolDrawing", drawing, "Type");
    if (kind >= 4 && kind <= 7 && points.size() == 2) {
        const auto a = position(points[0]), b = position(points[1]);
        rows.update("Point", points[0], {{"X", std::min(a.x, b.x)}, {"Y", std::min(a.y, b.y)}});
        rows.update("Point", points[1], {{"X", std::max(a.x, b.x)}, {"Y", std::max(a.y, b.y)}});
        return;
    }
    for (const auto point : points) {
        const auto [x, y] = position(point);
        rows.update("Point", point, {{"X", x}, {"Y", y}});
    }
}
}

void DchInput::early_extensions(const DchPreamble& head, std::span<const DchPlacedSymbol> symbols) {
    for (const auto& symbol : symbols) {
        const auto footprint = *rows_.child(symbol.part, "Pattern");
        const auto model = *rows_.child(footprint, "Model3D");
        rows_.update("Model3D", model, {{"Units", version_ >= model_units_since ? integer() : -1}});
        for (const auto pin : rows_.children(*rows_.child(symbol.part, "Pins"), "Pin"))
            rows_.update("Pin", pin, {{"NetName", version_ >= model_units_since ? text() : std::u16string{}}});
    }
    if (version_ >= classifications_since) {
        for (const auto& symbol : symbols) {
            footprint_classification(*rows_.child(symbol.part, "Pattern"));
            component_classification("Part", symbol.part);
        }
    }
    if (version_ >= page_identity_since) {
        for (const auto page : head.pages) rows_.update("Page", page, {{"PageHiddenId", integer()}});
        for (const auto& symbol : symbols) rows_.update("Part", symbol.part, {{"PageHiddenId", integer()}});
    }
}

void DchInput::classifications(Node owner, std::string_view kind) {
    read_classifications(input_, rows_, owner, kind, unicode_text());
}

void DchInput::footprint_classification(Node pattern) {
    rows_.update("Pattern", pattern, {{"Mounting", integer()}, {"Pattern_CategoryName", text()},
        {"Pattern_CategoryIndex", integer()}});
    classifications(pattern, "Pattern_CategoryTypes");
    read_possible_names(input_, rows_, pattern, unicode_text());
}

void DchInput::component_classification(std::string_view type, Node symbol) {
    rows_.update(type, symbol, {{"Manufacturer", text()}, {"Component_CategoryName", text()},
        {"Component_CategoryIndex", integer()}});
    classifications(symbol, "Component_CategoryTypes");
}

void DchInput::discard_obsolete_groups(std::size_t member_collections) {
    for (auto count = input_.count("obsolete cached groups"); count; --count) {
        (void)input_.boolean();
        (void)input_.integer();
        for (std::size_t i = 0; i != member_collections; ++i) {
            const auto members = input_.count("obsolete group members");
            (void)input_.take(static_cast<std::size_t>(members) * binary_integer_bytes);
        }
    }
}

void DchInput::cached_pins(Node symbol) {
    const auto pins = rows_.append("CachedPins", symbol, "Pins");
    for (auto count = input_.count("cached symbol pins"); count; --count) {
        (void)rows_.append("CachedPin", pins, "Pin", {
            {"Enabled", input_.boolean()}, {"Type", integer()}, {"Orientation", integer()}, {"Pad", integer()},
            {"X", input_.number()}, {"Y", input_.number()}, {"Length", input_.number()},
            {"Name", text()}, {"StringNumber", text()}, {"ShowName", input_.boolean()},
            {"PinNumXShift", input_.number()}, {"PinNumYShift", input_.number()},
            {"PinNameXShift", input_.number()}, {"PinNameYShift", input_.number()},
            {"ElectricType", integer()}, {"Locked", input_.boolean()}, {"ModelSig", text()},
            {"NameFontSize", integer()}, {"NameFontWidth", input_.number()}, {"NameFontScale", input_.number()},
            {"PinNameRotate", 0.}, {"PinNumRotate", 0.}});
    }
}

DchCachedDefinition DchInput::cached_definition(Node slot, DchFootprintOffsets* layout) {
    const auto definition = rows_.append("LibraryDefinition", slot, "Definition");
    const auto symbol = rows_.append("CachedPart", definition, "Part", {
        {"Enabled", input_.boolean()}, {"PartType", integer()}, {"PartName", text()}, {"ShowNumbers", integer()},
        {"Type", integer()}, {"HierarchyPage", integer()}, {"Number2", integer()}, {"Width", input_.number()}, {"Height", input_.number()},
        {"Name", text()}, {"RefDes", text()}, {"Value", text()}, {"LockProperties", input_.boolean()},
        {"Origin_X", 0.}, {"Origin_Y", 0.}, {"ModelType", std::int64_t{0}}, {"ModelString", u""},
        {"SubfolderIndex", std::int64_t{-1}}, {"Component_CategoryName", u""},
        {"Component_CategoryIndex", std::int64_t{-1}}, {"Verification", Tuple(verification_size, Value{false})}});
    auto footprint = footprint_parameters(definition, layout);
    rows_.update("CachedPart", symbol, {{"Origin_X", input_.number()}, {"Origin_Y", input_.number()}});
    default_pad_points(footprint.pattern);
    footprint_pads(footprint.pattern);
    footprint_graphics(footprint, layout);
    discard_obsolete_groups(3); // Pads, drawings and holes.
    footprint_user_fields(footprint.pattern);
    footprint_model(footprint.pattern);
    rows_.update("Model3D", *rows_.child(footprint.pattern, "Model3D"), {{"Units", integer()}});
    footprint_classification(footprint.pattern);

    cached_pins(symbol);
    bind_schematic_pin_pads(rows_, symbol, footprint.pattern, false, &recovered_pin_pads_, &unavailable_pin_pads_);
    symbol_drawings(symbol, false);
    discard_obsolete_groups(2); // Pins and drawings.
    const auto user_fields = rows_.append("ComponentUserFields", symbol, "UserFields");
    for (auto count = input_.count("cached symbol user fields"); count; --count)
        (void)rows_.append("ComponentUserField", user_fields, "UserField", {{"Name", text()}, {"Value", text()},
            {"Type", integer()}, {"Show", std::int64_t{0}}, {"Align", std::int64_t{0}}, {"Horz", std::int64_t{0}},
            {"Vert", std::int64_t{0}}, {"X", 0.}, {"Y", 0.}, {"Angle", 0.}});
    rows_.update("CachedPart", symbol, {{"ModelType", integer()}, {"ModelString", text()}});
    const auto body = rows_.append("ModelBody", symbol, "ModelBody");
    for (auto count = input_.count("cached model lines"); count; --count)
        (void)rows_.append("ModelLine", body, "Line", {{"Text", text()}});
    const auto folder = integer();
    Tuple verification(verification_size, Value{false});
    const auto count = input_.count("verification flags");
    for (std::size_t i = 0; i != count; ++i) {
        const auto flag = input_.boolean();
        if (i < verification.size()) verification[i] = flag;
    }
    rows_.update("CachedPart", symbol, {{"SubfolderIndex", folder}, {"Verification", std::move(verification)},
        {"Datasheet", text()}});
    component_classification("CachedPart", symbol);
    return {definition, symbol, std::move(footprint)};
}

std::vector<DchCachedDefinition> DchInput::library_cache(const DchPreamble& head, const Diagnostics& diagnostics) {
    if (version_ < cache_since) return {};
    const auto owner = head.schematic;
    read_project_library_settings(input_, rows_, owner, "Schematic");
    rows_.update("Schematic", owner, {{"DesignCache_Count", integer()}});
    const auto links = rows_.append("DesignCacheLinks", owner, "DesignCache_Links");
    for (auto count = input_.count("cache links"); count; --count)
        (void)rows_.append("DesignCacheLink", links, "Link", {{"Slot", integer()}});

    const auto cache = rows_.append("CacheLibrary", owner, "CacheLib");
    (void)read_categories(input_, rows_.assembler(), cache);
    read_cache_subfolders(input_, rows_, cache);
    const auto slots = rows_.append("Slots", cache, "Slots");
    struct Slot { Node node; bool occupied; };
    std::vector<Slot> paths;
    std::vector<DchCachedDefinition> definitions;
    for (auto count = input_.count("cache slots"); count; --count) {
        const auto offset = input_.position();
        const auto variants = input_.count("cache slot variants");
        if (!variants && version_ >= variable_paths_since)
            throw wire::ReadError(offset, "cache slot requires at least one definition");
        const auto slot = rows_.append("LibrarySlot", slots, "Slot", {{"LibPath", u""}});
        paths.push_back({slot, variants != 0});
        if (footprint_layouts_) footprint_layouts_->cache_slot_starts.push_back(footprint_layouts_->cached.size());
        for (auto remaining = variants; remaining; --remaining) {
            auto* layout = footprint_layouts_ ? &footprint_layouts_->cached.emplace_back() : nullptr;
            definitions.push_back(cached_definition(slot, layout));
        }
    }
    std::size_t unused_paths = 0;
    for (const auto slot : paths) {
        auto path = text();
        if (slot.occupied) rows_.update("LibrarySlot", slot.node, {{"LibPath", std::move(path)}});
        else if (!path.empty()) ++unused_paths;
    }
    if (unused_paths && diagnostics.report)
        diagnostics.report->notices.push_back({"unused-library-path", "dch",
            "Cleared unused paths on " + std::to_string(unused_paths) + " empty library slots.", {},
            "The empty slots remain; no definition owns these paths.",
            Severity::info, Operation::import_, diagnostics.file, diagnostics.label});
    return definitions;
}

void DchInput::synthesize_definition(Node slot, Node part) {
    auto& output = rows_.assembler();
    const auto definition = rows_.append("LibraryDefinition", slot, "Definition");
    const auto quarter = symbol_quarter(rows_.number("Part", part, "Angle"));
    const auto [x, y] = library_coordinates(rows_.number("Part", part, "Origin_X"), rows_.number("Part", part, "Origin_Y"), quarter);
    std::vector<NamedValue> fields{{"Origin_X", x}, {"Origin_Y", y}, {"Width", 0.}, {"Height", 0.},
        {"RefDes", library_refdes_prefix(std::get<std::u16string>(rows_.get("Part", part, "RefDes")))},
        {"SubfolderIndex", std::int64_t{-1}}, {"Datasheet", u""},
        {"Verification", Tuple(verification_size, Value{false})}};
    copy_fields(rows_, fields, "Part", part, {"Name", "Enabled", "PartType", "PartName", "ShowNumbers", "Type",
        "HierarchyPage", "Number2", "Value", "LockProperties", "ModelType", "ModelString", "Manufacturer",
        "Component_CategoryName", "Component_CategoryIndex"});
    const auto symbol = rows_.append("CachedPart", definition, "Part", fields);
    for (const auto kind : {"Component_CategoryTypes", "ModelBody"})
        (void)output.copy_subtree(*rows_.child(part, kind), symbol, kind);
    supplier(symbol, false);
    (void)rows_.append("LocalGroups", symbol, "Groups");
    const auto users = rows_.append("ComponentUserFields", symbol, "UserFields");
    for (const auto source : rows_.children(*rows_.child(part, "UserFields"), "UserField")) {
        fields.clear();
        copy_fields(rows_, fields, "ComponentUserField", source, {"Name", "Value", "Type"});
        (void)rows_.append("ComponentUserField", users, "UserField", fields);
    }

    const auto pattern = output.copy_subtree(*rows_.child(part, "Pattern"), definition, "Pattern");
    rows_.update("Model3D", *rows_.child(pattern, "Model3D"), {{"Model3DFile_Variable", u""}});
    const auto pads = rows_.children(*rows_.child(pattern, "Pads"), "Pad");
    const auto drawings = rows_.children(*rows_.child(pattern, "Shapes"), "Shape");
    if (!drawings.empty()) {
        rows_.update("PatternDrawing", drawings.front(), {{"Type", std::int64_t{0}}});
        if (drawings.size() > 1) rows_.update("PatternDrawing", drawings.back(), {{"Type", std::int64_t{0}}});
    }

    const auto pins = rows_.append("CachedPins", symbol, "Pins");
    for (const auto source : rows_.children(*rows_.child(part, "Pins"), "Pin")) {
        fields.clear();
        copy_fields(rows_, fields, "Pin", source, {"Enabled", "Locked", "ModelSig", "Type", "Length", "Name",
            "StringNumber", "ShowName", "PinNumXShift", "PinNumYShift", "PinNameXShift", "PinNameYShift",
            "ElectricType", "NameFontSize", "NameFontWidth", "NameFontScale", "PinNameRotate", "PinNumRotate"});
        fields.push_back({"GroupRef", rows_.get("Pin", source, "Group")});
        auto px = rows_.number("Pin", source, "X"), py = rows_.number("Pin", source, "Y");
        auto orientation = rows_.integer("Pin", source, "Orientation");
        if (rows_.boolean("Pin", source, "Enabled")) {
            const auto unrotated = library_coordinates(px, py, quarter);
            px = unrotated.x;
            py = unrotated.y;
            orientation = ((orientation % 4) + quarter + 4) % 4;
        }
        fields.insert(fields.end(), {{"X", px}, {"Y", py}, {"Orientation", orientation}});
        const auto selected = output.target_ordinal(source, rows_.field("Pin", "Pad"));
        if (!selected) fields.push_back({"Pad", rows_.get("Pin", source, "Pad")});
        const auto pin = rows_.append("CachedPin", pins, "Pin", fields);
        if (selected) rows_.resolve(pin, "Pad", pads.at(*selected));
    }
    const auto shapes = rows_.append("SymbolDrawings", symbol, "Shapes");
    for (const auto source : rows_.children(*rows_.child(part, "Shapes"), "Shape")) {
        if (!rows_.boolean("SymbolDrawing", source, "Enabled") || rows_.boolean("SymbolDrawing", source, "MarkingGenerated")) continue;
        unrotate_drawing(rows_, output.copy_subtree(source, shapes, "Shape"), quarter);
    }
    restore_cached_symbol_size(symbol);
}

void DchInput::modernize_cache(const DchPreamble& head, std::span<const DchPlacedSymbol> symbols) {
    if (version_ >= cache_since) return;
    const auto owner = head.schematic;
    initialize_project_library_settings(rows_, owner, "Schematic");
    const auto links = rows_.append("DesignCacheLinks", owner, "DesignCache_Links");
    const auto cache = rows_.append("CacheLibrary", owner, "CacheLib");
    (void)rows_.append("Categories", cache, "Categories");
    (void)rows_.append("Subfolders", cache, "Subfolders");
    const auto slots = rows_.append("Slots", cache, "Slots");
    std::unordered_map<std::u16string, std::optional<Node>> by_reference;
    std::unordered_set<std::u16string> names;
    std::int64_t count = 0;
    for (const auto& symbol : symbols) {
        const auto part = symbol.part;
        if (version_ < classifications_since) {
            const auto pattern = *rows_.child(part, "Pattern");
            (void)rows_.append("Classifications", pattern, "Pattern_CategoryTypes");
            (void)rows_.append("PossibleNames", pattern, "PossibleNames");
            (void)rows_.append("Classifications", part, "Component_CategoryTypes");
        }
        if (!rows_.boolean("Part", part, "Enabled")) continue;
        auto refdes = std::get<std::u16string>(rows_.get("Part", part, "RefDes"));
        // A later unassigned reference can contribute to an existing anonymous group,
        // but cannot seed a new cache entry after reference groups have been formed.
        if (refdes.empty() && !by_reference.empty() && !by_reference.contains(refdes)) continue;
        const auto [group, inserted] = by_reference.try_emplace(std::move(refdes));
        auto& slot = group->second;
        if (inserted && names.insert(std::get<std::u16string>(rows_.get("Part", part, "Name"))).second) {
            slot = rows_.append("LibrarySlot", slots, "Slot", {{"LibPath", u""}, {"VariablePath", u""}});
            (void)rows_.append("DesignCacheLink", links, "Link", {{"Slot", count++}});
        }
        if (slot) synthesize_definition(*slot, part);
    }
    rows_.update("Schematic", owner, {{"DesignCache_Count", count - 1}});
}

} // namespace diptrace::detail
