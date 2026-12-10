#include "pcb_xml_encoder.hpp"
#include "pcb_cached_group.hpp"
#include "pcb_static_via.hpp"
#include "pcb_import_placement.hpp"
#include "xml_catalog_output.hpp"
#include "xml_footprint_output.hpp"

#include <diptrace/detail/footprint_model.hpp>

#include <algorithm>

namespace diptrace::detail {
namespace {
#include "generated/symbol_xml_vocabulary.inc"

struct PhysicalTemplate {
    Record pattern;
    std::size_t index;
    std::string style;
    XmlFootprintKeys keys;
    std::optional<std::size_t> placement{};
};

class LibraryOutput : public XmlFootprintOutput {
public:
    LibraryOutput(xml::Writer& out, std::string_view version, bool current, bool pad_links, const xml::OutputContext& context)
        : XmlFootprintOutput({version, current, pad_links, current}, context, "dipxml", out) {}
    using XmlFootprintOutput::include_pcb_cache;
    using XmlFootprintOutput::include_pcb_placement;
    using XmlFootprintOutput::include_named_pad_style;
    using XmlFootprintOutput::footprint;
    using XmlFootprintOutput::pad_styles;

    void slot(const Record&, std::span<const PhysicalTemplate>, std::span<const std::optional<std::size_t>>,
              const XmlCatalogueOutput&);

private:
    bool active_symbol_record(const Record&);
    std::int64_t group_key(const Record&, std::span<const std::int64_t>);
    std::int64_t pin_key(const Record&, const PhysicalTemplate* primary);
    void part(const Record&, const Record& slot, const Record& definition, const PhysicalTemplate*,
              const PhysicalTemplate* primary, const XmlCatalogueOutput&);
};

bool LibraryOutput::active_symbol_record(const Record& row) {
    if (row.boolean("Enabled")) return true;
    notices.add("inactive-library-records", "DIPXML omits inactive symbol content.", row,
        "The source record remains editable.");
    return false;
}

std::int64_t LibraryOutput::group_key(const Record& row, std::span<const std::int64_t> keys) {
    if (const auto key = xml_missing_key(row.get("Group"))) {
        if (empty_cached_symbol_group(true, keys.size(), *key))
            notices.add("empty-cached-symbol-group", "Retained group zero for a symbol with no groups.", row,
                "No group assignment is required.", Severity::info);
        else notices.add("unresolved-local-reference", "DIPXML retains an unavailable symbol group.", row,
            "Generated group keys avoid the unavailable selection.");
    }
    return xml_selection(row, "Group", keys);
}

std::int64_t LibraryOutput::pin_key(const Record& pin, const PhysicalTemplate* primary) {
    const auto selection = pin.get("Pad");
    if (const auto* target = std::get_if<Record>(&selection)) {
        if (!primary || target->ordinal() >= primary->keys.objects[0].size())
            throw ReferenceError("DIPXML pin has no key in its primary footprint at " + pin.path());
        return primary->keys.objects[0][target->ordinal()];
    }
    if (const auto key = xml_missing_key(selection); key && *key > 0) {
        notices.add("unresolved-cached-pin", "DIPXML records the unavailable cached pin selector.", pin,
            "Current pad keys avoid the missing selector. The editor clears the assignment on reopen.");
        return *key;
    }
    if (std::holds_alternative<UnresolvedReference>(selection)) {
        notices.add("unresolved-cached-pin", "DIPXML cannot use this unavailable pin selector.", pin,
            "The pin remains unassigned.");
        return -1;
    }
    return pin.integer("Number");
}

void LibraryOutput::part(const Record& part, const Record& slot, const Record& definition,
        const PhysicalTemplate* physical, const PhysicalTemplate* primary, const XmlCatalogueOutput& catalogue) {
    if (!part.boolean("Enabled"))
        notices.add("inactive-library-state", "DIPXML imports the symbol definition as enabled.", part,
            "The destination carries the symbol data.");
    const auto verification = std::get<Tuple>(part.get("Verification", Tuple{}));
    if (std::ranges::any_of(verification, [](const auto& value) { return std::get<bool>(value); }))
        notices.add("symbol-verification", "DIPXML omits saved symbol verification states.", part,
            "Verification can be repeated in the editor.");
    out.begin("Part");
    if (!part.text("RefDes").empty()) attr(part, "RefDes");
    out.attribute("PartType", xml_label(part.integer("PartType"), part_types));
    if (const auto value = part.integer("ShowNumbers"); value > 0) out.attribute("ShowNumbers", xml_label(value, show));
    out.attribute("Type", xml_label(part.integer("Type"), symbol_types));
    attr(part, "Int1", "Number1"); attr(part, "Int2", "Number2");
    for (const auto name : {"Width", "Height"}) out.attribute(name, scale.from_shared(part.number(name)));
    attr(part, "LockTypeChange", "LockProperties");
    if (optional_integer(part, "SubfolderIndex", -1) >= 0) attr(part, "SubFolderIndex", "SubfolderIndex");
    optional_text(part, "Name"); field(part, "PartName"); optional_text(part, "Value");
    out.begin("Origin"); point({part.number("Origin_X"), part.number("Origin_Y")}); out.end();
    optional_text(part, "Datasheet");
    symbol_simulation(part);
    optional_text(part, "Manufacturer");
    catalogue.reference(out, part);
    if (part.child_count("Suppliers")) {
        const auto supplier = part.child("Suppliers");
        report_supplier_omissions(notices, supplier);
        constexpr std::string_view fields[]{"PartNumber", "Manufacturer", "Pattern", "Supplier", "Currency"};
        if (std::ranges::any_of(fields, [&](auto name) { return !supplier.text(name).empty(); })) {
            out.begin("Suppliers");
            for (const auto name : fields) optional_text(supplier, name);
            out.end();
        }
    }

    const auto pins = pcb_children(part, "Pins", "Pin"), drawings = pcb_children(part, "Shapes", "Shape");
    const auto groups = pcb_children(part, "Groups", "pt");
    std::unordered_set<std::int64_t> reserved;
    for (const auto& records : {std::span<const Record>{pins}, std::span<const Record>{drawings}})
        for (const auto& row : records) if (const auto key = xml_missing_key(row.get("Group")); key && *key >= 0) reserved.insert(*key);
    const auto allocated = xml_keys(std::ranges::count_if(groups, [](const Record& group) { return group.boolean("Enabled"); }), 0, reserved);
    std::vector<std::int64_t> keys(groups.size(), -1);
    std::size_t active = 0;
    for (const auto& group : groups) if (group.boolean("Enabled")) keys[group.ordinal()] = allocated[active++];
    out.begin("Pins");
    for (const auto& pin : pins) if (active_symbol_record(pin))
        symbol_pin(pin, {}, pin_key(pin, primary), group_key(pin, keys), pin.text("Name"));
    out.end();
    out.begin("Shapes");
    for (const auto& drawing : drawings) if (active_symbol_record(drawing)) {
        if (optional_boolean(drawing, "ShowPart", false) || optional_boolean(drawing, "MarkingGenerated", false))
            notices.add("cached-drawing-flags", "DIPXML omits symbol-drawing visibility and generation flags.", drawing,
                "The drawing retains its geometry and text.");
        symbol_drawing(drawing, {}, group_key(drawing, keys));
    }
    out.end();
    if (!allocated.empty()) {
        out.begin("Groups");
        for (const auto& group : groups) if (const auto key = keys[group.ordinal()]; key >= 0) {
            out.begin("Item"); out.attribute("Id", key); point({group.number("X"), group.number("Y")}); out.end();
        }
        out.end();
    }
    if (active != groups.size())
        notices.add("local-group-normalization", "DIPXML omits inactive local groups.", part,
            "Active group geometry and membership remain.", Severity::info);

    user_fields(part);
    if (physical) {
        out.begin("Pattern"); out.attribute("Style", physical->style); out.end();
        const auto connections = pcb_children(definition.child("Pattern"), "InternalConnections", "IntCon");
        if (!connections.empty()) {
            out.begin("InternalConnections");
            for (const auto& pair : connections) {
                out.begin("IntCon");
                out.attribute("X", xml_selection(pair, "Pad1", physical->keys.objects[0]));
                out.attribute("Y", xml_selection(pair, "Pad2", physical->keys.objects[0]));
                out.end();
            }
            out.end();
        }
    }
    out.begin("LibPath");
    field(slot, "Path", "LibPath"); field(slot, "Var", "VariablePath");
    out.end();
    out.end();
}

void LibraryOutput::slot(const Record& slot, std::span<const PhysicalTemplate> templates,
        std::span<const std::optional<std::size_t>> physical, const XmlCatalogueOutput& catalogue) {
    const auto definitions = pcb_cache_definitions_for_output(slot, notices);
    const auto declared = [&](std::size_t i) { return physical[i] ? &templates[*physical[i]] : nullptr; };
    const auto* primary = definitions.empty() ? nullptr : declared(definitions.front().ordinal());
    if (definitions.empty() && (!slot.text("LibPath").empty() || slot.get("VariablePath", u"") != Value{u""}))
        notices.add("empty-library-path", "DIPXML omits paths on a slot without definitions.", slot,
            "The empty slot remains available.");
    if (slot.get("Model3DFile_Variable", u"") != Value{u""})
        notices.add("unattached-model-path", "DIPXML omits a path without an owning 3D definition.", slot,
            "Physical definitions keep their own model paths.");
    out.begin("Component");
    out.attribute("ComponentStyle", "Component" + std::to_string(slot.ordinal()));
    for (const auto& definition : definitions)
        part(definition.child("Part"), slot, definition, declared(definition.ordinal()), primary, catalogue);
    out.end();
}

geometry::Point placement_shift(const Record& pattern, std::int64_t kind, bool fiducials) {
    // The receiving editor centers the new template on its first physical
    // envelope. Compensate the placement for that translation, so its pads,
    // origin and fixed markings keep their board positions after an edit.
    if (kind == static_via_type) return {};
    std::optional<geometry::Bounds> body;
    for (const auto name : {"Pads", "Shapes", "Holes"}) if (pattern.child_count(name)) {
        for (const auto& row : pattern.child(name).children()) {
            if (row.kind() == "Pad") {
                if ((!fiducials && kind != 20 && row.integer("PadShape_New") == 20)
                        || std::holds_alternative<Null>(row.get("PadWidth_New")) ||
                           std::holds_alternative<Null>(row.get("PadHeight_New"))) continue;
            }
            if (row.kind() == "Hole" && !row.boolean("Enabled")) continue;
            if (const auto bounds = footprint_object_bounds(row)) body = body ? body->united(*bounds) : *bounds;
        }
    }
    return body ? body->center() : geometry::Point{};
}

} // namespace

void PcbXmlEncoder::library_catalogues() {
    const auto cache = board_.child_count("CacheLib") ? board_.child("CacheLib") : Record{};
    const xml::OutputContext context{.units = units_.unit(), .diagnostics = options_diagnostics_};
    LibraryOutput stream(out_, name_, current(), !initial_profile(), context);
    XmlCatalogueOutput symbols(false), patterns(true);
    if (cache.valid() && cache.child_count("Categories")) symbols.seed(cache.child("Categories"));
    if (cache.valid() && cache.child_count("PatternCategories")) patterns.seed(cache.child("PatternCategories"));
    for (const auto& style : pcb_children(cache, "PadStyles", "PadStyle")) stream.include_named_pad_style(style);
    std::vector<PhysicalTemplate> templates;
    for (const auto& pattern : pcb_children(cache, "Patterns", "Pattern")) {
        if (!pcb_children(pattern, "InternalConnections", "IntCon").empty())
            throw ReferenceError("DIPXML requires an owning symbol for internal footprint connections at " + pattern.path());
        const auto index = stream.include_pcb_cache(pattern);
        templates.push_back({pattern, index, "CacheFootprint" + std::to_string(pattern.ordinal()),
            XmlFootprintKeys(pattern, {}, XmlFootprintScope::pcb_cache)});
    }
    const auto slots = pcb_children(cache, "Slots", "Slot");
    std::vector<Record> parts;
    std::vector<std::vector<std::optional<std::size_t>>> definitions;
    definitions.reserve(slots.size());
    for (const auto& slot : slots) {
        auto& physical = definitions.emplace_back();
        const auto variants = slot.children("Definition");
        if (variants.empty()) continue;
        const auto primary = slot.target("PinDefinition").value_or(variants.front());
        std::unordered_set<std::int64_t> reserved;
        for (const auto& definition : variants) {
            if (!definition.child_count("Part"))
                throw ReferenceError("DIPXML requires a cached symbol for a physical variant at " + definition.path());
            const auto part = definition.child("Part");
            parts.push_back(part);
            if (part.integer("PartType") == 0)
                for (const auto& pin : pcb_children(part, "Pins", "Pin")) if (pin.boolean("Enabled"))
                    if (const auto key = xml_missing_key(pin.get("Pad")); key && *key > 0) reserved.insert(*key);
        }
        for (const auto& definition : variants) {
            if (!definition.child_count("Pattern")) {
                physical.push_back(std::nullopt);
                continue;
            }
            const auto pattern = definition.child("Pattern");
            const auto index = stream.include_pcb_cache(pattern);
            physical.push_back(templates.size());
            templates.push_back({pattern, index, "SymbolFootprint" + std::to_string(index),
                XmlFootprintKeys(pattern, definition == primary ? std::move(reserved) : std::unordered_set<std::int64_t>{},
                                 XmlFootprintScope::pcb_cache)});
        }
    }
    const auto links = pcb_children(board_, "DesignCache_Links", "Link");
    const auto count = optional_integer(board_, "DesignCache_Count", -1);
    if (count < -1 || (count >= 0 && static_cast<std::uint64_t>(count) >= links.size()))
        throw ReferenceError("DIPXML cache count must select an active link prefix");
    if (static_cast<std::uint64_t>(count + 1) != slots.size() || links.size() != slots.size()
            || !std::ranges::equal(links, slots, [](const Record& link, const Record& slot) { return link.target("Slot") == slot; }))
        notices_.add("library-cache-selection", "DIPXML rebuilds the active cache selection from its component definitions.", board_,
            "All owned definitions remain available.", Severity::info);
    const auto components = board_.child("Components").children("Component");
    placements_.reserve(components.size());
    const auto settings = board_.child_count("Settings") ? board_.child("Settings") : Record{};
    const bool fiducials = !settings.valid() || optional_boolean(settings, "ShowCompFiducials", true);
    for (const auto& component : components) {
        const auto kind = project_pcb_placement_kind(component, notices_);
        if (implicit_placement(component, kind)) {
            placements_.push_back({kind, {}, {std::vector<std::int64_t>{1}, {}, {}}, {}});
            continue;
        }
        const auto pattern = component.child("Pattern");
        XmlFootprintKeys keys(pattern, {}, XmlFootprintScope::pcb_placement);
        const auto index = stream.include_pcb_placement(pattern, optional_boolean(component, "BottomSide", false));
        auto style = "BoardFootprint" + std::to_string(component.ordinal());
        placements_.push_back({kind, style, {}, placement_shift(pattern, kind, fiducials)});
        templates.push_back({pattern, index, std::move(style), std::move(keys), component.ordinal()});
    }
    if (!cache.valid() && templates.empty()) return;
    for (const auto& part : parts) symbols.reserve(part);
    for (const auto& item : templates) patterns.reserve(item.pattern);
    for (const auto& part : parts) symbols.include(part);
    for (const auto& item : templates) patterns.include(item.pattern);
    const auto library = [&](std::string_view type) {
        out_.begin("Library");
        out_.attribute("Type", type);
        out_.attribute("Version", name_);
        out_.attribute("Units", unit_name(units_.unit()));
    };
    library("DipTrace-ComponentLibrary");
    symbols.write(out_);
    if (const auto folders = pcb_children(cache, "Subfolders", "Folder"); !folders.empty()) {
        out_.begin("SubFolders");
        for (const auto& folder : folders) copy(folder, "Item", "Name");
        out_.end();
    }
    library("DipTrace-PatternLibrary");
    patterns.write(out_);
    stream.pad_styles();
    out_.begin("Patterns");
    for (auto& item : templates) {
        stream.footprint(item.index, item.keys, item.style, &patterns);
        if (item.placement) placements_[*item.placement].members = std::move(item.keys.objects);
    }
    out_.end();
    out_.end();
    out_.begin("Components");
    for (const auto& slot : slots) stream.slot(slot, templates, definitions[slot.ordinal()], symbols);
    out_.end();
    out_.end();
}

void PcbXmlEncoder::length_policy(const Record& policy, std::string_view tag, bool class_policy) {
    std::optional<Record> selected;
    auto results = policy;
    if (class_policy) {
        selected = policy;
        results = policy.child_count("LengthResults") ? policy.child("LengthResults") : Record{};
    } else if (tag == "MainLengthRule") selected = policy.target("Class");
    out_.begin(tag);
    out_.attribute("Type", selected ? "By NetClass" : "By User");
    out_.attribute("NetClass", order_.class_number(selected));
    if (const auto fixed = optional_number(policy, "FixedLength", -1.); fixed != -1.)
        out_.attribute("FixedLength", units_.from_shared(fixed));
    out_.attribute("Delta", units_.from_shared(optional_number(policy, class_policy ? "LengthDelta" : "Delta", 7.62)));
    out_.attribute("AnyError", results.valid() && results.boolean("AnyError"));
    scalar("Name", policy.get("Name", u""));
    out_.begin("Rules");
    for (const auto& row : pcb_children(results, "Rules", "Rule")) {
        out_.begin("Rule");
        out_.attribute("NetId", row.integer("NetId"));
        pad_endpoints(row);
        out_.attribute("Length", units_.from_shared(optional_number(row, "Length", 0.)));
        out_.attribute("Error", optional_boolean(row, "Error", false));
        out_.end();
    }
    out_.end();
    out_.end();
}

void PcbXmlEncoder::length_rules() {
    for (const auto& net_class : order_.classes())
        if (net_class.child_count("LengthResults") && !optional_boolean(net_class, "CheckLength", false))
            throw std::invalid_argument("DIPXML requires active length checks for class results at " + net_class.path());
    if (board_.child_count("MainLengthRule"))
        length_policy(board_.child("MainLengthRule"), "MainLengthRule");
    const auto policies = pcb_children(board_, "LengthRules", "LengthRule");
    if (policies.empty() && order_.length_classes().empty()) return;
    out_.begin("LengthRules");
    for (const auto& net_class : order_.length_classes()) length_policy(net_class, "LengthRule", true);
    for (const auto& policy : policies) length_policy(policy, "LengthRule");
    out_.end();
}

} // namespace diptrace::detail
