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
    XmlFootprintKeys keys;
    std::optional<std::size_t> placement{};
    std::string style{};
    bool centers_on_load = false;
};

class LibraryOutput : public XmlFootprintOutput {
public:
    LibraryOutput(xml::Writer& out, std::string_view version, bool current, bool pad_links, const xml::OutputContext& context)
        : XmlFootprintOutput({version, current, pad_links, current}, context, "dipxml", out) {}
    using XmlFootprintOutput::include_pcb_cache;
    using XmlFootprintOutput::include_pcb_placement;
    using XmlFootprintOutput::include_named_pad_style;
    using XmlFootprintOutput::footprint;
    using XmlFootprintOutput::pcb_footprint_frame;
    using XmlFootprintOutput::pad_styles;

    struct Definition { std::size_t index; bool keeps_placement_frame; };
    std::vector<Definition> footprint_definitions(std::span<const PhysicalTemplate>, std::size_t first_owned,
                                                  const XmlCatalogueOutput&, bool fiducials);
    void slot(const Record&, std::size_t index, std::span<const PhysicalTemplate>, std::span<const std::optional<std::size_t>>,
              const XmlCatalogueOutput&);

private:
    bool active_symbol_record(const Record&);
    std::int64_t group_key(const Record&, std::span<const std::int64_t>);
    std::int64_t pin_key(const Record&, const PhysicalTemplate* primary, bool assigns_pad);
    void part(const Record&, std::size_t index, const Record& slot, const Record& definition, const PhysicalTemplate*,
              const PhysicalTemplate* primary, const XmlCatalogueOutput&);
};

std::vector<LibraryOutput::Definition> LibraryOutput::footprint_definitions(std::span<const PhysicalTemplate> templates,
        std::size_t first_owned, const XmlCatalogueOutput& catalogue, bool fiducials) {
    // XML remeasures ordinary placed bodies on import. The cache keeps
    // its declared dimensions, and every owner keeps its local keys.
    // Independently retained library resources keep separate declarations.
    std::unordered_map<std::u16string, std::size_t> names;
    for (const auto& item : templates.subspan(first_owned)) ++names[item.pattern.text("Name")];

    const auto signature = [&](const PhysicalTemplate& item, const PcbFootprintComparison* comparison = nullptr) {
        const bool include_dimensions = item.pattern.integer("Type") >= 14;
        return capture([&] { footprint(item.index, item.keys, std::string_view{}, &catalogue, include_dimensions, comparison); });
    };
    const auto dimensions = [&](const PhysicalTemplate& item) {
        return pcb_saved_extents(item.index);
    };
    std::vector<Definition> definitions;
    definitions.reserve(templates.size());
    std::unordered_multimap<std::size_t, std::size_t> candidates;
    std::unordered_map<std::u16string, std::vector<std::size_t>> cached;
    struct Readback { LibraryFrame frame; std::string signature; };
    std::unordered_map<std::size_t, std::optional<Readback>> readbacks;
    // A cached template keeps its declared frame. Reusing it for an already
    // centered placement is safe when its decoded footprint is exactly the
    // placed body, including every saved selector and non-coordinate field.
    const auto reuse_cache = [&](const PhysicalTemplate& item, const std::u16string& name) -> std::optional<std::size_t> {
        if (!item.centers_on_load) return {};
        const auto group = cached.find(name);
        if (group == cached.end()) return {};
        std::optional<std::string> placement_body;
        for (const auto index : group->second) {
            const auto& candidate = templates[index];
            auto [entry, first] = readbacks.try_emplace(index);
            if (first) {
                const auto kind = candidate.pattern.integer("Type");
                const auto frame = pcb_footprint_frame(candidate.pattern, kind, fiducials, &candidate.keys);
                if (frame) {
                    const PcbFootprintComparison comparison{frame->center};
                    entry->second = Readback{*frame, signature(candidate, &comparison)};
                }
            }
            const auto& readback = entry->second;
            if (!readback || readback->frame.width != item.pattern.number("Width") ||
                    readback->frame.height != item.pattern.number("Height")) continue;
            if (!placement_body) {
                const PcbFootprintComparison comparison{};
                placement_body = signature(item, &comparison);
            }
            if (*placement_body == readback->signature) return index;
        }
        return {};
    };
    std::optional<std::size_t> previous;
    std::string previous_signature;
    for (std::size_t i = 0; i < templates.size(); ++i) {
        const auto& item = templates[i];
        if (i < first_owned) {
            definitions.push_back({i, false});
            continue;
        }
        const auto name = item.pattern.text("Name");
        if (names.at(name) == 1) {
            definitions.push_back({i, false});
            continue;
        }
        auto body = signature(item);
        const auto hash = std::hash<std::string_view>{}(body);
        const auto size = dimensions(item);
        const bool remeasured = item.placement.has_value() && item.pattern.integer("Type") < 14;
        std::optional<std::size_t> match;
        std::optional<std::size_t> compatible;
        if (previous && body == previous_signature && dimensions(templates[*previous]) == size) match = previous;
        if (!match) {
            const auto [begin, end] = candidates.equal_range(hash);
            for (auto entry = begin; entry != end; ++entry) {
                const auto index = entry->second;
                const auto& candidate = templates[index];
                const bool exact_size = dimensions(candidate) == size;
                if ((!exact_size && !remeasured)
                        || (previous && index == *previous ? body != previous_signature : body != signature(candidate)))
                    continue;
                if (exact_size) {
                    match = index;
                    break;
                }
                if (!compatible || index < *compatible) compatible = index;
            }
        }
        if (!match) match = compatible;
        const auto centered = match ? std::nullopt : reuse_cache(item, name);
        if (centered) {
            definitions.push_back({*centered, true});
            continue;
        }
        if (!match) {
            candidates.emplace(hash, i);
            if (!item.placement && item.pattern.integer("Type") < 14) cached[name].push_back(i);
        }
        definitions.push_back({match.value_or(i), false});
        previous = definitions.back().index;
        previous_signature = std::move(body);
    }
    return definitions;
}

bool LibraryOutput::active_symbol_record(const Record& row) {
    if (row.boolean("Enabled")) return true;
    const bool empty_drawing = row.kind() == "Shape" && row.integer("Type") == 0
        && !row.boolean("Locked") && !optional_boolean(row, "ShowPart", false)
        && !optional_boolean(row, "MarkingGenerated", false)
        && std::holds_alternative<Null>(row.get("Group", Null{})) && row.incoming().empty()
        && pcb_children(row, "Points_New", "pt").empty()
        && std::ranges::none_of(pcb_children(row, "TextLine", "pt"), [](const Record& line) {
            return !line.text("Text").empty();
        });
    if (empty_drawing)
        notices.add("inactive-empty-drawings", "Empty inactive drawing slots are omitted.", row,
            "No drawing, text or association is lost.", Severity::info);
    else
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

std::int64_t LibraryOutput::pin_key(const Record& pin, const PhysicalTemplate* primary, bool assigns_pad) {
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
    const auto number = pin.integer("Number");
    if (number >= 0 && assigns_pad && primary && !primary->keys.objects[0].empty()) {
        notices.add("unresolved-cached-pin", "DIPXML omits an unbound cached pin number.", pin,
            "The pin remains unassigned.");
        return -1;
    }
    return number;
}

void LibraryOutput::part(const Record& part, std::size_t index, const Record& slot, const Record& definition,
        const PhysicalTemplate* physical, const PhysicalTemplate* primary, const XmlCatalogueOutput& catalogue) {
    const auto verification = std::get<Tuple>(part.get("Verification", Tuple{}));
    const bool verified = std::ranges::any_of(verification, [](const auto& value) { return std::get<bool>(value); });
    if (!part.boolean("Enabled")) {
        constexpr std::string_view collections[]{"Pins", "Shapes", "Groups", "ModelBody"};
        const bool footprint_only = physical && !verified && !part.boolean("LockProperties")
            && part.text("PartName").empty() && part.text("ModelString").empty()
            && part.integer("PartType") == 0 && part.integer("Type") == 0 && part.integer("ShowNumbers") == 0
            && part.integer("Number1") == 0 && part.integer("Number2") == 0 && part.integer("ModelType") == 0
            && part.number("Width") == 0. && part.number("Height") == 0.
            && part.number("Origin_X") == 0. && part.number("Origin_Y") == 0.
            && std::ranges::none_of(collections, [&](auto name) {
                return part.child_count(name) && part.child(name).child_count();
            });
        if (footprint_only)
            notices.add("pcb-xml-empty-cached-symbol-state", "DIPXML initializes an empty cached symbol as enabled.", part,
                "The physical footprint remains available.", Severity::info);
        else
            notices.add("inactive-library-state", "DIPXML imports the symbol definition as enabled.", part,
                "The destination carries the symbol data.");
    }
    if (verified)
        notices.add("symbol-verification", "DIPXML omits saved symbol verification states.", part,
            "Verification can be repeated in the editor.");
    out.begin("Part");
    if (profile.current_fields) out.attribute("Id", static_cast<std::int64_t>(index));
    if (!part.text("RefDes").empty()) attr(part, "RefDes");
    const auto part_type = part.integer("PartType");
    out.attribute("PartType", xml_label(part_type, part_types));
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
    std::size_t pin_index = 0;
    for (const auto& pin : pins) if (active_symbol_record(pin)) {
        const auto key = profile.current_fields ? std::optional{pin_index} : std::nullopt;
        symbol_pin(pin, {}, pin_key(pin, primary, part_type == 0), group_key(pin, keys), pin.text("Name"), key);
        ++pin_index;
    }
    out.end();
    out.begin("Shapes");
    std::size_t drawing_index = 0;
    for (const auto& drawing : drawings) if (active_symbol_record(drawing)) {
        if (optional_boolean(drawing, "ShowPart", false) || optional_boolean(drawing, "MarkingGenerated", false))
            notices.add("cached-drawing-flags", "DIPXML omits symbol-drawing visibility and generation flags.", drawing,
                "The drawing retains its geometry and text.");
        const auto key = profile.current_fields ? std::optional{drawing_index} : std::nullopt;
        symbol_drawing(drawing, {}, group_key(drawing, keys), key);
        ++drawing_index;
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
    report_cached_user_field_label_omissions(notices, part);
    if (physical) {
        out.begin("Pattern"); out.attribute("Style", physical->style); out.end();
        const auto pattern = definition.child("Pattern");
        const auto connections = pcb_children(pattern, "InternalConnections", "IntCon");
        if (index && primary && (physical->style != primary->style || !connections.empty()))
            notices.add("pcb-xml-secondary-pattern", "DipTrace PCB Layout ignores this secondary footprint when opening DIPXML.",
                pattern, "The file retains the footprint. Use DIP to keep it when editing in DipTrace.", Severity::warning);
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

void LibraryOutput::slot(const Record& slot, std::size_t index, std::span<const PhysicalTemplate> templates,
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
    if (profile.current_fields) out.attribute("Id", static_cast<std::int64_t>(index));
    for (std::size_t i = 0; i < definitions.size(); ++i) {
        const auto& definition = definitions[i];
        part(definition.child("Part"), i, slot, definition, declared(definition.ordinal()), primary, catalogue);
    }
    out.end();
}

} // namespace

void PcbXmlEncoder::library_catalogues() {
    const auto cache = board_.child_count("CacheLib") ? board_.child("CacheLib") : Record{};
    const xml::OutputContext context{.units = units_.unit(), .diagnostics = options_diagnostics_};
    LibraryOutput stream(out_, name_, current(), !initial_profile(), context);
    XmlCatalogueOutput symbols(false), patterns(true, /*resolve_missing_labels=*/false);
    if (cache.valid() && cache.child_count("Categories")) symbols.seed(cache.child("Categories"));
    const auto pattern_categories = cache.valid() && cache.child_count("PatternCategories")
        ? cache.child("PatternCategories") : Record{};
    const bool declared_pattern_catalogue = pattern_categories.valid() && pattern_categories.child_count("Category");
    if (declared_pattern_catalogue) patterns.seed(pattern_categories);
    for (const auto& style : pcb_children(cache, "PadStyles", "PadStyle")) stream.include_named_pad_style(style);
    std::vector<PhysicalTemplate> templates;
    for (const auto& pattern : pcb_children(cache, "Patterns", "Pattern")) {
        if (!pcb_children(pattern, "InternalConnections", "IntCon").empty())
            throw ReferenceError("DIPXML requires an owning symbol for internal footprint connections at " + pattern.path());
        const auto index = stream.include_pcb_cache(pattern);
        templates.push_back({pattern, index, XmlFootprintKeys(pattern, {}, XmlFootprintScope::pcb_cache)});
    }
    const auto first_owned = templates.size();
    auto slots = pcb_children(cache, "Slots", "Slot");
    const auto links = pcb_children(board_, "DesignCache_Links", "Link");
    const auto count = optional_integer(board_, "DesignCache_Count", -1);
    if (count < -1 || (count >= 0 && static_cast<std::uint64_t>(count) >= links.size()))
        throw ReferenceError("DIPXML cache count must select an active link prefix");
    const bool full_selection = static_cast<std::uint64_t>(count + 1) == slots.size() && links.size() == slots.size();
    if (current() && full_selection) {
        std::vector<Record> selected;
        selected.reserve(links.size());
        std::vector<bool> used(slots.size());
        for (const auto& link : links) {
            const auto value = link.get("Slot");
            const auto* slot = std::get_if<Record>(&value);
            if (!slot || slot->ordinal() >= slots.size() || slots[slot->ordinal()] != *slot || used[slot->ordinal()])
                break;
            used[slot->ordinal()] = true;
            selected.push_back(*slot);
        }
        if (selected.size() == slots.size() && selected != slots) {
            notices_.add("pcb-xml-active-cache-order", "DIPXML writes cache slots in active selection order.",
                cache.child("Slots"), "The complete cache selection names each slot once.", Severity::info);
            slots = std::move(selected);
        }
    }
    if (!full_selection || !std::ranges::equal(links, slots,
            [](const Record& link, const Record& slot) { return link.get("Slot") == Value{slot}; }))
        notices_.add("library-cache-selection", "DIPXML rebuilds the active cache selection from its component definitions.", board_,
            "All owned definitions remain available.", Severity::info);

    std::vector<Record> parts;
    std::vector<std::vector<std::optional<std::size_t>>> definitions(slots.size());
    for (const auto& slot : slots) {
        auto& physical = definitions[slot.ordinal()];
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
            templates.push_back({pattern, index,
                XmlFootprintKeys(pattern, definition == primary ? std::move(reserved) : std::unordered_set<std::int64_t>{},
                                 XmlFootprintScope::pcb_cache)});
        }
    }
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
        const auto index = stream.include_pcb_placement(pattern, optional_boolean(component, "BottomSide", false), kind);
        const auto frame = stream.pcb_footprint_frame(pattern, kind, fiducials);
        // The receiving editor centers the template on its physical envelope.
        // Compensate the placement to keep geometry and markings in place.
        placements_.push_back({kind, {}, {}, frame ? frame->center : geometry::Point{}});
        templates.push_back({pattern, index, std::move(keys), component.ordinal()});
        const auto show = optional_integer(component, "ShowFiducial", 0);
        const bool include_fiducials = show == 1 || (show == 0 && fiducials);
        templates.back().centers_on_load = kind < 14 && kind == pattern.integer("Type") && include_fiducials == fiducials;
    }
    if (!cache.valid() && templates.empty()) return;
    if (notices_.enabled()) {
        // Check each owning footprint before sharing XML declarations.
        for (const auto& item : templates) {
            for (const auto& shape : pcb_children(item.pattern, "Shapes", "Shape")) {
                if (optional_integer(shape, "ShieldGroup", -1) != -1)
                    notices_.add("pattern-shield-group", "DIPXML export omits the drawing's shield-group assignment.",
                        shape, "The assignment remains available in the source model.");
            }
        }
    }
    for (const auto& part : parts) symbols.reserve(part);
    for (const auto& part : parts) symbols.include(part);
    // Current XML carries the physical selections inline when they already
    // have keys. A separate table can make the receiving editor rekey them.
    if (!current() || declared_pattern_catalogue || std::ranges::any_of(templates,
            [&](const auto& item) { return patterns.requires_generated_keys(item.pattern); })) {
        for (const auto& item : templates) patterns.reserve(item.pattern);
        for (const auto& item : templates) patterns.include(item.pattern);
    }
    const auto library = [&](std::string_view type) {
        out_.begin("Library");
        out_.attribute("Type", type);
        out_.attribute("Version", name_);
        out_.attribute("Units", unit_name(units_.unit()));
    };
    library("DipTrace-ComponentLibrary");
    library("DipTrace-PatternLibrary");
    stream.pad_styles();
    patterns.write(out_);
    const auto definitions_for_output = stream.footprint_definitions(templates, first_owned, patterns, fiducials);
    out_.begin("Patterns");
    std::size_t next_style = 0;
    for (std::size_t i = 0; i < templates.size(); ++i) {
        auto& item = templates[i];
        const auto [definition, keeps_placement_frame] = definitions_for_output[i];
        if (definition == i) {
            item.style = xml_pattern_style_key(next_style++);
            stream.footprint(item.index, item.keys, item.style, &patterns);
        } else item.style = templates[definition].style;
        if (item.placement) {
            auto& placement = placements_[*item.placement];
            placement.style = item.style;
            if (keeps_placement_frame) placement.shift = {};
            // These ordinal maps belong to the placement, even when omitted
            // rows or generated markings give it a shared definition.
            placement.members = std::move(item.keys.objects);
        }
    }
    out_.end();
    out_.end();
    if (const auto folders = pcb_children(cache, "Subfolders", "Folder"); !folders.empty()) {
        out_.begin("SubFolders");
        for (const auto& folder : folders) copy(folder, "Item", "Name");
        out_.end();
    }
    symbols.write(out_);
    out_.begin("Components");
    for (std::size_t index = 0; index < slots.size(); ++index) {
        const auto& slot = slots[index];
        stream.slot(slot, index, templates, definitions[slot.ordinal()], symbols);
    }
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
